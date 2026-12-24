#pragma once

#include "write.h"
#include <functional>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

// 通道接口、数据存储和更新
namespace r3 {

inline void check(bool ok) {
    if (!ok) {
        throw std::runtime_error("check failed");
    }
}

/*
接口应该放在哪一层，首先取决于调用者需要在什么抽象层次完成操作
如果某个操作需要由持有基类引用的通用框架完成，就需要考虑提供统一的基类接口。
如果该操作依赖具体类型，则需要进一步将类型相关的部分封装到实现层
*/
struct IChannel {
    virtual ~IChannel() = default;
    virtual bool available() const = 0;
    virtual bool update(const Batch& batch) = 0; // 声明统一更新契约
    virtual bool consume() {
        return false;
    }
};

template<class T, class W = T>
struct Channel : public IChannel { 
    // 恢复具体写入类型
    bool update(const Batch& batch) override final {
        std::vector<W> values;
        for (const auto& item : batch) {
            const W& value = std::any_cast<W>(item);
            values.push_back(value);
        }
        return apply(values);
    }

    virtual const T& get() const = 0;

protected:
    virtual bool apply(const std::vector<W>& values) = 0;
};

template<class T>
struct LastValue : Channel<T> {
private:
    std::optional<T> value;
public:
    bool available() const override final {
        return value.has_value();
    }
    const T& get() const override final {
        return value.value();
    }
    bool apply(const std::vector<T>& values) override final{
        if (values.empty()) {
            return false;
        }
        if (values.size() > 1) {
            throw std::runtime_error("LastValue: too many values");
        }
        value = values.front();
        return true;
    }
};

template<class T>
struct Aggregate : Channel<T> { 
private:
    using Reducer = std::function<T(const T&, const T&)>;
    T value;
    Reducer reducer;
public:
    Aggregate(T initial, Reducer reducer)
        : value(std::move(initial))
        , reducer(std::move(reducer)) {
    }
    bool available() const override final {
        return true;
    }

    const T& get() const override final {
        return value;
    }

    bool apply(const std::vector<T>& values) override final {
        if (values.empty()) {
            return false;
        }
        for (const auto& delta : values) {
            this->value = reducer(this->value, delta);
        }
        return !values.empty();
    }
};

using Names = std::set<Id>;

struct Barrier : public Channel<Names, Id> {
    explicit Barrier(Names ids)
        : expected(ids) {
            check(!ids.empty());
    }

    bool available() const override final {
        return arrived == expected;
    }

    const Names& get() const override final {
        check(available());
        return arrived;
    }

    bool consume() override final {
        if (!available()) {
            return false;
        }
        arrived.clear();
        return true;
    }

    bool apply(const std::vector<Id>& ids) override final { 
        auto before = arrived.size();
        for (const auto& id : ids) {
            check(expected.count(id));
            arrived.insert(id);
        }
        return arrived.size() > before;
    }
private:
    Names expected;
    Names arrived;

};
}