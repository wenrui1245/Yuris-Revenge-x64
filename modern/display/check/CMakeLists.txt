# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)
project(yr_dx11_presenter_check LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use a Windows x64 toolchain.")
endif()

enable_testing()
add_executable(yr_dx11_presenter_check
    dx11_presenter_check.cpp
    ../dx11_presenter.cpp
    ../dx11_frame_renderer.cpp
    ../dx11_sprite_raster.cpp)
target_compile_features(yr_dx11_presenter_check PRIVATE cxx_std_20)
target_compile_definitions(yr_dx11_presenter_check PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(yr_dx11_presenter_check PRIVATE d3d11 dxgi d3dcompiler user32)

add_test(NAME dx11_warp COMMAND yr_dx11_presenter_check warp)
add_test(NAME dx11_hardware COMMAND yr_dx11_presenter_check hardware)
set_tests_properties(dx11_hardware PROPERTIES SKIP_RETURN_CODE 77)
