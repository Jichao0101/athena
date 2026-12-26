// [直接使用] DMS、调度、续跑与派发的回归用例。
#include "dispatch.h"
#include <iostream>
#include <stdexcept>

namespace {
using namespace dms;
using namespace athena;

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class F>
void rejects(F action, const std::string& expected) {
    try { action(); }
    catch (const std::exception& e) {
        if (std::string(e.what()).find(expected) != std::string::npos) return;
        throw;
    }
    throw std::logic_error("expected failure: " + expected);
}

using Nodes = std::vector<std::string>;
void testDms() {
    const auto plan = makePlan();
    const Runtime runtime;
    for (const auto& frame : {sample(101), sample(105,68,std::nullopt),
                              sample(105,67,std::nullopt), sample(106,68,Eyes{0.7f,0.1f}),
                              sample(107,68,Eyes{0.6f,0.6f}), sample(108,68,std::nullopt,false),
                              sample(109,67)}) {
        auto a = runtime.run(plan, put(image, frame));
        auto b = Runtime{64,true}.run(plan, put(image, frame));
        const auto& out = a.read(output);
        check(a.trace.size() == 5, "wrong step count");
        check(a.trace[0].nodes == Nodes{"Detect"} && a.trace[1].nodes == Nodes{"SelectDriver"},
              "wrong entry order");
        check(a.trace[2].nodes == Nodes{"Landmark","Quality"}, "not the same step");
        check(a.trace[3].nodes == Nodes{"PrepareGazeInput"} && a.trace[4].nodes == Nodes{"Evaluate"},
              "wrong join");
        check(out.frame == frame->id && out.ready == (frame->id == 101), "wrong DMS decision");
        check(b.read(output).reason == out.reason && b.trace.back().versions == a.trace.back().versions,
              "execution order changed output");
        const auto& lm = a.read(landmarks);
        const auto& q = a.read(quality);
        const auto& both = a.trace[2];
        check(both.writes.at("landmarks") == 1 && both.writes.at("quality") == 1 &&
              both.versions.at("landmarks") == 1 && both.versions.at("quality") == 1,
              "each branch must publish exactly one independent result");
        check(lm.frame == frame->id && q.frame == frame->id, "invalid source frame");
        check(lm.value.has_value() == (frame->driverPresent && frame->pointCount >= 68)
              && q.value.has_value() == (frame->driverPresent && frame->occlusion.has_value()),
              "validity differs from observation");
        if (frame->id == 101) {
            check(out.track == 7 && a.read(prepared).input.value().eyes.right == 0.3f, "wrong eyes");
        } else if (frame->id == 105 && frame->pointCount == 68) {
            check(out.reason == "missing quality", "missing quality not reported");
        } else if (frame->id == 105 || frame->id == 109) {
            check(out.reason == "insufficient landmarks", "missing landmarks not reported");
        } else if (frame->id == 108) {
            check(!out.track && out.reason == "no driver", "no driver");
        } else check(out.reason == "occluded", "threshold");
    }
    Driver d{101,7};
    LandmarkResult lm{101,Landmarks{7,68}};
    QualityResult q{100,EyeQuality{7,{0.2f,0.3f}}};
    check(prepareGazeInput(d,lm,q).reason == "frame mismatch", "accepted stale frame");
    q = {101,EyeQuality{8,{0.2f,0.3f}}};
    check(prepareGazeInput(d,lm,q).reason == "track mismatch", "accepted wrong driver");
}

// 同一轮替换图像并检测时，Detect 必须仍然读到轮初的第 101 帧。
void testVisibility() {
    Field<Image> next{"next"};
    // image 是内部输出，先用一个独立节点注入首帧，再用其完成信号启动两个任务。
    Graph pipeline;
    Field<Image> original{"original"};
    pipeline.addNode("Seed",image,prepareQuality,original);
    pipeline.on("Seed",original);
    pipeline.addNode("Advance",image,prepareQuality,next);
    pipeline.addNode("Detect",faces,detect,image);
    pipeline.addEdge("Seed","Advance");
    pipeline.addEdge("Seed","Detect");
    pipeline.addNode("SelectDriver",driver,selectDriver,faces);
    pipeline.addJoin({"Advance","Detect"},"SelectDriver");
    pipeline.addEdge("Detect","SelectDriver");
    auto plan = pipeline.compile();
    for (bool reverse : {false,true}) {
        auto r = Runtime{64,reverse}.run(plan,Writes{put(original,sample(101)),put(next,sample(202))});
        check(r.read(image)->id==202 && r.read(faces).frame==101 && r.read(driver).frame==101,
              "same-step write became visible");
        check(r.trace.size()==3 && r.trace.back().nodes==Nodes{"SelectDriver"} &&
              r.trace.back().versions.at("driver")==1, "triggered twice in one step");
    }
}

void testPause() {
    const auto plan = makePlan(true);
    Runtime first;
    auto ctx = first.start(plan, put(image, sample(101)));
    for (int i=0; i<3; ++i) {
        bool advanced = first.step(ctx);
        check(advanced, "stopped too early");
    }
    check(ctx.steps() == 3, "wrong pause boundary");
    auto other = first.run(plan, put(image, sample(105,67,std::nullopt)));
    check(!other.read(output).ready, "runs mixed");
    Runtime second;
    auto resumed = second.finish(std::move(ctx));
    auto direct = first.run(plan, put(image, sample(101)));
    check(resumed.trace.size() == 6 && resumed.trace[2].nodes == Nodes{"Landmark","PrepareQuality"}
          && resumed.trace[3].nodes == Nodes{"Quality"}
          && resumed.trace[4].nodes == Nodes{"PrepareGazeInput"}
          && resumed.trace[5].nodes == Nodes{"Evaluate"}, "resume replayed wrong nodes");
    check(resumed.read(output).ready && resumed.read(output).frame == 101 &&
          resumed.trace.back().versions == direct.trace.back().versions, "wrong resumed state");
    const auto& early = resumed.trace[2].versions;
    const auto& late = resumed.trace[3].versions;
    check(early.at("landmarks") == 1 && early.at("quality") == 0 &&
          late.at("landmarks") == 1 && late.at("quality") == 1, "wrong delayed versions");
}

void testBinding() {
    Runtime runtime;
    auto plan = makePlan();
    rejects([&]{ runtime.run(plan, put(Field<int>{"image"},1)); }, "invalid input");
    rejects([&]{ runtime.run(plan, put(Field<int>{"unknown"},1)); }, "invalid input");
    rejects([&]{ runtime.run(plan, Writes{put(image,sample(101)),put(quality,QualityResult{101,std::nullopt})}); },
            "internal output");
    Graph bad;
    bad.addNode("Detect",faces,detect,image);
    bad.on("Detect",Field<int>{"image"});
    rejects([&]{ bad.compile(); }, "field type conflict");
    Graph g;
    Field<Image> other{"otherCamera"};
    g.addNode("Detect",faces,detect,image);
    g.addNode("SelectDriver",driver,selectDriver,faces);
    g.addNode("Landmark",landmarks,landmarkNode,image,driver);
    g.addNode("Quality",quality,qualityNode,other,driver);
    g.on("Detect",image);
    g.addEdge("Detect","SelectDriver");
    g.addEdge("SelectDriver","Landmark");
    g.addEdge("SelectDriver","Quality");
    g.addJoin({"Landmark","Quality"},"Prepare");
    g.addNode("Prepare",prepared,prepareGazeInput,driver,landmarks,quality);
#ifdef R3_BAD_BINDING
    g.addNode("Wrong",quality,qualityNode,driver,image);
#endif
    auto misbound = g.compile();
    Writes inputs{put(image,sample(101)),put(other,sample(202))};
    auto mixed = runtime.run(misbound,inputs);
    check(mixed.read(prepared).reason == "frame mismatch","same-type misbinding undetected");
    rejects([&]{ runtime.run(misbound,put(image,sample(101))); }, "missing input");
    rejects([&]{ Runtime{2}.run(plan,put(image,sample(101))); }, "step limit");
}

using Starts = std::vector<std::pair<int,int>>;
Starts replay(Trigger policy, int first = 50) {
    auto plan = makePlan();
    Runtime runtime;
    Dispatch gate(policy);
    Image active;
    int done = 0;
    int durations[] = {first,60,30,40};
    Starts starts;
    for (int t=0; t<170 || active; ++t) {
        if (t <= 132 && t % 33 == 0) gate.push(sample(1+t/33,68,Eyes{0.2f,0.3f},true,t));
        if (t == 170) gate.stop();
        if (active && t == done) {
            auto result = runtime.run(plan,put(image,active));
            check(result.read(output).frame == active->id && result.read(output).ready,"wrong frame");
            gate.complete();
            active.reset();
        }
        if (t % 40 == 0) gate.tick();
        if (t==0 || t==20 || t==25 || t==120) gate.signal();
        check(gate.cached() <= 2, "history overflow");
        if (auto selected = gate.tryStart()) {
            check(!active && t<170,"slot or stop violated");
            active = std::move(selected);
            done = t + durations[starts.size()<3 ? starts.size() : 3];
            starts.emplace_back(t,active->id);
        }
    }
    return starts;
}

void testDispatch() {
    Starts expected{{0,1},{50,2},{110,4},{140,5}};
    check(replay(Trigger::Continuous)==expected,"continuous");
    check(replay(Trigger::Periodic)==Starts{{0,1},{80,3},{160,5}},"periodic");
    check(replay(Trigger::ImageUpdate)==expected,"update");
    check(replay(Trigger::Signal)==Starts{{0,1},{50,2},{120,4}},"signal");
    check(replay(Trigger::Continuous,10).at(1)==std::make_pair(10,1),"repeat");
    check(replay(Trigger::ImageUpdate,10).at(1)==std::make_pair(33,2),"wait for new frame");

    Dispatch gate(Trigger::Continuous,1);
    check(!gate.tryStart(),"empty cache");
    gate.push(sample(1));
    auto lease = gate.tryStart();
    std::weak_ptr<const Frame> weak = lease;
    gate.push(sample(2));
    gate.stop();
    check(lease && lease->id==1 && !weak.expired(),"premature release");
    gate.complete();
    lease.reset();
    check(weak.expired() && !gate.tryStart(),"stop or lifetime");
}
} // namespace

int main() {
    testDms();
    testVisibility();
    testPause();
    testBinding();
    testDispatch();
    std::cout << "PASS: DMS, same-step visibility, delayed join, pause/resume, binding, four triggers\n";
}
