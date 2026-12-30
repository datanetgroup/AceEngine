#include "Distribution.h"
#include "Toolchain.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Ace::Build
{
    namespace
    {
        void Copy(const fs::path& input, const fs::path& output)
        {
            if (!fs::is_regular_file(input))
                throw std::runtime_error("Missing runtime dependency " + input.string());
            fs::create_directories(output.parent_path());
            fs::copy_file(input, output);
        }

        std::string Lower(std::string text)
        {
            std::ranges::transform(text, text.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            return text;
        }

        std::string Array(const Names& names)
        {
            std::string result = "[";
            for (const auto& name : names)
                result += (result.size() == 1 ? "\"" : ", \"") + name + '"';
            return result + ']';
        }

        // Staged descriptors contain only runtime composition, content roots
        // and the cooked entry point. Local configuration is never copied.
        std::string Descriptor(const Projects::Definition& project, const fs::path& startup)
        {
            std::ostringstream data;
            data << "{\n    \"schema\": 1,\n    \"name\": \"" << project.name << "\",\n"
                 << "    \"engine\": \"" << project.engine << "\",\n"
                 << "    \"plugins\": " << Array(project.plugins) << ",\n"
                 << "    \"modules\": " << Array(project.modules) << ",\n"
                 << "    \"contentRoots\": [\"Content\"],\n"
                 << "    \"startupMap\": \"" << startup.generic_string() << "\"\n}\n";
            return data.str();
        }

        // Run the staged executable with just the OS search path. A compiler
        // directory inherited from the shell must not conceal a missing DLL.
        struct RuntimePath
        {
#ifdef _WIN32
            std::wstring previous;
            RuntimePath()
            {
                previous.resize(GetEnvironmentVariableW(L"PATH", nullptr, 0));
                GetEnvironmentVariableW(L"PATH", previous.data(), static_cast<DWORD>(previous.size()));
                std::wstring system(32768, L'\0');
                const auto size = GetSystemDirectoryW(system.data(), static_cast<UINT>(system.size()));
                if (!size || size >= system.size() || !SetEnvironmentVariableW(L"PATH", system.c_str()))
                    throw std::runtime_error("Cannot isolate runtime search path");
            }
            ~RuntimePath() { SetEnvironmentVariableW(L"PATH", previous.c_str()); }
#endif
        };

        // Build tools and game have separate graphs. Only the latter is
        // considered when forming the shipped link or dependency closure.
        Paths BuildTools(const Graph& game, const Options& options)
        {
            Options host = options;
            auto& request = host.request;
            request.shipping = false;
            request.configuration = "Debug";
            request.targets = {"AceCook"};
            if (game.project.cook != "Map")
                request.targets.push_back("AceEditor");
            const auto graph = Resolve(request);
            const auto paths = Layout(graph, true);
            const BuildLock lock(paths.intermediate);
            Generate(graph, paths.intermediate / "Generated");
            const auto plan = MakePlan(graph, host, paths);
            if (Direct(host, paths, plan, false))
                throw std::runtime_error("Failed to build cooking tools");
            return paths;
        }

        std::map<std::string, fs::path> Files(const fs::path& root)
        {
            std::map<std::string, fs::path> files;
            for (const auto& entry : fs::recursive_directory_iterator(root))
            {
                const auto& file = entry.path();
                const auto name = file.lexically_relative(root).generic_string();
                if (entry.is_symlink())
                    throw std::runtime_error("Unexpected symlink in package " + name);
                if (entry.is_directory() || name == "Ace.manifest")
                    continue;
                if (!entry.is_regular_file())
                    throw std::runtime_error("Invalid staged entry " + name);
                files.emplace(name, file);
            }
            return files;
        }

        struct Metadata
        {
            std::string project, engine, profile, compiler, linker;
            std::set<std::string> modules, plugins, tools;

            void Record(const std::string& line)
            {
                std::istringstream input(line);
                std::string key, name, version, digest, extra;
                bool ok = false;
                if (input >> key >> name)
                {
                    if (key == "project" && project.empty())
                    {
                        Projects::RequireName(name);
                        project = name;
                        ok = true;
                    }
                    else if (key == "engine" && engine.empty())
                    {
                        engine = name;
                        ok = IsVersion(engine, 2);
                    }
                    else if (key == "profile" && profile.empty())
                    {
                        profile = name;
                        ok = name == "shipping" || name == "development";
                    }
                    else if (key == "compiler" && compiler.empty())
                    {
                        compiler = name;
                        ok = (input >> version >> digest) && IsVersion(version, 2) && IsDigest(digest);
                    }
                    else if (key == "linker" && linker.empty())
                    {
                        linker = name;
                        ok = IsDigest(linker);
                    }
                    else if (key == "tool")
                        ok = (input >> version >> digest) && version == engine && IsDigest(digest)
                            && tools.insert(name).second;
                    else if (key == "module" || key == "plugin")
                    {
                        Projects::RequireName(name);
                        ok = key == "module" ? modules.insert(name).second
                            : (input >> version) && IsVersion(version) && plugins.insert(name).second;
                    }
                }
                if (!ok || input >> extra)
                    throw std::runtime_error("Malformed or duplicate package record " + line);
            }

            void Check(const fs::path& descriptor) const
            {
                if (descriptor.empty() || project.empty() || engine.empty() || profile.empty()
                    || compiler.empty() || linker.empty() || !tools.contains("AceBuild.exe")
                    || !tools.contains("AceCook.exe") || !modules.contains("Projects"))
                    throw std::runtime_error("Incomplete package metadata");
                const auto game = Projects::ReadProject(descriptor);
                if (project != game.name || engine.substr(0, engine.rfind('.')) != game.engine
                    || !std::ranges::all_of(game.modules, [&](const auto& module) { return modules.contains(module); })
                    || !std::ranges::all_of(game.plugins, [&](const auto& plugin) { return plugins.contains(plugin); }))
                    throw std::runtime_error("Package metadata disagrees with " + descriptor.string());
                const auto root = descriptor.parent_path();
                if (!fs::is_regular_file(root / "Config/DefaultEngine.ini")
                    || !fs::is_regular_file(root / "Content" / game.startupMap))
                    throw std::runtime_error("Missing packaged configuration or startup map for " + project);
            }
        };

        class Stager
        {
        public:
            Stager(const Graph& game, const Options& selected, const Paths& layout, const Paths& tools, fs::path temp)
                : graph(game), options(selected), paths(layout), host(tools), work(std::move(temp)),
                  runtime(work / "Game"), log(work / "Diagnostics"),
                  root(game.request.root), source(game.Source(game.descriptor).parent_path()),
                  compiler(fs::path(Tools::Compiler).parent_path()) {}

            void Build()
            {
                fs::create_directories(log);
                fs::create_directories(runtime);
                fs::create_directories(work / "Symbols");
                for (const auto& name : graph.order)
                    if (graph.modules.at(name).role == "Editor"
                        || (graph.request.shipping && graph.modules.at(name).role != "Runtime"))
                        throw std::runtime_error("Non-runtime module in game link " + name);
                Binary();
                CopyRuntimeNotices(runtime);
                Content();
                Manifest();
                VerifyPackage(runtime);
                {
                    [[maybe_unused]] RuntimePath isolated;
                    const auto launcher = (runtime / "AceLauncher.exe").generic_string();
                    Command("Describe", {launcher, "--describe"});
                    if (graph.project.cook != "Map")
                        Command("Preview", {launcher, "--capture", (log / "Preview.bmp").generic_string()});
                }
                VerifyPackage(runtime);
            }

        private:
            std::string Command(const std::string& name, const Names& args, bool echo = true)
            {
                const auto report = log / (name + ".log");
                const int code = Run(args, work, options.verbose, report);
                const auto text = ReadText(report);
                if (code != 0)
                    throw std::runtime_error(name + " failed (" + std::to_string(code) + ") " + text);
                if (echo)
                    std::cout << text;
                return text;
            }

            void Binary()
            {
                const auto input = paths.binaries / "AceLauncher.exe";
                const auto output = runtime / "AceLauncher.exe";
                const auto objcopy = (compiler / "objcopy.exe").generic_string();
                Command("Symbols", {objcopy, "--preserve-dates", "--only-keep-debug", input.generic_string(),
                    (work / "Symbols/AceLauncher.debug").generic_string()});
                if (graph.request.shipping)
                    Command("Strip", {objcopy, "--preserve-dates", "--strip-all", input.generic_string(), output.generic_string()});
                else
                    Copy(input, output);
                Copy(paths.intermediate / "compile_commands.json", log / "compile_commands.json");
                Copy(input.string() + ".rsp", log / "Link.rsp");
                const std::set<std::string> system{"user32.dll", "kernel32.dll", "kernelbase.dll", "msvcrt.dll",
                    "advapi32.dll", "ntdll.dll", "d3d11.dll", "dxgi.dll", "gdi32.dll", "shell32.dll",
                    "ole32.dll", "oleaut32.dll", "bcrypt.dll", "ws2_32.dll", "winmm.dll", "imm32.dll"};
                const std::set<std::string> mingw{"libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll"};
                std::set<std::string> staged;
                Names pending{"AceLauncher.exe"};
                while (!pending.empty())
                {
                    const auto name = pending.back();
                    pending.pop_back();
                    const auto dump = Command(name, {(compiler / "objdump.exe").generic_string(), "-p",
                        (runtime / name).generic_string()}, false);
                    std::istringstream inputLines(dump);
                    bool found = false;
                    for (std::string line; std::getline(inputLines, line);)
                    {
                        const auto marker = line.find("DLL Name:");
                        if (marker == std::string::npos)
                            continue;
                        found = true;
                        std::istringstream stream(line.substr(marker + 9));
                        std::string library;
                        stream >> library;
                        library = Lower(library);
                        if (system.contains(library) || library.starts_with("api-ms-win-")
                            || (!graph.request.shipping && library == "d3dcompiler_47.dll"))
                            continue;
                        if (!mingw.contains(library))
                            throw std::runtime_error("Unresolved runtime dependency " + name + " -> " + library);
                        if (staged.insert(library).second)
                        {
                            Copy(compiler / library, runtime / library);
                            pending.push_back(library);
                        }
                    }
                    if (!found)
                        throw std::runtime_error("No import table found in " + name);
                }
            }

            void Content()
            {
                const auto& project = graph.project;
                const auto game = runtime / graph.descriptor.parent_path();
                auto startup = fs::path(project.startupMap);
                if (project.cook == "Scene")
                    startup.replace_extension(".acescene");
                const auto scene = game / "Content" / startup;
                fs::create_directories(scene.parent_path());
                Copy(root / "Engine/Config/BaseEngine.ini", runtime / "Engine/Config/BaseEngine.ini");
                Copy(source / "Config/DefaultEngine.ini", game / "Config/DefaultEngine.ini");
                WriteChanged(runtime / graph.descriptor, Descriptor(project, startup));
                const auto cooker = (host.binaries / "AceCook.exe").generic_string();
                // Cache keys already include the input, recipe and converter.
                // Keep their 64-character names and temporary suffixes out of
                // the deep platform/configuration/target directory on Windows.
                const auto cookCache = (paths.cache.parent_path() / "Cook").generic_string();
                unsigned catalogIndex{};
                for (const auto& [relative, file] : graph.resources)
                {
                    if (file.extension() == ".acecatalog")
                        Command("Plugin-" + std::to_string(++catalogIndex), {cooker, file.generic_string(),
                            "--out", (game / relative).generic_string(), "--cache", cookCache});
                    else
                        Copy(file, game / relative);
                }
                if (project.cook != "Scene")
                {
                    for (const auto& folder : project.contentRoots)
                        if (fs::is_regular_file(source / folder / project.startupMap))
                        {
                            Copy(source / folder / project.startupMap, scene);
                            break;
                        }
                    if (!fs::is_regular_file(scene))
                        throw std::runtime_error("Missing startup map " + project.startupMap);
                }

                Command("Shaders", {cooker, "--shaders", (runtime / "Engine/Shaders").generic_string()});
                if (!project.catalog.empty())
                {
                    const fs::path path(project.catalog);
                    const auto catalog = (*path.begin() == "Engine" ? root : source) / path;
                    Command("Assets", {cooker, catalog.generic_string(), "--out",
                        (scene.parent_path() / "Gallery.acepack").generic_string(), "--cache", cookCache});
                }
                if (project.cook != "Map")
                {
                    auto output = scene;
                    if (project.cook == "Rule")
                        output.replace_extension(".acecode");
                    Names args{(host.binaries / "AceEditor.exe").generic_string(), "--cook", output.generic_string()};
                    if (!graph.resources.empty())
                        args.insert(args.end(), {"--resources", game.generic_string()});
                    if (!options.scene.empty())
                        args.insert(args.end(), {"--scene", options.scene.generic_string()});
                    Command("Graphs", args);
                }
                else if (!options.scene.empty())
                    throw std::runtime_error("--scene requires a scene or rule project");
            }

            void Manifest() const
            {
                std::ostringstream data;
                data << "AceStage 1\nproject " << graph.project.name << "\nengine " << graph.version
                     << "\nprofile " << options.profile << "\ncompiler " << Tools::CompilerId << ' ' << Tools::Version
                     << ' ' << HashFile(Tools::Compiler) << "\nlinker " << HashFile(Tools::Linker) << '\n';
                const auto tool = [&](const fs::path& path) {
                    data << "tool " << path.filename().generic_string() << ' ' << graph.version << ' ' << HashFile(path) << '\n';
                };
                tool(options.executable);
                if (std::ranges::any_of(graph.modules, [](const auto& entry) { return !entry.second.reflect.empty(); }))
                    tool(options.executable.parent_path() / "AceReflect.exe");
                tool(host.binaries / "AceCook.exe");
                if (graph.project.cook != "Map")
                    tool(host.binaries / "AceEditor.exe");
                for (const auto& [name, version] : graph.plugins)
                    data << "plugin " << name << ' ' << version << '\n';
                for (const auto& module : graph.order)
                    data << "module " << module << '\n';
                for (const auto& [name, file] : Files(runtime))
                    data << "file " << HashFile(file) << ' ' << fs::file_size(file) << ' ' << std::quoted(name) << '\n';
                WriteChanged(runtime / "Ace.manifest", data.str());
            }

            const Graph& graph;
            const Options& options;
            const Paths& paths;
            const Paths& host;
            const fs::path work, runtime, log, root, source, compiler;
        };
    }

    void VerifyPackage(const fs::path& directory)
    {
        const auto runtime = fs::is_regular_file(directory / "Ace.manifest") ? directory : directory / "Game";
        const auto manifest = runtime / "Ace.manifest";
        std::ifstream input(manifest);
        std::string line;
        if (!std::getline(input, line) || line != "AceStage 1")
            throw std::runtime_error("Missing or incompatible manifest " + manifest.string());
        auto files = Files(runtime);
        const auto count = files.size();
        if (!files.contains("AceLauncher.exe") || !files.contains("Engine/Config/BaseEngine.ini"))
            throw std::runtime_error("Missing executable or base configuration");
        Metadata metadata;
        fs::path descriptor;
        while (std::getline(input, line))
        {
            if (!line.starts_with("file "))
            {
                metadata.Record(line);
                continue;
            }
            std::istringstream parser(line.substr(5));
            std::string digest, name, extra;
            std::uintmax_t size{};
            if (!(parser >> digest >> size >> std::quoted(name)) || parser >> extra)
                throw std::runtime_error("Malformed file record " + line);
            auto entry = files.extract(name);
            if (!entry)
                throw std::runtime_error("Missing or duplicate packaged file " + name);
            const auto& file = entry.mapped();
            if (size != fs::file_size(file) || digest != HashFile(file))
                throw std::runtime_error("Packaged file hash mismatch " + name);
            if (file.extension() == ".aceproject")
            {
                if (!descriptor.empty())
                    throw std::runtime_error("Multiple packaged projects");
                descriptor = file;
            }
        }
        if (!input.eof())
            throw std::runtime_error("Cannot read package manifest");
        if (!files.empty())
            throw std::runtime_error("Unlisted file in package " + files.begin()->first);
        metadata.Check(descriptor);
        std::cout << "Verified " << count << " runtime files\n";
    }

    void Package(const Graph& game, const Options& options, const Paths& paths)
    {
        const auto tools = BuildTools(game, options);
        const auto& destination = options.output;
        const auto temporary = Reserve(destination);
        try
        {
            Stager(game, options, paths, tools, temporary).Build();
            Publish(temporary, destination);
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error("Package incomplete at " + temporary.string() + "\n" + error.what());
        }
        std::cout << "Published " << (destination / "Game/AceLauncher.exe").generic_string() << '\n';
    }
}
