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

# R2 示例
add_executable(r2
    examples/from_scratch/r2/main.cpp
)

foreach(target r1 r2)
    target_compile_options(${target} PRIVATE
        -Wall
        -Wextra
        -Werror
        -pedantic
    )
endforeach()

include(CTest)
add_subdirectory(examples/from_scratch/r3)
