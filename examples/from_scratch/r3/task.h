#pragma once

#include "channel.h"
#include <map>
#include <memory>

// 执行对象与运行状态
namespace r3 { 

// 通道存储
struct Store {
    std::map<ChannelId, std::unique_ptr<IChannel>> data;
    
    template<class T>
    const T& read(const ChannelId& key) const {
        const auto& channel = dynamic_cast<const Channel<T>&>(*data.at(key));
        return channel.get();
    }
};


}