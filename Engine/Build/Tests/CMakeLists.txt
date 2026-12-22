cmake_minimum_required(VERSION 4.1)
file(STRINGS "${ACE_ROOT}/Engine/Build/Version.txt" ace_version LIMIT_COUNT 1)
project(AceChecks VERSION ${ace_version} LANGUAGES NONE)

# AceBuild already produced these programs. Use the same CTest registrations
# as the CMake compatibility path, with no toolchain detection or compilation.
enable_testing()
get_filename_component(ACE_GENERATED "${ACE_PLAN}" DIRECTORY)
include("${ACE_PLAN}")
foreach(program IN LISTS ACE_PROGRAMS)
    add_executable(${program} IMPORTED)
    set_property(TARGET ${program} PROPERTY IMPORTED_LOCATION "${ACE_BIN}/${program}.exe")
endforeach()
include(../Checks.cmake)
