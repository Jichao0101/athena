#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/* 业务定义*/
struct Quality {
    float left;
    float right;
};

struct FrameEvent {
    std::uint64_t frameId;
    int driverId;
    int landmarkCount;
    std::optional<Quality> quality;
};

enum class Fact {
    DriverSelected,
    LandmarksOK,
    QualityOK
};

using Facts = std::vector<Fact>;

inline Facts appendFacts(
    const Facts& old,
    const Facts& delta)
{
    Facts out = old;

    out.insert(
        out.end(),
        delta.begin(),
        delta.end()
    );

    return out;
}

struct State {
    const FrameEvent& frame;
    const Facts& facts;
};

struct StateUpdate {
    Facts facts;
    std::optional<bool> ready;
};

// 业务节点无需知道引擎怎样存储数据、管理版本、选择任务
inline StateUpdate checkLandmarks(const State& state) {
    StateUpdate update;
    if (state.frame.landmarkCount >= 68) {
        update.facts.push_back(Fact::LandmarksOK);
    }
    return update;
}

inline StateUpdate checkQuality(const State& state) {
    StateUpdate update;
    if (!state.frame.quality.has_value())
        return update;
    const Quality& q = state.frame.quality.value();
    const float threshold = 0.6f;
    const double singleLimit  = threshold + 0.1;
    bool both = q.left >= threshold && q.right >= threshold;
    bool single = q.left >= singleLimit || q.right >= singleLimit;
    if (!both && !single)
        update.facts.push_back(Fact::QualityOK);
    return update;
}

inline StateUpdate evaluate(const State& state) {
    StateUpdate update;
    const Facts& facts = state.facts;
    auto lm = std::find(facts.begin(), facts.end(), Fact::LandmarksOK);
    auto fq = std::find(facts.begin(), facts.end(), Fact::QualityOK);
    update.ready = lm != facts.end() && fq != facts.end();
    return update;
}