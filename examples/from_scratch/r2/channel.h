#pragma once

#include "business.h"
#include "../r1/channel.h"

// 业务字段标识，位于工作流层
enum class Field {
    Event,
    CurrentFacts,
    HistoryFacts,
};

// 定义实际存储
struct Channels {
    LastValue<FrameEvent> event;
    Aggregate<Facts> current;
    Aggregate<Facts> history;
    
    Channels(const Facts& now, const Facts& past) :
        current(now, appendFacts),
        history(past, appendFacts)
        {}
};

// 将字段标识转换成读取操作
inline const Facts& readCurrent(const Channels& channels) {
    return channels.current.get();
}

inline const Facts& readHistory(const Channels& channels) {
    return channels.history.get();
}

using Reader = const Facts& (*)(const Channels&);

// 编译辅助函数，将Facts字段标识转换成读取操作
inline Reader resolve(Field field) {
    switch (field) {
        case Field::CurrentFacts:
            return readCurrent;
        case Field::HistoryFacts:
            return readHistory;
        default:
            throw std::invalid_argument("expected Facts");
    }
}