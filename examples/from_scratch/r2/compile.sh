#!/usr/bin/env bash

set -euo pipefail

cd /home/jichao/athena

# 配置
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug

# 编译
cmake --build build --target r2 -j"$(nproc)"

# 运行
./build/r2