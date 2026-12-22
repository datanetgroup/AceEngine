#pragma once

#include <Projects/Descriptor.h>

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace Ace::Build
{
    namespace fs = std::filesystem;
    using Projects::Names;
    using Projects::Definition;

    struct Request
    {
        fs::path root;
        // External projects keep a logical Games/Name path for generated code
        // and staging. Only the build and editor see the physical descriptor.
        fs::path external;
        // Validate an edited descriptor before publishing it.
        fs::path draft;
        std::string project, platform, configuration;
        bool client = true, tests = true;
        bool shipping = false, installed = false;
        Names targets;
    };

    struct Module
    {
        std::string name, role;
        fs::path directory;
        Names targets, exports, imports, system, sources, tests, suites, reflect;
        bool startup = false, scene = false;
        Names Dependencies() const;
        bool HasObjects() const;
    };

    struct Target
    {
        std::string name, kind;
        fs::path directory;
        Names sources, programRoots, roots, order;
    };

    struct Graph
    {
        Request request;
        fs::path descriptor;
        Definition project;
        std::string version;
        std::map<std::string, std::string> plugins;
        Names clientExtensions, editorBindings;
        std::map<fs::path, fs::path> resources;
        std::map<std::string, Module> modules;
        Names order;
        std::vector<Target> targets;
        std::set<fs::path> inputs;

        fs::path Source(const fs::path& relative) const;
        bool Prebuilt(const fs::path& directory) const;
        // Public include roots visible when compiling a module or one of its consumers.
        std::set<std::string> Visible(const Names& roots) const;
        const Target* Find(const std::string& kind) const;
    };

    Graph Resolve(Request request);
    bool IsVersion(std::string_view value, int dots = 1);
    std::string EngineVersion(const fs::path& root);
    fs::path Library(const Request& request, const std::string& group, const std::string& name);
    void WriteChanged(const fs::path& path, const std::string& contents);
    void Generate(const Graph& graph, const fs::path& output);
    void Print(const Graph& graph);
}
