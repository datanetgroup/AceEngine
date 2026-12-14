ace_add_program(AceTests
    Private/Main.cpp
    Private/ReplayTests.cpp
    ../../Runtime/Simulation/Tests/SimulationTests.cpp
    ../../../Plugins/Runtime/RTS/Source/RTSSim/Tests/UnitsTests.cpp
    ../../../Plugins/Runtime/RTS/Source/RTSSim/Tests/MatchTests.cpp
    ../../../Plugins/Runtime/RTS/Source/RTSSim/Tests/SpatialGridTests.cpp
)
target_link_libraries(AceTests PRIVATE AceBenchScenarios)
add_dependencies(AceTests AceBench)

foreach(suite IN ITEMS Core.BuildIdentifier Simulation.Basics RTSSim.Units RTSSim.Commands RTSSim.SpatialGrid ReplayLab.Determinism)
    add_test(NAME ${suite} COMMAND AceTests ${suite})
endforeach()
add_test(NAME March.Files COMMAND "${CMAKE_COMMAND}"
    "-DBENCH=$<TARGET_FILE:AceBench>" -P "${CMAKE_CURRENT_SOURCE_DIR}/Private/March.cmake")
add_test(NAME ReplayLab.Files COMMAND "${CMAKE_COMMAND}"
    "-DBENCH=$<TARGET_FILE:AceBench>" -P "${CMAKE_CURRENT_SOURCE_DIR}/Private/ReplayLab.cmake")
add_test(NAME AceBench.Startup COMMAND AceBench)
set_tests_properties(AceBench.Startup PROPERTIES
    PASS_REGULAR_EXPRESSION "AceBench [|] Ace Engine ${PROJECT_VERSION} [|] $<CONFIG> [|] ${CMAKE_CXX_COMPILER_ID}"
)
