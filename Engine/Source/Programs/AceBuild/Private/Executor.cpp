#include "Executor.h"
#include "Distribution.h"
#include "Toolchain.h"

#include <algorithm>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Ace::Build
{
    fs::path Executable(const char* fallback)
    {
#ifdef _WIN32
        std::wstring buffer(32768, L'\0');
        const auto size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (size && size < buffer.size())
            return buffer.substr(0, size);
#endif
        return fs::absolute(fallback);
    }

    int Execute(const std::string& action, const Options& options)
    {
        if (action == "verify")
        {
            VerifyPackage(options.output);
            return 0;
        }
        if (action == "verify-install")
        {
            VerifyInstallation(options.request.root);
            return 0;
        }
        if (action == "install")
        {
            Install(options);
            return 0;
        }
        if (action == "associate")
        {
            Associate(options.request);
            return 0;
        }
        if (action == "upgrade")
        {
            UpgradeProject(options);
            return 0;
        }
        if (action == "example")
        {
            CopyExample(options);
            return 0;
        }
        if (action == "add-plugin" || action == "add-module" || action == "enable-plugin" || action == "disable-plugin")
        {
            Scaffold(options, action);
            return 0;
        }
        if (action == "new")
        {
            CreateProject(options);
            return 0;
        }
        const auto graph = Resolve(options.request);
        if (options.selectPlugins && !std::ranges::is_permutation(options.plugins, graph.project.plugins))
            throw std::runtime_error("Requested plugin set differs from " + graph.descriptor.generic_string()
                + ". Edit its plugins list and rebuild");
        if (action == "list" || action == "resolve")
        {
            if (action == "resolve")
            {
                if (options.output.empty())
                    throw std::invalid_argument("Specify --output for generated files");
                Generate(graph, options.output);
            }
            Print(graph);
            return 0;
        }
        if (std::string_view(Tools::System) != "Windows" || options.request.platform != "Windows"
            || std::string_view(Tools::CompilerId) != "GNU")
            throw std::runtime_error("AceBuild currently requires Windows and MinGW GCC");
        if (action == "test" && !graph.Find("Tests"))
            throw std::invalid_argument("Use test without --no-tests or a single program selection");
        const auto paths = Layout(graph, options.native);
        PrepareEnvironment();
        // Ninja invokes AceBuild generate while holding the outer build.
        const std::unique_ptr<BuildLock> lock = options.native
            ? std::make_unique<BuildLock>(paths.intermediate) : nullptr;
        if (!options.native && action == "clean")
        {
            if (!fs::exists(paths.intermediate / "build.ninja"))
            {
                std::cout << "Already clean\n";
                return 0;
            }
            return Run({Tools::Ninja, "-t", "clean"}, paths.intermediate, options.verbose);
        }
        Generate(graph, paths.intermediate / "Generated");
        const auto plan = MakePlan(graph, options, paths);
        if (action == "clean")
        {
            Clean(paths, plan);
            return 0;
        }
        if (action == "generate")
            return 0;
        Print(graph);
        std::cout << "Programs: " << paths.binaries.generic_string() << '\n';
        if (options.native)
        {
            const int result = Direct(options, paths, plan, action == "test");
            if (result == 0 && action == "package")
                Package(graph, options, paths);
            return result;
        }
        Names args{Tools::Ninja};
        if (options.jobs)
            args.insert(args.end(), {"-j", std::to_string(options.jobs)});
        if (options.explain)
            args.insert(args.end(), {"-d", "explain"});
        if (options.verbose)
            args.push_back("-v");
        if (action == "test")
            args.push_back("check");
        return Run(args, paths.intermediate, options.verbose);
    }
}
