#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace Ace::Edit
{
    namespace fs = std::filesystem;
    bool ValidAssetName(const std::string& name);

    // Project-shared named levels coexist with the original editor save.
    struct LevelFiles
    {
        fs::path project, saved;
        std::string original;
        fs::path File(const std::string& name) const;
        fs::path Recovery(const std::string& name) const;
        std::vector<std::string> Names() const;
        void RequireNew(const std::string& name) const;
        std::string Startup() const;
        void Startup(const std::string& name) const;
        std::string Last() const;
        void Remember(const std::string& name) const;
        static bool Valid(const std::string& name);
    };
}
