cmake_minimum_required(VERSION 3.20)
project(HFTBacktester VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(bt_core STATIC
    src/core/types.cpp
    src/data/csv_bar_feed.cpp
    src/execution/simulator.cpp
    src/portfolio/portfolio.cpp
    src/portfolio/metrics.cpp
    src/engine/backtest_engine.cpp
)

target_include_directories(bt_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if (MSVC)
    target_compile_options(bt_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(bt_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(backtester src/main.cpp)
target_link_libraries(backtester PRIVATE bt_core)

add_executable(bt_benchmark benchmarks/benchmark_engine.cpp)
target_link_libraries(bt_benchmark PRIVATE bt_core)

enable_testing()

add_executable(bt_tests
    tests/test_main.cpp
    tests/test_milestone1.cpp
    tests/test_milestone2.cpp
    tests/test_milestone3.cpp
    tests/test_milestone4.cpp
)
target_link_libraries(bt_tests PRIVATE bt_core)

add_test(NAME bt_tests COMMAND bt_tests)
