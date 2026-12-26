# R3 · 用单驾驶员 DMS 学习图编译与执行

**续学入口**　先看 [main.cpp](main.cpp) 的 `runtime.run` 和 [dms.h](reference/dms.h) 的 `makePlan`，跑一次第 101 帧。已经写到字段和 Store 时，直接从 **[手写 03](reference/channel.h#L81)** 的 `Layout::ensure` 继续，接着写 **[手写 04](reference/graph.h#L10)** 的 `compileNode`。

`reference/` 是完整、可运行的 C++17 实现，`tests/` 是可直接使用的自动化测试。R3 根目录原有的头文件保留为早期手写草稿，不参与默认构建。示例独立于 R1、R2。图像、检测和质量结果使用合成数据。

## 1. 先跑参考实现

在 Athena 仓库根目录执行。Linux 或 WSL 需要 Bash、GCC 和 `timeout`。

```bash
cd examples/from_scratch/r3
./run-tests.sh
```

脚本会运行 DMS 示例、DMS 测试和独立归约测试，最后故意对调 `image` 和 `driver`，确认错误绑定编译失败。最后三行都应以 `PASS` 开头。后续命令均以本目录为起点。

也可以用 CMake 单独构建 R3。以下命令把构建产物放在仓库根目录的 `build-r3/` 中。

```bash
cmake -S . -B ../../../build-r3
cmake --build ../../../build-r3 -j 2
ctest --test-dir ../../../build-r3 --output-on-failure
../../../build-r3/r3_dms
```

CTest 中的 `r3_dms_test` 和 `r3_aggregate_test` 可以用 `-R` 分别执行。负向编译检查在脚本中。

## 2. 按调用顺序读一帧

1. [main.cpp](main.cpp) 编译一次 Plan，给每帧注入一份 `put(image, frame)`。观察输出中每对方括号里的节点和 L、Q 两个字段的版本。
2. [dms.h](reference/dms.h) 先读 `makePlan(false)`，再看 `prepareGazeInput`。区分函数读取的三个字段与 Join 等待的两个完成信号。先跳过模型替身的细节。
3. [graph.h](reference/graph.h) 从 `Graph::compile` 追到 `compileNode`，再到 [channel.h](reference/channel.h) 的 `Layout::ensure`。观察同名同型的字段如何复用一个定义，输入和输出如何绑定到函数。
4. [runtime.h](reference/runtime.h) 按 `run → start → finish → step` 阅读。Plan 可跨帧共享，通道实例、已见版本和已提交轮数属于单次运行。
5. [step.h](reference/step.h) 按 `schedule → execute → applyWrites` 走一轮。回来对照 [channel.h](reference/channel.h) 的 `Barrier::consume`，确认先消费旧信号，再提交当前轮的到达。
6. [dms_tests.cpp](tests/dms_tests.cpp) 依次看 `testDms`、`testPause`、`testVisibility`、`testBinding`。单帧跑通后再读 [独立归约测试](tests/aggregate_tests.cpp)。最后对照 `testDispatch` 读 [dispatch.h](reference/dispatch.h)。

普通图共五轮，第三轮的两个任务都读取轮初状态。

```text
1  Detect
2  SelectDriver
3  Landmark + Quality
4  PrepareGazeInput
5  Evaluate
```

## 3. 按依赖顺序手写

在编辑器搜索 `[手写 ` 可以定位全部 13 处。每次重写一小段，保留其余可运行的参考代码。`[直接使用]` 标识可复用的数据、模型替身和测试。示例入口与构建脚本也无需抄写。

| 标记 | 建议手写的部分 | 用什么现象检查 |
|---|---|---|
| **01** | [field.h](reference/field.h) 的 Field、Write、put | 输入类型随字段确定，异构值进入同一写入列表 |
| **02** | [channel.h](reference/channel.h) 的 LastValue、Aggregate、Barrier | 单值冲突、按序归约、半满屏障保留 |
| **03** | [channel.h](reference/channel.h) 的 Store、Layout::ensure、create | 默认工厂只登记一次，每帧得到独立通道 |
| **04** | [graph.h](reference/graph.h) 的 compileNode | 展开参数包，区分完整输出与可选增量 |
| **05** | [graph.h](reference/graph.h) 的 Node、Program、Plan 和 Graph::compile | 数据绑定和执行依赖分开装配 |
| **06–08** | [step.h](reference/step.h) 的 Task、schedule、execute、applyWrites | 反序执行仍读到相同快照，同一节点每轮至多执行一次 |
| **09–10** | [runtime.h](reference/runtime.h) 的 RunContext、start、step、finish、run | 暂停期间插入另一帧，续跑时没有重做已完成任务 |
| **11–12** | [dms.h](reference/dms.h) 的 prepareGazeInput 和 makePlan | 分别识别缺失观测、错帧和跟踪编号不一致 |
| **13 · R3-B** | [dispatch.h](reference/dispatch.h) 的 Dispatch | 切换策略时保持同一单帧图，比较启动时间和所选帧 |

### 用同一套测试验证自己的代码

可以在独立练习分支直接修改上述头文件。也可以在本地创建一份练习副本。以下命令只在练习目录不存在时初始化，重复执行不会覆盖已有练习。

```bash
if [ ! -e practice ]; then cp -R reference practice; fi
./run-tests.sh ./practice
```

脚本的可选参数指定整套头文件目录。用 CMake 时也可以配置 `-DR3_HEADERS="$PWD/practice"`，建议另用一个构建目录。切换终端前，记得提交并推送自己要保留的练习文件。未提交的改动只在当前工作区可见。

## 4. 读懂测试结果

**DMS 直接组合独立字段。** Landmark 和 Quality 分别发布带帧号的结果。正常完成后，即使 `value` 为空，字段也已更新。用 `result.has(quality)` 判断字段是否已发布，用 `result.read(quality).value.has_value()` 判断观测是否有效。

| 合成输入 | 关键点有效 | 质量有效 | 输出原因 |
|---|---|---|---|
| F101，68 点，左右眼 0.2、0.3 | 是 | 是 | ready |
| F105，68 点，质量缺失 | 是 | 否 | missing quality |
| F105，67 点，质量缺失 | 否 | 否 | insufficient landmarks |
| F106，68 点，左右眼 0.8、0.1 | 是 | 是 | occluded |

**延迟与暂停。** `makePlan(true)` 增加 PrepareQuality。第 3 轮后的版本为 (1, 0)，此时暂停第 101 帧并完整运行第 105 帧。换一个 Runtime 接续第 101 帧，第 4 轮仅执行 Quality，版本变为 (1, 1)。第 5、6 轮依次准备和判断。这里验证进程内上下文隔离，持久化和进程重启恢复留到 R4。

**独立验证 Aggregate。** A、B 向同一个字符串字段追加字母，正序和反序执行都应得到 `_AB`，版本只增加一次。两个任务都不写增量时 Read 仍被唤起，读到初始值 `_`，版本为 0。移除归约策略后同轮多写必须报错，失败上下文不得续用。

**图外选帧。** 模拟时钟下，持续和图像更新模式都取得 F1、F2、F4、F5，定时模式取得 F1、F3、F5，外部刷新取得 F1、F2、F4。首轮耗时缩短为 10 ms 后，持续模式允许重复 F1，图像更新模式会等到 F2。

当前图内串行执行。模型替身只检查输入可用性。真实模型、线程池、OMS、CAN 同步与通信链路留待后续工程验证。
