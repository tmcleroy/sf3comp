# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy

cmake_minimum_required(VERSION 3.28)
project(sf3comp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif ()

# (the game built unless said: the first of the collection's, tools/gamecfg.py --first)
if (NOT GAME)
    execute_process(COMMAND python3 "${CMAKE_SOURCE_DIR}/cps3recomp/tools/gamecfg.py" --first
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE FIRST_GAME OUTPUT_STRIP_TRAILING_WHITESPACE)
endif ()
set(GAME "${FIRST_GAME}" CACHE STRING "Game id (directory under games/)")
# Several games in one folder (make games, cps3recomp/tools/collection.sh, the releases): each one's program is the
# target <id>, put in GAMES_OUT/<id>/ (build/<id>/<id>, where the tools look), and what every game has (the board, the
# runtime, most of the program) is compiled once for them all. GAME is still the game the headless runner and the
# launcher are built for. With GAME alone, the targets keep their names: game_cfg, cps3runtime, <id>.
set(GAMES "" CACHE STRING "several game ids (spaces or semicolons between them), built together in this folder")
string(REPLACE " " ";" GAMES "${GAMES}")
list(REMOVE_ITEM GAMES "")
set(GAMES_OUT "" CACHE PATH "with GAMES: where each game's program goes (GAMES_OUT/<id>/), this folder unless said")
set(GAME_DIR "${CMAKE_SOURCE_DIR}/games/${GAME}")
set(WORK_DIR "${CMAKE_SOURCE_DIR}/work" CACHE PATH "the folder of each game's translated code and made headers (<id>/)")
set(CR "${CMAKE_SOURCE_DIR}/cps3recomp")

# (Linux on 64-bit ARM: the translated code makes a program of over 128 MB, past the reach of a call; GNU ld then
# fails with "relocation truncated to fit", gold adds the long-branch stubs)
if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    add_link_options(-fuse-ld=gold)
endif ()

# (Android: each game is a shared library, so the static libraries it is made of are position-independent too)
if (ANDROID)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif ()

find_package(ZLIB REQUIRED)
include(${CR}/recomp-common/archive.cmake) # (recomp_archive: the ROM sets' .zip and .7z, recomp-common/archive.h)
if (APPLE)
    find_package(SDL3 3.4.16 REQUIRED CONFIG)
else ()
    find_package(SDL3 REQUIRED CONFIG)
endif ()
file(STRINGS "${CMAKE_SOURCE_DIR}/VERSION" RECOMP_VERSION LIMIT_COUNT 1)

set(MACHINE_SOURCES
    ${CR}/machine/sh2.cpp ${CR}/machine/machine.cpp ${CR}/machine/crypt.cpp ${CR}/machine/romset.cpp
    ${CR}/machine/state.cpp ${CR}/machine/bus.cpp ${CR}/video/renderer.cpp ${CR}/video/native.cpp ${CR}/video/raster.cpp ${CR}/sound/pcm.cpp ${CR}/sound/native_sound.cpp)
add_library(cps3machine STATIC ${MACHINE_SOURCES})
target_include_directories(cps3machine PUBLIC ${CR}/machine ${CR}/video ${CR}/sound ${CR}/runtime ${CR}/port)
target_link_libraries(cps3machine PUBLIC ZLIB::ZLIB recomp_archive)
target_compile_options(cps3machine PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_compile_options(cps3machine PUBLIC -fsigned-char)

# The runtime (runtime/recomp.cpp), and the empty table of a game with no translated code of its own: the same for
# every game, compiled once; each game's cps3runtime is made of them and its translated code
add_library(cps3runtime_objects OBJECT ${CR}/runtime/recomp.cpp)
add_library(cps3noblocks_objects OBJECT ${CR}/runtime/no_blocks.cpp)
foreach (t cps3runtime_objects cps3noblocks_objects)
    target_link_libraries(${t} PUBLIC cps3machine)
    target_compile_options(${t} PRIVATE -Wno-unused-label -Wno-unused-variable)
endforeach ()

# The video recording's encoders (port/video_record.h), other projects' code compiled as it is: minih264 (H.264) and
# minimp4 (the MP4 file), CC0, in cps3recomp/third_party/ and compiled by port/encoders*.c; and FAAC 2.2 (AAC),
# LGPL-2.1, downloaded (its release's archive, checked against its SHA-256) and compiled with port/faac_config.h: its
# plain C quantizer only, the SSE2 one left out, so that it is the same everywhere (cps2recomp's, the same)
include(FetchContent)
FetchContent_Declare(faac
    URL https://github.com/knik0/faac/archive/refs/tags/faac-2.2.tar.gz
    URL_HASH SHA256=a93963573907c83e26e8cfabbf80d3a9c360f06ea4ecf1ea6cb74a202494d8d9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(faac) # (its sources only: it has no CMakeLists.txt, and its own build, meson's, is not used)
file(GLOB FAAC_SOURCES "${faac_SOURCE_DIR}/libfaac/*.c")
list(REMOVE_ITEM FAAC_SOURCES "${faac_SOURCE_DIR}/libfaac/quantize_sse.c")
add_library(video_encoders STATIC ${CR}/port/encoders.c ${CR}/port/encoders_mp4.c ${FAAC_SOURCES})
target_include_directories(video_encoders PUBLIC ${CR}/third_party "${faac_SOURCE_DIR}/include" PRIVATE "${faac_SOURCE_DIR}/libfaac")
# (minih264's colour description on, and its scalable video off: minih264e.h)
target_compile_definitions(video_encoders PRIVATE H264E_VUI_BT709=1 H264E_SVC_API=0 NDEBUG)
target_compile_options(video_encoders PRIVATE -w -include "${CR}/port/faac_config.h")
set_target_properties(video_encoders PROPERTIES POSITION_INDEPENDENT_CODE ON)
if (UNIX AND NOT APPLE)
    target_link_libraries(video_encoders PRIVATE m)
endif ()

# (Switchres, GPL-2.0-or-later, downloaded and linked in on Windows and Linux: the Arcade monitor's modes made at the board's
# exact rate, recomp-common's arcade_screen.h)
include(${CR}/recomp-common/switchres.cmake)
# (Side art's pictures of the player's own, recomp-common/own_pictures.h: stb_image, downloaded)
include(${CR}/recomp-common/own_pictures.cmake)
if (WIN32)
    # (what the program is, whose and which version: cps3recomp/port/windows/)
    include(${CR}/port/windows/resources.cmake)
endif ()
# (the collection the games are of: collection.cfg's name, its folder's, and exe, its launcher's program's: port/port.h)
foreach (key name exe)
    file(STRINGS "${CMAKE_SOURCE_DIR}/collection.cfg" line REGEX "^${key}[ \t]*=")
    string(REGEX REPLACE "^${key}[ \t]*=[ \t]*" "" COLLECTION_${key} "${line}")
endforeach ()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/collection.cfg")

# The program, with its window, menu and features (port/, taken from cps2recomp; recomp-common/ is the shared copy), in
# the order its objects are linked. The files marked + read the game's game_cfg.h (work/<game>/) and are compiled for
# each game; the rest are the same for every game and compiled once: each run of them an object library, cps3port_<n>.
set(PORT_SOURCES
    +${CR}/port/main.cpp ${CR}/port/crash_log.cpp ${CR}/port/scene.cpp ${CR}/port/video_record.cpp +${CR}/port/frontend_sdl.cpp ${CR}/port/present.cpp ${CR}/port/bezel.cpp ${CR}/port/shading.cpp ${CR}/port/zoom.cpp
    +${CR}/port/replay.cpp ${CR}/port/menu.cpp ${CR}/port/hud.cpp +${CR}/port/touch.cpp +${CR}/port/netplay.cpp
    ${CR}/port/soundtrack.cpp ${CR}/port/decoders.cpp ${CR}/port/content.cpp ${CR}/port/dreamcast.cpp ${CR}/port/native_gpu.cpp
    ${CR}/recomp-common/launcher/src/online.cpp ${CR}/recomp-common/launcher/src/run_program.cpp
    ${CR}/recomp-common/menu.cpp ${CR}/recomp-common/settings.cpp ${CR}/recomp-common/arcade_screen.cpp ${CR}/recomp-common/own_pictures.cpp
    ${CR}/runtime/game.cpp ${CR}/runtime/system.cpp ${CR}/runtime/soundtrack.cpp ${CR}/runtime/spare.cpp ${CR}/fight/frames.cpp ${CR}/fight/training.cpp ${CR}/fight/session.cpp
    +GAME_SOURCES)
if (APPLE)
    enable_language(OBJCXX)
    list(APPEND PORT_SOURCES ${CR}/port/front_macos.mm)
endif ()
# (Android: a library, lib<id>.so, which the game's activity loads and calls the main of: android/,
# tools/release/android.sh)
if (ANDROID)
    list(APPEND PORT_SOURCES ${CR}/port/android.cpp)
endif ()
# what a program's objects are compiled with, shared or the game's own
function(cps3_port_settings target)
    target_include_directories(${target} PRIVATE ${CR}/runtime ${CR}/port ${CR}/fight)
    target_link_libraries(${target} PRIVATE cps3machine SDL3::SDL3 video_encoders)
    recomp_switchres(${target})
    recomp_own_pictures(${target})
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-unused-label -Wno-unused-variable)
    target_compile_definitions(${target} PRIVATE RECOMP_VERSION="${RECOMP_VERSION}"
        RECOMP_COLLECTION_NAME="${COLLECTION_name}" RECOMP_COLLECTION_EXE="${COLLECTION_exe}")
    # (the gamepad's buttons that open the in-game menu until the player chooses, on the launcher's Controllers page:
    # Guide, or Start and Select together; not the left stick's click, which a player presses by accident. The game's,
    # for a game started on its own; the launcher's is set the same in cps3recomp/launcher/CMakeLists.txt.
    # recomp-common/menu_buttons.h)
    target_compile_definitions(${target} PRIVATE RECOMP_MENU_BUTTON_DEFAULT="guide")
    if (WIN32)
        # (online play's requests made with WinHTTP, not a hidden curl.exe, which antivirus programs take for a
        # downloader: recomp-common/launcher/src/winhttp_curl.h)
        target_compile_definitions(${target} PRIVATE RECOMP_WINHTTP=1)
    endif ()
endfunction()
set(PORT_RUNS "")
set(run "")
set(run_game OFF)
set(n 0)
foreach (src ${PORT_SOURCES} +END)
    string(SUBSTRING "${src}" 0 1 mark)
    if (mark STREQUAL "+")
        set(this_game ON)
    else ()
        set(this_game OFF)
    endif ()
    if (run AND (NOT this_game STREQUAL run_game OR src STREQUAL "+END"))
        math(EXPR n "${n} + 1")
        if (run_game)
            list(APPEND PORT_RUNS "game:${run}")
        else ()
            string(REPLACE "," ";" files "${run}")
            add_library(cps3port_${n} OBJECT ${files})
            cps3_port_settings(cps3port_${n})
            list(APPEND PORT_RUNS "shared:cps3port_${n}")
        endif ()
        set(run "")
    endif ()
    string(REGEX REPLACE "^\\+" "" src "${src}")
    if (NOT src STREQUAL "END")
        if (run)
            string(APPEND run ",${src}")
        else ()
            set(run "${src}")
        endif ()
        set(run_game ${this_game})
    endif ()
endforeach ()

# A game's translated code (work/<id>/gen/blocks_*.cpp, written by cps3recomp/tools/recomp.py: make translate), an
# object library compiled once, cps3gen_<id>, though several programs link it (3rd Strike has the stage games'). Without
# it the game still builds and everything runs in the interpreter. Code generated with --prefix (a stage game: its
# tables register themselves by name) is linked as objects, never left out; the game's own runs from cps3runtime.
function(cps3_gen id out_objects out_prefixed)
    set(${out_objects} "" PARENT_SCOPE)
    set(${out_prefixed} OFF PARENT_SCOPE)
    file(GLOB gen CONFIGURE_DEPENDS "${WORK_DIR}/${id}/gen/blocks_*.cpp")
    if (NOT gen)
        return()
    endif ()
    if (NOT TARGET cps3gen_${id})
        add_library(cps3gen_${id} OBJECT ${gen})
        target_link_libraries(cps3gen_${id} PUBLIC cps3machine)
        target_compile_options(cps3gen_${id} PRIVATE -Wno-unused-label -Wno-unused-variable)
    endif ()
    set(${out_objects} cps3gen_${id} PARENT_SCOPE)
    if (EXISTS "${WORK_DIR}/${id}/gen/blocks_index.cpp")
        file(READ "${WORK_DIR}/${id}/gen/blocks_index.cpp" index)
        string(FIND "${index}" "RegisterBlockTables(" prefixed)
        if (NOT prefixed EQUAL -1)
            set(${out_prefixed} ON PARENT_SCOPE)
        endif ()
    endif ()
endfunction()

# game.cfg's value of key, for the game id
function(game_cfg_of id key out)
    file(STRINGS "${CMAKE_SOURCE_DIR}/games/${id}/game.cfg" line REGEX "^${key}[ \t]*=")
    string(REGEX REPLACE "^${key}[ \t]*=[ \t]*" "" line "${line}")
    set(${out} "${line}" PARENT_SCOPE)
endfunction()

# One game: its game.cfg headers, its cps3runtime (the runtime and its translated code), the other games' translated
# code it runs (game.cfg's stage_games) and its program. prefix: its targets' names (game_cfg and cps3runtime with
# none); program: the program's target.
function(cps3_game id prefix program)
    set(game_dir "${CMAKE_SOURCE_DIR}/games/${id}")
    set(work_dir "${WORK_DIR}/${id}")
    # game.cfg's values as GAME_<KEY> strings
    add_custom_command(OUTPUT "${work_dir}/game_cfg.h"
        COMMAND python3 "${CR}/tools/gamecfg.py" --header "${work_dir}/game_cfg.h" ${id}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        DEPENDS "${game_dir}/game.cfg" "${CR}/tools/gamecfg.py")
    add_custom_command(OUTPUT "${work_dir}/game_info.h"
        COMMAND python3 "${CR}/tools/gamecfg.py" --header "${work_dir}/game_info.h" ${id}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        DEPENDS "${game_dir}/game.cfg" "${CR}/tools/gamecfg.py")
    add_custom_target(${prefix}game_cfg DEPENDS "${work_dir}/game_cfg.h" "${work_dir}/game_info.h")

    cps3_gen(${id} gen prefixed)
    set(stage_gen "")
    if (gen AND NOT prefixed)
        message(STATUS "sf3comp: ${id}: translated code found in ${work_dir}/gen")
        set(own $<TARGET_OBJECTS:${gen}>)
    else ()
        message(STATUS "sf3comp: ${id}: no translated code of its own (interpreter, or registered code)")
        set(own $<TARGET_OBJECTS:cps3noblocks_objects>)
        if (gen)
            list(APPEND stage_gen ${gen})
        endif ()
    endif ()
    # Other games' translated code linked into this one's program (game.cfg's `stage_games`: the games whose stage
    # code a game runs for its guest stages), each when it has been generated (work/<id>/gen, with --prefix:
    # tools/translate.sh does that for a game with a `translate_prefix`)
    game_cfg_of(${id} stage_games stages)
    separate_arguments(stages)
    foreach (stage ${stages})
        cps3_gen(${stage} stage_objects stage_prefixed)
        if (stage_objects)
            message(STATUS "sf3comp: ${id}: the stage game ${stage}'s translated code too")
            list(APPEND stage_gen ${stage_objects})
        endif ()
    endforeach ()
    # The registered code (the stage games', and this game's own when prefixed) as objects: their index files are
    # referenced by nothing, they register themselves, so a static library alone would leave them out. They go on the
    # program's link line (INTERFACE), and into the library too, first, where a single game's build has always put them
    # (so the library's members are in the same order and the programs the same).
    set(stage_objects "")
    foreach (g ${stage_gen})
        list(APPEND stage_objects $<TARGET_OBJECTS:${g}>)
    endforeach ()
    add_library(${prefix}cps3runtime STATIC ${stage_objects} $<TARGET_OBJECTS:cps3runtime_objects> ${own})
    target_link_libraries(${prefix}cps3runtime PUBLIC cps3machine)
    if (stage_objects)
        target_link_libraries(${prefix}cps3runtime INTERFACE ${stage_gen} ${stage_objects})
    endif ()

    # the game's own sources: its src/, a folder of sources several games share (game.cfg's `shared_sources`, a folder
    # under games/, e.g. shared/sf3) and another game's, by name (game.cfg's `sources_of`, a game and files of its src,
    # e.g. sfiii3 battle bonus)
    file(GLOB game_sources CONFIGURE_DEPENDS "${game_dir}/src/*.cpp")
    set(include_dirs "${work_dir}" "${game_dir}")
    game_cfg_of(${id} shared_sources shared_dir)
    if (shared_dir)
        file(GLOB shared_sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/games/${shared_dir}/*.cpp")
        list(APPEND game_sources ${shared_sources})
        list(APPEND include_dirs "${CMAKE_SOURCE_DIR}/games/${shared_dir}")
    endif ()
    game_cfg_of(${id} sources_of sources_of)
    if (sources_of)
        separate_arguments(sources_of)
        list(POP_FRONT sources_of sources_game)
        foreach (name ${sources_of})
            list(APPEND game_sources "${CMAKE_SOURCE_DIR}/games/${sources_game}/src/${name}.cpp")
        endforeach ()
        list(APPEND include_dirs "${CMAKE_SOURCE_DIR}/games/${sources_game}/src")
    endif ()
    if (NOT game_sources)
        set(game_sources ${CR}/runtime/no_game.cpp)
    endif ()

    # the program: every run of PORT_SOURCES's objects in order, the game's own runs compiled here
    set(objects "")
    set(k 0)
    foreach (r ${PORT_RUNS})
        if (r MATCHES "^shared:(.*)")
            list(APPEND objects $<TARGET_OBJECTS:${CMAKE_MATCH_1}>)
        else ()
            string(REGEX REPLACE "^game:" "" files "${r}")
            string(REPLACE "," ";" names "${files}")
            set(files "")
            foreach (f ${names})
                if (f STREQUAL "GAME_SOURCES")
                    list(APPEND files ${game_sources})
                else ()
                    list(APPEND files ${f})
                endif ()
            endforeach ()
            math(EXPR k "${k} + 1")
            add_library(${prefix}own_${k} OBJECT ${files})
            cps3_port_settings(${prefix}own_${k})
            target_include_directories(${prefix}own_${k} PRIVATE ${include_dirs})
            add_dependencies(${prefix}own_${k} ${prefix}game_cfg)
            list(APPEND objects $<TARGET_OBJECTS:${prefix}own_${k}>)
        endif ()
    endforeach ()
    if (ANDROID)
        add_library(${program} SHARED ${objects})
    else ()
        add_executable(${program} ${objects})
    endif ()
    set_target_properties(${program} PROPERTIES OUTPUT_NAME ${id} LINKER_LANGUAGE CXX)
    if (GAMES)
        set(out "${CMAKE_BINARY_DIR}")
        if (GAMES_OUT)
            set(out "${GAMES_OUT}")
        endif ()
        set_target_properties(${program} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${out}/${id}" LIBRARY_OUTPUT_DIRECTORY "${out}/${id}")
    endif ()
    add_dependencies(${program} ${prefix}game_cfg)
    if (WIN32)
        set_target_properties(${program} PROPERTIES WIN32_EXECUTABLE ON)
        game_cfg_of(${id} name full_name)
        recomp_windows_resources(${program} ${id} "${full_name}" "${RECOMP_VERSION}")
    endif ()
    target_link_libraries(${program} PRIVATE ${prefix}cps3runtime cps3machine SDL3::SDL3 video_encoders)
    recomp_switchres(${program})
    if (APPLE)
        target_link_libraries(${program} PRIVATE "-framework AppKit")
    endif ()
    if (WIN32)
        target_link_libraries(${program} PRIVATE ws2_32 iphlpapi winhttp)
    endif ()
    if (ANDROID)
        target_link_libraries(${program} PRIVATE log)
    endif ()
endfunction()

set(ids ${GAMES})
if (NOT GAME IN_LIST ids)
    list(APPEND ids ${GAME})
endif ()
foreach (id ${ids})
    if (GAMES)
        cps3_game(${id} "${id}_" ${id})
    else ()
        cps3_game(${id} "" ${id})
    endif ()
endforeach ()
if (GAMES)
    set(P "${GAME}_")
else ()
    set(P "")
endif ()

add_executable(${GAME}-headless ${CR}/port/headless.cpp)
add_dependencies(${GAME}-headless ${P}game_cfg)
target_include_directories(${GAME}-headless PRIVATE "${WORK_DIR}/${GAME}")
target_link_libraries(${GAME}-headless PRIVATE ${P}cps3runtime cps3machine)

# The launcher (cps3recomp/launcher; recomp-common's), told about the game from its game.cfg
function(game_cfg key out)
    file(STRINGS "${GAME_DIR}/game.cfg" line REGEX "^${key}[ \t]*=")
    string(REGEX REPLACE "^${key}[ \t]*=[ \t]*" "" line "${line}")
    set(${out} "${line}" PARENT_SCOPE)
endfunction()
game_cfg(name GAME_NAME)
game_cfg(app_id APP_ID)
game_cfg(disclaimer DISCLAIMER)
game_cfg(rom_set ROM_SET)
game_cfg(rom_parent ROM_PARENT)
game_cfg(rom_name ROM_NAME)
game_cfg(bios ROM_BIOS)
foreach (n 1 2 3 4 5 6)
    game_cfg(simm${n} ROM_SIMM${n})
endforeach ()
game_cfg(program_enciphered PROGRAM_ENCIPHERED)
game_cfg(launcher_extra_sets EXTRA_SETS_WORDS)
game_cfg(display DISPLAY_SWITCHES)
set(GAME_EXE ${GAME})
string(TOUPPER "${GAME}_HOME" HOME_ENV)
set(GAME_VERSION ${RECOMP_VERSION})
add_subdirectory(cps3recomp/launcher)
set_target_properties(launcher PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
