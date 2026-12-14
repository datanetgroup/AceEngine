add_library(AceBenchScenarios STATIC
    Public/AceBench/ReplayLab.h
    Private/ReplayLab.cpp
    Private/ReplayFiles.cpp
)
target_include_directories(AceBenchScenarios PUBLIC Public)
target_link_libraries(AceBenchScenarios PUBLIC Ace::RTSSim)

ace_add_program(AceBench Private/Main.cpp Private/March.cpp Private/MarchReport.cpp Private/Allocations.cpp)
target_link_libraries(AceBench PRIVATE AceBenchScenarios)
