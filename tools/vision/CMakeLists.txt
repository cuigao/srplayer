cmake_minimum_required(VERSION 3.20)
project(srvision LANGUAGES CXX)

# Test-only visual auto-player for Symphonic Rain (original and clone).
# Never linked into srplayer. Heavy dependencies stay outside the repository:
#   LibTorch:       -DSR_LIBTORCH_DIR=<libtorch root containing include/ and lib/>
#   model weights:  --model <exported.pt> or SR_SRPLAYNET_MODEL
#   Interception:   --interception-dll <interception.dll> or INTERCEPTION_DLL
#
# LibTorch is linked directly rather than with find_package(Torch): TorchConfig
# unconditionally enables CUDA as a CMake language and fails on newer MSVC
# toolchains even though this tool never compiles CUDA sources.
#
# Build (x64 MSVC developer environment; Ninja avoids VS CUDA integration):
#   cmake -S tools/vision -B build-vision -G Ninja -DCMAKE_BUILD_TYPE=Release ^
#         -DSR_LIBTORCH_DIR=D:/temp/libtorch
#   cmake --build build-vision --config Release

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SR_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(SR_LIBTORCH_DIR "" CACHE PATH "LibTorch root (contains include/ and lib/)")
if(NOT SR_LIBTORCH_DIR AND EXISTS "${SR_REPO_ROOT}/local/libtorch/include/torch/script.h")
    set(SR_LIBTORCH_DIR "${SR_REPO_ROOT}/local/libtorch")
endif()

add_library(sr_vision_support STATIC
    src/profile.cpp
    src/tracker.cpp
    src/score.cpp
    "${SR_REPO_ROOT}/src/core/json.cpp"
)
target_include_directories(sr_vision_support PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${SR_REPO_ROOT}/src"
)
target_compile_definitions(sr_vision_support PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_compile_options(sr_vision_support PRIVATE /W4 /permissive- /utf-8)

add_executable(srvision_tracker_test
    tests/tracker_test.cpp
)
target_link_libraries(srvision_tracker_test PRIVATE sr_vision_support)
target_compile_definitions(srvision_tracker_test PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(srvision_tracker_test PRIVATE /W4 /permissive- /utf-8)

if(SR_LIBTORCH_DIR AND EXISTS "${SR_LIBTORCH_DIR}/include/torch/script.h" AND EXISTS "${SR_LIBTORCH_DIR}/lib")
    file(GLOB SR_LIBTORCH_LIBS "${SR_LIBTORCH_DIR}/lib/*.lib")
    add_executable(srvision_player
        src/main.cpp
        src/window_target.cpp
        src/capture_dxgi.cpp
        src/detector.cpp
        src/injector.cpp
    )
    target_include_directories(srvision_player PRIVATE
        "${SR_LIBTORCH_DIR}/include"
        "${SR_LIBTORCH_DIR}/include/torch/csrc/api/include"
    )
    target_link_libraries(srvision_player PRIVATE
        sr_vision_support
        ${SR_LIBTORCH_LIBS}
        d3d11 dxgi user32 gdi32 bcrypt winmm
    )
    target_compile_definitions(srvision_player PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(srvision_player PRIVATE /W4 /permissive- /utf-8)
else()
    message(STATUS "srvision_player disabled: set SR_LIBTORCH_DIR to a LibTorch root with include/ and lib/")
endif()
