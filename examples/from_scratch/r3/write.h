#pragma once

#include <any>
#include <map>
#include <string>
#include <vector>

// 通用数据写入表示
namespace r3 {

using Id = std::string;
using ChannelId = std::string;

struct Write {
    ChannelId key;
    std::any value;
};

using Writes = std::vector<Write>;
using Batch = std::vector<std::any>;
using Batches = std::map<ChannelId, Batch>;

}