#include "graph.h"

#include <iostream>
#include <vector>

void runFrame(const CompiledGraph& plan, const FrameEvent& frame) {
    Channels c({Fact::DriverSelected}, {});
    c.event.update({frame});
    Barrier<Id> join(plan.required);
    LastValue<bool> ready;

    // 第一轮，执行检查节点
    std::vector<Facts> writes;
    std::vector<Id> completed;
    for (const Id id : {"Landmark", "Quality"}) {
        const auto& node = plan.nodes.at(id);
        StateUpdate u = node.call(c);
        if (!u.facts.empty())
            writes.push_back(u.facts);
        if (node.writesJoin)
            completed.push_back(id);
    }
    bool changes = c.current.update(writes);
    join.update(completed);

    // 第二轮，执行汇合节点
    const auto& judge = plan.nodes.at("Evaluate");
    if(!judge.waitsJoin || !join.isAvailable()) {
        throw std::logic_error("Evaluate should wait for join");
    }
    StateUpdate res = judge.call(c);
    ready.update({res.ready.value()});
    join.consume();

    std::cout
    << frame.frameId
    << " facts=" << c.current.get().size()
    << " changed=" << changes
    << " ready=" << ready.get()
    << std::endl;
}

int main() {
    std::cout << std::boolalpha;

    Graph g;
    g.addNode("Landmark", checkPoints, Field::Event);
    g.addNode("Quality", checkEyes, Field::Event);
    g.addNode("Evaluate", evaluateFacts, Field::CurrentFacts);
    g.addJoin({"Landmark", "Quality"}, "Evaluate");
    const auto plan = g.compile();
    runFrame(plan, {101, 7, 68, Quality{0.20f, 0.30f}});
    runFrame(plan, {105, 7, 68, std::nullopt});
}