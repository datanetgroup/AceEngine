cmake_minimum_required(VERSION 4.1)

# Isolate this exercise from any local map, speed or budget overrides.
string(RANDOM LENGTH 16 id)
set(dir "${CMAKE_CURRENT_BINARY_DIR}/Saved/Replay/${id}")
foreach(file IN ITEMS SandboxRTS.aceproject Config/DefaultEngine.ini Content/Maps/Pass.acemap)
    configure_file("${PROJECT_DIR}/${file}" "${dir}/${file}" COPYONLY)
endforeach()
set(args --project "${dir}/SandboxRTS.aceproject")
execute_process(COMMAND "${LAUNCHER}" ${args} --exercise "${dir}/test.aceorders" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${LAUNCHER}" ${args} --replay "${dir}/test.aceorders" COMMAND_ERROR_IS_FATAL ANY)
