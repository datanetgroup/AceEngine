cmake_minimum_required(VERSION 4.1)
project(AceBuildHost LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
include(../../../Build/AceTargets.cmake)

# The bootstrap may only consume checked-in host sources. It never imports
# the project graph or headers generated from it.
add_executable(AceBuild
    Private/Main.cpp
    Private/Executor.cpp
    Private/Layout.cpp
    Private/Process.cpp
    Private/Digest.cpp
    Private/Installation.cpp
    Private/Native.cpp
    Private/Package.cpp
    Private/Distribution.cpp
    Private/Upgrade.cpp
    Private/Ninja.cpp
    Private/Template.cpp
    Private/Graph.cpp
    Private/Generate.cpp
    ../../Runtime/Core/Private/Path.cpp
    ../../Runtime/Projects/Private/Descriptor.cpp
)
option(ACE_PORTABLE_SDK "Omit build-machine tool paths from public SDK binaries" OFF)
if(ACE_PORTABLE_SDK AND (NOT MINGW OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8))
    message(FATAL_ERROR "The public SDK requires 64-bit MinGW")
endif()
configure_file(Private/Toolchain.h.in Generated/Toolchain.h @ONLY)
target_include_directories(AceBuild PRIVATE ../../Runtime/Core/Public ../../Runtime/Projects/Public
    "${CMAKE_CURRENT_BINARY_DIR}/Generated")
ace_target_defaults(AceBuild)
if(WIN32)
    target_link_libraries(AceBuild PRIVATE bcrypt)
endif()
if(TARGET AceRuntimeFiles)
    add_dependencies(AceBuild AceRuntimeFiles)
endif()
add_executable(AceReflect ../AceReflect/Private/Main.cpp ../AceReflect/Private/Compiler.cpp)
ace_target_defaults(AceReflect)
if(TARGET AceRuntimeFiles)
    add_dependencies(AceReflect AceRuntimeFiles)
endif()
add_dependencies(AceBuild AceReflect)

option(ACE_BUILD_HUB "Build the Windows project manager" ${WIN32})
if(WIN32 AND ACE_BUILD_HUB)
    add_subdirectory(../AceHub Hub)
    add_dependencies(AceBuild AceHub)
endif()

# Exercise real Win32 sharing semantics without adding a test program to the
# installed tools or to ordinary game builds.
if(WIN32)
    add_executable(AcePublicationTests EXCLUDE_FROM_ALL Tests/Publication.cpp Private/Process.cpp)
    target_include_directories(AcePublicationTests PRIVATE Private ../../Runtime/Projects/Public
        "${CMAKE_CURRENT_BINARY_DIR}/Generated")
    ace_target_defaults(AcePublicationTests)
    if(TARGET AceRuntimeFiles)
        add_dependencies(AcePublicationTests AceRuntimeFiles)
    endif()
    add_custom_target(CheckPublication
        COMMAND "$<TARGET_FILE:AcePublicationTests>"
        DEPENDS AcePublicationTests VERBATIM)
endif()
