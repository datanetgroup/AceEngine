#pragma once

#include <filesystem>

namespace Ace::RHI
{
    // Tool entry point. Shipping clients only load the resulting bytecode.
    void CookShaders(const std::filesystem::path& directory);
}
