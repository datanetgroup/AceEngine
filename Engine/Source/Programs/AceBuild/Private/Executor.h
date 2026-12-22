#pragma once

#include "Graph.h"

#include <string_view>

namespace Ace::Build
{
    struct Options
    {
        Request request;
        fs::path executable, output, scene;
        std::string profile, name, projectTemplate;
        Names flags, plugins;
        bool native = false, cache = true;
        bool selectPlugins = false, explain = false, verbose = false;
        int jobs = 0;
    };

    struct Paths
    {
        fs::path intermediate, binaries, cache;
    };

    void CreateProject(const Options& options);
    void Package(const Graph& game, const Options& options, const Paths& paths);
    void VerifyPackage(const fs::path& directory);
    // The Ninja writer and the direct executor consume one resolved plan.
    // Object names are relative to intermediate. Source paths are absolute.
    enum class Kind { Reflect, Compile, Link, Copy };

    struct Action
    {
        Kind kind;
        std::string label;
        fs::path output;
        Names inputs, arguments;
    };

    struct Plan
    {
        std::vector<Action> actions;
        Names registerTests, runTests;
        // Distribution builds archive each module and program entry separately.
        std::map<fs::path, Names> archives;
    };

    Plan MakePlan(const Graph& graph, const Options& options, const Paths& paths);
    Plan MakeLibraries(const Graph& graph, const Options& options, const Paths& paths);
    int Direct(const Options& options, const Paths& paths, const Plan& plan, bool tests);
    void Clean(const Paths& paths, const Plan& plan);
    Paths Layout(const Request& request, const std::string& project, bool native);
    inline Paths Layout(const Graph& graph, bool native)
    {
        return Layout(graph.request, graph.project.name, native);
    }
    void PrepareEnvironment();
    int Run(const Names& command, const fs::path& directory, bool verbose = false,
            const fs::path& log = {});
    std::string CommandLine(const Names& command);
    std::string HashText(std::string_view text);
    bool IsDigest(std::string_view text);
    std::string HashFile(const fs::path& file);
    void Replace(const fs::path& from, const fs::path& to);
    void Publish(const fs::path& temporary, const fs::path& destination);

    // File handles close on process exit, so a failed build cannot leave
    // a permanent lock. Hold across generation, execution and cleanup.
    class BuildLock
    {
    public:
        explicit BuildLock(const fs::path& directory);
        ~BuildLock();
        BuildLock(const BuildLock&) = delete;
        BuildLock& operator=(const BuildLock&) = delete;
    private:
        void* handle{};
    };
    int Execute(const std::string& action, const Options& options);
    fs::path Executable(const char* fallback);
    std::string Quote(const std::string& argument);
}
