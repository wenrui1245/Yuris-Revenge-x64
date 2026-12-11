# SPDX-License-Identifier: GPL-3.0-or-later
# Standalone software tile draw check, from x64 Developer PowerShell:
# cmake -S modern/terrain/check -B build/draw-tile-check -A x64 -DTIBSUN_CODE_DIR=<pinned-code>
# cmake --build build/draw-tile-check --config Release
# ctest --test-dir build/draw-tile-check -C Release --output-on-failure
cmake_minimum_required(VERSION 3.24)
project(yr_draw_tile_check LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The tile draw fixture requires MSVC on Windows x64.")
endif()

get_filename_component(repo "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(TIBSUN_CODE_DIR "${repo}/reference/tibsun/code" CACHE PATH "Pinned TibSun code directory")
if(NOT EXISTS "${TIBSUN_CODE_DIR}/always.h")
    message(FATAL_ERROR "Set TIBSUN_CODE_DIR to the pinned TibSun code directory.")
endif()

# Mirror the game's quote-include precedence without configuring the game.
set(headers "${CMAKE_CURRENT_BINARY_DIR}/legacy-headers")
file(GLOB_RECURSE header_dependencies CONFIGURE_DEPENDS
    "${TIBSUN_CODE_DIR}/*.h" "${TIBSUN_CODE_DIR}/*.hh" "${TIBSUN_CODE_DIR}/*.hpp" "${TIBSUN_CODE_DIR}/*.inl"
    "${repo}/include/*.h" "${repo}/include/*.hh" "${repo}/include/*.hpp" "${repo}/include/*.inl")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${header_dependencies})
file(COPY "${TIBSUN_CODE_DIR}/" DESTINATION "${headers}" FILES_MATCHING
    PATTERN "*.h" PATTERN "*.hh" PATTERN "*.hpp" PATTERN "*.inl")
file(COPY "${repo}/include/" DESTINATION "${headers}")
file(READ "${headers}/always.h" always)
string(REPLACE "#define override" "// Native override" always "${always}")
file(CONFIGURE OUTPUT "${headers}/always.h" CONTENT "${always}" @ONLY)

# Compile the production Draw_Tile body and its span tables without also
# pulling in theater registration, save/load, and their game vtables.
set(isotype "${repo}/src/isotype.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${isotype}")
file(READ "${isotype}" tile_source)
string(FIND "${tile_source}" "struct IsoBlitState {" draw_begin)
string(FIND "${tile_source}" "// FUNCTION: GAMEMD 0x00549830" draw_end)
if(draw_begin LESS 0 OR draw_end LESS_EQUAL draw_begin)
    message(FATAL_ERROR "Production Draw_Tile implementation boundaries changed.")
endif()
math(EXPR draw_length "${draw_end} - ${draw_begin}")
string(SUBSTRING "${tile_source}" ${draw_begin} ${draw_length} draw_body)
set(draw_include "${CMAKE_CURRENT_BINARY_DIR}/draw_tile_production.inc")
file(CONFIGURE OUTPUT "${draw_include}" CONTENT "${draw_body}" @ONLY)
set_property(SOURCE draw_tile_check.cpp APPEND PROPERTY OBJECT_DEPENDS "${draw_include}")

add_executable(yr_draw_tile_check draw_tile_check.cpp
    "${repo}/modern/iso_tile_file.cpp"
    "${repo}/modern/iso_extra_blit.cpp"
    "${repo}/src/abuffer.cpp"
    "${repo}/src/zbuffer.cpp"
    "${repo}/src/alphalighting.cpp"
    "${repo}/src/xsurface.cpp"
    "${repo}/src/buff.cpp"
    "${repo}/src/blit.cpp")
target_compile_features(yr_draw_tile_check PRIVATE cxx_std_20)
target_compile_definitions(yr_draw_tile_check PRIVATE
    WIN32 YR_MODERN_BUILD NDEBUG _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
target_include_directories(yr_draw_tile_check PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${headers}" "${repo}/modern")
target_compile_options(yr_draw_tile_check PRIVATE /Gy /Zc:inline /Zc:strictStrings-)
target_link_options(yr_draw_tile_check PRIVATE /OPT:REF)

enable_testing()
foreach(case IN ITEMS crop alpha-wrap depth-wrap extra without-depth)
    add_test(NAME yr_draw_tile_${case} COMMAND yr_draw_tile_check ${case})
    set_tests_properties(yr_draw_tile_${case} PROPERTIES TIMEOUT 15)
endforeach()
