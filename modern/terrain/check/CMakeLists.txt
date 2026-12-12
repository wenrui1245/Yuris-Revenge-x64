# SPDX-License-Identifier: GPL-3.0-or-later
# Standalone software and DX11 tile draw checks, from x64 Developer PowerShell:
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

# Keep viewport dispatch tests on the production method bodies without linking
# the full game. Find each end marker after its start to avoid adjacent branches.
function(viewport_source_slice source start finish output)
    string(FIND "${${source}}" "${start}" begin)
    if(begin LESS 0)
        message(FATAL_ERROR "Viewport fixture start marker not found: ${start}")
    endif()
    string(SUBSTRING "${${source}}" ${begin} -1 slice)
    if(NOT finish STREQUAL "")
        string(FIND "${slice}" "${finish}" length)
        if(length LESS_EQUAL 0)
            message(FATAL_ERROR "Viewport fixture end marker not found after ${start}: ${finish}")
        endif()
        string(SUBSTRING "${slice}" 0 ${length} slice)
    endif()
    set(${output} "${slice}" PARENT_SCOPE)
endfunction()

set(cell "${repo}/src/cell.cpp")
set(tactical "${repo}/src/tactical.cpp")
set(shroud "${repo}/modern/game/shroud.cpp")
set(shape "${repo}/src/draw.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${cell}" "${tactical}" "${shroud}" "${shape}")
file(READ "${cell}" cell_source)
file(READ "${tactical}" tactical_source)
file(READ "${shroud}" shroud_source)
file(READ "${shape}" shape_source)

viewport_source_slice(cell_source "// FUNCTION: GAMEMD 0x0047FF80"
    "// FUNCTION: GAMEMD 0x00480110" cell_render_rect)
viewport_source_slice(cell_source "Point2D CellClass::Overlay_Draw_Offset("
    "// FUNCTION: GAMEMD 0x00480180" overlay_offset)
viewport_source_slice(cell_source "void CellClass::Draw_Fog_Shape("
    "// FUNCTION: GAMEMD 0x0047F510" draw_fog)
viewport_source_slice(cell_source "void CellClass::Draw_Shroud_And_Fog("
    "inline void CellClass::Fetch_Icon(" draw_shroud_and_fog)
# The bridge branch returns before any of the unrelated overlay types.
viewport_source_slice(cell_source "void CellClass::Draw_Overlay("
    "\tif (otype->IsTiberium)" draw_bridge)
viewport_source_slice(shroud_source "void CellClass::Draw_Shroud_Or_Fog_Shape("
    "" draw_shroud_asset)
viewport_source_slice(tactical_source "void Tactical::Wipe_Depth("
    "// FUNCTION: GAMEMD 0x006D2DE0" wipe_depth)
viewport_source_slice(tactical_source "void Tactical::Render_Tiles("
    "// FUNCTION: GAMEMD 0x006D3040" render_tiles)
viewport_source_slice(tactical_source "void Tactical::Render_Overlays("
    "// FUNCTION: GAMEMD 0x006D3470" render_overlays)
viewport_source_slice(tactical_source "void Tactical::Draw_Sparkles("
    "static inline Coord Tile_Center(" draw_sparkles)
viewport_source_slice(draw_sparkles "#if defined(YR_MODERN_BUILD) && defined(_WIN64)"
    "pixel.X += fx->OffsetX;" sparkle_anchor)
viewport_source_slice(tactical_source "void Tactical::Render_Shroud("
    "// FUNCTION: GAMEMD 0x006D3870" render_shroud)
viewport_source_slice(tactical_source "Wipe_Depth(fullredraw, xoffset, yoffset, bounds);"
    "for (int index = DirtyAreas.Count() - 1; index >= 0; index--)" viewport_passes)
viewport_source_slice(shape_source "void Draw_Shape("
    "// FUNCTION: GAMEMD 0x004AF2A0" draw_shape)
string(STRIP "${viewport_passes}" viewport_passes)
string(STRIP "${sparkle_anchor}" sparkle_anchor)

