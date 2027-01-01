cmake_minimum_required(VERSION 4.1)
string(RANDOM LENGTH 16 id)
set(dir "${CMAKE_CURRENT_BINARY_DIR}/Saved/Creation test ${id}")
execute_process(COMMAND "${EDITOR}" --check-creation "${dir}" COMMAND_ERROR_IS_FATAL ANY)
