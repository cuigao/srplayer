cmake_minimum_required(VERSION 3.20)
project(sr_replica LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# SDL2 / SDL2_image / Dear ImGui are fetched into this ignored directory by
# tools/fetch_deps.ps1. They are not part of the repository.
set(SR_DEPS_DIR "${CMAKE_SOURCE_DIR}/local/deps" CACHE PATH
    "Directory containing SDL2, SDL2_image, and imgui")

add_library(sr_core
    src/app/config.cpp
    src/app/option_state.cpp
    src/app/song_catalog.cpp
    src/core/bmp.cpp
    src/core/cocotte.cpp
    src/core/dfm.cpp
    src/core/layout.cpp
    src/core/hypack.cpp
    src/core/chart.cpp
    src/core/kgo.cpp
    src/core/kgo_analysis.cpp
    src/core/kgo_disasm.cpp
    src/core/kgo_opcode.cpp
    src/core/songmeta.cpp
    src/core/json.cpp
)
target_include_directories(sr_core PUBLIC src)

add_library(sr_format
    src/format/song_package.cpp
)
target_link_libraries(sr_format PUBLIC sr_core)

set(MINIZ_ROOT "${CMAKE_SOURCE_DIR}/src/third_party/miniz")
add_library(sr_miniz STATIC
    "${MINIZ_ROOT}/miniz.c"
    "${MINIZ_ROOT}/miniz_tdef.c"
    "${MINIZ_ROOT}/miniz_tinfl.c"
    "${MINIZ_ROOT}/miniz_zip.c"
)
target_include_directories(sr_miniz PUBLIC "${MINIZ_ROOT}")

add_library(sr_import
    src/import/song_import.cpp
    src/import/ui_import.cpp
    src/import/layout_import.cpp
)
target_link_libraries(sr_import PUBLIC sr_core sr_miniz)

add_library(sr_ui
    src/ui/ui_pack.cpp
    src/ui/layout_bridge.cpp
)
target_link_libraries(sr_ui PUBLIC sr_core)

add_library(sr_game
    src/game/clef_animation.cpp
    src/game/rhythm_judge.cpp
    src/game/freeplay_flow.cpp
    src/game/heartbeat_clock.cpp
    src/game/timeline_clock.cpp
    src/game/water_ripple.cpp
    src/game/effect_assets.cpp
    src/game/halo_blend.cpp
)
target_link_libraries(sr_game PUBLIC sr_core)
if (WIN32)
    target_link_libraries(sr_game PUBLIC winmm)
endif()

set(SDL2_ROOT "${SR_DEPS_DIR}/SDL2")
set(SDL2_IMAGE_ROOT "${SR_DEPS_DIR}/SDL2_image")
set(IMGUI_ROOT "${SR_DEPS_DIR}/imgui")
set(MINIAUDIO_ROOT "${SR_DEPS_DIR}/miniaudio")

set(SR_READER_DEPS_READY OFF)
if (EXISTS "${SDL2_ROOT}/include/SDL.h"
    AND EXISTS "${SDL2_ROOT}/lib/x64/SDL2.lib"
    AND EXISTS "${SDL2_IMAGE_ROOT}/include/SDL_image.h"
    AND EXISTS "${SDL2_IMAGE_ROOT}/lib/x64/SDL2_image.lib"
    AND EXISTS "${IMGUI_ROOT}/imgui.cpp"
    AND EXISTS "${MINIAUDIO_ROOT}/miniaudio.h"
    AND EXISTS "${MINIAUDIO_ROOT}/stb_vorbis.c")
    set(SR_READER_DEPS_READY ON)
endif()

if (SR_READER_DEPS_READY)
    add_library(SDL2::SDL2 SHARED IMPORTED)
    set_target_properties(SDL2::SDL2 PROPERTIES
        IMPORTED_LOCATION "${SDL2_ROOT}/lib/x64/SDL2.dll"
        IMPORTED_IMPLIB "${SDL2_ROOT}/lib/x64/SDL2.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${SDL2_ROOT}/include"
    )

    add_library(SDL2::SDL2_image SHARED IMPORTED)
    set_target_properties(SDL2::SDL2_image PROPERTIES
        IMPORTED_LOCATION "${SDL2_IMAGE_ROOT}/lib/x64/SDL2_image.dll"
        IMPORTED_IMPLIB "${SDL2_IMAGE_ROOT}/lib/x64/SDL2_image.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${SDL2_IMAGE_ROOT}/include"
        INTERFACE_LINK_LIBRARIES SDL2::SDL2
    )

    add_library(sr_imgui STATIC
        "${IMGUI_ROOT}/imgui.cpp"
        "${IMGUI_ROOT}/imgui_draw.cpp"
        "${IMGUI_ROOT}/imgui_tables.cpp"
        "${IMGUI_ROOT}/imgui_widgets.cpp"
        "${IMGUI_ROOT}/backends/imgui_impl_sdl2.cpp"
        "${IMGUI_ROOT}/backends/imgui_impl_sdlrenderer2.cpp"
        "${IMGUI_ROOT}/backends/imgui_impl_opengl3.cpp"
    )
    target_include_directories(sr_imgui PUBLIC
        "${IMGUI_ROOT}"
        "${IMGUI_ROOT}/backends"
    )
    target_link_libraries(sr_imgui PUBLIC SDL2::SDL2)

    add_library(sr_render
        src/render/canvas.cpp
        src/render/gl_api.cpp
        src/render/lyrics.cpp
        src/render/loading_overlay.cpp
        src/render/mask_transition.cpp
        src/render/texture.cpp
        src/render/reader_scene.cpp
        src/render/text_renderer.cpp
    )
    target_link_libraries(sr_render PUBLIC
        sr_core
        sr_format
        sr_game
        sr_ui
        SDL2::SDL2
        SDL2::SDL2_image
    )
    # Cross-platform fallback text rasterizer uses the public-domain
    # stb_truetype header shipped with the fetched ImGui dependency
    # (imstb_truetype.h); Windows keeps GDI for original-parity fallback text.
    if (EXISTS "${IMGUI_ROOT}/imstb_truetype.h")
        target_include_directories(sr_render PRIVATE "${IMGUI_ROOT}")
        target_compile_definitions(sr_render PRIVATE SR_HAVE_STB_TRUETYPE=1)
    endif()
    if (WIN32)
        target_link_libraries(sr_render PUBLIC opengl32 gdi32)
    elseif (UNIX)
        find_package(OpenGL REQUIRED)
        target_link_libraries(sr_render PUBLIC OpenGL::GL)
    endif()

    add_library(sr_audio
        src/audio/audio_clock.cpp
        src/audio/time_stretch.cpp
        "${MINIAUDIO_ROOT}/stb_vorbis.c"
    )
    target_include_directories(sr_audio PUBLIC
        src
        "${MINIAUDIO_ROOT}"
    )
    target_compile_definitions(sr_audio PRIVATE _CRT_SECURE_NO_WARNINGS)

    set(STRETCH_ROOT "${SR_DEPS_DIR}/signalsmith-stretch")
    set(LINEAR_ROOT "${SR_DEPS_DIR}/signalsmith-linear")
    if (EXISTS "${STRETCH_ROOT}/signalsmith-stretch.h"
        AND EXISTS "${LINEAR_ROOT}/include/signalsmith-linear/stft.h")
        target_include_directories(sr_audio PRIVATE
            "${STRETCH_ROOT}"
            "${LINEAR_ROOT}/include"
        )
        target_compile_definitions(sr_audio PRIVATE SR_HAVE_TIMESTRETCH=1)
        message(STATUS "sr_audio: pitch-preserving time stretch enabled")
    else()
        message(STATUS "sr_audio: time stretch disabled (speed changes pitch)")
    endif()

    add_executable(srplayer
        src/app/srplayer_main.cpp
        src/app/app_session.cpp
        src/app/select_main.cpp
        src/reader/main.cpp
    )
    target_link_libraries(srplayer PRIVATE
        sr_render sr_imgui sr_audio sr_ui sr_format sr_core sr_game
        SDL2::SDL2 SDL2::SDL2_image
    )

    add_executable(srheadless_test tests/headless_canvas_test.cpp)
    target_link_libraries(srheadless_test PRIVATE sr_render)

    add_executable(srmask_test tests/mask_transition_test.cpp)
    target_link_libraries(srmask_test PRIVATE sr_render)

    add_executable(srtimestretch_test tests/time_stretch_test.cpp)
    target_link_libraries(srtimestretch_test PRIVATE sr_audio)

    add_executable(sraudio_test tests/audio_clock_test.cpp)
    target_link_libraries(sraudio_test PRIVATE sr_audio)

    add_custom_command(TARGET srplayer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${SDL2_ROOT}/lib/x64/SDL2.dll"
            "$<TARGET_FILE_DIR:srplayer>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${SDL2_IMAGE_ROOT}/lib/x64/SDL2_image.dll"
            "$<TARGET_FILE_DIR:srplayer>"
        COMMENT "Copying SDL2 runtime DLLs for srplayer"
    )
else()
    message(STATUS "srplayer disabled: run tools/fetch_deps.ps1 to install SDL2/SDL2_image/ImGui")
endif()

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

add_executable(srjudge_test tests/rhythm_judge_test.cpp)
target_link_libraries(srjudge_test PRIVATE sr_game)

add_executable(srfreeplay_test tests/freeplay_flow_test.cpp)
target_link_libraries(srfreeplay_test PRIVATE sr_game)

add_executable(srheartbeat_test tests/heartbeat_clock_test.cpp)
target_link_libraries(srheartbeat_test PRIVATE sr_game)

add_executable(srwater_test tests/water_ripple_test.cpp)
target_link_libraries(srwater_test PRIVATE sr_game)

add_executable(sreffect_test tests/effect_assets_test.cpp)
target_link_libraries(sreffect_test PRIVATE sr_game)

add_executable(srhalo_test tests/halo_blend_test.cpp)
target_link_libraries(srhalo_test PRIVATE sr_game)

add_executable(srsongs_test tests/song_catalog_test.cpp)
target_link_libraries(srsongs_test PRIVATE sr_core)

add_executable(srconfig_test tests/config_option_test.cpp)
target_link_libraries(srconfig_test PRIVATE sr_core)

add_executable(srchartparse_test tests/chart_parse_test.cpp)
target_link_libraries(srchartparse_test PRIVATE sr_core)

add_executable(srui_test tests/ui_pack_test.cpp)
target_link_libraries(srui_test PRIVATE sr_ui)

add_executable(srreplay src/cli/replay_main.cpp)
target_link_libraries(srreplay PRIVATE sr_format sr_game)

add_executable(srdfm src/cli/dfm_main.cpp)
target_link_libraries(srdfm PRIVATE sr_import)

add_executable(srdfm_test tests/dfm_test.cpp)
target_link_libraries(srdfm_test PRIVATE sr_import)

add_executable(srkgo src/cli/kgo_main.cpp)
target_link_libraries(srkgo PRIVATE sr_core)

add_executable(srkgo_test tests/kgo_parse_test.cpp)
target_link_libraries(srkgo_test PRIVATE sr_core)

if (MSVC)
    target_compile_options(srjudge_test PRIVATE /W4 /permissive-)
    target_compile_options(srfreeplay_test PRIVATE /W4 /permissive-)
    target_compile_options(srheartbeat_test PRIVATE /W4 /permissive-)
    target_compile_options(srreplay PRIVATE /W4 /permissive-)
    target_compile_options(srchart PRIVATE /W4 /permissive-)
    target_compile_options(srchartparse_test PRIVATE /W4 /permissive-)
    target_compile_options(srconfig_test PRIVATE /W4 /permissive-)
    target_compile_options(srimport PRIVATE /W4 /permissive-)
    target_compile_options(srvalidate PRIVATE /W4 /permissive-)
    target_compile_options(srkgo PRIVATE /W4 /permissive-)
    target_compile_options(srdfm PRIVATE /W4 /permissive-)
    target_compile_options(srdfm_test PRIVATE /W4 /permissive-)
    target_compile_options(srkgo_test PRIVATE /W4 /permissive-)
    target_compile_definitions(sr_import PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(sr_format PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(sr_ui PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(sr_game PRIVATE /W4 /permissive-)
    if (TARGET sr_render)
        target_compile_options(sr_render PRIVATE /W4 /permissive-)
        target_compile_options(srplayer PRIVATE /W4 /permissive-)
        target_compile_options(srheadless_test PRIVATE /W4 /permissive-)
        target_compile_options(srmask_test PRIVATE /W4 /permissive-)
        target_compile_options(sr_imgui PRIVATE /W3 /permissive-)
        target_compile_options(sr_audio PRIVATE /W3 /permissive-)
        target_compile_options(srtimestretch_test PRIVATE /W4 /permissive-)
        target_compile_options(sraudio_test PRIVATE /W4 /permissive-)
    endif()
else()
    target_compile_options(srchart PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srchartparse_test PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srconfig_test PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srreplay PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srimport PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srvalidate PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srkgo PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srdfm PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srdfm_test PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(srkgo_test PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(sr_game PRIVATE -Wall -Wextra -Wpedantic)
    if (TARGET sr_render)
        target_compile_options(sr_render PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(srplayer PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(srheadless_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(srmask_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(sr_audio PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(srtimestretch_test PRIVATE -Wall -Wextra -Wpedantic)
        target_compile_options(sraudio_test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
