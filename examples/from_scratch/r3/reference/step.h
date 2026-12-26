#pragma once
#include "graph.h"

namespace athena {

struct Step {
    std::vector<std::string> nodes;
    std::map<std::string, std::size_t> writes;
    Versions versions;
};

namespace detail {
using Seen = std::map<std::string, Versions>;

// [手写 06] 实现 Task 与 schedule。一个节点的所有就绪触发源合成一个任务。
struct Task {
    std::string id;
    Names fired;
    Writes writes;
};

inline std::vector<Task> schedule(const Program& p, const Store& store, const Seen& seen) {
    std::vector<Task> tasks;
    for (const auto& [id, node] : p.nodes) {
        Names fired;
        auto history = seen.find(id);
        for (const auto& key : node.triggers) {
            auto previous = history != seen.end() && history->second.count(key)
                          ? history->second.at(key) : 0;
            if (store.data.at(key)->available() && store.version.at(key) > previous)
                fired.insert(key);
        }
        if (!fired.empty()) tasks.push_back({id, std::move(fired), {}});
    }
    return tasks;
}

// reverse 只改变执行顺序，用于验证提交结果与完成先后无关。
// [手写 07] 只读轮初状态，业务写入和完成通知都放入当前任务。
inline void execute(const Program& p, const Store& store,
                    std::vector<Task>& tasks, bool reverse) {
    for (std::size_t i = 0; i < tasks.size(); ++i) {
        auto& task = tasks[reverse ? tasks.size() - 1 - i : i];
        const auto& node = p.nodes.at(task.id);
        task.writes = node.invoke(store);
        // 即使没有业务增量，正常完成仍通知所有下游屏障。
        for (const auto& key : node.emits) task.writes.push_back({key, task.id});
    }
}

// [手写 08] 记住已见版本，归集写入，消费旧信号，最后按通道提交。
inline void applyWrites(Store& store, Seen& seen, std::vector<Task>& tasks) {
    Names used;
    std::map<std::string, Batch> batches;
    // tasks 始终按节点名排序，归约顺序固定。
    for (auto& task : tasks) {
        for (const auto& key : task.fired) {
            seen[task.id][key] = store.version.at(key);
            used.insert(key);
        }
        for (auto& w : task.writes) batches[w.key].push_back(std::move(w.value));
    }
    // 未到齐的屏障不在 used 内。先消费旧信号，再写入本轮新信号。
    for (const auto& key : used)
        if (store.data.at(key)->consume()) ++store.version.at(key);

    for (const auto& [key, batch] : batches)
        if (store.data.at(key)->update(batch)) ++store.version.at(key);
}

} // namespace detail
} // namespace athena
