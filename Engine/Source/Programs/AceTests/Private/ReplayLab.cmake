cmake_minimum_required(VERSION 4.1)

function(run_match result)
    execute_process(COMMAND "${BENCH}" ${ARGN}
        OUTPUT_VARIABLE output COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCH "tick=400 units=100 hash=([0-9a-f]+)([ \r\n]|$)" summary "${output}")
    string(LENGTH "${CMAKE_MATCH_1}" digits)
    if(NOT summary OR NOT digits EQUAL 16)
        message(FATAL_ERROR "Missing ReplayLab final hash for ${ARGN}\n${output}")
    endif()
    set(${result} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()

function(expect_failure)
    execute_process(COMMAND "${BENCH}" ${ARGN}
        RESULT_VARIABLE status ERROR_VARIABLE error)
    if(NOT status MATCHES "^[1-9][0-9]*$" OR status GREATER 255 OR error STREQUAL "")
        message(FATAL_ERROR "Expected a diagnostic and clean failure for ${ARGN}, got ${status}")
    endif()
endfunction()

# Unique filenames ensure a previous run cannot supply a missing recording or save.
string(RANDOM LENGTH 12 run_id)
set(replay "ReplayLab-${run_id}.replay")
set(snapshot "ReplayLab-${run_id}.save")
run_match(direct --scenario ReplayLab --seed 42 --record "${replay}" --save "${snapshot}")
run_match(played --replay "${replay}")
run_match(resumed --replay "${replay}" --resume "${snapshot}")
if(NOT direct STREQUAL played OR NOT direct STREQUAL resumed)
    message(FATAL_ERROR "ReplayLab mismatch: direct=${direct} replay=${played} resume=${resumed}")
endif()

expect_failure(--scenario ReplayLab --record "${replay}" --save "${replay}")
expect_failure(--scenario ReplayLab --seed -1)
expect_failure(--scenario ReplayLab --seed 1 --seed 2)
expect_failure(--replay "${replay}" --seed 1)

# Change a single valid destination and require an exact first-divergence diagnostic.
file(READ "${replay}" original)
string(REPLACE "250 2 205 move 99 1 0 -6000" "250 2 205 move 99 1 1 -6000" changed "${original}")
file(WRITE "${replay}" "${changed}")
execute_process(COMMAND "${BENCH}" --replay "${replay}" --resume "${snapshot}"
    RESULT_VARIABLE status ERROR_VARIABLE error)
if(NOT status EQUAL 1 OR NOT error MATCHES "diverged at tick 250:")
    message(FATAL_ERROR "Unexpected changed-order result: ${status} ${error}")
endif()
file(WRITE "${replay}" "${original}")
file(WRITE "${snapshot}" "invalid snapshot")
expect_failure(--replay "${replay}" --resume "${snapshot}")
file(WRITE "${replay}" "invalid replay")
expect_failure(--replay "${replay}")
expect_failure(--replay)
expect_failure(--unknown-option)
file(REMOVE "${replay}" "${snapshot}")
