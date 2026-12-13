cmake_minimum_required(VERSION 4.1)

if(DEFINED MINGW_BIN)
    if(NOT EXISTS "${MINGW_BIN}/g++.exe")
        message(FATAL_ERROR "MINGW_BIN must point to the directory containing g++.exe")
    endif()
    set(ENV{PATH} "${MINGW_BIN};$ENV{PATH}")
endif()

function(run_check)
    execute_process(
        COMMAND ${ARGV}
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../.."
        COMMAND_ERROR_IS_FATAL ANY
    )
endfunction()

foreach(preset IN ITEMS windows-debug windows-release)
    message(STATUS "Checking ${preset}")
    run_check("${CMAKE_COMMAND}" --preset "${preset}" --fresh)
    run_check("${CMAKE_COMMAND}" --build --preset "${preset}" --clean-first)
    run_check("${CMAKE_CTEST_COMMAND}" --preset "${preset}" --no-tests=error)
    run_check("Engine/Binaries/Windows/${preset}/AceBench.exe")
endforeach()
