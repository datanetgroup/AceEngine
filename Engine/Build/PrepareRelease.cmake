cmake_minimum_required(VERSION 4.1)

# Local only. Build from the checkout, then test the exact two ZIPs before
# exposing a fresh upload directory. Never create a tag or contact GitHub.
get_filename_component(source "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
file(READ "${source}/Engine/Build/Version.txt" version)
string(STRIP "${version}" version)
set(component "(0|[1-9][0-9]*)")
if(NOT WIN32 OR NOT version MATCHES "^${component}\\.${component}\\.${component}$")
    message(FATAL_ERROR "Run on Windows with a major.minor.patch in Engine/Build/Version.txt")
endif()
if(PREVIOUS_ARCHIVE)
    include("${CMAKE_CURRENT_LIST_DIR}/PreviousSDK.cmake")
    get_filename_component(PREVIOUS_ARCHIVE "${PREVIOUS_ARCHIVE}" ABSOLUTE)
    ace_check_previous_sdk("${PREVIOUS_ARCHIVE}")
endif()
if(NOT OUTPUT)
    set(OUTPUT "${source}/Engine/Saved/Releases/${version}")
endif()
get_filename_component(output "${OUTPUT}" ABSOLUTE)
if(NOT VERIFY_ONLY AND EXISTS "${output}")
    message(FATAL_ERROR "Refusing to overwrite ${output}. Choose a new -DOUTPUT directory.")
endif()
if(NOT JOBS)
    set(JOBS 6)
endif()
if(NOT "$ENV{ACE_MINGW_BIN}" STREQUAL "")
    find_program(compiler NAMES c++.exe PATHS "$ENV{ACE_MINGW_BIN}" NO_DEFAULT_PATH REQUIRED)
else()
    find_program(compiler NAMES c++.exe REQUIRED)
endif()
get_filename_component(bin "${compiler}" DIRECTORY)
set(ENV{ACE_MINGW_BIN} "${bin}")
set(sdk "Ace-${version}")
set(hub "AceHub-${version}")

function(checksums directory result)
    set(text "")
    foreach(folder IN ITEMS "${sdk}" "${hub}")
        set(name "${folder}-Windows-x64.zip")
        file(SHA256 "${directory}/${name}" digest)
        string(APPEND text "${digest}  ${name}\n")
    endforeach()
    set(${result} "${text}" PARENT_SCOPE)
endfunction()

function(check_assets directory)
    file(READ "${directory}/SHA256SUMS.txt" recorded)
    checksums("${directory}" actual)
    if(NOT recorded STREQUAL actual)
        message(FATAL_ERROR "The ZIPs in ${directory} do not match SHA256SUMS.txt")
    endif()
    set(archive "${directory}/${sdk}-Windows-x64.zip")
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DARCHIVE=${archive}"
        "-DHUB_ARCHIVE=${directory}/${hub}-Windows-x64.zip" -DCHECK_AUTHORING=ON
        "-DPREVIOUS_ARCHIVE=${PREVIOUS_ARCHIVE}"
        -P "${source}/Engine/Build/CheckHub.cmake"
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DARCHIVE=${archive}"
        "-DPREVIOUS_ARCHIVE=${PREVIOUS_ARCHIVE}"
        -P "${source}/Engine/Build/CheckDistribution.cmake" COMMAND_ERROR_IS_FATAL ANY)
endfunction()

if(VERIFY_ONLY)
    check_assets("${output}")
    message(STATUS "Rechecked v${version} release assets in ${output}")
    return()
endif()

set(host "${source}/Engine/Intermediate/ReleaseHost")
string(RANDOM LENGTH 8 id)
set(work "${source}/Engine/Intermediate/Release-${id}")
set(staging "${work}/Assets")
file(MAKE_DIRECTORY "${staging}")
message(STATUS "Preparing v${version} in ${work}")
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${source}/Engine/Source/Programs/AceBuild" -B "${host}" -G Ninja
    "-DCMAKE_CXX_COMPILER=${compiler}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_SCAN_FOR_MODULES=OFF
    -DCMAKE_COMPILE_WARNING_AS_ERROR=ON -DACE_PORTABLE_SDK=ON -DACE_BUILD_HUB=ON COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${host}" --parallel "${JOBS}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${host}/bin/AceBuild.exe" install --root "${source}" --output "${work}/${sdk}" --jobs "${JOBS}"
    WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${work}/${sdk}/Bin/AceBuild.exe" verify-install WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)

# The standalone download works with an empty engine library. The developer
# compiler and the rest of the SDK do not belong in this ZIP.
foreach(notice IN ITEMS MinGW/gcc/COPYING.RUNTIME MinGW/crt/COPYING MinGW/winpthreads/COPYING zlib/LICENSE)
    file(SIZE "${work}/${sdk}/Licenses/${notice}" bytes)
    if(NOT bytes)
        message(FATAL_ERROR "Empty ${notice} in the selected toolchain")
    endif()
endforeach()
file(COPY "${work}/${sdk}/Licenses" DESTINATION "${work}/${hub}")
foreach(binary IN ITEMS AceHub.exe libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
    file(COPY "${work}/${sdk}/Bin/${binary}" DESTINATION "${work}/${hub}")
endforeach()
foreach(folder IN ITEMS "${sdk}" "${hub}")
    set(name "${folder}-Windows-x64.zip")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${staging}/${name}" --format=zip "${folder}"
        WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY)
endforeach()
checksums("${staging}" sums)
file(WRITE "${staging}/SHA256SUMS.txt" "${sums}")
check_assets("${staging}")

# The output may be on another volume. Only publish the sibling directory
# after all three copies match the files tested above.
set(pending "${output}.partial-${id}")
file(COPY "${staging}/" DESTINATION "${pending}")
checksums("${pending}" copied)
file(READ "${pending}/SHA256SUMS.txt" recorded)
if(NOT copied STREQUAL sums OR NOT recorded STREQUAL sums)
    message(FATAL_ERROR "Release copy failed verification. Tested assets remain in ${staging}.")
endif()
file(RENAME "${pending}" "${output}" NO_REPLACE RESULT status)
if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Cannot publish ${output} (${status}). Verified assets remain in ${pending}.")
endif()
message(STATUS "Verified local v${version} release assets in ${output}\n${sums}")
