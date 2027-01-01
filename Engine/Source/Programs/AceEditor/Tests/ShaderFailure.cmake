cmake_minimum_required(VERSION 4.1)
string(RANDOM LENGTH 16 id)
set(dir "${CMAKE_CURRENT_BINARY_DIR}/Saved/Shader failure ${id}")
execute_process(COMMAND "${EDITOR}" --check-creation "${dir}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT status STREQUAL "1" OR NOT output MATCHES "Shader failure preserved preview, blocked both saves and recovered on undo"
    OR NOT "${output}${error}" MATCHES "Inset / Surface / Masked +PSMasked: .*X3501")
    message(FATAL_ERROR "Unexpected shader failure result ${status}\n${output}\n${error}")
endif()
