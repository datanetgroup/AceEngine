#pragma once

#include "Graph.h"
#include <fstream>

namespace Ace::Build
{
    // Both the build host and Hub validate an SDK without running its binaries.
    std::ifstream OpenInventory(const fs::path& root, const std::string& compilerLabel = {},
                                const std::string& fingerprint = {});
    std::map<std::string, fs::path> InstalledFiles(const fs::path& root);
    size_t VerifyInventory(const fs::path& directory, std::ifstream input);
}
