#pragma once

#include <optional>
#include <stdexcept>
#include <functional>
#include <utility>
#include <vector>
#include <set>

/* 通道机制*/

template <typename T, typename Write=T>
class Channel {
public:
    virtual ~Channel() = default;
    // 当前是否有可读的数据
    virtual bool isAvailable() const = 0;
    // 读取当前数据
    virtual const T& get() const = 0;
    // 接收本轮的全部更新
    virtual bool update(const std::vector<Write>& updates) = 0;
    // 通知通道，其订阅任务已经执行
    virtual bool consume() {
        return false;
    }
};

template <typename T>
class LastValue : public Channel<T> {
private:
    std::optional<T> value_;
public:
    bool isAvailable() const override {
        return value_.has_value();
    }
    const T& get() const override {
        return value_.value();
    }
    bool update(const std::vector<T>& updates) override {
        if (updates.empty()) {
            return false;
        }
        if (updates.size() > 1) {
            throw std::runtime_error("LastValue can only handle one update");
        }
        value_ = updates.front();
        return true;
    }
};

template <typename T>
class Aggregate : public Channel<T> {
private:
    using Reducer = std::function<T(const T&, const T&)>;
    T value_;
    Reducer reducer_;
public:
    Aggregate(T initial, Reducer reducer) : value_(std::move(initial)), reducer_(std::move(reducer)) {}
    bool isAvailable() const override {
        return true; //Aggregate 构造时必须提供初始值，因此始终返回 true
    }
    const T& get() const override {
        return value_;
    }
    bool update(const std::vector<T>& updates) override {
        for (auto& update : updates){
            value_ = reducer_(value_, update);
        }
        return !updates.empty();
    }
};



//Barrier Channel 记录的是节点完成信号，与节点产生的业务数据无关
template <typename Id>
class Barrier : public Channel<std::set<Id>, Id> {
private:
    std::set<Id> expected_;

    std::set<Id> seen_;
public:
    explicit Barrier(const std::set<Id>& expected) : expected_(expected) {
        if (expected.empty())
            throw std::runtime_error("Barrier cannot be empty");
    }
    bool isAvailable() const override {
        return seen_ == expected_;
    }

    const std::set<Id>& get() const override {
        if (!isAvailable()){
            throw std::runtime_error("Barrier is not available");
        }
        return seen_;
    }

    bool update(const std::vector<Id>& updates) override {
        auto before = seen_.size();
        for (auto update : updates){
            if (!expected_.count(update))
                throw std::runtime_error("Barrier received unexpected update");
            seen_.insert(update);
        }
        return seen_.size() != before;
    }

    bool consume() override {
        if (!isAvailable())
            return false;
        seen_.clear();
        return true;
    }

};