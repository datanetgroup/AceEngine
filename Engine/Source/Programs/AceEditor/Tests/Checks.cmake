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
