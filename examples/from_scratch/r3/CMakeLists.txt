cmake_minimum_required(VERSION 3.16)
project(athena_r3 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(CTest)
endif()

set(R3_HEADERS "${CMAKE_CURRENT_SOURCE_DIR}/reference" CACHE PATH
    "Directory with the complete R3 reference or handwritten headers")

function(r3_executable name source)
    add_executable(${name} ${source})
    target_include_directories(${name} PRIVATE "${R3_HEADERS}")
    target_compile_features(${name} PRIVATE cxx_std_17)
    set_target_properties(${name} PROPERTIES CXX_EXTENSIONS OFF)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${name} PRIVATE -Wall -Wextra -Werror -pedantic)
    endif()
endfunction()

r3_executable(r3_dms main.cpp)
if(BUILD_TESTING)
    r3_executable(r3_tests tests/dms_tests.cpp)
    r3_executable(r3_aggregate_tests tests/aggregate_tests.cpp)
    add_test(NAME r3_dms_test COMMAND r3_tests)
    add_test(NAME r3_aggregate_test COMMAND r3_aggregate_tests)
    set_tests_properties(r3_dms_test r3_aggregate_test PROPERTIES TIMEOUT 15)
endif()
