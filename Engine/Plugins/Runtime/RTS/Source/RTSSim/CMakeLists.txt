ace_add_module(RTSSim
    SOURCES
        Public/RTSSim/Units.h
        Public/RTSSim/Match.h
        Public/RTSSim/SpatialGrid.h
        Private/SpatialGrid.cpp
        Private/Units.cpp
        Private/Match.cpp
    PUBLIC_DEPS Ace::Simulation
    TESTS Tests/UnitsTests.cpp Tests/MatchTests.cpp Tests/SpatialGridTests.cpp
)
