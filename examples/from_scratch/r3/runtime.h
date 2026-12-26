#pragma once
#include "step.h"

namespace athena {

// [手写 09] 区分共享计划、每次运行的状态和调试轨迹。Result 可直接使用。
class RunContext {
    friend class Runtime;
    std::shared_ptr<const detail::Program> program;
    detail::Store store;
    detail::Seen seen;
    std::size_t committed = 0;
    bool failed = false;
    std::vector<Step> trace;

    explicit RunContext(std::shared_ptr<const detail::Program> p)
        : program(std::move(p)), store(program->layout.create()) {}
public:
    std::size_t steps() const { return committed; }
};

class Result {
    friend class Runtime;
    detail::Store store;
    Result(detail::Store data, std::vector<Step> log)
        : store(std::move(data)), trace(std::move(log)) {}
public:
    std::vector<Step> trace;

    template<class T>
    bool has(const Field<T>& f) const { return store.channel(f).available(); }

    template<class T>
    const T& read(const Field<T>& f) const & { return store.read(f); }

    template<class T>
    const T& read(const Field<T>&) const && = delete;
};

// [手写 10] 实现 start、step、finish 和 run。每次 step 最多提交一轮。
class Runtime {
    std::size_t limit;
    bool reverse;
public:
    explicit Runtime(std::size_t maxSteps = 64, bool reverseOrder = false)
        : limit(maxSteps), reverse(reverseOrder) {}

    RunContext start(const Plan& plan, Write input) const {
        Writes inputs;
        inputs.push_back(std::move(input));
        return start(plan, std::move(inputs));
    }

    RunContext start(const Plan& plan, Writes inputs) const {
        if (!plan.program) throw std::logic_error("empty plan");
        const auto& p = *plan.program;
        bool triggered = false;
        for (const auto& w : inputs) {
            auto it = p.layout.types.find(w.key);
            if (it == p.layout.types.end() || it->second != w.value.type())
                throw std::invalid_argument("invalid input: " + w.key);
            if (p.outputs.count(w.key) && !p.entries.count(w.key))
                throw std::invalid_argument("cannot seed internal output: " + w.key);
            if (p.entries.count(w.key)) triggered = true;
        }
        if (!triggered) throw std::invalid_argument("no entry input");
        RunContext ctx(plan.program);
        std::vector<detail::Task> seed;
        seed.push_back({"", {}, std::move(inputs)});
        detail::applyWrites(ctx.store, ctx.seen, seed);
        return ctx;
    }

    // 只有成功提交后才推进轮次。无就绪任务时返回 false。
    bool step(RunContext& ctx) const {
        if (!ctx.program || ctx.failed) throw std::logic_error("invalid run context");
        auto tasks = detail::schedule(*ctx.program, ctx.store, ctx.seen);
        if (tasks.empty()) return false;
        if (ctx.committed >= limit) throw std::runtime_error("step limit");
        try {
            detail::execute(*ctx.program, ctx.store, tasks, reverse);
            Step record;
            for (const auto& task : tasks) {
                record.nodes.push_back(task.id);
                for (const auto& w : task.writes) ++record.writes[w.key];
            }
            detail::applyWrites(ctx.store, ctx.seen, tasks);
            record.versions = ctx.store.version;
            ctx.trace.push_back(std::move(record));
            ++ctx.committed;
            return true;
        } catch (...) {
            // 可能已原地更新部分通道，失败上下文必须丢弃。
            ctx.failed = true;
            throw;
        }
    }

    Result finish(RunContext ctx) const {
        while (step(ctx)) {}
        return Result(std::move(ctx.store), std::move(ctx.trace));
    }

    Result run(const Plan& plan, Write input) const {
        return finish(start(plan, std::move(input)));
    }

    Result run(const Plan& plan, Writes inputs) const {
        return finish(start(plan, std::move(inputs)));
    }
};

} // namespace athena
