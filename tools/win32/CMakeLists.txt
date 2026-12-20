cmake_minimum_required(VERSION 3.20)
project(srwin32 LANGUAGES CXX)

# Dev-only analysis tools for the 32-bit SR.exe. Never linked into srplayer.
# Build with:
#   cmake -S tools/win32 -B build-win32 -G "Visual Studio 17 2022" -A Win32
#   cmake --build build-win32 --config Release

if (NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "srwin32 tools must be built for Win32 (SR.exe is 32-bit)")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(srhook SHARED hook/hook.cpp)
target_compile_definitions(srhook PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0601
    _CRT_SECURE_NO_WARNINGS)
target_compile_options(srhook PRIVATE /W4 /permissive-)
target_link_libraries(srhook PRIVATE d3d9 dsound gdi32 msimg32 winmm user32 psapi)

add_executable(srhook_launcher injector/main.cpp)
target_compile_definitions(srhook_launcher PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(srhook_launcher PRIVATE /W4 /permissive-)
target_link_libraries(srhook_launcher PRIVATE user32)

add_custom_command(TARGET srhook_launcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:srhook>" "$<TARGET_FILE_DIR:srhook_launcher>"
    COMMENT "Copying srhook.dll next to the launcher")
