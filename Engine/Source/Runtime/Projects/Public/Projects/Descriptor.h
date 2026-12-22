#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace Ace::Projects
{
    using Names = std::vector<std::string>;

    // Ace schema 1 is a flat JSON object. Build tools and runtime share this reader.
    class Descriptor
    {
    public:
        explicit Descriptor(const std::filesystem::path& path);
        std::string Take(const std::string& key);
        Names List(const std::string& key);
        bool Has(const std::string& key) const { return strings.contains(key) || arrays.contains(key); }
        void Finish() const;

    private:
        std::string source;
        std::map<std::string, std::string> strings;
        std::map<std::string, Names> arrays;
    };

    struct Definition
    {
        std::string name, engine;
        Names plugins, modules, contentRoots;
        std::string startupMap;
        Names editorModules{}, developmentModules{};
        std::string cook{"Map"}, catalog{};
    };

    Definition ReadProject(const std::filesystem::path& path);
    void RequireName(const std::string& name);
    void RequireRelative(const std::filesystem::path& path);
}
