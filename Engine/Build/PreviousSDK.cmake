# Pin the SDK asset uploaded to the 0.4.0 prerelease. The older source-tag
# build and the development SDK have the same version but different bytes.
function(ace_check_previous_sdk archive)
    file(SHA256 "${archive}" digest)
    if(NOT digest STREQUAL "23d520eafe6ef7ff5d4967c1e30e4a038e3649195ae8d5fde765a543226496c2")
        message(FATAL_ERROR "Expected the published Ace-0.4.0-Windows-x64.zip. Got SHA-256 ${digest}")
    endif()
endfunction()
