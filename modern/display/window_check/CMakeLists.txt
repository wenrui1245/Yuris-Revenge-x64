cmake_minimum_required(VERSION 3.25)
project(yr_window_presentation_check LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "This check requires Windows x64")
endif()

enable_testing()
add_executable(yr_window_presentation_check window_presentation_check.cpp)
target_compile_features(yr_window_presentation_check PRIVATE cxx_std_20)
target_link_libraries(yr_window_presentation_check PRIVATE user32)
add_test(NAME yr_window_presentation_check COMMAND yr_window_presentation_check)
