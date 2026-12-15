ace_add_module(Simulation
    SOURCES Public/Simulation/Simulation.h Private/Simulation.cpp
    PRIVATE_DEPS Ace::Core
    TESTS Tests/SimulationTests.cpp
)
