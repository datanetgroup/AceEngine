#pragma once

#include <filesystem>

namespace Ace
{
    // Resolve links in the existing prefix, even when the final file has
    // not been created or a parent directory cannot be enumerated.
    std::filesystem::path ResolvedPath(const std::filesystem::path& path);
    bool Within(const std::filesystem::path& path, const std::filesystem::path& directory);
}
