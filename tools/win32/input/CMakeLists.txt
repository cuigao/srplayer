cmake_minimum_required(VERSION 3.20)
project(srinput_probe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SR_DEPS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../local/deps" CACHE PATH
    "Directory containing SDL2")

set(SDL2_INCLUDE "${SR_DEPS_DIR}/SDL2/include")
set(SDL2_LIB "${SR_DEPS_DIR}/SDL2/lib/x64/SDL2.lib")
set(SDL2_DLL "${SR_DEPS_DIR}/SDL2/lib/x64/SDL2.dll")

add_executable(srinput_probe srinput_probe.cpp)
target_include_directories(srinput_probe PRIVATE "${SDL2_INCLUDE}")
target_compile_definitions(srinput_probe PRIVATE
    SDL_MAIN_HANDLED NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
    _CRT_SECURE_NO_WARNINGS)
target_compile_options(srinput_probe PRIVATE /W4 /permissive-)
target_link_libraries(srinput_probe PRIVATE
    "${SDL2_LIB}" dinput8 dxguid user32 gdi32 winmm)

add_custom_command(TARGET srinput_probe POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${SDL2_DLL}" "$<TARGET_FILE_DIR:srinput_probe>"
    COMMENT "Copying SDL2.dll next to srinput_probe")
