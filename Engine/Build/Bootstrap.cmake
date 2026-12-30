# Build the standalone host first, even on an empty checkout.
set(ACE_HOST_DIR "${CMAKE_BINARY_DIR}/Host")
set(ACE_GENERATED "${CMAKE_BINARY_DIR}/Generated")
set(ACE_BUILD_SOURCE "${PROJECT_SOURCE_DIR}/Engine/Source/Programs/AceBuild")
set(ACE_HOST_TOOL "${ACE_HOST_DIR}/bin/AceBuild${CMAKE_EXECUTABLE_SUFFIX}")
set(ACE_REFLECT_TOOL "${ACE_HOST_DIR}/bin/AceReflect${CMAKE_EXECUTABLE_SUFFIX}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${ACE_BUILD_SOURCE}/CMakeLists.txt"
    "${ACE_BUILD_SOURCE}/../AceReflect/Private/Compiler.h"
    "${ACE_BUILD_SOURCE}/../AceReflect/Private/Compiler.cpp"
    "${ACE_BUILD_SOURCE}/../AceReflect/Private/Main.cpp"
    "${ACE_BUILD_SOURCE}/Private/Graph.h"
    "${ACE_BUILD_SOURCE}/Private/Graph.cpp"
    "${ACE_BUILD_SOURCE}/Private/Generate.cpp"
    "${ACE_BUILD_SOURCE}/Private/Main.cpp"
    "${ACE_BUILD_SOURCE}/Private/Executor.h"
    "${ACE_BUILD_SOURCE}/Private/Executor.cpp"
    "${ACE_BUILD_SOURCE}/Private/Layout.cpp"
    "${ACE_BUILD_SOURCE}/Private/Ninja.cpp"
    "${ACE_BUILD_SOURCE}/Private/Process.cpp"
    "${ACE_BUILD_SOURCE}/Private/Digest.cpp"
    "${ACE_BUILD_SOURCE}/Private/Installation.h"
    "${ACE_BUILD_SOURCE}/Private/Installation.cpp"
    "${ACE_BUILD_SOURCE}/Private/Native.cpp"
    "${ACE_BUILD_SOURCE}/Private/Package.cpp"
    "${ACE_BUILD_SOURCE}/Private/Distribution.h"
    "${ACE_BUILD_SOURCE}/Private/Distribution.cpp"
    "${ACE_BUILD_SOURCE}/Private/Upgrade.cpp"
    "${ACE_BUILD_SOURCE}/Private/Template.cpp"
    "${ACE_BUILD_SOURCE}/Private/Toolchain.h.in"
    "${PROJECT_SOURCE_DIR}/Engine/Source/Runtime/Core/Public/Core/Path.h"
    "${PROJECT_SOURCE_DIR}/Engine/Source/Runtime/Core/Private/Path.cpp"
    "${PROJECT_SOURCE_DIR}/Engine/Source/Runtime/Projects/Public/Projects/Descriptor.h"
    "${PROJECT_SOURCE_DIR}/Engine/Source/Runtime/Projects/Private/Descriptor.cpp"
)

if(WIN32 AND ACE_BUILD_CLIENT)
    set(ACE_HUB_TOOL "${ACE_HOST_DIR}/bin/AceHub${CMAKE_EXECUTABLE_SUFFIX}")
    file(GLOB hub_inputs CONFIGURE_DEPENDS "${ACE_BUILD_SOURCE}/../AceHub/Private/*.cpp"
        "${ACE_BUILD_SOURCE}/../AceHub/Private/*.h" "${ACE_BUILD_SOURCE}/../AceHub/Tests/*.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${ACE_BUILD_SOURCE}/../AceHub/CMakeLists.txt" ${hub_inputs}
        "${PROJECT_SOURCE_DIR}/Engine/Source/Developer/AssetTools/Private/Json.h"
        "${PROJECT_SOURCE_DIR}/Engine/Source/Developer/AssetTools/Private/Json.cpp")
endif()

if(CMAKE_GENERATOR STREQUAL "Ninja")
    set(ace_host_ninja "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${ACE_BUILD_SOURCE}" -B "${ACE_HOST_DIR}" -G Ninja ${ace_host_ninja}
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}" -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF "-DACE_BUILD_HUB=${ACE_BUILD_CLIENT}"
    "-DCMAKE_COMPILE_WARNING_AS_ERROR=${CMAKE_COMPILE_WARNING_AS_ERROR}"
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${ACE_HOST_DIR}" COMMAND_ERROR_IS_FATAL ANY)

set(ace_options "")
if(NOT ACE_BUILD_CLIENT)
    list(APPEND ace_options --headless)
endif()
if(NOT BUILD_TESTING)
    list(APPEND ace_options --no-tests)
endif()
execute_process(COMMAND "${ACE_HOST_TOOL}" resolve --root "${PROJECT_SOURCE_DIR}" --project "${ACE_PROJECT}"
    --output "${ACE_GENERATED}" --platform "${CMAKE_SYSTEM_NAME}" --config "${CMAKE_BUILD_TYPE}" ${ace_options}
    COMMAND_ERROR_IS_FATAL ANY)

add_custom_target(AceReflect
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ACE_REFLECT_TOOL}" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    VERBATIM)
add_custom_target(AceBuild ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ACE_HOST_TOOL}" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    VERBATIM)
add_dependencies(AceBuild AceReflect)
if(ACE_HUB_TOOL)
    add_custom_target(AceHub)
    add_dependencies(AceHub AceBuild)
    add_custom_command(TARGET AceBuild POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ACE_HUB_TOOL}" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
        VERBATIM)
endif()
if(TARGET AceRuntimeFiles)
    add_dependencies(AceReflect AceRuntimeFiles)
endif()
