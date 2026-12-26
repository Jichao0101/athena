// [先读] 从 makePlan 和 runtime.run 开始。示例和输出代码可直接使用。
#include <dms.h>  // 构建时选择参考目录或手写目录，避免误用同级练习草稿。
#include <iostream>

int main() {
    using namespace dms;
    athena::Runtime runtime;
    const auto plan = makePlan();
    for (const Image& frame : {sample(101), sample(105, 68, std::nullopt),
                               sample(105, 67, std::nullopt), sample(106, 68, Eyes{0.8f, 0.1f})}) {
        auto result = runtime.run(plan, athena::put(image, frame));
        const auto& out = result.read(output);
        std::cout << "F" << out.frame << " points=" << frame->pointCount;
        for (const auto& step : result.trace) {
            std::cout << " [";
            for (const auto& id : step.nodes) std::cout << id << ' ';
            std::cout << "L=" << step.versions.at(landmarks.name)
                      << " Q=" << step.versions.at(quality.name) << ']';
        }
        std::cout << std::boolalpha << " valid(L,Q)=" << result.read(landmarks).value.has_value()
                  << "," << result.read(quality).value.has_value()
                  << " ready=" << out.ready << " (" << out.reason << ")\n";
    }
}