set(cell_include "${CMAKE_CURRENT_BINARY_DIR}/viewport_cell_production.inc")
set(shroud_include "${CMAKE_CURRENT_BINARY_DIR}/viewport_layers_production.inc")
set(passes_include "${CMAKE_CURRENT_BINARY_DIR}/viewport_passes_production.inc")
set(shape_include "${CMAKE_CURRENT_BINARY_DIR}/viewport_shape_production.inc")
set(sparkle_include "${CMAKE_CURRENT_BINARY_DIR}/viewport_sparkle_anchor_production.inc")
file(CONFIGURE OUTPUT "${cell_include}" CONTENT
    "${cell_render_rect}${overlay_offset}${draw_fog}${draw_shroud_and_fog}${draw_bridge}\tstd::abort();\n}\n\n${draw_shroud_asset}" @ONLY)
file(CONFIGURE OUTPUT "${shroud_include}" CONTENT "${wipe_depth}${render_shroud}${render_tiles}${render_overlays}" @ONLY)
file(CONFIGURE OUTPUT "${passes_include}" CONTENT "${viewport_passes}\n" @ONLY)
file(CONFIGURE OUTPUT "${shape_include}" CONTENT "${draw_shape}" @ONLY)
file(CONFIGURE OUTPUT "${sparkle_include}" CONTENT "${sparkle_anchor}\n" @ONLY)
set_property(SOURCE viewport_check.cpp APPEND PROPERTY OBJECT_DEPENDS
    "${draw_include}" "${cell_include}" "${shroud_include}" "${passes_include}" "${shape_include}" "${sparkle_include}")

set(terrain_sources
    "${repo}/modern/iso_tile_file.cpp"
    "${repo}/modern/iso_extra_blit.cpp"
    "${repo}/src/abuffer.cpp"
    "${repo}/src/zbuffer.cpp"
    "${repo}/src/alphalighting.cpp"
    "${repo}/src/xsurface.cpp"
    "${repo}/src/buff.cpp"
    "${repo}/src/blit.cpp")
add_executable(yr_draw_tile_check draw_tile_check.cpp ${terrain_sources})
add_executable(yr_viewport_check viewport_check.cpp ${terrain_sources} "${repo}/modern/shroud_blit.cpp")
add_executable(yr_dx11_tile_check draw_tile_check.cpp dx11_tile_check.cpp ${terrain_sources}
    "${repo}/modern/display/dx11_sprite_raster.cpp"
    "${repo}/modern/display/dx11_voxel_raster.cpp")
target_compile_definitions(yr_dx11_tile_check PRIVATE YR_DX11_TILE_CHECK)
target_link_libraries(yr_dx11_tile_check PRIVATE d3d11 d3dcompiler)
foreach(target IN ITEMS yr_draw_tile_check yr_viewport_check yr_dx11_tile_check)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE
        WIN32 YR_MODERN_BUILD NDEBUG _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${headers}" "${repo}/modern")
    target_compile_options(${target} PRIVATE /Gy /Zc:inline /Zc:strictStrings-)
    target_link_options(${target} PRIVATE /OPT:REF)
endforeach()

enable_testing()
foreach(case IN ITEMS crop alpha-wrap depth-wrap extra without-depth extra-overlap extra-overlap-without-depth)
    add_test(NAME yr_draw_tile_${case} COMMAND yr_draw_tile_check ${case})
    set_tests_properties(yr_draw_tile_${case} PROPERTIES TIMEOUT 15)
endforeach()
foreach(case IN ITEMS crop alpha-wrap depth-wrap plain-diamond depth-rules coverage
        extra without-depth extra-overlap extra-overlap-without-depth)
    add_test(NAME yr_dx11_tile_${case} COMMAND yr_dx11_tile_check ${case})
    set_tests_properties(yr_dx11_tile_${case} PROPERTIES TIMEOUT 30)
endforeach()
add_test(NAME yr_dx11_tile_hardware COMMAND yr_dx11_tile_check hardware)
set_tests_properties(yr_dx11_tile_hardware PROPERTIES TIMEOUT 90 SKIP_RETURN_CODE 77)
add_test(NAME yr_viewport_check COMMAND yr_viewport_check)
set_tests_properties(yr_viewport_check PROPERTIES TIMEOUT 15)
