#pragma once

#include <Projects/Descriptor.h>

#include <filesystem>
#include <string>
#include <vector>

namespace Ace::Hub
{
    namespace fs = std::filesystem;
    using Paths = std::vector<fs::path>;

    struct Engine
    {
        fs::path root, host;
        std::string version;
        bool installed{};

        std::string Series() const;
    };

    struct Project
    {
        fs::path file;
        Projects::Definition settings;
        fs::path association;
        std::string pinnedVersion, error;
        bool stale{};

        bool Ready() const { return error.empty(); }
        bool Matches(const Engine& engine) const;
        bool InCheckout(const Engine& engine) const;
    };

    struct Plugin
    {
        std::string name, version;
        bool local{}, enabled{}, available{};
    };

    // The catalog contains references only. Forgetting an entry never touches
    // the installation, a project's files or the AceBuild association.
    struct Library
    {
        fs::path directory, compiler, projectsFolder;
        std::vector<Engine> engines;
        Paths recent;
        size_t active{};

        const Engine& Current() const;
        fs::path EnginesFolder() const { return directory.parent_path() / "Engines"; }
        size_t Register(const fs::path& directory);
        void Load(const fs::path& home, const fs::path& executable, const fs::path& defaultProjects);
        void Save() const;
        void Remember(const fs::path& file);
        void Forget(const fs::path& file);
        Paths Projects() const;
        Paths Examples() const;
    };

    bool Same(const fs::path& a, const fs::path& b);
    Project Inspect(const fs::path& file);
    std::vector<Plugin> Plugins(const Engine& engine, const Project& project);
    fs::path CompilerDirectory(const Library& library);
    void ValidateName(const std::string& name);
    std::wstring Display(const std::string& text);
    std::string Identifier(const std::wstring& text);
}
