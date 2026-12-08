cmake_minimum_required(VERSION 4.3.2)

project(atk)

add_library(atk INTERFACE "")

target_include_directories(
    atk
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)

target_compile_features(atk INTERFACE cxx_std_26)
