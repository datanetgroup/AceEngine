cmake_minimum_required(VERSION 4.1)
project(AceEngine VERSION 0.3.1 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build configuration" FORCE)
endif()

option(BUILD_TESTING "Build Ace Engine tests" ON)
if(BUILD_TESTING)
    enable_testing()
    add_library(AceTestSupport INTERFACE)
    target_include_directories(AceTestSupport INTERFACE Engine/Source/Developer/TestSupport/Public)
endif()

include(Engine/Build/AceTargets.cmake)
add_subdirectory(Engine/Source/Runtime/Core)
add_subdirectory(Engine/Source/Runtime/Simulation)
add_subdirectory(Engine/Plugins/Runtime/RTS/Source/RTSSim)
add_subdirectory(Engine/Source/Programs/AceBench)

if(BUILD_TESTING)
    add_subdirectory(Engine/Source/Programs/AceTests)
endif()
