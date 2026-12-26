#pragma once
#include "runtime.h"

namespace dms {
using athena::Field;
using athena::Graph;
using athena::Plan;

// 合成图像携带模型替身所需的观测值。实际应用可换为只读图像缓冲区。
// [直接使用] 业务类型、合成输入和模型替身可直接复用。
struct Eyes { float left, right; };
struct Frame {
    int id, capturedMs;
    bool driverPresent;
    int pointCount;
    std::optional<Eyes> occlusion;
};
using Image = std::shared_ptr<const Frame>;

inline Image sample(int id, int points = 68,
                    std::optional<Eyes> eyes = Eyes{0.2f, 0.3f},
                    bool present = true, int ms = 0) {
    return std::make_shared<const Frame>(Frame{id, ms, present, points, eyes});
}

struct Face { int track; bool driverSeat; };
struct Faces { int frame; std::vector<Face> items; };
struct Driver { int frame; std::optional<int> track; };

// 帧号属于本次模型运行。即使没有有效观测，结果仍能标明来源。
struct Landmarks { int track, count; };
struct EyeQuality { int track; Eyes eyes; };
struct LandmarkResult { int frame; std::optional<Landmarks> value; };
struct QualityResult { int frame; std::optional<EyeQuality> value; };

struct GazeInput { int frame, track, count; Eyes eyes; };
struct Prepared {
    int frame;
    std::optional<int> track;
    std::optional<GazeInput> input;
    std::string reason;
};
struct DmsResult {
    int frame;
    std::optional<int> track;
    bool ready;
    std::string reason;
};

inline const Field<Image> image{"image"};
inline const Field<Faces> faces{"faces"};
inline const Field<Driver> driver{"driver"};
inline const Field<LandmarkResult> landmarks{"landmarks"};
inline const Field<QualityResult> quality{"quality"};
inline const Field<Prepared> prepared{"prepared"};
inline const Field<DmsResult> output{"output"};

inline Faces detect(const Image& img) {
    if (!img) throw std::invalid_argument("empty image");
    Faces out{img->id, {}};
    if (img->driverPresent) out.items.push_back({7, true});
    return out;
}

inline Driver selectDriver(const Faces& all) {
    for (const auto& face : all.items)
        if (face.driverSeat) return {all.frame, face.track};
    return {all.frame, std::nullopt};
}

// 两个模型均发布本帧的完整结果。无有效观测时仅 value 为空。
inline LandmarkResult landmarkNode(const Image& img, const Driver& d) {
    if (!img) throw std::invalid_argument("empty image");
    if (!d.track || img->pointCount < 68) return {img->id, std::nullopt};
    return {img->id, Landmarks{*d.track, img->pointCount}};
}

inline QualityResult qualityNode(const Image& img, const Driver& d) {
    if (!img) throw std::invalid_argument("empty image");
    if (!d.track || !img->occlusion) return {img->id, std::nullopt};
    return {img->id, EyeQuality{*d.track, *img->occlusion}};
}

// [手写 11] 直接读三个独立字段，校验帧号、观测和跟踪编号。
inline Prepared prepareGazeInput(const Driver& d, const LandmarkResult& lm,
                                 const QualityResult& q) {
    auto skip = [&](std::string reason) {
        return Prepared{d.frame, d.track, std::nullopt, std::move(reason)};
    };
    if (lm.frame != d.frame || q.frame != d.frame) return skip("frame mismatch");
    if (!d.track) return skip("no driver");
    if (!lm.value) return skip("insufficient landmarks");
    if (!q.value) return skip("missing quality");
    if (lm.value->track != *d.track || q.value->track != *d.track)
        return skip("track mismatch");
    GazeInput input{d.frame, *d.track, lm.value->count, q.value->eyes};
    return {d.frame, d.track, input, ""};
}

// 仅表示视线模型的输入是否可用，阈值为本例的测试参数。
inline DmsResult evaluate(const Prepared& p) {
    if (!p.input) return {p.frame, p.track, false, p.reason};
    const auto& eyes = p.input->eyes;
    bool blocked = (eyes.left >= 0.6f && eyes.right >= 0.6f)
                || eyes.left >= 0.7f || eyes.right >= 0.7f;
    return {p.frame, p.track, !blocked, blocked ? "occluded" : "ready"};
}

inline Image prepareQuality(const Image& img) { return img; }

// [手写 12] 先写普通图，再加延迟分支。只用 addJoin 表达两个模型都要完成。
inline Plan makePlan(bool delayQuality = false) {
    Graph g;
    g.addNode("Detect", faces, detect, image);
    g.addNode("SelectDriver", driver, selectDriver, faces);
    g.addNode("Landmark", landmarks, landmarkNode, image, driver);
    g.on("Detect", image);
    g.addEdge("Detect", "SelectDriver");
    g.addEdge("SelectDriver", "Landmark");

    if (delayQuality) {
        // 仅用于把质量分支延迟一个 Superstep，复用同一图像缓冲区。
        Field<Image> crop{"crop"};
        g.addNode("PrepareQuality", crop, prepareQuality, image);
        g.addNode("Quality", quality, qualityNode, crop, driver);
        g.addEdge("SelectDriver", "PrepareQuality");
        g.addEdge("PrepareQuality", "Quality");
    } else {
        g.addNode("Quality", quality, qualityNode, image, driver);
        g.addEdge("SelectDriver", "Quality");
    }

    g.addNode("PrepareGazeInput", prepared, prepareGazeInput, driver, landmarks, quality);
    g.addJoin({"Landmark", "Quality"}, "PrepareGazeInput");
    g.addNode("Evaluate", output, evaluate, prepared);
    g.addEdge("PrepareGazeInput", "Evaluate");
    return g.compile();
}
} // namespace dms
