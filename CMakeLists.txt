cmake_minimum_required(VERSION 3.16)

project(athena LANGUAGES CXX)

# C++ 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# R1 示例
add_executable(r1
    examples/from_scratch/r1/main.cpp
)

target_compile_options(r1 PRIVATE
    -Wall
    -Wextra
    -Werror
    -pedantic
)