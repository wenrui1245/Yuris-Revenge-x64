cmake_minimum_required(VERSION 3.24)
project(yr_bink_worker LANGUAGES CXX)

if(NOT MSVC OR NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The legacy Bink playback process requires an x86 Windows build.")
endif()

add_executable(yr_bink_worker worker.cpp)
target_compile_features(yr_bink_worker PRIVATE cxx_std_20)
target_include_directories(yr_bink_worker PRIVATE ../../include)
target_link_libraries(yr_bink_worker PRIVATE dsound)
