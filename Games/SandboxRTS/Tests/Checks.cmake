add_test(NAME Sandbox.Exercise COMMAND "${CMAKE_COMMAND}"
    "-DLAUNCHER=$<TARGET_FILE:AceLauncher>" "-DPROJECT_DIR=${ACE_ROOT}/${ACE_GAME_DIR}"
    -P "${CMAKE_CURRENT_LIST_DIR}/Exercise.cmake")
add_test(NAME Sandbox.March COMMAND AceLauncher --check-march)
add_test(NAME Sandbox.Armies COMMAND AceLauncher --check-armies)
