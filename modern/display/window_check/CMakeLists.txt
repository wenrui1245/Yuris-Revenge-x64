cmake_minimum_required(VERSION 3.25)
project(yr_window_presentation_check LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "This check requires Windows x64")
endif()

enable_testing()
add_executable(yr_window_presentation_check
    window_presentation_check.cpp
    ../dx11_frame_renderer.cpp
    ../dx11_presenter.cpp
    ../dx11_sprite_raster.cpp
    ../dx11_voxel_raster.cpp)
target_compile_features(yr_window_presentation_check PRIVATE cxx_std_20)
target_compile_definitions(yr_window_presentation_check PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(yr_window_presentation_check PRIVATE d3d11 dxgi d3dcompiler user32)
add_test(NAME yr_window_presentation_check COMMAND yr_window_presentation_check)

add_executable(yr_trackbar_layout_check trackbar_layout_check.cpp)
target_compile_features(yr_trackbar_layout_check PRIVATE cxx_std_20)
add_test(NAME yr_trackbar_layout_check COMMAND yr_trackbar_layout_check)

add_executable(yr_game_cursor_clip_check game_cursor_clip_check.cpp)
target_compile_features(yr_game_cursor_clip_check PRIVATE cxx_std_20)
target_compile_definitions(yr_game_cursor_clip_check PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(yr_game_cursor_clip_check PRIVATE user32)
add_test(NAME yr_game_cursor_clip_check COMMAND yr_game_cursor_clip_check)

add_executable(yr_game_dialog_viewport_check game_dialog_viewport_check.cpp)
target_compile_features(yr_game_dialog_viewport_check PRIVATE cxx_std_20)
target_compile_definitions(yr_game_dialog_viewport_check PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(yr_game_dialog_viewport_check PRIVATE user32)
add_test(NAME yr_game_dialog_viewport_check COMMAND yr_game_dialog_viewport_check)
