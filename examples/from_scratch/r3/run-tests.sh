#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C

# 可选参数指向包含全部七个头文件的手写目录。
src=$(cd "$(dirname "$0")" && pwd)
headers=${1:-"$src/reference"}
if [[ ! -d "$headers" ]]; then
    echo "Missing R3 headers directory: $headers" >&2
    exit 1
fi
temp=$(mktemp -d)
trap 'rm -f "$temp/demo" "$temp/tests" "$temp/aggregate" "$temp/error.log"; rmdir "$temp"' EXIT
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Werror -I "$headers")
g++ "${flags[@]}" "$src/main.cpp" -o "$temp/demo"
"$temp/demo"
g++ "${flags[@]}" "$src/tests/dms_tests.cpp" -o "$temp/tests"
timeout 15 "$temp/tests"
g++ "${flags[@]}" "$src/tests/aggregate_tests.cpp" -o "$temp/aggregate"
timeout 15 "$temp/aggregate"

# 先确保正常测试已通过编译，避免把其他编译错误当作预期失败。
if g++ "${flags[@]}" -DR3_BAD_BINDING -fsyntax-only "$src/tests/dms_tests.cpp" 2>"$temp/error.log"; then
    echo "FAIL: wrong field order compiled" >&2
    exit 1
fi
grep -q 'no matching function.*addNode' "$temp/error.log" || { cat "$temp/error.log"; exit 1; }
echo "PASS: wrong field order rejected by compiler"
