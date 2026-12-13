add_library(AceSimulation STATIC
    Public/Simulation/Simulation.h
    Private/Simulation.cpp
)
add_library(Ace::Simulation ALIAS AceSimulation)

target_include_directories(AceSimulation PUBLIC Public)
target_link_libraries(AceSimulation PUBLIC Ace::Core)
