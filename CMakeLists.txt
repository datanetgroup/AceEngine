cmake_minimum_required(VERSION 4.1)
project(AceEngine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build configuration" FORCE)
endif()

include(Engine/Build/AceProgram.cmake)
add_subdirectory(Engine/Source/Runtime/Core)
add_subdirectory(Engine/Source/Programs/AceBench)

option(BUILD_TESTING "Build Ace Engine tests" ON)
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(Engine/Source/Programs/AceTests)
endif()
