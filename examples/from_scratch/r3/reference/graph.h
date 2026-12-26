#pragma once
#include "channel.h"
#include <type_traits>

namespace athena {
namespace detail {

using Adapter = std::function<Writes(const Store&)>;

// [手写 04] 展开 inputs 参数包，处理完整返回值和可选增量。
template<class R, class Ret, class... Args>
Adapter compileNode(Layout& layout, Field<R> output,
                    Ret (*fn)(const Args&...), Field<Args>... inputs) {
    static_assert(std::is_same_v<Ret, R> || std::is_same_v<Ret, std::optional<R>>,
                  "return type must be R or optional<R>");
    layout.ensure(output);
    (layout.ensure(inputs), ...);
    return [=](const Store& store) -> Writes {
        auto result = fn(store.read(inputs)...);
        Writes writes;
        if constexpr (std::is_same_v<Ret, R>)
            writes.push_back(put(output, std::move(result)));
        else if (result)
            writes.push_back(put(output, std::move(*result)));
        return writes;
    };
}

// [手写 05] 从 Node、Program 和 Plan 写到 Graph::compile。绑定输入与订阅触发分别装配。
struct Node {
    Adapter invoke;
    Names triggers, emits;
};

struct Program {
    Layout layout;
    std::map<std::string, Node> nodes;
    Names outputs, entries;

    Node& node(const std::string& id) {
        auto it = nodes.find(id);
        if (it == nodes.end()) throw std::invalid_argument("unknown node: " + id);
        return it->second;
    }
};

} // namespace detail

class Plan {
    friend class Graph;
    friend class Runtime;
    std::shared_ptr<const detail::Program> program;
    explicit Plan(detail::Program p)
        : program(std::make_shared<const detail::Program>(std::move(p))) {}
};

class Graph {
    using Rule = std::function<void(detail::Program&)>;
    std::vector<Rule> policies, builders, subscriptions;
    std::set<std::pair<Names, std::string>> joins;

public:
    template<class T, class Reducer>
    void aggregate(Field<T> field, T initial, Reducer merge) {
        policies.push_back([=](detail::Program& p) {
            p.layout.declare(field, [=] {
                return std::make_unique<detail::Aggregate<T>>(initial, merge);
            });
        });
    }

    template<class R, class Ret, class... Args>
    void addNode(std::string id, Field<R> output, Ret (*fn)(const Args&...),
                 Field<Args>... inputs) {
        builders.push_back([=](detail::Program& p) {
            if (id.empty() || !fn || p.nodes.count(id))
                throw std::invalid_argument("invalid or duplicate node: " + id);
            p.nodes[id].invoke = detail::compileNode(p.layout, output, fn, inputs...);
            p.outputs.insert(output.name);
        });
    }

    template<class T>
    void on(std::string id, Field<T> source) {
        subscriptions.push_back([=](detail::Program& p) {
            p.layout.ensure(source);
            p.node(id).triggers.insert(source.name);
            p.entries.insert(source.name);
        });
    }

    void addJoin(Names from, std::string to) {
        if (from.empty()) throw std::invalid_argument("empty join");
        joins.emplace(std::move(from), std::move(to));
    }

    void addEdge(std::string from, std::string to) {
        addJoin({from}, std::move(to));
    }

    Plan compile() const {
        detail::Program p;
        // 先登记显式策略，后续 ensure 只补齐默认字段。
        for (const auto& rule : policies) rule(p);
        for (const auto& rule : builders) rule(p);
        for (const auto& rule : subscriptions) rule(p);
        if (p.entries.empty()) throw std::invalid_argument("graph needs an entry trigger");

        // 同一组内为 AND，多组之间为 OR。控制通道使用保留前缀。
        std::size_t index = 0;
        for (const auto& [from, to] : joins) {
            auto key = "$" + std::to_string(index++);
            p.layout.factories[key] = [ids = from] {
                return std::make_unique<detail::Barrier>(ids);
            };
            for (const auto& id : from) p.node(id).emits.insert(key);
            p.node(to).triggers.insert(key);
        }
        for (const auto& [id, node] : p.nodes)
            if (node.triggers.empty()) throw std::invalid_argument("no trigger: " + id);
        return Plan(std::move(p));
    }
};

} // namespace athena
