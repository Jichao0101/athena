#pragma once
#include "field.h"
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <typeindex>

namespace athena::detail {

using Batch = std::vector<std::any>;

// [手写 02] 实现通道接口和三种更新规则。屏障只在到齐并被消费后清空。
struct IChannel {
    virtual ~IChannel() = default;
    virtual bool available() const = 0;
    virtual bool update(const Batch&) = 0;
    virtual bool consume() { return false; }
};

template<class T>
struct Channel : IChannel {
    virtual const T& get() const = 0;
};

template<class T>
class LastValue final : public Channel<T> {
    std::optional<T> value;
public:
    bool available() const override { return value.has_value(); }
    const T& get() const override { return value.value(); }
    bool update(const Batch& batch) override {
        if (batch.empty()) return false;
        if (batch.size() != 1) throw std::logic_error("multiple writes to LastValue");
        value.emplace(std::any_cast<const T&>(batch.front()));
        return true;
    }
};

template<class T>
class Aggregate final : public Channel<T> {
    using Reducer = std::function<T(const T&, const T&)>;
    T value;
    Reducer merge;
public:
    Aggregate(T initial, Reducer fn) : value(std::move(initial)), merge(std::move(fn)) {
        if (!merge) throw std::invalid_argument("empty reducer");
    }
    bool available() const override { return true; }
    const T& get() const override { return value; }
    bool update(const Batch& batch) override {
        for (const auto& item : batch) value = merge(value, std::any_cast<const T&>(item));
        return !batch.empty();
    }
};

// 控制信号只有到齐与消费语义，不作为业务函数的参数。
class Barrier final : public IChannel {
    Names expected, arrived;
public:
    explicit Barrier(Names ids) : expected(std::move(ids)) {
        if (expected.empty()) throw std::invalid_argument("empty join");
    }
    bool available() const override { return arrived == expected; }
    bool consume() override {
        if (!available()) return false;
        arrived.clear();
        return true;
    }
    bool update(const Batch& batch) override {
        const auto before = arrived.size();
        for (const auto& item : batch) {
            const auto& id = std::any_cast<const std::string&>(item);
            if (!expected.count(id)) throw std::logic_error("unexpected sender: " + id);
            arrived.insert(id);
        }
        return before != arrived.size();
    }
};

// [手写 03] 实现 Store 和 Layout。同一字段复用工厂，每次运行创建独立实例。
struct Store {
    std::map<std::string, std::unique_ptr<IChannel>> data;
    Versions version;

    template<class T>
    const Channel<T>& channel(const Field<T>& f) const {
        auto it = data.find(f.name);
        if (it == data.end()) throw std::invalid_argument("unknown field: " + f.name);
        auto* typed = dynamic_cast<const Channel<T>*>(it->second.get());
        if (!typed) throw std::invalid_argument("wrong field type: " + f.name);
        return *typed;
    }

    template<class T>
    const T& read(const Field<T>& f) const {
        const auto& ch = channel(f);
        if (!ch.available()) throw std::logic_error("missing input: " + f.name);
        return ch.get();
    }
};

struct Layout {
    using Factory = std::function<std::unique_ptr<IChannel>()>;
    std::map<std::string, Factory> factories;
    std::map<std::string, std::type_index> types;

    template<class T>
    void declare(const Field<T>& f, Factory make) {
        if (f.name.empty() || f.name.front() == '$')
            throw std::invalid_argument("invalid field: " + f.name);
        if (!types.emplace(f.name, typeid(T)).second)
            throw std::invalid_argument("duplicate policy: " + f.name);
        factories.emplace(f.name, std::move(make));
    }

    template<class T>
    void ensure(const Field<T>& f) {
        auto it = types.find(f.name);
        if (it == types.end())
            declare(f, [] { return std::make_unique<LastValue<T>>(); });
        else if (it->second != typeid(T))
            throw std::invalid_argument("field type conflict: " + f.name);
    }

    Store create() const {
        Store store;
        for (const auto& [key, make] : factories) {
            store.data.emplace(key, make());
            store.version.emplace(key, 0);
        }
        return store;
    }
};

} // namespace athena::detail
