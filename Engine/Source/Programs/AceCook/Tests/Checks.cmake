set(launcher "")
if(TARGET AceLauncher AND ACE_GAME_DIR STREQUAL "Games/Workshop")
    set(launcher "$<TARGET_FILE:AceLauncher>")
endif()
add_test(NAME AceCook.Gallery COMMAND "${CMAKE_COMMAND}"
    "-DCOOK=$<TARGET_FILE:AceCook>" "-DLAUNCHER=${launcher}" "-DSOURCE=${ACE_ROOT}/Engine/Content/Tests"
    -P "${CMAKE_CURRENT_LIST_DIR}/Gallery.cmake")
