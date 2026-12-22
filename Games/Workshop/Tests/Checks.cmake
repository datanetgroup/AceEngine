add_test(NAME Workshop.Scene COMMAND AceLauncher --check-scene)
add_test(NAME Workshop.Views COMMAND AceLauncher --check-views)
add_test(NAME Workshop.Properties COMMAND "${CMAKE_COMMAND}"
    "-DLAUNCHER=$<TARGET_FILE:AceLauncher>" "-DGAME=${ACE_ROOT}/${ACE_GAME_DIR}"
    -P "${CMAKE_CURRENT_LIST_DIR}/Properties.cmake")
add_test(NAME Workshop.Prefabs COMMAND AceLauncher --check-prefabs)
