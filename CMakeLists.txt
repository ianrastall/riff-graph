cmake_minimum_required(VERSION 3.28)

# Static C runtime everywhere, so the game runs without the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# The version is written once, in game/project.godot.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/game/project.godot" VERSION_LINE REGEX "^config/version=")
string(REGEX REPLACE ".*\"([0-9.]+)\".*" "\\1" RIFF_VERSION "${VERSION_LINE}")
project(RiffGraph VERSION ${RIFF_VERSION} LANGUAGES C CXX)

# The engine's inner loops, in assembly as well as in C.
set(RIFF_ASSEMBLY)
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    enable_language(ASM_MASM)
    set(RIFF_ASSEMBLY core/asm/x64/dsp.asm)
endif()

# Control-flow protection has to cover every object in the DLL, Godot's bindings included.
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/guard:cf> $<$<COMPILE_LANGUAGE:C,CXX>:/guard:ehcont>)
    add_link_options(/guard:cf /guard:ehcont /CETCOMPAT)
endif()

function(riff_strict target)
    if(MSVC)
        target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:C,CXX>:/W4> $<$<COMPILE_LANGUAGE:C,CXX>:/utf-8> $<$<COMPILE_LANGUAGE:C,CXX>:/sdl>)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# --- Sound engine (C17, no dependencies) ---
add_library(rg_core STATIC core/src/rg_core.c core/src/rg_riffs.c core/src/rg_book.c core/src/rg_kit.c core/src/rg_dsp.c core/src/rg_threads.c core/src/rg_export.c core/src/rg_sound.c core/src/rg_spectra.c core/src/rg_match.c core/src/rg_room.c ${RIFF_ASSEMBLY})
target_include_directories(rg_core PUBLIC core/include PRIVATE core/src)
set_target_properties(rg_core PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
riff_strict(rg_core)

enable_testing()
set(KIT_PATH "${CMAKE_SOURCE_DIR}/game/riff_kit.bin")
add_executable(test_core tests/test_core.c)
target_include_directories(test_core PRIVATE core/src) # the kit reader is tested directly
target_compile_definitions(test_core PRIVATE RG_KIT_PATH="${KIT_PATH}")
target_link_libraries(test_core PRIVATE rg_core)
foreach(group RANGE 1 26)
    add_test(NAME core_${group} COMMAND test_core ${group})
endforeach()
foreach(group 2 10 24) # once more with the C loops
    add_test(NAME core_${group}_portable COMMAND test_core ${group} portable)
endforeach()

add_executable(render_demo tools/render_demo.c)
target_compile_definitions(render_demo PRIVATE RG_KIT_PATH="${KIT_PATH}")
target_link_libraries(render_demo PRIVATE rg_core)

# --- Godot extension ---
# GODOT_CPP_DIR may name a checkout that is here already; otherwise this exact commit is downloaded.
set(GODOTCPP_TARGET "template_release" CACHE STRING "")
set(GODOTCPP_API_VERSION "4.8" CACHE STRING "")
set(GODOTCPP_BUILD_PROFILE "${CMAKE_SOURCE_DIR}/extension/build_profile.json" CACHE PATH "")
if(DEFINED ENV{GODOT_CPP_DIR})
    set(FETCHCONTENT_SOURCE_DIR_GODOT-CPP "$ENV{GODOT_CPP_DIR}" CACHE PATH "" FORCE)
endif()
include(FetchContent)
FetchContent_Declare(godot-cpp
    GIT_REPOSITORY https://github.com/godotengine/godot-cpp.git
    GIT_TAG 7d69bf214ce5f4bd2a75ce9047f606bdd536e679
    EXCLUDE_FROM_ALL SYSTEM)
FetchContent_MakeAvailable(godot-cpp)

add_library(riff_engine SHARED extension/riff_engine.cpp extension/riff_loader.cpp extension/riff_sound.cpp extension/desktop.cpp extension/register_types.cpp)
target_link_libraries(riff_engine PRIVATE rg_core godot::cpp shell32 ole32 propsys mfplat mfreadwrite mfuuid delayimp)
# Not every Windows has the media features; the game must open without them.
target_link_options(riff_engine PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
set_target_properties(riff_engine PROPERTIES
    CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/game/addons/riff_engine/bin") # Debug stays in its build folder
riff_strict(riff_engine)

# --- Game scripts, when the GODOT environment variable names the Godot console program ---
# Only for Release: they are the same scripts either way, and two Godots must not import one project at once.
if(DEFINED ENV{GODOT} AND CMAKE_BUILD_TYPE STREQUAL "Release")
    # Godot 4.8 crashes at the end of a project's first import if it meets the extension only then.
    # Listing it beforehand, as Godot itself does afterwards, avoids that.
    set(EXTENSION_LIST "${CMAKE_SOURCE_DIR}/game/.godot/extension_list.cfg")
    if(NOT EXISTS "${EXTENSION_LIST}")
        file(WRITE "${EXTENSION_LIST}" "res://addons/riff_engine/riff_engine.gdextension\n")
    endif()
    set(GAME "$ENV{GODOT}" --headless --path "${CMAKE_SOURCE_DIR}/game")
    add_test(NAME game_import COMMAND ${GAME} --import)
    set_tests_properties(game_import PROPERTIES FIXTURES_SETUP game)
    foreach(script song song_file balance export sounds recovery)
        add_test(NAME game_${script} COMMAND ${GAME} --script tests/test_${script}.gd)
        set_tests_properties(game_${script} PROPERTIES FIXTURES_REQUIRED game TIMEOUT 60 FAIL_REGULAR_EXPRESSION "FAIL  ;SCRIPT ERROR")
    endforeach()
endif()
