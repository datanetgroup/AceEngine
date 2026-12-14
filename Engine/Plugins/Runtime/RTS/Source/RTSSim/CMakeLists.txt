add_library(AceRTSSim STATIC
    Public/RTSSim/Units.h
    Public/RTSSim/Match.h
    Public/RTSSim/SpatialGrid.h
    Private/SpatialGrid.cpp
    Private/Units.cpp
    Private/Match.cpp
)
add_library(Ace::RTSSim ALIAS AceRTSSim)

target_include_directories(AceRTSSim PUBLIC Public)
target_link_libraries(AceRTSSim PUBLIC Ace::Simulation)
