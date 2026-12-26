// [直接使用] 独立图验证归约与冲突，仅依赖 Runtime 和标准库。
#include "runtime.h"
#include <iostream>

namespace {
using namespace athena;
const Field<int> event{"event"};
const Field<std::string> logField{"log"};
const Field<std::string> report{"report"};

std::optional<std::string> sourceA(const int& mask) {
    if (mask & 1) return "A";
    return std::nullopt;
}
std::optional<std::string> sourceB(const int& mask) {
    if (mask & 2) return "B";
    return std::nullopt;
}
std::string append(const std::string& prior, const std::string& delta) {
    return prior + delta;
}
std::string readLog(const std::string& log) { return log; }

void addNodes(Graph& g) {
    g.addNode("A", logField, sourceA, event);
    g.addNode("B", logField, sourceB, event);
    g.addNode("Read", report, readLog, logField);
    g.on("A", event);
    g.on("B", event);
    g.addJoin({"A", "B"}, "Read");
}

void check(bool ok, const char* msg) {
    if (!ok) throw std::logic_error(msg);
}

template<class Fn>
void rejects(Fn action, const std::string& expected) {
    try { action(); }
    catch (const std::exception& e) {
        if (std::string(e.what()).find(expected) != std::string::npos) return;
        throw;
    }
    throw std::logic_error("expected error: " + expected);
}

void testBatches(bool policyFirst) {
    Graph g;
    if (policyFirst) g.aggregate(logField, std::string{"_"}, append);
    addNodes(g);
    if (!policyFirst) g.aggregate(logField, std::string{"_"}, append);
    const auto plan = g.compile();

    // 非交换归约可以检测执行顺序是否意外影响了提交顺序。
    for (bool reverse : {false, true}) {
        Runtime runtime(64, reverse);
        struct Case { int mask; const char* expected; std::size_t writes; };
        for (auto c : {Case{3,"_AB",2}, Case{0,"_",0}, Case{1,"_A",1}, Case{2,"_B",1}}) {
            const auto r = runtime.run(plan, put(event, c.mask));
            check(r.trace.size() == 2 && r.trace.back().nodes == std::vector<std::string>{"Read"},
                  "completion must trigger Read exactly once");
            const auto& first = r.trace.front();
            auto n = first.writes.count("log") ? first.writes.at("log") : 0;
            check(n == c.writes, "lost a delta");
            check(first.versions.at("log") == (n == 0 ? 0u : 1u), "wrong batch version");
            check(r.read(report) == c.expected && r.read(logField) == c.expected, "wrong reduction");
        }
    }
    g.aggregate(logField, std::string{}, append);
    rejects([&]{ g.compile(); }, "duplicate policy");
}

void testDefaultConflict() {
    Graph g;
    addNodes(g);
    const auto plain = g.compile();
    Runtime runtime;
    auto ctx = runtime.start(plain, put(event, 3));
    rejects([&]{ runtime.step(ctx); }, "multiple writes");
    check(ctx.steps()==0, "failed commit counted");
    rejects([&]{ runtime.step(ctx); }, "invalid run context");
    g.aggregate(logField, std::string{}, append);
    auto ok = runtime.run(g.compile(), put(event,3));
    check(ok.read(report) == "AB", "late policy ignored");
    rejects([&]{ runtime.run(plain,put(event,3)); }, "multiple writes");
}
} // namespace

int main() {
    testBatches(true);
    testBatches(false);
    testDefaultConflict();
    std::cout << "PASS: Aggregate order, batch versions, isolation, empty writes, conflicts\n";
}
