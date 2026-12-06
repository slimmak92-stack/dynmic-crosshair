cmake_minimum_required(VERSION 3.20)
project(DynamicCrosshair LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(DynamicCrosshair SHARED src/main.cpp)
set_target_properties(DynamicCrosshair PROPERTIES PREFIX "" SUFFIX ".asi")
if(MSVC)
  target_compile_options(DynamicCrosshair PRIVATE /W3 /MT$<$<CONFIG:Debug>:d>)
endif()
