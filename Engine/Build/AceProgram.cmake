# Stage MinGW runtimes once per build so the tools also work outside CLion.
if(MINGW)
    get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(runtime_dlls "")
    foreach(dll IN ITEMS libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
        if(EXISTS "${compiler_bin}/${dll}")
            list(APPEND runtime_dlls "${compiler_bin}/${dll}")
        endif()
    endforeach()
    if(runtime_dlls)
        if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
            set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
        endif()
        add_custom_target(AceRuntimeFiles
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${runtime_dlls} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
            VERBATIM
        )
    endif()
endif()

function(ace_add_program target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE Ace::Core)
    if(TARGET AceRuntimeFiles)
        add_dependencies(${target} AceRuntimeFiles)
    endif()
endfunction()
