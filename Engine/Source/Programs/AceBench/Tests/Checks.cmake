foreach(scenario IN ITEMS Crossing Blockade)
    add_test(NAME Navigation.${scenario} COMMAND AceBench --scenario ${scenario} --units 100 --runs 2 --pace fast)
endforeach()
add_test(NAME Navigation.Small COMMAND AceBench --scenario Crossing --units 20 --runs 2 --pace fast)
add_test(NAME Navigation.Wide COMMAND AceBench --scenario Crossing --units 100 --runs 2 --pace fast --opening wide)
add_test(NAME Navigation.Files COMMAND "${CMAKE_COMMAND}"
    "-DBENCH=$<TARGET_FILE:AceBench>" "-DROOT=${ACE_ROOT}" "-DCONFIG=$<CONFIG>"
    -P "${CMAKE_CURRENT_LIST_DIR}/Navigation.cmake")
add_test(NAME March.RegressionCheck COMMAND "${CMAKE_COMMAND}"
    "-DROOT=${ACE_ROOT}" -P "${CMAKE_CURRENT_LIST_DIR}/PerformanceCheck.cmake")
add_test(NAME March.Files COMMAND "${CMAKE_COMMAND}"
    "-DBENCH=$<TARGET_FILE:AceBench>" -P "${CMAKE_CURRENT_LIST_DIR}/March.cmake")
add_test(NAME ReplayLab.Files COMMAND "${CMAKE_COMMAND}"
    "-DBENCH=$<TARGET_FILE:AceBench>" -P "${CMAKE_CURRENT_LIST_DIR}/ReplayLab.cmake")
if(ACE_GAME_DIR STREQUAL "Games/SandboxRTS")
    set(hold_client "")
    if(TARGET AceLauncher)
        set(hold_client "$<TARGET_FILE:AceLauncher>")
    endif()
    add_test(NAME Hold.Replay COMMAND "${CMAKE_COMMAND}"
        "-DBENCH=$<TARGET_FILE:AceBench>" "-DLAUNCHER=${hold_client}" "-DGAME=${ACE_ROOT}/${ACE_GAME_DIR}"
        -P "${CMAKE_CURRENT_LIST_DIR}/Hold.cmake")
    set_tests_properties(Hold.Replay PROPERTIES TIMEOUT 90)
endif()
add_test(NAME AceBench.Startup COMMAND AceBench)
set_tests_properties(AceBench.Startup PROPERTIES
    PASS_REGULAR_EXPRESSION "AceBench [|] Ace Engine ${PROJECT_VERSION} [|] $<CONFIG> [|] ${ACE_COMPILER}"
)
