ace_add_program(AceTests Private/Main.cpp)

add_test(NAME Core.BuildIdentifier COMMAND AceTests)
add_test(NAME AceBench.Startup COMMAND AceBench)
set_tests_properties(AceBench.Startup PROPERTIES
    PASS_REGULAR_EXPRESSION "AceBench [|] Ace Engine ${PROJECT_VERSION} [|] $<CONFIG> [|] ${CMAKE_CXX_COMPILER_ID}"
)
