#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace Ace::ReflectTool
{
    namespace fs = std::filesystem;
    std::string Compile(const std::string& module, const std::vector<fs::path>& headers, bool strip);
}
