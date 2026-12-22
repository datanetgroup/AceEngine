#include "Executor.h"
#include "Toolchain.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace Ace::Build
{
    namespace
    {
        std::string NinjaText(const std::string& value, bool path = false)
        {
            std::string result;
            for (char c : value)
            {
                if (c == '\r' || c == '\n' || (path && c == '|'))
                    throw std::runtime_error("Invalid build argument " + value);
                if (c == '$' || (path && (c == ':' || c == ' ')))
                    result.push_back('$');
                result.push_back(c);
            }
            return result;
        }

        std::string Path(const fs::path& path)
        {
            return NinjaText(path.generic_string(), true);
        }

        std::string Arguments(const Names& args)
        {
            std::string result;
            for (const auto& arg : args)
                result += (result.empty() ? "" : " ") + NinjaText(Quote(arg));
            return result;
        }

        std::string Json(const std::string& text)
        {
            std::string result = "\"";
            for (char c : text)
            {
                if (c == '"' || c == '\\')
                    result.push_back('\\');
                if (static_cast<unsigned char>(c) < 32)
                    throw std::runtime_error("Invalid control character in compiler argument");
                result.push_back(c);
            }
            return result + "\"";
        }

        void Identify(std::ostream& out, const fs::path& file)
        {
            if (!fs::is_regular_file(file))
                throw std::runtime_error("Missing host tool " + file.string() + ". Reconfigure the bootstrap");
            out << file.generic_string() << ' ' << fs::file_size(file) << ' '
                << fs::last_write_time(file).time_since_epoch().count() << '\n';
        }

        class Planner
        {
        public:
            Planner(const Graph& resolved, const Options& selected, const Paths& layout)
                : graph(resolved), options(selected), paths(layout), root(resolved.request.root) {}

            Plan Libraries()
            {
                Rules();
                for (const auto& name : graph.order)
                {
                    const auto& module = graph.modules.at(name);
                    if (*module.directory.begin() != "Engine" || !module.HasObjects())
                        continue;
                    CompileModule(module);
                    result.archives.emplace(Library(graph.request, "Modules", name), objects.at(name));
                }
                // Leave the generated project composition out of the archive.
                // An installed host compiles it for each external project.
                for (const auto& target : graph.targets)
                {
                    auto& inputs = result.archives[Library(graph.request, "Programs", target.name)];
                    Compile("Programs/" + target.name, root / target.directory, target.sources, target.programRoots, inputs);
                }
                return std::move(result);
            }

            Plan Write()
            {
                fs::create_directories(paths.binaries);
                Rules();
                if (!options.native)
                    Generation();
                Runtimes();
                for (const auto& name : graph.order)
                {
                    const auto& module = graph.modules.at(name);
                    if (graph.Prebuilt(module.directory))
                    {
                        auto& files = objects[name];
                        if (module.HasObjects())
                            files.push_back((root / Library(graph.request, "Modules", name)).generic_string());
                    }
                    else
                        CompileModule(module);
                    if (graph.Find("Tests") && !module.tests.empty())
                        Compile("Tests/" + name, graph.Source(module.directory), module.tests, {name}, tests);
                }
                for (const auto& target : graph.targets)
                    Program(target);
                plan << "build all: phony";
                for (const auto& target : graph.targets)
                    plan << ' ' << target.name;
                plan << "\ndefault all\n";
                if (graph.Find("Tests"))
                    RegisterTests();
                database << "\n]\n";
                WriteChanged(paths.intermediate / "compile_commands.json", database.str());
                if (!options.native)
                    WriteChanged(paths.intermediate / "build.ninja", plan.str());
                return std::move(result);
            }

        private:
            void CompileModule(const Module& module)
            {
                auto dependencies = module.Dependencies();
                dependencies.push_back(module.name);
                Compile("Modules/" + module.name, graph.Source(module.directory), module.sources,
                    dependencies, objects[module.name]);
                if (!module.reflect.empty())
                    Reflect(module, dependencies);
            }

            void Rules()
            {
                base = {"-std=c++20", "-Wall", "-Wextra", "-Wpedantic", "-Wshadow", "-Wconversion"};
                if (graph.request.configuration == "Debug")
                    base.push_back("-g");
                else
                    base.insert(base.end(), {"-O3", "-DNDEBUG"});
                base.insert(base.end(), options.flags.begin(), options.flags.end());
                if (graph.request.shipping)
                    base.insert(base.end(), {"-DACE_SHIPPING=1", "-g"});

                std::ostringstream identity;
                identity << "AceBuild actions 1\n" << Tools::CompilerId << ' ' << Tools::Version << '\n';
                Identify(identity, Tools::Compiler);
                Identify(identity, Tools::Linker);
                WriteChanged(paths.intermediate / "Generated/Toolchain.txt", identity.str());

                plan << "# Generated by AceBuild\nninja_required_version = 1.10\n"
                     << "compiler = " << Arguments({Tools::Compiler}) << "\n"
                     << "rule cxx\n"
                     << "  command = $compiler $flags -MD -MF $out.d -MT $out -c $in -o $out\n"
                     << "  description = Compile $owner $in\n"
                     << "  deps = gcc\n  depfile = $out.d\n"
                     << "rule link\n"
                     << "  command = $compiler $in -o $out $libs\n"
                     << "  description = Link $out\n"
                     << "rule copy\n"
                     << "  command = " << Arguments({Tools::CMake}) << " -E copy_if_different $in $out\n"
                     << "  description = Stage $out\n  restat = 1\n";
                database << "[";
            }

            void Generation()
            {
                Names args{options.executable.generic_string(), "generate", "--root", root.generic_string(),
                    "--project", graph.request.project, "--platform", graph.request.platform,
                    "--config", graph.request.configuration};
                if (!graph.request.client)
                    args.push_back("--headless");
                if (!graph.request.tests)
                    args.push_back("--no-tests");
                for (const auto& target : graph.request.targets)
                    args.insert(args.end(), {"--target", target});
                for (const auto& flag : options.flags)
                    args.insert(args.end(), {"--flag", flag});
                if (options.selectPlugins)
                {
                    std::string plugins;
                    for (const auto& plugin : options.plugins)
                        plugins += (plugins.empty() ? "" : ",") + plugin;
                    args.insert(args.end(), {"--plugins", plugins.empty() ? "none" : plugins});
                }
                plan << "rule generate\n  command = " << Arguments(args) << "\n"
                     << "  generator = 1\n  restat = 1\n  description = Resolve " << graph.project.name << "\n"
                     << "build build.ninja compile_commands.json Generated/Toolchain.txt Generated/Graph.cmake";
                if (graph.Find("Client"))
                    plan << " Generated/Composition.cpp";
                if (std::ranges::find(graph.targets, "AceEditor", &Target::name) != graph.targets.end())
                    plan << " Generated/EditorModules.cpp";
                if (graph.Find("Tests"))
                    plan << " Generated/TestSuites.inc Generated/TestPlan.cmake";
                plan << ": generate " << Path(options.executable) << " " << Path(Tools::Compiler)
                     << " " << Path(Tools::Linker);
                for (const auto& input : graph.inputs)
                    if (input.extension() != ".cpp" && input.extension() != ".h")
                        plan << " " << Path(root / input);
                plan << "\n";
            }

            void Reflect(const Module& module, const Names& dependencies)
            {
                const auto tool = options.executable.parent_path() / "AceReflect.exe";
                if (!fs::is_regular_file(tool))
                    throw std::runtime_error("Missing AceReflect beside AceBuild. Rebuild the bootstrap");
                const auto file = module.name + ".reflect.cpp";
                Action reflect{Kind::Reflect, "Reflect " + module.name, fs::path("Generated") / file, {},
                    {tool.generic_string(), "--module", module.name}};
                if (graph.request.configuration == "Release")
                    reflect.arguments.push_back("--strip-editor");
                for (const auto& header : module.reflect)
                    reflect.inputs.push_back(graph.Source(module.directory / header).generic_string());
                result.actions.push_back(std::move(reflect));
                plan << "rule reflect_" << module.name << "\n  command = " << Arguments({tool.generic_string()})
                     << " --module " << module.name << " --output $out"
                     << (graph.request.configuration == "Release" ? " --strip-editor" : "")
                     << " $in\n  restat = 1\n  description = Reflect " << module.name << "\n"
                     << "build Generated/" << file << ": reflect_" << module.name;
                for (const auto& header : module.reflect)
                    plan << ' ' << Path(graph.Source(module.directory / header));
                plan << " | " << Path(tool) << '\n';
                Compile("Modules/" + module.name, "Generated", {file}, dependencies, objects[module.name]);
            }

            void Runtimes()
            {
                if (!graph.request.external.empty() && !graph.request.shipping)
                {
                    // This local sidecar is deliberately excluded from packages.
                    const auto file = paths.intermediate / "Generated/Ace.workspace";
                    WriteChanged(file, "AceWorkspace 1\n" + root.generic_string() + "\n"
                        + graph.request.external.generic_string() + "\n");
                    result.actions.push_back({Kind::Copy, "Stage Ace.workspace", paths.binaries / "Ace.workspace",
                        {file.generic_string()}, {}});
                }
                if (std::ranges::find(graph.targets, "AceEditor", &Target::name) != graph.targets.end())
                {
                    for (const auto* name : {"AceBuild.exe", "AceReflect.exe"})
                    {
                        const auto file = options.executable.parent_path() / name;
                        const auto output = paths.binaries / name;
                        if (file == output)
                            continue;
                        result.actions.push_back({Kind::Copy, "Stage " + std::string(name), output,
                            {file.generic_string()}, {}});
                        plan << "build " << Path(output) << ": copy " << Path(file) << '\n';
                        runtimes += " " + Path(output);
                    }
                }
                for (const auto* dll : {"libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"})
                {
                    const auto file = fs::path(Tools::Compiler).parent_path() / dll;
                    if (fs::is_regular_file(file))
                    {
                        result.actions.push_back({Kind::Copy, "Stage " + std::string(dll), paths.binaries / dll,
                            {file.generic_string()}, {}});
                        const auto output = Path(paths.binaries / dll);
                        plan << "build " << output << ": copy " << Path(file) << '\n';
                        runtimes += " " + output;
                    }
                }
            }

            void Command(const fs::path& source, const fs::path& object, const Names& flags)
            {
                if (commands++)
                    database << ',';
                database << "\n  {\"directory\":" << Json(paths.intermediate.generic_string())
                         << ",\"file\":" << Json(source.generic_string()) << ",\"output\":" << Json(object.generic_string())
                         << ",\"arguments\":[" << Json(Tools::Compiler);
                for (const auto& flag : flags)
                    database << ',' << Json(flag);
                const auto out = object.generic_string();
                for (const auto& arg : Names{"-MD", "-MF", out + ".d", "-MT", out, "-c", source.generic_string(), "-o", out})
                    database << ',' << Json(arg);
                database << "]}";
            }

            void Compile(const std::string& owner, const fs::path& directory, const Names& files,
                         const Names& dependencies, Names& outputs)
            {
                Names flags = base;
                for (const auto& dependency : graph.Visible(dependencies))
                {
                    const auto& module = graph.modules.at(dependency);
                    flags.push_back("-I" + graph.Source(module.directory / "Public").generic_string());
                }
                if (owner == "Modules/Core")
                {
                    flags.push_back("-DACE_VERSION=\"" + graph.version + "\"");
                    flags.push_back("-DACE_CONFIG=\"" + graph.request.configuration + "\"");
                    flags.push_back("-DACE_COMPILER=\"" + std::string(Tools::CompilerId) + " " + Tools::Version + "\"");
                }
                if (owner.starts_with("Tests/"))
                {
                    flags.push_back("-I" + (root / "Engine/Source/Developer/TestSupport/Public").generic_string());
                    flags.push_back("-DACE_FIXTURE_ROOT=\"" + root.generic_string() + "\"");
                }
                const bool runner = owner == "Programs/AceTests";
                if (runner)
                    flags.push_back("-I" + (paths.intermediate / "Generated").generic_string());
                for (const auto& file : files)
                {
                    if (!file.ends_with(".cpp"))
                        continue;
                    const auto source = directory / file;
                    const auto object = fs::path("Objects") / owner / (file + ".obj");
                    outputs.push_back(object.generic_string());
                    result.actions.push_back({Kind::Compile, "Compile " + owner + " " + source.generic_string(),
                        object, {(paths.intermediate / source).generic_string()}, flags});
                    plan << "build " << Path(object) << ": cxx " << Path(source) << " | Generated/Toolchain.txt";
                    if (runner)
                        plan << " Generated/TestSuites.inc";
                    plan << "\n  flags = " << Arguments(flags) << "\n  owner = " << owner << '\n';
                    Command(paths.intermediate / source, object, flags);
                }
            }

            void Program(const Target& target)
            {
                Names inputs;
                const auto owner = "Programs/" + target.name;
                if (graph.Prebuilt(target.directory))
                    inputs.push_back((root / Library(graph.request, "Programs", target.name)).generic_string());
                else
                    Compile(owner, root / target.directory, target.sources, target.roots, inputs);
                if (target.kind == "Client")
                    Compile(owner, "Generated", {"Composition.cpp"}, target.roots, inputs);
                if (target.name == "AceEditor")
                    Compile(owner, "Generated", {"EditorModules.cpp"}, target.roots, inputs);
                if (target.kind == "Tests")
                    inputs.insert(inputs.end(), tests.begin(), tests.end());
                std::set<std::string> libraries;
                for (const auto& module : target.order)
                {
                    inputs.insert(inputs.end(), objects.at(module).begin(), objects.at(module).end());
                    const auto& system = graph.modules.at(module).system;
                    libraries.insert(system.begin(), system.end());
                }
                // Link only the objects in the current graph. Removing a source
                // cannot leave an older archive member on the link line.
                if (graph.request.shipping)
                    libraries.erase("d3dcompiler_47");
                const auto executable = paths.binaries / (target.name + ".exe");
                Action link{Kind::Link, "Link " + executable.generic_string(), executable, inputs, {}};
                if (graph.request.shipping)
                    link.arguments.push_back("-Wl,--no-insert-timestamp");
                for (const auto& library : libraries)
                    link.arguments.push_back("-l" + library);
                result.actions.push_back(std::move(link));
                const auto output = Path(executable);
                plan << "build " << output << ": link";
                for (const auto& input : inputs)
                    plan << ' ' << Path(input);
                plan << " | Generated/Toolchain.txt\n  libs =";
                for (const auto& library : libraries)
                    plan << " -l" << library;
                plan << "\nbuild " << target.name << ": phony " << output << runtimes << '\n';
            }

            void RegisterTests()
            {
                const auto testDir = root / "Engine/Build/Tests";
                const auto testPlan = paths.intermediate / "Generated/TestPlan.cmake";
                std::ostringstream registry;
                registry << "set(ACE_GAME_DIR \"" << graph.descriptor.parent_path().generic_string() << "\")\n"
                         << "set(ACE_PROGRAMS";
                for (const auto& target : graph.targets)
                    registry << ' ' << target.name;
                registry << ")\nset(ACE_SUITES";
                for (const auto& name : graph.order)
                    for (const auto& suite : graph.modules.at(name).suites)
                        registry << ' ' << suite.substr(0, suite.find('='));
                registry << ")\nset(ACE_REFLECTED_MODULES";
                for (const auto& name : graph.order)
                    if (!graph.modules.at(name).reflect.empty())
                        registry << ' ' << name;
                registry << ")\n";
                for (const auto& name : graph.order)
                {
                    const auto& module = graph.modules.at(name);
                    if (module.reflect.empty())
                        continue;
                    registry << "set(ACE_HEADERS_" << name;
                    for (const auto& header : module.reflect)
                        registry << " \"${ACE_ROOT}/" << (module.directory / header).generic_string() << "\"";
                    registry << ")\n";
                }
                WriteChanged(testPlan, registry.str());

                const Names configure{Tools::CMake, "-S", testDir.generic_string(), "-B", "Checks", "-G", "Ninja",
                    "-DCMAKE_MAKE_PROGRAM=" + std::string(Tools::Ninja), "-DACE_ROOT=" + root.generic_string(),
                    "-DACE_BIN=" + paths.binaries.generic_string(), "-DACE_PLAN=" + testPlan.generic_string(),
                    "-DACE_HOST_TOOL=" + options.executable.generic_string(), "-DACE_COMPILER=" + std::string(Tools::CompilerId),
                    "-DCMAKE_BUILD_TYPE=" + graph.request.configuration};
                result.registerTests = configure;
                result.runTests = {Tools::CTest, "--test-dir", "Checks", "--no-tests=error", "--output-on-failure"};
                plan << "rule configure_tests\n  command = " << Arguments(configure)
                     << "\n  description = Register test programs\n  restat = 1\n"
                     << "build Checks/CTestTestfile.cmake: configure_tests Generated/TestPlan.cmake "
                     << Path(testDir / "CMakeLists.txt") << ' ' << Path(root / "Engine/Build/Checks.cmake")
                     << ' ' << Path(root / "Engine/Build/Version.txt");
                const auto includeChecks = [&](const fs::path& directory) {
                    const auto script = root / directory / "Tests/Checks.cmake";
                    if (fs::exists(script))
                        plan << ' ' << Path(script);
                };
                if (graph.Find("Client"))
                    includeChecks(graph.descriptor.parent_path());
                for (const auto& target : graph.targets)
                    includeChecks(target.directory);
                plan << "\nrule run_tests\n  command = " << Arguments(result.runTests) << "\n  description = Test " << graph.project.name
                     << "\n  pool = console\nbuild check: run_tests all Checks/CTestTestfile.cmake\n";
            }

            Plan result;
            const Graph& graph;
            const Options& options;
            const Paths& paths;
            fs::path root;
            std::ostringstream plan, database;
            std::map<std::string, Names> objects;
            Names base, tests;
            std::string runtimes;
            std::size_t commands{};
        };
    }

    Plan MakePlan(const Graph& graph, const Options& options, const Paths& paths)
    {
        return Planner(graph, options, paths).Write();
    }

    Plan MakeLibraries(const Graph& graph, const Options& options, const Paths& paths)
    {
        return Planner(graph, options, paths).Libraries();
    }
}
