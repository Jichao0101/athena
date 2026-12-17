#pragma once

#include <cstdint>
#include <map>

/*版本管理*/

// Key用于标识，Channel用于管理，两者之间没有任何自动关联,在 Runtime 管理 Channel 的代码中显式建立联系 
// 当前业务图中存在的节点
enum class Node {
    Landmark,
    Quality,
    Evaluate
};

// 当前业务图中存在的通道
enum class Key {
    Event, //本次流程需要处理的输入信息
    Facts, // 节点计算产生的事实集合
    Ready, //对后续执行条件的综合判断
    Join //记录指定上游节点的完成情况
};

using Version = std::uint64_t;

struct Versions {
    // 每个channel 当前的版本
    std::map<Key, Version> current;

    // 每个节点已处理的触发通道版本
    std::map<Node, std::map<Key, Version>> seen;

    // 当通道发生有效更新时推进版本
    void bump(Key k, bool changed)
    {
        if (changed) {
            ++current[k];
        }
    }

    // 判断节点是否存在尚未处理的触发更新
    bool pending(
        Node n,
        Key k,
        bool available)
    {
        return available
            && current[k] > seen[n][k];
    }

    // 记录节点本轮已经处理的版本
    void acknowledge(Node n, Key k)
    {
        seen[n][k] = current[k];
    }
};