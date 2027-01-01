set(launcher "")
if(TARGET AceLauncher AND ACE_GAME_DIR STREQUAL "Games/Workshop")
    set(launcher "$<TARGET_FILE:AceLauncher>")
endif()
add_test(NAME AceEditor.Session COMMAND "${CMAKE_COMMAND}"
    "-DEDITOR=$<TARGET_FILE:AceEditor>" "-DLAUNCHER=${launcher}" -P "${CMAKE_CURRENT_LIST_DIR}/Session.cmake")
set_tests_properties(AceEditor.Session PROPERTIES TIMEOUT 90)
add_test(NAME AceEditor.Creation COMMAND "${CMAKE_COMMAND}"
    "-DEDITOR=$<TARGET_FILE:AceEditor>" -P "${CMAKE_CURRENT_LIST_DIR}/Creation.cmake")
set_tests_properties(AceEditor.Creation PROPERTIES TIMEOUT 90)

# Link one test editor with a missing material entry point. The normal editor,
# SDK, other presets and source files keep the original shaders.
if(ACE_GAME_DIR STREQUAL "Games/Workshop" AND CMAKE_BUILD_TYPE STREQUAL "Release")
    set(rhi_private "${ACE_ROOT}/Engine/Source/Runtime/RHI/Private")
    set(fixture "${CMAKE_CURRENT_BINARY_DIR}/MissingMasked")
    configure_file("${rhi_private}/Shaders.cpp" "${fixture}/Shaders.cpp" COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${rhi_private}/MeshShader.h")
    file(READ "${rhi_private}/MeshShader.h" mesh_source)
    string(REPLACE "Output PSMasked(" "Output MissingMasked(" mesh_source "${mesh_source}")
    file(GENERATE OUTPUT "${fixture}/MeshShader.h" CONTENT "${mesh_source}")
    get_target_property(editor_sources AceEditor SOURCES)
    get_target_property(editor_libs AceEditor LINK_LIBRARIES)
    add_executable(AceShaderCheck ${editor_sources} "${fixture}/Shaders.cpp")
    ace_target_defaults(AceShaderCheck)
    target_include_directories(AceShaderCheck PRIVATE "${rhi_private}")
    target_link_libraries(AceShaderCheck PRIVATE ${editor_libs} Ace::RHI)
    add_dependencies(AceTests AceShaderCheck)
    add_test(NAME AceEditor.ShaderFailure COMMAND "${CMAKE_COMMAND}"
        "-DEDITOR=$<TARGET_FILE:AceShaderCheck>" -P "${CMAKE_CURRENT_LIST_DIR}/ShaderFailure.cmake")
    set_tests_properties(AceEditor.ShaderFailure PROPERTIES TIMEOUT 90)
endif()
