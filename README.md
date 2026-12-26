# Athena

Athena 是一个从零学习 C++ AI 工作流运行时的仓库。当前先用离线小程序验证执行语义，后续再依据平台设计提取可复用接口和实现。学习代码不计入平台 v0 或板端验收。

## R3 续学入口

[从单驾驶员 DMS 开始](examples/from_scratch/r3/README.md)。先跑完整示例，再按源码中的手写标记逐段实现。DMS 与 Aggregate 分开测试。

## 从 R1 开始

在 `examples/from_scratch/r1/` 手写事件审核流程。根目录的 `test.cpp` 是独立草稿，不参与示例构建。首次克隆时可用 `mkdir -p examples/from_scratch/r1` 创建尚未提交源码的空目录。

| 建议文件 | 手写时要回答的问题 |
| --- | --- |
| `channel.hpp` | 谁持有数据，谁合并写入，谁记录汇合信号？ |
| `version.hpp` | 一个节点怎样判断自己是否已经响应过某次更新？ |
| `runtime.hpp` | 怎样让两个检查节点看到同一份状态，再统一提交结果？ |
| `main.cpp` | 如何用断言区分无写入、同值重写和旧信号重复触发？ |

写完以上四个文件后，在仓库根目录执行以下命令。

```sh
mkdir -p build
g++ -std=c++17 -Wall -Wextra -pedantic examples/from_scratch/r1/main.cpp -o build/r1
./build/r1
```

本练习用同一轮串行计算、统一提交来观察状态可见性。两个检查节点读取事件编号，各自追加一条事实。判断节点由汇合信号触发，通过状态视图读取事实。重复提交相同事件编号应产生新触发，空转一轮应保持静止。版本记录只描述处理进度，无法恢复旧值。

## 后续演进

R2 把固定流程拆成图定义与编译结果，R3 验证调度轨迹，R4 和 R5 再研究检查点、中断与重试。学习阶段的例子保留在 `examples/from_scratch/`。

平台目录随实现和测试逐步建立。公共契约放在 `include/platform/`，组件装配放在 `framework/`，共享执行与恢复机制放在 `runtime/`。应用规则归 `apps/`，可注册实现归 `plugins/`，厂商依赖隔离在 `adapters/`。部署选择归 `profiles/`，契约与故障测试归 `tests/`。

设计参考为知识库 `02_Projects/cpp-ai-runtime/` 下的《C++AI运行平台项目总览》《C++基础开发平台v0设计方案》§1.7.3 和《LangGraph 双主线学习计划》。当前采用 C++17，练习不依赖 LangGraph，也不承诺兼容其 API 或检查点格式。
