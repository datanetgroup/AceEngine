#include "Installation.h"
#include "Executor.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Ace::Build
{
    namespace
    {
        const fs::path Manifest = "Ace.install";
    }

    bool IsVersion(std::string_view value, int dots)
    {
        return std::ranges::count(value, '.') == dots && !value.starts_with('.') && !value.ends_with('.')
            && value.find("..") == value.npos && value.find_first_not_of("0123456789.") == value.npos;
    }

    std::string EngineVersion(const fs::path& root)
    {
        std::ifstream stream(root / "Engine/Build/Version.txt");
        std::string version, extra;
        if (!(stream >> version) || stream >> extra || !IsVersion(version, 2))
            throw std::runtime_error("Expected engine major.minor.patch under " + root.string());
        return version;
    }

    std::ifstream OpenInventory(const fs::path& root, const std::string& compilerLabel, const std::string& fingerprint)
    {
        std::ifstream input(root / Manifest);
        std::string header, version, compiler;
        if (!std::getline(input, header) || header != "AceInstall 1" || !std::getline(input, version)
            || version != EngineVersion(root) || !std::getline(input, compiler))
            throw std::runtime_error("Missing or incompatible Ace.install under " + root.string());

        // Hub can install an SDK built by a newer compiler. Its own AceBuild
        // checks the exact label and toolchain fingerprint when building.
        const auto split = compiler.rfind(' ');
        if (!compiler.starts_with("Windows x64 ") || split <= 12 || !IsDigest(compiler.substr(split + 1))
            || (!compilerLabel.empty() && compiler.substr(0, split + 1) != compilerLabel)
            || (!fingerprint.empty() && compiler.substr(split + 1) != fingerprint))
            throw std::runtime_error("Incompatible compiler for " + version + ". Expected " + compiler
                + ". Set ACE_MINGW_BIN to the matching toolchain");
        return input;
    }

    std::map<std::string, fs::path> InstalledFiles(const fs::path& root)
    {
        std::map<std::string, fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root))
        {
            const auto& file = entry.path();
            const auto relative = file.lexically_relative(root);
            if (entry.is_symlink() || (!entry.is_regular_file() && !entry.is_directory()))
                throw std::runtime_error("Unexpected installation entry " + file.string());
            if (entry.is_regular_file() && relative != Manifest)
                files.emplace(relative.generic_string(), file);
        }
        return files;
    }

    size_t VerifyInventory(const fs::path& directory, std::ifstream input)
    {
        auto files = InstalledFiles(directory);
        const auto count = files.size();
        for (const auto* required : {"Bin/AceBuild.exe", "Bin/AceReflect.exe", "Engine/Build/Version.txt",
                                     "Engine/Config/BaseEngine.ini", "Engine/Libraries/Windows/Debug/Modules/libCore.a"})
            if (!files.contains(required))
                throw std::runtime_error("Missing installed file " + std::string(required));
        for (std::string line; std::getline(input, line);)
        {
            std::istringstream parser(line);
            std::string digest, name, extra;
            if (!(parser >> digest >> std::quoted(name)) || parser >> extra || !IsDigest(digest))
                throw std::runtime_error("Malformed Ace.install file record");
            const auto entry = files.extract(name);
            if (!entry || HashFile(entry.mapped()) != digest)
                throw std::runtime_error("Missing, duplicate or changed installed file " + name);
        }
        if (!input.eof() || !files.empty())
            throw std::runtime_error("Incomplete installation inventory or unlisted files");
        return count;
    }
}
