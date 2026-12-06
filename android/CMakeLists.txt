cmake_minimum_required(VERSION 3.22.1)
project(DynamicCrosshair LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(DynamicCrosshair64 SHARED
    src/main.cpp
)

target_compile_options(DynamicCrosshair64 PRIVATE
    -Wall
    -Wextra
    -fvisibility=hidden
)

find_library(log-lib log)

target_link_libraries(DynamicCrosshair64 PRIVATE
    ${log-lib}
    dl
)
