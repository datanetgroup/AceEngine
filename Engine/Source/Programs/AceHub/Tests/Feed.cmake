# Reproduce the fields used from GitHub Releases without requiring network
# access, a token or a published release. Keep this feed out of upload assets.
function(ace_release_fixture output archive version)
    get_filename_component(name "${archive}" NAME)
    file(SIZE "${archive}" bytes)
    file(SHA256 "${archive}" digest)
    set(item "{\"tag_name\":\"v${version}\",\"draft\":false,\"prerelease\":false,\"assets\":[")
    string(APPEND item "{\"name\":\"${name}\",\"state\":\"uploaded\",\"size\":${bytes},\"digest\":\"sha256:${digest}\"}]}")
    set(${output} "${item}" PARENT_SCOPE)
endfunction()
