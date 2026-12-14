cmake_minimum_required(VERSION 4.1)

# Run cases sequentially so they don't compete for CPU time. The paced cases
# measure deadlines. The second pass compares density at unrestricted speed.
set(root "${CMAKE_CURRENT_LIST_DIR}/../..")
set(bench "${root}/Engine/Binaries/Windows/windows-release/AceBench.exe")
if(NOT DEFINED RESULTS)
    if(VERIFY_ONLY)
        message(FATAL_ERROR "Specify -DRESULTS=<matrix directory> for verification")
    endif()
    string(TIMESTAMP stamp "%Y%m%d-%H%M%S")
    set(RESULTS "${root}/Engine/Saved/Benchmarks/March-${stamp}")
endif()
get_filename_component(RESULTS "${RESULTS}" ABSOLUTE)
message(STATUS "March matrix in ${RESULTS}")

function(march_case units layout pace)
    set(dir "${RESULTS}/${layout}-${units}-${pace}")
    if(NOT VERIFY_ONLY)
        execute_process(
            COMMAND "${bench}" --scenario March --units "${units}" --seed 42 --hz 20
                    --warmup-ticks 200 --ticks 2400 --runs 3 --pace "${pace}"
                    --layout "${layout}" --output "${dir}"
            COMMAND_ERROR_IS_FATAL ANY
        )
        file(SHA256 "${bench}" checksum)
        file(WRITE "${dir}/AceBench.sha256" "${checksum}\n")
        if(DEFINED REFERENCE_PC)
            configure_file("${REFERENCE_PC}" "${dir}/ReferencePC.md" COPYONLY)
        endif()
    endif()
    file(READ "${dir}/summary.json" json)
    foreach(field IN ITEMS scenario version build units seed hz warmup_ticks ticks layout pace hashes_match worst_p95_ms)
        string(JSON actual_${field} GET "${json}" "${field}")
    endforeach()
    string(JSON repetitions LENGTH "${json}" runs)
    if(NOT actual_scenario STREQUAL "March" OR NOT actual_version EQUAL 1 OR
       NOT actual_build MATCHES " Release " OR NOT actual_units EQUAL units OR
       NOT actual_seed STREQUAL "42" OR NOT actual_hz EQUAL 20 OR
       NOT actual_warmup_ticks EQUAL 200 OR NOT actual_ticks EQUAL 2400 OR
       NOT actual_layout STREQUAL layout OR NOT actual_pace STREQUAL pace OR
       NOT repetitions EQUAL 3 OR NOT actual_hashes_match)
        message(FATAL_ERROR "Unexpected matrix inputs or divergence in ${dir}")
    endif()
    # Preserve the decimal precision written by the benchmark.
    string(REGEX MATCH "\"worst_p95_ms\":[ ]*([0-9.]+)" raw_p95 "${json}")
    set(display_p95 "${CMAKE_MATCH_1}")
    message(STATUS "${layout} ${units} ${pace} worst p95 = ${display_p95} ms")
    foreach(i RANGE 0 2)
        foreach(metric IN ITEMS p95_ms p99_ms missed_deadlines end_debt_ms allocations final_hash)
            string(JSON ${metric} GET "${json}" runs ${i} "${metric}")
        endforeach()
        if(i GREATER 0 AND NOT final_hash STREQUAL previous)
            message(FATAL_ERROR "Final hashes differ in ${dir}")
        endif()
        set(previous "${final_hash}")
        if(allocations GREATER 0 OR missed_deadlines GREATER 0)
            message(WARNING "${dir} run index ${i} had ${allocations} allocations and ${missed_deadlines} missed deadlines")
        endif()
        if(units EQUAL 50000 AND layout STREQUAL "lanes" AND pace STREQUAL "realtime")
            if(p95_ms GREATER 25 OR p99_ms GREATER_EQUAL 50 OR end_debt_ms GREATER 0)
                message(SEND_ERROR "March timing budget missed in ${dir}, run index ${i}")
            endif()
        endif()
    endforeach()
    if(layout STREQUAL "lanes")
        if(pace STREQUAL "realtime")
            set(hash_${units} "${previous}" PARENT_SCOPE)
        elseif(NOT previous STREQUAL hash_${units})
            message(FATAL_ERROR "Final state changed with pacing for ${units} units")
        endif()
    endif()
endfunction()

foreach(n IN ITEMS 50000 75000 10000 1000)
    march_case(${n} lanes realtime)
endforeach()
foreach(n IN ITEMS 1000 10000 50000 75000)
    march_case(${n} lanes fast)
    march_case(${n} crowd fast)
endforeach()
