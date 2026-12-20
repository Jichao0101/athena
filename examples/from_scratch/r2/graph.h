#pragma once

#include "channel.h"

#include <functional>
#include <map>
#include <stdexcept>
#include <variant>

using Id = std::string; //图内节点标识

using LandmarkFn = StateUpdate (*)(const LandmarkInput&);
using QualityFn = StateUpdate (*)(const QualityInput&);
using EvaluateFn = StateUpdate (*)(const EvaluateInput&);
using Function = std::variant<LandmarkFn, QualityFn, EvaluateFn>;

// 图编译后的统一调用接口
using Adapter = std::function<StateUpdate(const Channels&)>;

// 图定义阶段的节点声明
struct NodeDef {
    Function fn;
    Field source;
};

inline Adapter makeAdapter(const NodeDef& def) {
    // 1. evaluate节点
    if (std::holds_alternative<EvaluateFn>(def.fn)) {
        EvaluateFn fn = std::get<EvaluateFn>(def.fn);
        //编译阶段解析字段来源
        Reader read = resolve(def.source); 
        //返回执行阶段使用的适配器
        return [fn, read](const Channels& c) {
            EvaluateInput input{read(c)};
            return fn(input);
        };  
    }

    // 检查FrameEvent类型的数据来源
    if (def.source != Field::Event) {
        throw std::invalid_argument("expected Event");
    }

    // 2. landmark节点
    if (std::holds_alternative<LandmarkFn>(def.fn)) {
        LandmarkFn fn = std::get<LandmarkFn>(def.fn);
        return [fn](const Channels& c) {
            LandmarkInput in{c.event.get().landmarkCount};
            return fn(in);
        };
    }

    // 3. quality节点
    QualityFn fn = std::get<QualityFn>(def.fn);
    return [fn](const Channels& c) {
        QualityInput in{c.event.get().quality};
        return fn(in);
    };
}

struct CompiledNode {
    Adapter call;
    bool writesJoin = false; //节点正常完成后是否发送汇合信号
    bool waitsJoin = false; //节点是否等待汇合信号
};

struct CompiledGraph {
    //节点标识->编译后的节点
    std::map<Id, CompiledNode> nodes;
    //创建Barrier所需的等待集合
    std::set<Id> required;
};

class Graph {
private:
    //一条汇合边的声明
    struct Join {
        std::set<Id> from;
        Id to;
    };
    //节点声明表
    std::map<Id, NodeDef> defs;
    std::optional<Join> join;
public:
    //注册节点
    void addNode(Id id, Function fn, Field source) {
        if (std::visit([](auto f){return f == nullptr;}, fn))
            throw std::invalid_argument("null function" + id);        
    
        //保存节点定义
        if (!defs.emplace(id, NodeDef{fn, source}).second)
            throw std::invalid_argument("duplicate node:" + id);
    }
    // 注册汇合边
    void addJoin(std::set<Id> from, Id to) {
        if (join || from.empty() || from.count(to))
            throw std::invalid_argument("invalid or repeated join");
        join = Join{from, to};
    }

    // 编译图
    CompiledGraph compile() const {
        CompiledGraph plan;
        // 第一步，编译所有节点
        for (const auto& [id, def] : defs) {
            plan.nodes.emplace(id, CompiledNode{makeAdapter(def)});
        }
        //没有汇合边时，节点编译完成即可返回
        if (!join)
            return plan;
        
        //查找已经编译的节点
        auto requireNode = [&](const Id& id) -> CompiledNode& {
            auto it = plan.nodes.find(id);
            if (it == plan.nodes.end())
                throw std::invalid_argument("unknown node:" + id);
            return it->second;
        };

        // 第二步，生成屏障等待集合
        plan.required = join->from;

        // 第三步，生成上游完成信号写入规则
        for (const Id& id : join->from)
            requireNode(id).writesJoin = true;
        
        // 第四步，生成下游触发规则
        requireNode(join->to).waitsJoin = true;
        return plan;

    }
};