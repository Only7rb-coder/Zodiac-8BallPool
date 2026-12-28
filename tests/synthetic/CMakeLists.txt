# CMakeLists.txt — Standalone synthetic billiards test executable.
# Pure C++20, no Android NDK, no game memory, no Zygisk.
# Builds and runs on the host in CI.

cmake_minimum_required(VERSION 3.16)
project(zodiac_synthetic_tests C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(zodiac_synthetic_tests
    test_main.cpp
    synthetic_tests.cpp
    billiards_math.cpp
)

target_include_directories(zodiac_synthetic_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(zodiac_synthetic_tests PRIVATE
    -Wall -Wextra -Werror
)
