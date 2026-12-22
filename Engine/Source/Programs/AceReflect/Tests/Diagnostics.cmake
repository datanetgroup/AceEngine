cmake_minimum_required(VERSION 4.1)
string(RANDOM LENGTH 16 id)
set(dir "${CMAKE_CURRENT_BINARY_DIR}/Saved/AceReflect-${id}")
set(header "${dir}/Public/Sample/Panel.h")
set(source "${dir}/Sample.reflect.cpp")

function(generate expected)
    execute_process(COMMAND "${TOOL}" --module Sample --output "${source}" ${ARGN} "${header}"
        RESULT_VARIABLE status ERROR_VARIABLE message)
    if(expected STREQUAL "OK")
        if(NOT status EQUAL 0)
            message(FATAL_ERROR "${message}")
        endif()
    elseif(status EQUAL 0 OR NOT message MATCHES "${expected}")
        message(FATAL_ERROR "Expected '${expected}', got '${message}'")
    endif()
endfunction()

set(valid [=[namespace Ace::Sample
{
    ACE_RECORD(Class, 1, 1, "Panel description")
    class Panel
    {
    public:
        ACE_FIELD(11, "Brightness", "Lights", "%", Edit | Save, 0, 100)
        int intensity = 10;
        ACE_CALL(12, "Toggle", Script)
        void Toggle();
    };
    ACE_RECORD(Struct, 2, 1, "Options")
    struct Options
    {
        ACE_FIELD(1, "Text", "Settings", "", Edit)
        std::string label = "Live";
    };
}
]=])
file(WRITE "${header}" "${valid}")
generate("Stale generated file" --check)
generate("OK")
generate("OK" --check)
file(READ "${source}" generated)
if(NOT generated MATCHES "Kind::Class" OR NOT generated MATCHES "Kind::Struct" OR NOT generated MATCHES "Brightness")
    message(FATAL_ERROR "Generated record or field missing")
endif()
file(APPEND "${source}" "// stale\n")
generate("Stale generated file" --check)
generate("OK" --strip-editor)
generate("OK" --strip-editor --check)
file(READ "${source}" runtime)
if(runtime MATCHES "Brightness|Panel description|Lights" OR NOT runtime MATCHES "T::intensity")
    message(FATAL_ERROR "Runtime metadata stripped incorrectly")
endif()

function(reject old new diagnostic)
    string(REPLACE "${old}" "${new}" bad "${valid}")
    file(WRITE "${header}" "${bad}")
    generate("Panel.h:[0-9]+: ${diagnostic}")
    file(READ "${source}" after)
    if(NOT after STREQUAL runtime)
        message(FATAL_ERROR "Compiler replaced good output after a failed parse")
    endif()
endfunction()
reject("ACE_CALL(12" "ACE_CALL(11" "Zero or duplicate ID")
reject("Struct, 2," "Struct, 1," "Zero or duplicate ID")
reject("void Toggle();" "int Toggle(int first, int second);" "Unsupported signature")
reject("public:" "private:" "Cannot expose a private")
reject("int intensity" "double intensity" "Unsupported scalar type")
reject("0, 100" "200, 100" "Invalid property range")
reject("Edit | Save" "Edit | Hidden" "Unknown or duplicate property permission")
