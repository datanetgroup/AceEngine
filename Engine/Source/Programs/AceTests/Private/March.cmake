cmake_minimum_required(VERSION 4.1)

string(RANDOM LENGTH 12 run_id)
set(output "${CMAKE_CURRENT_BINARY_DIR}/March-${run_id}")
set(options --scenario March --units 100 --seed 42 --hz 20 --warmup-ticks 3
    --ticks 805 --runs 2 --report json --pace fast --layout lanes)
execute_process(COMMAND "${BENCH}" ${options} --output "${output}" COMMAND_ERROR_IS_FATAL ANY)

file(READ "${output}/summary.json" report)
string(JSON units GET "${report}" units)
string(JSON ticks GET "${report}" ticks)
string(JSON runs LENGTH "${report}" runs)
string(JSON agree GET "${report}" hashes_match)
if(NOT units EQUAL 100 OR NOT ticks EQUAL 805 OR NOT runs EQUAL 2 OR NOT agree)
    message(FATAL_ERROR "Unexpected March summary: ${report}")
endif()

foreach(index IN ITEMS 0 1)
    math(EXPR run "${index} + 1")
    string(JSON hash GET "${report}" runs ${index} final_hash)
    string(JSON p95 GET "${report}" runs ${index} p95_ms)
    string(JSON allocations GET "${report}" runs ${index} allocations)
    if(NOT hash MATCHES "^[0-9a-f]+$" OR NOT p95 GREATER_EQUAL 0 OR NOT allocations EQUAL 0)
        message(FATAL_ERROR "Invalid March metrics for run ${run}")
    endif()
    if(DEFINED previous_hash AND NOT hash STREQUAL previous_hash)
        message(FATAL_ERROR "March hashes differ: ${previous_hash} and ${hash}")
    endif()
    set(previous_hash "${hash}")

    file(STRINGS "${output}/run-${run}.csv" rows)
    list(LENGTH rows height)
    list(GET rows 0 header)
    list(GET rows 1 first)
    list(GET rows -1 last)
    list(GET rows 397 turn)
    list(FILTER rows INCLUDE REGEX "^[0-9]+,[1-9][0-9]*,")
    if(NOT height EQUAL 806 OR NOT header MATCHES "^tick,orders," OR
       NOT first MATCHES "^4,0," OR NOT last MATCHES "^808,0," OR NOT turn MATCHES "^400,0,1," OR
       NOT rows MATCHES "^401,100,[^;]*;801,100,[^;]*$")
        message(FATAL_ERROR "Unexpected measured ticks or order changes in run-${run}.csv")
    endif()
endforeach()

# Incomplete last group, fixed-area layout, and no warm-up. Check stdout is
# parseable JSON even when the caller captures it instead of reading the file.
execute_process(COMMAND "${BENCH}" --scenario March --units 1001 --ticks 2 --warmup-ticks 0
    --runs 1 --pace fast --layout crowd --report json --output "${output}/crowd"
    OUTPUT_VARIABLE crowd COMMAND_ERROR_IS_FATAL ANY)
string(JSON size GET "${crowd}" snapshot_bytes)
string(JSON comparison TYPE "${crowd}" hashes_match)
file(STRINGS "${output}/crowd/run-1.csv" initial REGEX "^1,1001,0,")
if(NOT size EQUAL 24024 OR NOT initial OR NOT comparison STREQUAL "NULL")
    message(FATAL_ERROR "Incorrect initial group expansion or snapshot size")
endif()

function(reject option value)
    list(FIND options "${option}" index)
    math(EXPR index "${index} + 1")
    list(REMOVE_AT options ${index})
    list(INSERT options ${index} "${value}")
    execute_process(COMMAND "${BENCH}" ${options} --output "${output}-invalid"
        RESULT_VARIABLE status ERROR_VARIABLE error)
    if(NOT status STREQUAL "1" OR NOT error MATCHES "error. AceBench: ")
        message(FATAL_ERROR "Expected a diagnostic for ${option} ${value}, got ${status}")
    endif()
endfunction()

reject(--units 0)
reject(--units 100001)
reject(--hz 30)
reject(--ticks 0)
reject(--runs 0)
reject(--warmup-ticks -1)
reject(--pace unknown)
reject(--layout unknown)
file(REMOVE_RECURSE "${output}")
