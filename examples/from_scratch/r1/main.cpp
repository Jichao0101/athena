#include "channel.h"
#include "event_review.h"
#include "version.h"

#include <iostream>

void check (bool ok, const char* message) {
    if (!ok) {
        throw std::logic_error(message);
    }
}

void runFrame(const FrameEvent& input, bool expected, std::size_t count) {
    // 创建单值通道
    LastValue<FrameEvent> event;
    LastValue<bool> ready;

    // 准备初始事实
    Facts initial;
    initial.push_back(Fact::DriverSelected);

    // 创建累积通道
    Aggregate<Facts> facts(initial, appendFacts);

    // 创建控制通道
    std::set<Node> required;
    required.insert(Node::Landmark);
    required.insert(Node::Quality);
    Barrier<Node> join(required);

    // 创建版本管理对象
    Versions v;

    // 提交输入帧
    std::vector<FrameEvent> frames;
    frames.push_back(input);
    bool changed = event.update(frames);
    v.bump(Key::Event, changed);

    // 判断两个节点的执行条件
    bool readable = event.isAvailable();
    bool runLM = v.pending(Node::Landmark, Key::Event, readable);
    bool runQM = v.pending(Node::Quality, Key::Event, readable);
    check(runLM && runQM, "missing frame");

    // 第一轮，执行节点
    StateUpdate lm;
    StateUpdate fq;
    {
        const FrameEvent& frame = event.get();
        const Facts& before = facts.get();
        State view {
            frame,
            before
        };
        // 验证本轮初始状态
        check(view.facts == initial, "invalid initial facts");
        lm = checkLandmarks(view);
        // 验证landmark未提前写入
        check(view.facts == initial, "eraly landmakr write");
        fq = checkQuality(view);
        // 验证quality未提前写入
        check(view.facts == initial, "early quality write");
    }
    // 收集业务更新
    std::vector<Facts> writes;
    if (!lm.facts.empty()) {
        writes.push_back(lm.facts);

    }
    if (!fq.facts.empty()) {
        writes.push_back(fq.facts);
    }
    // 收集执行完成信号
    std::vector<Node> completed;
    completed.push_back(Node::Landmark);
    completed.push_back(Node::Quality);

    //记录第一轮已见版本
    v.acknowledge(Node::Landmark, Key::Event);
    v.acknowledge(Node::Quality, Key::Event);

    // 提交第一轮业务数据更新
    bool factsChanged = facts.update(writes);
    v.bump(Key::Facts, factsChanged);

    // 提交第一轮控制信号更新
    bool joinChanged = join.update(completed);
    v.bump(Key::Join, joinChanged);

    // 第二轮执行evaluate
    // 判断汇合条件
    bool available = join.isAvailable();
    bool runJudge = v.pending(Node::Evaluate, Key::Join, available);
    check(runJudge, "incomplete join");
    check(!ready.isAvailable(), "early decision");
    check(facts.get().size() == count, "incomplete facts");

    StateUpdate decision;
    {
        const FrameEvent& frame = event.get();
        const Facts& after = facts.get();
        State view {frame, after};
        decision = evaluate(view);
    }

    // 准备最终写入
    check(decision.ready.has_value(), "no decision");
    std::vector<bool> results;
    results.push_back(decision.ready.value());

    // 记录已见版本，消费汇合信号
    v.acknowledge(Node::Evaluate, Key::Join);
    bool consumed = join.consume();
    v.bump(Key::Join, consumed);

    // 提交业务结果
    bool published = ready.update(results);
    v.bump(Key::Ready, published);

    // 验证最终执行进度
        Version seen =
        v.seen.at(Node::Evaluate)
              .at(Key::Join);

    Version current =
        v.current.at(Key::Join);

    bool open =
        join.isAvailable();

    bool again = v.pending(
        Node::Evaluate,
        Key::Join,
        open
    );

    check(
        seen == 1 && current == 2,
        "join versions"
    );

    check(
        !open && !again,
        "stale join"
    );

    check(
        ready.get() == expected,
        "wrong decision"
    );

    // 最终输出结果
        std::cout
        << std::boolalpha
        << input.frameId
        << " driver=" << input.driverId
        << " facts=" << facts.get().size()
        << " ready=" << ready.get()
        << " join=" << current
        << " seen=" << seen
        << '\n';
}

int main() {
    FrameEvent frame{};

    // 101：两个条件都满足
    frame.frameId = 101;
    frame.driverId = 7;
    frame.landmarkCount = 68;
    frame.quality = Quality{0.20f, 0.30f};

    runFrame(frame, true, 3);

    // 102：单眼遮挡超限
    frame.frameId = 102;
    frame.quality = Quality{0.75f, 0.20f};

    runFrame(frame, false, 2);

    // 103：双眼同时遮挡
    frame.frameId = 103;
    frame.quality = Quality{0.65f, 0.65f};

    runFrame(frame, false, 2);

    // 104：关键点数量不足
    frame.frameId = 104;
    frame.landmarkCount = 67;
    frame.quality = Quality{0.20f, 0.30f};

    runFrame(frame, false, 2);

    // 105：关键点不足，质量结果缺失
    frame.frameId = 105;
    frame.quality.reset();

    runFrame(frame, false, 1);
}