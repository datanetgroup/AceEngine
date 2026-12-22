#include "Distribution.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace Ace::Build
{
    namespace
    {
        std::string List(const Names& names)
        {
            std::string result;
            for (const auto& name : names)
                result += (result.empty() ? "" : ", ") + ("\"" + name + "\"");
            return result;
        }

        void CheckName(const fs::path& root, const std::string& name)
        {
            Projects::RequireName(name);
            for (const auto* role : {"Runtime", "Developer", "Editor", "Programs"})
                if (fs::exists(root / "Engine/Source" / role / name))
                    throw std::runtime_error("Name conflicts with engine code " + name);
        }

        struct Template
        {
            fs::path source, destination;
            std::map<std::string, std::string> tokens;

            void File(const fs::path& input, const fs::path& output) const
            {
                auto text = ReadText(source / input);
                if (text.empty())
                    throw std::runtime_error("Empty template " + (source / input).string());
                for (const auto& [key, value] : tokens)
                    for (auto pos = text.find(key); pos != text.npos; pos = text.find(key, pos + value.size()))
                        text.replace(pos, key.size(), value);
                WriteChanged(destination / output, text);
            }
        };

        void CreateModule(const Request& request, const std::string& name, const fs::path& stage, bool plugin)
        {
            const auto version = EngineVersion(request.root);
            const auto base = request.root / "Engine/Build/Templates";
            // Stable IDs belong to the created files. Renaming a plugin later
            // must keep its IDs so saved components and graph pins still load.
            const auto id = 1000000u + std::stoul(HashText(name).substr(0, 7), nullptr, 16);
            const Template files{base / (plugin ? "Plugin" : "Module"), stage, {
                {"@NAME@", name}, {"@ENGINE@", version.substr(0, version.rfind('.'))},
                {"@ID@", std::to_string(id)}, {"@TEXTURE@", std::to_string(id + 1)}
            }};
            if (!plugin)
            {
                files.File("Module.acemodule.in", name + ".acemodule");
                files.File("Startup.cpp.in", "Private/Startup.cpp");
                return;
            }
            const auto runtime = fs::path("Source") / name;
            const auto editor = fs::path("Source") / (name + "Editor");
            files.File("Plugin.aceplugin.in", name + ".aceplugin");
            files.File("Runtime.acemodule.in", runtime / (name + ".acemodule"));
            files.File("Signal.h.in", runtime / "Public" / name / "Signal.h");
            files.File("Signal.cpp.in", runtime / "Private/Signal.cpp");
            files.File("Editor.acemodule.in", editor / (name + "Editor.acemodule"));
            files.File("Panel.cpp.in", editor / "Private/Panel.cpp");
            files.File("Signal.acegraph.in", "Resources/Signal.acegraph");
            files.File("Signal.acecatalog.in", "Resources/Signal.acecatalog");
            for (const auto* file : {"Signal.gltf", "Signal.png"})
                fs::copy_file(request.root / "Engine/Content/Tests" / file, stage / "Resources" / file);
        }
    }

    void CreateProject(const Options& options)
    {
        auto request = options.request;
        const auto& root = request.root;
        const auto& name = request.project;
        CheckName(root, name);
        const bool external = !options.output.empty();
        const auto game = external ? options.output : root / "Games" / name;
        const auto version = EngineVersion(root);
        for (const auto& plugin : options.plugins)
        {
            int matches = 0;
            for (const auto* role : {"Runtime", "Developer", "Editor"})
                matches += fs::is_regular_file(root / "Engine/Plugins" / role / plugin / (plugin + ".aceplugin"));
            if (matches != 1)
                throw std::runtime_error("Missing or ambiguous plugin " + plugin);
        }
        const auto& choice = options.projectTemplate;
        if (!choice.empty() && choice != "blank" && choice != "basic")
            throw std::invalid_argument("Expected --template basic or blank");
        const bool blank = choice.empty() ? external : choice == "blank";
        const auto stage = Reserve(game);
        const Template files{root / "Engine/Build/Templates" / (blank ? "Blank" : "Basic"), stage, {
            {"@PROJECT@", name}, {"@ENGINE@", version.substr(0, version.rfind('.'))}, {"@PLUGINS@", List(options.plugins)}
        }};
        const auto runtime = fs::path("Source") / name;
        files.File("Project.aceproject.in", name + ".aceproject");
        files.File("Module.acemodule.in", runtime / (name + ".acemodule"));
        files.File("Startup.cpp.in", runtime / "Private/Startup.cpp");
        files.File("DefaultEngine.ini", "Config/DefaultEngine.ini");
        files.File("Main.acemap", "Content/Maps/Main.acemap");
        if (blank)
        {
            const auto editor = fs::path("Source") / (name + "Tools");
            files.File("Stage.h.in", runtime / "Public" / name / "Stage.h");
            files.File("Stage.cpp.in", runtime / "Private/Stage.cpp");
            files.File("Tools.acemodule.in", editor / (name + "Tools.acemodule"));
            files.File("Tools.cpp.in", editor / "Private/Tools.cpp");
        }
        if (external)
        {
            request.external = stage / (name + ".aceproject");
            request.tests = false;
            Associate(request);
        }
        Publish(stage, game);
        std::cout << "Created " << (game / (name + ".aceproject")).generic_string() << '\n';
    }

    void Scaffold(const Options& options, const std::string& action)
    {
        auto request = options.request;
        request.tests = false;
        const auto graph = Resolve(request);
        const auto file = graph.Source(graph.descriptor);
        const auto project = file.parent_path();
        const auto& name = options.name;
        const bool module = action == "add-module";
        const bool create = module || action == "add-plugin";
        if (create)
            CheckName(request.root, name);
        if (action == "add-plugin" && (graph.project.editorModules.empty() || graph.project.cook != "Scene"))
            throw std::runtime_error("The signal plugin template requires a scene project with an editor binding");
        auto names = module ? graph.project.modules : graph.project.plugins;
        const auto entry = std::ranges::find(names, name);
        if (action == "disable-plugin")
        {
            if (entry == names.end())
                throw std::runtime_error("Plugin is not enabled " + name);
            names.erase(entry);
        }
        else
        {
            if (entry != names.end())
                throw std::runtime_error("Already enabled " + name);
            names.push_back(name);
        }
        const auto working = project / "Saved/AceBuild";
        const BuildLock lock(working);
        const auto original = ReadText(file);
        auto data = original;
        SetField(data, module ? "modules" : "plugins", "[" + List(names) + "]");
        request.draft = working / "Pending.aceproject";
        WriteChanged(request.draft, data);
        const auto target = project / (module ? "Source" : "Plugins") / name;
        fs::path stage;
        if (create)
        {
            stage = Reserve(target);
            CreateModule(request, name, stage, !module);
            Publish(stage, target);
        }
        try
        {
            Resolve(request);
            if (ReadText(file) != original)
                throw std::runtime_error("Project changed while editing " + file.string());
            WriteChanged(working / "Previous.aceproject", original);
            Replace(request.draft, file);
        }
        catch (...)
        {
            if (create)
                fs::rename(target, stage);
            throw;
        }
        std::cout << action << " " << name << " in " << file.generic_string() << ". Rebuild the project\n";
    }
}
