#include "Graph.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace Ace::Build
{
    namespace
    {
        using Projects::Descriptor;
        using Projects::RequireName;
        using Projects::RequireRelative;

        bool Contains(const Names& names, const std::string& value)
        {
            return std::ranges::find(names, value) != names.end();
        }

        void Require(bool success, const std::string& message)
        {
            if (!success)
                throw std::runtime_error(message);
        }

        void CheckNames(const Names& names)
        {
            for (const auto& name : names)
                RequireName(name);
        }

        // All generated paths are project-relative and use a deliberately small
        // alphabet. Root paths with spaces stay outside the generated fragments.
        void CheckPath(const fs::path& path)
        {
            RequireRelative(path);
            for (unsigned char c : path.generic_string())
                Require(std::isalnum(c) || c == '/' || c == '_' || c == '-' || c == '.' || c == ' ',
                    "Unsupported character in build path " + path.string());
        }

        void CheckVersion(const std::string& value)
        {
            Require(IsVersion(value), "Invalid major.minor version " + value);
        }

        // Keep the entire chain when an error originates in a nested reader.
        template<class F>
        void WithContext(const std::string& name, F operation)
        {
            try { operation(); }
            catch (const std::exception& error)
            {
                throw std::runtime_error(name + " -> " + error.what());
            }
        }

        struct Resolver
        {
            Graph graph;
            Names programs;
            std::map<std::string, fs::path> locations;
            std::set<std::string> pendingPlugins, visiting, finished;
            std::set<std::string> testNames, functions;
            std::string engine;

            bool Exists(const fs::path& path) const
            {
                return fs::is_regular_file(graph.Source(path));
            }

            fs::path Input(const fs::path& path)
            {
                CheckPath(path);
                Require(Exists(path), "Missing file " + path.generic_string());
                graph.inputs.insert(path);
                return graph.Source(path);
            }

            void Register(const std::string& name, const fs::path& directory)
            {
                RequireName(name);
                Require(locations.emplace(name, directory).second, "Duplicate module " + name);
            }

            void Plugin(const std::string& reference)
            {
                const auto at = reference.find('@');
                const auto name = reference.substr(0, at);
                RequireName(name);
                const auto required = at == std::string::npos ? "" : reference.substr(at + 1);
                if (at != std::string::npos)
                    CheckVersion(required);
                Require(!pendingPlugins.contains(name), "Plugin dependency cycle");
                if (!graph.plugins.contains(name))
                {
                    pendingPlugins.insert(name);
                    fs::path directory;
                    for (const auto& base : {graph.descriptor.parent_path() / "Plugins",
                             fs::path("Engine/Plugins/Runtime"), fs::path("Engine/Plugins/Developer"),
                             fs::path("Engine/Plugins/Editor")})
                    {
                        const auto candidate = base / name;
                        if (!Exists(candidate / (name + ".aceplugin")))
                            continue;
                        Require(directory.empty(), "Ambiguous plugin " + name);
                        directory = candidate;
                    }
                    Require(!directory.empty(), "Missing plugin " + name);
                    Descriptor data(Input(directory / (name + ".aceplugin")));
                    Require(data.Take("name") == name, "Plugin name mismatch");
                    const auto version = data.Take("version");
                    CheckVersion(version);
                    CheckEngine(data.Take("engine"));
                    for (const auto& dependency : data.List("dependencies"))
                        WithContext(dependency, [&] { Plugin(dependency); });
                    const auto modules = data.List("modules");
                    for (const auto& module : modules)
                        Register(module, directory / "Source" / module);
                    const auto extensions = [&](const std::string& field, Names& roots) {
                        if (data.Has(field))
                            for (const auto& module : data.List(field))
                            {
                                Require(Contains(modules, module), "Undeclared plugin module " + module);
                                Require(!Contains(roots, module), "Duplicate plugin binding " + module);
                                roots.push_back(module);
                            }
                    };
                    extensions("clientModules", graph.clientExtensions);
                    extensions("editorModules", graph.editorBindings);
                    for (const auto& program : data.List("programs"))
                    {
                        RequireName(program);
                        Require(!Contains(programs, program), "Duplicate program " + program);
                        programs.push_back(program);
                    }
                    if (data.Has("resources"))
                        for (const auto& file : data.List("resources"))
                        {
                            CheckPath(file);
                            const fs::path path(file);
                            const auto ext = path.extension();
                            Require(*path.begin() == "Resources" && (ext == ".txt" || ext == ".ini"
                                || ext == ".acepack" || ext == ".acecode" || ext == ".acecatalog"),
                                "Invalid runtime resource " + file);
                            auto destination = fs::path("Plugins") / name / path;
                            if (ext == ".acecatalog")
                                destination.replace_extension(".acepack");
                            Require(graph.resources.emplace(destination, Input(directory / path)).second,
                                "Duplicate plugin resource " + file);
                        }
                    data.Finish();
                    graph.plugins.emplace(name, version);
                    pendingPlugins.erase(name);
                }
                Require(required.empty() || required == graph.plugins.at(name),
                    "Incompatible plugin version, found " + graph.plugins.at(name));
            }

            void CheckEngine(const std::string& version) const
            {
                Require(version == engine, "Incompatible engine " + version + ", expected " + engine);
            }

            void CheckSources(const fs::path& directory, const Names& sources, bool tests)
            {
                Require(!sources.empty(), "Empty source list");
                std::set<fs::path> paths;
                for (const auto& file : sources)
                {
                    const fs::path relative(file);
                    CheckPath(relative);
                    const auto folder = *relative.begin();
                    Require(tests ? folder == "Tests" : (folder == "Private" || folder == "Public"),
                        "Invalid source directory for " + file);
                    Require(relative.extension() == ".cpp" || relative.extension() == ".h",
                        "Unsupported source " + file);
                    Require(paths.insert(relative).second, "Duplicate file " + file);
                    if (folder == "Public" || !graph.Prebuilt(directory))
                        Input(directory / relative);
                }
            }

            fs::path Locate(const std::string& name) const
            {
                fs::path result;
                if (locations.contains(name))
                    result = locations.at(name);
                for (const auto& role : {"Runtime", "Developer", "Editor"})
                {
                    const auto candidate = fs::path("Engine/Source") / role / name;
                    if (Exists(candidate / (name + ".acemodule")))
                    {
                        Require(result.empty(), "Ambiguous module " + name);
                        result = candidate;
                    }
                }
                Require(!result.empty(), "Missing module or disabled plugin");
                return result;
            }

            Module ReadModule(const std::string& name)
            {
                Module module;
                module.directory = Locate(name);
                Descriptor data(Input(module.directory / (name + ".acemodule")));
                module.name = data.Take("name");
                Require(module.name == name, "Module name mismatch");
                module.role = data.Take("role");
                Require(Contains({"Developer", "Editor", "Runtime"}, module.role), "Unknown role " + module.role);
                module.targets = data.List("targets");
                for (const auto& kind : module.targets)
                    Require(Contains({"Client", "Headless", "Editor", "Tests"}, kind), "Unknown target " + kind);
                module.exports = data.List("public");
                module.imports = data.List("private");
                module.system = data.List("system");
                CheckNames(module.exports);
                CheckNames(module.imports);
                CheckNames(module.system);
                for (const auto& dependency : module.imports)
                    Require(!Contains(module.exports, dependency), "Both public and private dependency " + dependency);
                module.sources = data.List("sources");
                CheckSources(module.directory, module.sources, false);
                if (data.Has("reflect"))
                {
                    module.reflect = data.List("reflect");
                    Require(!module.reflect.empty() && Contains(module.exports, "Reflection"),
                        "Reflection requires annotated headers and a public Reflection dependency");
                    for (const auto& header : module.reflect)
                        Require(header.starts_with("Public/") && header.ends_with(".h") && Contains(module.sources, header),
                            "Unknown reflected public header " + header);
                }
                if (data.Has("startup"))
                {
                    Require(data.Take("startup") == "automatic", "Unknown startup policy");
                    module.startup = true;
                    Require(Contains(module.Dependencies(), "Projects"), "Automatic startup requires Projects");
                }
                if (data.Has("scene"))
                {
                    Require(data.Take("scene") == "automatic", "Unknown scene binding policy");
                    Require(module.role == "Runtime" && Contains(module.Dependencies(), "ScenePlugins")
                        && module.HasObjects(), "Scene bindings require a Runtime implementation and ScenePlugins");
                    module.scene = true;
                }
                Require(module.HasObjects() || (module.imports.empty() && module.system.empty() && !module.startup),
                    "Header-only module cannot own private dependencies, system libraries or startup hooks");
                if (data.Has("tests"))
                {
                    module.tests = data.List("tests");
                    module.suites = data.List("suites");
                    if (graph.request.tests)
                        CheckSources(module.directory, module.tests, true);
                    Require(!module.suites.empty(), "Missing test suites");
                    for (const auto& suite : module.suites)
                    {
                        const auto split = suite.find('=');
                        Require(split != std::string::npos, "Expected suite=entry");
                        const auto label = suite.substr(0, split);
                        const auto entry = suite.substr(split + 1);
                        auto identifier = label;
                        std::ranges::replace(identifier, '.', '_');
                        RequireName(identifier);
                        RequireName(entry);
                        Require(testNames.insert(label).second && functions.insert(entry).second,
                            "Duplicate test " + suite);
                    }
                }
                data.Finish();
                return module;
            }

            void Audit(const Module& module) const
            {
                const auto visible = graph.Visible(module.exports);
                const auto reachable = graph.Visible(module.imports);
                for (const auto& source : module.sources)
                {
                    if (graph.Prebuilt(module.directory) && !source.starts_with("Public/"))
                        continue;
                    std::ifstream in(graph.Source(module.directory / source));
                    Require(in.good(), "Cannot read " + source);
                    const bool exported = source.starts_with("Public/");
                    unsigned lineNumber = 0;
                    for (std::string line; std::getline(in, line);)
                    {
                        ++lineNumber;
                        auto pos = line.find_first_not_of(" \t");
                        if (pos == line.npos || line[pos] != '#')
                            continue;
                        pos = line.find_first_not_of(" \t", pos + 1);
                        if (pos == line.npos || line.compare(pos, 7, "include") != 0)
                            continue;
                        const auto first = line.find_first_of("<\"", pos + 7);
                        if (first == line.npos)
                            continue;
                        const auto last = line.find_first_of(">\"", first + 1);
                        if (last == line.npos)
                            continue;
                        auto include = line.substr(first + 1, last - first - 1);
                        std::ranges::replace(include, '\\', '/');
                        const auto where = " in " + source + ":" + std::to_string(lineNumber);
                        const fs::path path(include);
                        for (const auto& part : path)
                        {
                            auto segment = part.string();
                            std::ranges::transform(segment, segment.begin(), [](unsigned char ch) {
                                return static_cast<char>(std::tolower(ch));
                            });
                            Require(segment != "private" && segment != ".." && !path.has_root_path(),
                                include + " -> Private header or relative include escape" + where);
                        }
                        if (!exported || include.find('/') == include.npos)
                            continue;
                        for (const auto& dependency : reachable)
                        {
                            if (visible.contains(dependency))
                                continue;
                            const auto& dep = graph.modules.at(dependency);
                            Require(!Contains(dep.sources, "Public/" + include),
                                dependency + " -> Private dependency exposed by public header" + where);
                        }
                    }
                    Require(!in.bad(), "Cannot read " + source);
                }
            }

            void Visit(Target& target, const std::string& name, const std::string& fromRole)
            {
                WithContext(name, [&] {
                    if (!graph.modules.contains(name))
                        graph.modules.emplace(name, ReadModule(name));
                    const auto& module = graph.modules.at(name);
                    Require(fromRole != "Runtime" || module.role == "Runtime",
                        "Runtime cannot depend on " + module.role);
                    Require(module.role != "Editor" || target.kind == "Editor", "Editor code in " + target.kind);
                    Require(!graph.request.shipping || module.role == "Runtime",
                        "Only Runtime modules are available in shipping builds");
                    Require(Contains(module.targets, target.kind), "Unsupported target " + target.kind);
                    if (finished.contains(name))
                        return;
                    Require(visiting.insert(name).second, "Module dependency cycle");
                    for (const auto& dependency : module.Dependencies())
                        Visit(target, dependency, module.role);
                    if (!Contains(graph.order, name))
                    {
                        if (graph.Prebuilt(module.directory) && module.HasObjects())
                            Input(Library(graph.request, "Modules", name));
                        Audit(module);
                        graph.order.push_back(name);
                    }
                    visiting.erase(name);
                    finished.insert(name);
                    target.order.push_back(name);
                });
            }

            void Program(const std::string& name)
            {
                const auto& request = graph.request;
                Target target;
                target.name = name;
                target.directory = fs::path("Engine/Source/Programs") / name;
                Descriptor data(Input(target.directory / (name + ".acetarget")));
                Require(data.Take("name") == name && data.Take("role") == "Program", "Expected named Program");
                target.kind = data.Take("kind");
                Require(Contains({"Client", "Headless", "Editor", "Tests"}, target.kind), "Unknown program kind");
                Require(Contains(data.List("platforms"), request.platform), "Unsupported platform " + request.platform);
                Require(Contains(data.List("configurations"), request.configuration),
                    "Unsupported configuration " + request.configuration);
                target.sources = data.List("sources");
                CheckSources(target.directory, target.sources, false);
                if (graph.Prebuilt(target.directory))
                    Input(Library(request, "Programs", name));
                target.programRoots = data.List("roots");
                target.roots = target.programRoots;
                CheckNames(target.roots);
                for (const auto& local : data.List("local"))
                    Register(local, target.directory);
                data.Finish();
                if (target.kind == "Client")
                {
                    target.roots.insert(target.roots.end(), graph.clientExtensions.begin(), graph.clientExtensions.end());
                    target.roots.insert(target.roots.end(), graph.project.modules.begin(), graph.project.modules.end());
                }
                if (target.kind == "Client" && !request.shipping)
                    for (const auto& extension : graph.project.developmentModules)
                    {
                        if (!locations.contains(extension))
                            Register(extension, graph.descriptor.parent_path() / "Source" / extension);
                        target.roots.push_back(extension);
                    }
                if (target.name == "AceEditor")
                {
                    Require(target.kind == "Editor", "AceEditor must be an editor target");
                    for (const auto& extension : graph.editorBindings)
                    {
                        if (!locations.contains(extension))
                            Register(extension, graph.descriptor.parent_path() / "Source" / extension);
                        target.roots.push_back(extension);
                    }
                }
                finished.clear();
                for (const auto& module : target.roots)
                    Visit(target, module, "Program");
                if (target.kind == "Client")
                {
                    for (const auto& extension : graph.clientExtensions)
                        Require(graph.modules.at(extension).role == "Runtime", "Expected runtime module " + extension);
                    Require(std::ranges::any_of(graph.project.modules, [&](const auto& module) {
                        return graph.modules.at(module).startup;
                    }), "No project module has automatic startup");
                }
                if (target.kind == "Client" && !request.shipping)
                    for (const auto& extension : graph.project.developmentModules)
                        Require(graph.modules.at(extension).role == "Developer", "Expected developer module " + extension);
                if (target.name == "AceEditor")
                    for (const auto& extension : graph.editorBindings)
                        Require(graph.modules.at(extension).role == "Editor", "Expected editor module " + extension);
                // Tests exercise the modules already selected by their owning
                // targets. Link their dependency closures without adding a client
                // or an unrelated game to the test process.
                if (target.kind == "Tests")
                {
                    std::set<std::string> required(target.order.begin(), target.order.end());
                    for (auto it = graph.order.rbegin(); it != graph.order.rend(); ++it)
                    {
                        const auto& module = graph.modules.at(*it);
                        if (!module.tests.empty() || required.contains(*it))
                        {
                            required.insert(*it);
                            for (const auto& dependency : module.Dependencies())
                                required.insert(dependency);
                        }
                    }
                    target.order.clear();
                    for (const auto& item : graph.order)
                        if (required.contains(item))
                            target.order.push_back(item);
                }
                graph.targets.push_back(std::move(target));
            }

            void Project()
            {
                const auto& request = graph.request;
                Input("Engine/Build/Version.txt");
                graph.version = EngineVersion(request.root);
                engine = graph.version.substr(0, graph.version.rfind('.'));
                CheckVersion(engine);
                if (!request.external.empty())
                {
                    const auto name = request.external.stem().string();
                    RequireName(name);
                    graph.descriptor = fs::path("Games") / name / (name + ".aceproject");
                }
                else if (fs::path(request.project).extension() == ".aceproject")
                    graph.descriptor = fs::path(request.project).lexically_normal();
                else
                {
                    RequireName(request.project);
                    graph.descriptor = fs::path("Games") / request.project / (request.project + ".aceproject");
                }
                const auto source = Input(graph.descriptor);
                graph.project = Projects::ReadProject(request.draft.empty() ? source : request.draft);
                Require(request.external.empty() || request.external.stem() == graph.project.name,
                    "External descriptor must be named " + graph.project.name + ".aceproject");
                CheckEngine(graph.project.engine);
                for (const auto& module : graph.project.modules)
                    Register(module, graph.descriptor.parent_path() / "Source" / module);
                graph.editorBindings = graph.project.editorModules;
                for (const auto& plugin : graph.project.plugins)
                    WithContext(plugin, [&] { Plugin(plugin); });
                Require(graph.editorBindings.empty() || !graph.project.editorModules.empty(),
                    "Plugin requires a project editor binding");
                if (request.client)
                {
                    programs.push_back("AceLauncher");
                    // Tool targets live beside the client in a full Windows tree.
                    // A standalone game template needs only the launcher.
                    if (request.platform == "Windows" && Exists("Engine/Source/Programs/AceCook/AceCook.acetarget"))
                        programs.push_back("AceCook");
                    if (request.platform == "Windows" && !graph.project.editorModules.empty())
                        programs.push_back("AceEditor");
                }
                if (request.tests)
                    programs.push_back("AceTests");
                for (const auto& target : request.targets)
                    Require(Contains(programs, target), "Unavailable target " + target + " for " + graph.project.name);
                for (const auto& program : programs)
                    if (request.targets.empty() || Contains(request.targets, program))
                        WithContext(program, [&] { Program(program); });
                Require(!graph.targets.empty(), "No enabled targets for this project");
            }
        };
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

    Names Module::Dependencies() const
    {
        Names result = exports;
        result.insert(result.end(), imports.begin(), imports.end());
        return result;
    }

    fs::path Graph::Source(const fs::path& relative) const
    {
        if (!request.external.empty() && !relative.empty() && *relative.begin() == "Games")
        {
            const auto part = relative.lexically_relative(descriptor.parent_path());
            Projects::RequireRelative(part);
            return request.external.parent_path() / part;
        }
        return request.root / relative;
    }

    bool Graph::Prebuilt(const fs::path& directory) const
    {
        return request.installed && !directory.empty() && *directory.begin() == "Engine";
    }

    fs::path Library(const Request& request, const std::string& group, const std::string& name)
    {
        return fs::path("Engine/Libraries") / request.platform / (request.shipping ? "Shipping" : request.configuration)
            / group / ("lib" + name + ".a");
    }

    bool Module::HasObjects() const
    {
        return !reflect.empty() || std::ranges::any_of(sources, [](const auto& path) { return path.ends_with(".cpp"); });
    }

    std::set<std::string> Graph::Visible(const Names& roots) const
    {
        std::set<std::string> result;
        Names stack = roots;
        while (!stack.empty())
        {
            const auto& module = modules.at(stack.back());
            stack.pop_back();
            if (result.insert(module.name).second)
                stack.insert(stack.end(), module.exports.begin(), module.exports.end());
        }
        return result;
    }

    const Target* Graph::Find(const std::string& kind) const
    {
        const auto it = std::ranges::find(targets, kind, &Target::kind);
        return it == targets.end() ? nullptr : &*it;
    }

    Graph Resolve(Request request)
    {
        Resolver resolver;
        resolver.graph.request = std::move(request);
        WithContext(resolver.graph.request.project, [&] { resolver.Project(); });
        return std::move(resolver.graph);
    }
}
