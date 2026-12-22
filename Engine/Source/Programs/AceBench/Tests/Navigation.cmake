cmake_minimum_required(VERSION 4.1)

string(RANDOM LENGTH 16 id)
set(dir "${CMAKE_CURRENT_BINARY_DIR}/Saved/Navigation-${id}")
set(script "${ROOT}/Engine/Build/NavigationMatrix.cmake")
execute_process(COMMAND "${CMAKE_COMMAND}" "-DBENCH=${BENCH}" "-DRESULTS=${dir}"
    -DSTAGE=fixtures "-DTEST_CONFIGURATION=${CONFIG}" -P "${script}" COMMAND_ERROR_IS_FATAL ANY)

# A resumed matrix must validate a complete case instead of trying to
# overwrite its output directory.
execute_process(COMMAND "${CMAKE_COMMAND}" "-DBENCH=${BENCH}" "-DRESULTS=${dir}"
    -DSTAGE=fixtures "-DTEST_CONFIGURATION=${CONFIG}" -DRESUME=ON -P "${script}" COMMAND_ERROR_IS_FATAL ANY)

function(expect_failure)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE status OUTPUT_QUIET ERROR_QUIET)
    if(status EQUAL 0)
        message(FATAL_ERROR "Unexpected success for ${ARGN}")
    endif()
endfunction()

expect_failure("${BENCH}" --scenario Crossing --units 1)
expect_failure("${BENCH}" --scenario Blockade --units 100 --layout crowd)
expect_failure("${BENCH}" --scenario Crossing --pace slow)
expect_failure("${BENCH}" --scenario Crossing --output "${dir}/Crossing-100")
set(path "${dir}/Crossing-100/ticks-2.csv")
file(READ "${path}" ticks)
string(REGEX REPLACE "\n1,([^,]+),([^,]+),([^,]+),([^,]+),([^,]+),[0-9]+," "\n1,0,0,0,0,0,0," altered "${ticks}")
if(ticks STREQUAL altered)
    message(FATAL_ERROR "No tick changed")
endif()
file(WRITE "${path}" "${altered}")
expect_failure("${CMAKE_COMMAND}" "-DRESULTS=${dir}" -DVERIFY_ONLY=ON -DSTAGE=fixtures "-DTEST_CONFIGURATION=${CONFIG}" -P "${script}")
