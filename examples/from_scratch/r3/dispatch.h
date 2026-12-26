#pragma once
#include "dms.h"
#include <deque>

namespace dms {

enum class Trigger { Continuous, Periodic, ImageUpdate, Signal };

// 图外派发策略。调用者串行投递事件，定时器与信号源由测试提供。
// [手写 13] R3-B 再写。到实际启动时才取最新帧，忙时按策略合并或跳过。
class Dispatch {
    Trigger policy;
    std::size_t capacity;
    std::deque<Image> history;
    bool busy = false, pending = false, stopped = false;

public:
    explicit Dispatch(Trigger mode, std::size_t depth = 2)
        : policy(mode), capacity(depth) {
        if (depth == 0) throw std::invalid_argument("empty history capacity");
    }

    void push(Image frame) {
        if (stopped) return;
        if (!frame) throw std::invalid_argument("empty image");
        history.push_back(std::move(frame));
        if (history.size() > capacity) history.pop_front();
        if (policy == Trigger::ImageUpdate) pending = true;
    }

    void tick() {
        if (!stopped && !busy && !history.empty() && policy == Trigger::Periodic)
            pending = true;
    }

    void signal() {
        if (!stopped && policy == Trigger::Signal) pending = true;
    }

    // 返回的共享句柄由调用者持有至设备结束，历史淘汰不影响在途帧。
    Image tryStart() {
        if (stopped || busy || history.empty()) return {};
        if (!pending && policy != Trigger::Continuous) return {};
        busy = true;
        pending = false;
        return history.back();
    }

    void complete() {
        if (!busy) throw std::logic_error("no active inference");
        busy = false;
    }

    void stop() {
        stopped = true;
        pending = false;
        history.clear();
    }

    std::size_t cached() const { return history.size(); }
};
} // namespace dms
