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
    src/core/json.cpp
)
target_include_directories(sr_core PUBLIC src)

add_library(sr_format
    src/format/song_package.cpp
)
target_link_libraries(sr_format PUBLIC sr_core)

add_library(sr_import
    src/import/song_import.cpp
    src/import/ui_import.cpp
)
target_link_libraries(sr_import PUBLIC sr_core)

add_library(sr_ui
    src/ui/ui_pack.cpp
)
target_link_libraries(sr_ui PUBLIC sr_core)

add_library(sr_game
    src/game/clef_animation.cpp
)
target_link_libraries(sr_game PUBLIC sr_core)

if (MSVC)
    target_compile_options(sr_core PRIVATE /W4 /permissive-)
    target_compile_definitions(sr_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(sr_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(srchart src/cli/main.cpp)
target_link_libraries(srchart PRIVATE sr_core)

add_executable(srimport src/cli/import_main.cpp)
target_link_libraries(srimport PRIVATE sr_import)

add_executable(srvalidate src/cli/validate_main.cpp)
target_link_libraries(srvalidate PRIVATE sr_format sr_ui)

if (MSVC)
    target_compile_options(srchart PRIVATE /W4 /permissive-)
    target_compile_options(srimport PRIVATE /W4 /permissive-)
    target_compile_options(srvalidate PRIVATE /W4 /permissive-)
    target_compile_definitions(sr_import PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(sr_format PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(sr_ui PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(sr_game PRIVATE /W4 /permissive-)
else()
    target_compile_options(srchart PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srimport PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srvalidate PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(sr_game PRIVATE -Wall -Wextra -Wpedantic)
endif()
