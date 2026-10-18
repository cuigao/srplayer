cmake_minimum_required(VERSION 3.20)
project(sr_replica LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(sr_core
    src/core/cocotte.cpp
    src/core/hypack.cpp
    src/core/chart.cpp
    src/core/songmeta.cpp
)
target_include_directories(sr_core PUBLIC src)

if (MSVC)
    target_compile_options(sr_core PRIVATE /W4 /permissive-)
    target_compile_definitions(sr_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(sr_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(srchart src/cli/main.cpp)
target_link_libraries(srchart PRIVATE sr_core)

if (MSVC)
    target_compile_options(srchart PRIVATE /W4 /permissive-)
else()
    target_compile_options(srchart PRIVATE -Wall -Wextra -Wpedantic)
endif()
