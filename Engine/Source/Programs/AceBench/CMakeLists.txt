ace_add_module(BenchScenarios
    SOURCES Public/AceBench/ReplayLab.h Private/ReplayLab.cpp Private/ReplayFiles.cpp
    PUBLIC_DEPS Ace::RTSSim
    PRIVATE_DEPS Ace::Core
)

ace_add_program(AceBench Private/Main.cpp Private/March.cpp Private/MarchReport.cpp Private/Allocations.cpp)
target_link_libraries(AceBench PRIVATE Ace::BenchScenarios)
