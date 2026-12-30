foreach(suite IN LISTS ACE_SUITES)
    add_test(NAME ${suite} COMMAND AceTests ${suite})
endforeach()
add_test(NAME AceBuild.Dependencies COMMAND "${CMAKE_COMMAND}" "-DTOOL=${ACE_HOST_TOOL}"
    -P "${ACE_ROOT}/Engine/Source/Programs/AceBuild/Tests/Dependencies.cmake")
if(ACE_HUB_TOOL)
    add_test(NAME AceHub.Workspace COMMAND "${CMAKE_COMMAND}" "-DHUB=${ACE_HUB_TOOL}"
        -P "${ACE_ROOT}/Engine/Source/Programs/AceHub/Tests/Workspace.cmake")
    add_test(NAME AceHub.Releases COMMAND "${CMAKE_COMMAND}" "-DHUB=${ACE_HUB_TOOL}"
        -P "${ACE_ROOT}/Engine/Source/Programs/AceHub/Tests/Releases.cmake")
endif()
if(TARGET AceLauncher)
    add_test(NAME Projects.Description COMMAND AceLauncher --describe)
    include("${ACE_ROOT}/${ACE_GAME_DIR}/Tests/Checks.cmake" OPTIONAL)
endif()
foreach(program IN LISTS ACE_PROGRAMS)
    include("${ACE_ROOT}/Engine/Source/Programs/${program}/Tests/Checks.cmake" OPTIONAL)
endforeach()
if(ACE_REFLECTED_MODULES)
    get_filename_component(host_dir "${ACE_HOST_TOOL}" DIRECTORY)
    set(strip "")
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        set(strip --strip-editor)
    endif()
    foreach(module IN LISTS ACE_REFLECTED_MODULES)
        add_test(NAME AceReflect.Fresh.${module}
            COMMAND "${host_dir}/AceReflect${CMAKE_EXECUTABLE_SUFFIX}" --module "${module}"
            --output "${ACE_GENERATED}/${module}.reflect.cpp" --check ${strip} ${ACE_HEADERS_${module}})
    endforeach()
    add_test(NAME AceReflect.Diagnostics COMMAND "${CMAKE_COMMAND}"
        "-DTOOL=${host_dir}/AceReflect${CMAKE_EXECUTABLE_SUFFIX}"
        -P "${ACE_ROOT}/Engine/Source/Programs/AceReflect/Tests/Diagnostics.cmake")
endif()
