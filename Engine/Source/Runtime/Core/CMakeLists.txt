ace_add_module(Core SOURCES
    Public/Core/BuildInfo.h
    Public/Core/Diagnostics.h
    Private/BuildInfo.cpp
    Private/Diagnostics.cpp
)

target_compile_definitions(AceCore PRIVATE
    ACE_VERSION="${PROJECT_VERSION}"
    ACE_CONFIG="$<CONFIG>"
    ACE_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
)
