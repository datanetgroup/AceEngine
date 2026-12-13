add_library(AceCore STATIC
    Public/Core/BuildInfo.h
    Private/BuildInfo.cpp
)
add_library(Ace::Core ALIAS AceCore)

target_include_directories(AceCore PUBLIC Public)
target_compile_features(AceCore PUBLIC cxx_std_20)
target_compile_definitions(AceCore PRIVATE
    ACE_VERSION="${PROJECT_VERSION}"
    ACE_CONFIG="$<CONFIG>"
    ACE_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
)
