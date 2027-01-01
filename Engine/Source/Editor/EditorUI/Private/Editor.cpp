#include <EditorUI/Editor.h>
#include <AssetTools/Cook.h>
#include <Core/Path.h>
#include <Projects/Host.h>
#include "Workspace.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace Ace::Edit
{
    namespace
    {
        void Cook(const Project& project, const fs::path& root, const fs::path& destination,
                  const fs::path& source, const fs::path& resources)
        {
            if (fs::exists(destination))
                throw std::runtime_error("Refusing to overwrite " + destination.string());
            Reflect::Registry registry;
            project.registerTypes(registry);
            auto map = source.empty() ? project.initial(project.File(root).parent_path(), registry)
                                      : Scene::Map::Load(source, registry);
            if (!map.classes.empty())
                ClassLibrary::Open(project.File(root).parent_path(), registry).Resolve(map);
            const auto gallery = destination.parent_path() / "Gallery.acepack";
            auto meshes = project.meshes;
            Assets::Package package;
            if (fs::is_regular_file(gallery))
                package = Assets::Load(gallery);
            Assets::Bytes merged;
            if (!source.empty() && project.standalone)
            {
                const auto directory = project.File(root).parent_path();
                const auto content = directory / "Content/Assets";
                if (!Within(content, directory))
                    throw std::invalid_argument("Project assets must be inside the project folder");
                std::set<Assets::Id> models;
                for (const auto& actor : map.Bake().actors)
                    for (const auto& part : actor.components)
                        if (const auto* mesh = std::get_if<Scene::Mesh>(&part.data))
                            models.insert(mesh->asset);
                auto custom = AssetTools::Content::Open(content).Build(directory / "Saved/Editor/Cache/Package", models);
                if (!custom.actions.empty())
                {
                    package = Assets::Merge(std::move(package), std::move(custom.package));
                    merged = Assets::Encode(package);
                }
            }
            for (const auto& [relative, input] : project.packs)
            {
                if (resources.empty())
                    throw std::runtime_error("Specify --resources with the cooked project directory");
                package = Assets::Merge(std::move(package), Assets::Load(resources / relative));
            }
            if (source.empty())
                AddGallery(map, package);
            for (const auto& model : package.models)
                meshes.insert(model.id);
            const Document document(std::move(map));
            if (auto issues = document.Validate(meshes); !issues.empty())
                throw std::runtime_error("Scene validation failed: " + issues.front());
            std::optional<AssetsUI::Definitions> definitions;
            if (!document.Map().agentTrees.empty())
            {
                project.CheckClient(document.Map());
                definitions = AssetsUI::Definitions::Open(project.File(root).parent_path());
            }
            const auto cooked = document.Cook(definitions ? &*definitions : nullptr);
            std::string data;
            if (project.standalone && destination.extension() == ".acescene")
                data = cooked.Encode();
            else if (project.checkRule && destination.extension() == ".acecode")
            {
                if (!cooked.scripts.contains(project.ruleAsset))
                    throw std::runtime_error("Missing objective graph");
                data = cooked.scripts.at(project.ruleAsset);
                project.checkRule(data);
            }
            else
                throw std::runtime_error("Unsupported cook output for " + project.name);
            // The runtime loads plugin packs separately from the project gallery.
            if (!merged.empty())
                AssetTools::Publish(gallery, merged);
            AssetTools::Publish(destination, Assets::Bytes(data.begin(), data.end()));
            std::cout << "Cooked " << project.level << ", " << cooked.scripts.size()
                      << " graphs, " << data.size() << " bytes\n";
        }

        void Require(bool ok, const std::string& reason)
        {
            if (!ok)
                throw std::runtime_error("Editor check failed - " + reason);
        }

        fs::path Fresh(const fs::path& base)
        {
            const auto directory = base / ("Test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
            if (!fs::create_directories(directory))
                throw std::runtime_error("Cannot create isolated editor directory");
            return directory;
        }
    }

    void Workspace::ExerciseUnresolved(const fs::path& original)
    {
        Require(savedError && layout.page == Shelf::Output && !layout.collapsed, "expected a visible load error");
        const auto error = std::ranges::find_if(output, [](const auto& line) {
            return line.starts_with("Unresolved scene.");
        });
        Require(error != output.end(), "missing load error");
        std::cout << *error << '\n';
        document->Translate({.25f, 0, 0});
        Require(document->Dirty(), "failed to edit fallback level");
        for (auto action : {Action::Save, Action::Package})
        {
            try { Execute(action); }
            catch (const std::runtime_error&) { continue; }
            throw std::runtime_error("Editor accepted a write after a failed scene load");
        }
        Close();
        std::ifstream source(original, std::ios::binary), saved(scenePath, std::ios::binary);
        using Bytes = std::istreambuf_iterator<char>;
        Require(source && saved && std::equal(Bytes(source), Bytes(), Bytes(saved), Bytes())
            && !fs::exists(recoveryPath) && !fs::exists(folder / "Packages"), "unresolved scene was overwritten");
        std::cout << "Unresolved scene protected from save, autosave and packaging\n";
    }

    void Workspace::Exercise()
    {
        CheckDocument(project, root, folder, knownMeshes);
        using App::Event;
        using App::Input;
        const auto frame = [&](Point p, std::initializer_list<Event> events) {
            this->Input({true, false, false, .016f, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            Draw(1440, 900, 1);
        };
        const auto locate = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing UI control " + std::to_string(int(action)));
        };
        const auto click = [&](Action action, Id value = 0) {
            const auto p = locate(action, value);
            frame(p, {{Input::Down, p.x, p.y}, {Input::Up, p.x, p.y}, {Input::Cancel}});
        };
        Draw(1440, 900, 1);
        const auto prior = document->Map().Encode();
        Require(stats.visible > 0 && !document->Selected().empty() && !thumbnails.empty(), "empty panels or view");
        if (!project.panels.empty())
        {
            const auto count = document->Editor().Size();
            click(Action::ShowTools);
            click(Action::ApplyPanel);
            Require(document->Dirty() && document->Map().Encode() != prior, "plugin panel did not edit the document");
            Require(document->Validate(knownMeshes).empty(), "plugin added unresolved resources");
            Graph::Cook(document->Map());
            click(Action::Undo);
            Require(!document->Dirty() && document->Map().Encode() == prior && document->Editor().Size() == count,
                "plugin transaction lost the original scene");
            click(Action::ShowContent);
            std::cout << "Plugin panel verified, " << project.panels.front().name << ", edit and undo\n";
        }
        click(Action::ShowPackage);
        click(Action::Profile);
        Require(!stage.shipping && !stage.process, "profile selection");
        click(Action::Profile, 1);
        click(Action::ShowContent);
        const auto control = fields.empty() || fields.front().native ? Action::Axis : Action::Property;
        click(control);
        Require(Editing(control), "no property text editor");
        if (control == Action::Property && std::holds_alternative<float>(fields.front().value))
        {
            const auto digit = std::get<float>(fields.front().value) == 53.f ? '4' : '3';
            frame({}, {{Input::Text, 0, 0, '5'}, {Input::Text, 0, 0, digit}, {Input::Key, 0, 0, 13}});
        }
        else
        {
            const auto digit = text == Reflect::Format(2.f) ? '1' : '2';
            frame({}, {{Input::Text, 0, 0, digit}, {Input::Key, 0, 0, 13}});
        }
        Require(document->Dirty() && document->Map().Encode() != prior, "edited value did not apply");
        click(Action::Undo);
        Require(document->Map().Encode() == prior && !document->Dirty(), "undo did not restore the map");
        click(Action::Redo);
        Require(document->Dirty(), "redo did not apply");
        click(Action::Save);
        Require(!document->Dirty() && fs::exists(scenePath), "missing save");
        Require(fs::file_size(folder / "Thumbnail.bmp") == 54 + 400 * 200 * 4, "missing project thumbnail");
        if (project.checkRule)
        {
            // Rule assets have their own palette and validation, independent of activation in a play session.
            const auto priorSelection = document->Selected();
            const auto& placements = document->Map().level.placements;
            const auto objective = std::ranges::find(placements, project.ruleAsset, &Scene::Placement::prefab);
            Require(objective != placements.end(), "missing placed rule asset");
            Select({objective->id});
            Draw(1440, 900, 1);
            click(Action::GraphTab);
            click(Action::GraphCompile);
            Require(graphOpen && graph.asset == project.ruleAsset && graph.compiled, "rule graph did not compile");
            const auto at = Point{viewRect.x + 7, viewRect.y + 7};
            frame(at, {{Input::Right, at.x, at.y}});
            Require(menu.Open() && !menu.items.empty() && std::ranges::all_of(menu.items, [&](const auto& option) {
                if (option.action != Action::GraphAdd)
                    return false;
                const auto& op = graph.palette.at(option.value).action;
                return !op.target.actor && op.pin <= Graph::Pin::Int && op.op != Graph::Op::Write && !op.RequiresV2();
            }), "rule graph offered an unsupported operation");
            frame({}, {{Input::Key, 0, 0, 27}});
            click(Action::Camera);
            Select(priorSelection);
            Draw(1440, 900, 1);
            Execute(Action::ExportRule);
            Require(fs::file_size(folder / project.ruleFile) > 0, "missing compiled rule");
        }
        else if (project.use && !document->Map().scripts.empty())
            ExerciseGraph();
        const auto actor = *document->Selected().begin();
        const auto pose = document->Editor().Global(document->Editor().Find(actor));
        const auto start = View().view.Project(pose.position).value();
        const auto end = View().view.Project(pose.position + Scene::Vec3{
            50.f * View().view.MetersPerPixel(pose.position), 0, 0}).value();
        const Point handle{physical.x + int(std::round(end.x)), physical.y + int(std::round(end.y))};
        const Point dragged{handle.x + 36, handle.y};
        Require(end.x > start.x + 10, "X handle not projected");
        frame(handle, {{Input::Down, handle.x, handle.y}});
        frame(dragged, {});
        Require(View().Dragging() && !document->Dirty(), "live gesture created a premature edit");
        frame(dragged, {{Input::Key, 0, 0, 27}});
        Require(!View().Dragging() && !document->Dirty(), "cancel added an edit");
        frame(handle, {{Input::Down, handle.x, handle.y}});
        frame(dragged, {{Input::Up, dragged.x, dragged.y}, {Input::Cancel}});
        Require(document->Dirty() && document->Editor().Global(document->Editor().Find(actor)).position.x
            > pose.position.x, "gizmo move did not reach the document");
        click(Action::Undo);
        Require(!document->Dirty(), "gizmo drag generated multiple transactions");
        click(Action::Camera, 1);
        Require(layout.tab == 1, "wrong camera tab");
        click(Action::Camera);
        const auto n = document->Editor().Size();
        const auto asset = locate(Action::Inspect, 502);
        const auto point = viewRect.Center();
        frame(asset, {{Input::Down, asset.x, asset.y}});
        frame(point, {{Input::Up, point.x, point.y}, {Input::Cancel}});
        Require(document->Editor().Size() == n + 1 && document->Dirty(), "drop placement");
        click(Action::Undo);
        Require(document->Editor().Size() == n, "placement undo");
        document->Translate({.25f, 0, 0});
        AfterEdit();
        const auto dirty = document->Map().Encode();
        click(Action::Play);
        Require(document->PlayActors() == n, "start play");
        if (project.use)
            click(Action::Use);
        click(Action::Pause);
        const auto steps = document->Steps();
        click(Action::Step);
        Require(document->Paused() && document->Steps() == steps + 1, "pause and step");
        click(Action::Stop);
        Require(!document->PlayActors() && document->Map().Encode() == dirty && document->Dirty(), "play isolation");
        Snapshot(folder / "Standalone.acescene");
        ExercisePlay();
        ExerciseViews();
        ExerciseOutliner();
        ExerciseDetails();
        ExerciseContent();
        ExercisePlacement();
        ExercisePreferences();
        ExerciseDocking();
        const auto dock = locate(Action::DockHead);
        frame(dock, {{Input::Down, dock.x, dock.y}});
        const auto destination = right.Center();
        frame(destination, {{Input::Up, destination.x, destination.y}});
        Require(Swapped(), "dock transfer");
        click(Action::ShowLog);
        Draw(1100, 740, 1.5f);
        Draw(1720, 920, 1.25f);
        Close();
        Require(fs::exists(configPath) && fs::exists(recoveryPath), "missing recovery or layout");
        std::cout << "Editor controls verified, " << n << " actors, " << stats.visible
                  << " parts, " << stats.draws << " draws, " << thumbnails.size() << " thumbnails\n";
    }

    int Run(Project project, const fs::path& executable, std::span<const std::string> arguments)
    {
        const auto bin = fs::absolute(executable).parent_path();
        const auto [root, external] = Projects::Locate(bin);
        project.external = external;
        const auto actual = Projects::ReadProject(project.File(root));
        Projects::Validate(actual, project.linked);
        if (!actual.catalog.empty())
            project.catalog = actual.catalog;
        if (actual.editorModules != project.linked.editorModules)
            throw std::runtime_error("Project editor bindings changed. Rebuild the editor");
        if (arguments.size() >= 2 && arguments.front() == "--cook")
        {
            fs::path scene, resources;
            for (std::size_t i = 2; i < arguments.size(); i += 2)
            {
                if (i + 1 == arguments.size())
                    throw std::invalid_argument("Missing cook path");
                if (arguments[i] == "--resources" && resources.empty())
                    resources = arguments[i + 1];
                else if (arguments[i] == "--scene" && scene.empty())
                    scene = arguments[i + 1];
                else
                    throw std::invalid_argument("Invalid cook option " + arguments[i]);
            }
            if (scene.empty() && project.standalone)
            {
                const auto directory = project.File(root).parent_path();
                const LevelFiles files{directory, directory / "Saved/Editor", project.level};
                const auto startup = files.Startup();
                if (startup != project.level || (fs::exists(directory / "Config/StartupLevel.ini")
                    && fs::is_regular_file(files.File(startup))))
                    scene = files.File(startup);
            }
            Cook(project, root, arguments[1], scene, resources);
            return 0;
        }
        const auto home = project.File(root).parent_path() / "Saved/Editor";
        const bool namedPackage = arguments.size() == 4 && arguments.front() == "--check-package" &&
            arguments[2] == "--level" && LevelFiles::Valid(arguments[3]);
        const bool package = namedPackage || (arguments.size() == 2 && arguments.front() == "--check-package");
        const bool creation = (arguments.size() == 2 || (arguments.size() == 3 && arguments.back() == "--capture"))
            && arguments.front() == "--check-creation";
        const bool verify = (arguments.size() == 2 || (arguments.size() == 4 && arguments[2] == "--scene"))
            && arguments.front() == "--check-editor";
        const bool unresolved = arguments.size() == 2 && arguments.front() == "--check-unresolved";
        const bool windowCheck = arguments.size() == 1 && arguments.front() == "--check-window";
        const bool captureGraph = arguments.size() == 3 && arguments[0] == "--graph" && arguments[1] == "--capture";
        const bool capturePackage = arguments.size() == 3 && arguments[0] == "--package" && arguments[1] == "--capture";
        const bool captureTools = arguments.size() == 3 && arguments[0] == "--tools" && arguments[1] == "--capture";
        const bool captureSplit = arguments.size() == 3 && arguments[0] == "--split" && arguments[1] == "--capture";
        const bool capture = capturePackage || captureGraph || captureTools || captureSplit
            || (arguments.size() == 2 && arguments.front() == "--capture");
        if (!arguments.empty() && !creation && !verify && !unresolved && !package && !windowCheck && !capture)
        {
            std::cout << "AceEditor (" << project.name << ") [[--graph|--package|--tools|--split] --capture FILE.bmp | "
                         "--check-editor NEW_DIRECTORY [--scene FILE] | --check-unresolved FILE | "
                         "--check-creation NEW_DIRECTORY [--capture] | --check-package NEW_DIRECTORY [--level NAME] | --check-window | "
                         "--cook FILE [--scene FILE] [--resources DIR]]\n";
            return arguments.size() == 1 && arguments.front() == "--help" ? 0 : 2;
        }
        constexpr int width = 1440, height = 900;
        if (verify || creation || unresolved || package || capture || windowCheck)
        {
            const auto folder = verify || creation || package ? fs::absolute(arguments[1])
                : Fresh(external.empty() ? root / "Engine/Saved/Editor" : home);
            if ((verify || creation || package) && !fs::create_directories(folder))
                throw std::runtime_error("Choose a new test directory");
            if (unresolved || (verify && arguments.size() == 4))
                fs::copy_file(arguments.back(), folder / (project.level + ".acescene"));
            std::optional<App::Window> window;
            if (windowCheck)
                window.emplace(L"Ace Editor check", width, height, false);
            RHI::Device device(window ? window->Handle() : nullptr, width, height);
            if (creation)
            {
                for (const bool reopened : {false, true})
                {
                    Workspace test(project, root, folder / "Saved/Editor", bin, device, nullptr, folder);
                    test.ExerciseCreation(reopened, arguments.size() == 3);
                    test.Close();
                }
                const auto materials = folder / "Materials";
                for (const bool reopened : {false, true})
                {
                    Workspace test(project, root, materials / "Saved/Editor", bin, device, nullptr, materials);
                    test.ExerciseMaterials(reopened, arguments.size() == 3);
                    test.Close();
                }
                const auto agents = folder / "Agents";
                for (const bool reopened : {false, true})
                {
                    Workspace test(project, root, agents / "Saved/Editor", bin, device, nullptr, agents);
                    test.ExerciseAI(reopened, arguments.size() == 3);
                    test.Close();
                }
                return 0;
            }
            {
                Workspace editor(project, root, folder, bin, device, nullptr,
                    verify || unresolved || (package && !namedPackage) ? folder / "TestProject" : fs::path{});
                if (unresolved)
                {
                    editor.Draw(width, height, 1);
                    editor.ExerciseUnresolved(arguments[1]);
                    return 0;
                }
                if (captureSplit)
                    editor.Execute(Action::SplitViews);
                if (captureGraph)
                    editor.InspectGraph();
                if (capturePackage)
                    editor.Execute(Action::ShowPackage);
                if (captureTools)
                    editor.Execute(Action::ShowTools);
                if (package)
                    editor.ExercisePackage(namedPackage ? arguments[3] : std::string{});
                editor.Draw(width, height, 1);
                if (capture)
                    device.CaptureBmp(arguments.back());
                if (verify)
                    editor.Exercise();
                if (windowCheck)
                {
                    if (!editor.Level().Selected().empty())
                        editor.ExercisePlay();
                    device.Present();
                    window->SetSize(1152, 720);
                    Require(window->Poll() && window->Width() == 1152, "hardware resize");
                    editor.Draw(window->Width(), window->Height(), window->DpiScale());
                    device.Present();
                    std::cout << "Editor presented on " << device.Adapter() << " at 1440x900 and 1152x720\n";
                }
            }
            if (verify && arguments.size() == 2)
            {
                const auto scratch = folder / "Named project";
                for (const bool reopened : {false, true})
                {
                    Workspace test(project, root, scratch / "Saved/Editor", bin, device, nullptr, scratch);
                    test.ExerciseLevels(reopened);
                    test.Close();
                }
                const auto shared = folder / "Class project";
                for (const bool reopened : {false, true})
                {
                    Workspace test(project, root, shared / "Saved/Editor", bin, device, nullptr, shared);
                    test.ExerciseClasses(reopened);
                    test.Close();
                }
            }
            if (verify)
            {
                Workspace reopened(project, root, folder, bin, device, nullptr, folder / "TestProject");
                Require(reopened.Swapped(), "docking layout did not survive restart");
                const auto saved = reopened.Level().Map().Encode();
                reopened.Execute(Action::Recover);
                Require(reopened.Level().Map().Encode() != saved && reopened.Level().Dirty(), "restart recovery");
                reopened.Execute(Action::Undo);
                Require(reopened.Level().Map().Encode() == saved && !reopened.Level().Dirty(), "undo recovery");
                reopened.Draw(width, height, 1);

                // Reopen the saved project with no catalog reachable. Its
                // previous cooked package must still supply the gallery.
                const auto offline = folder / "Offline";
                fs::create_directories(offline / "Games");
                Workspace cached(project, offline, folder, bin, device, nullptr, folder / "TestProject");
                Require(cached.Level().Map().Encode() == saved, "offline import lost edits");
                cached.Draw(width, height, 1);
                const auto cold = offline / "Empty";
                fs::create_directories(cold);
                fs::copy_file(folder / (project.level + ".acescene"), cold / (project.level + ".acescene"));
                Workspace missing(project, offline, cold, bin, device, nullptr, folder / "TestProject");
                Require(missing.Level().Map().Encode() == saved, "missing gallery blocked scene load");
                missing.Draw(width, height, 1);
            }
            return 0;
        }

        App::Window window(std::wstring(L"Ace Editor   /   ") + std::wstring(project.name.begin(), project.name.end()),
            width, height);
        RHI::Device device(window.Handle(), width, height);
        Workspace editor(project, root, home, bin, device, window.Handle());
        window.EnableFileDrops();
        using Clock = std::chrono::steady_clock;
        auto last = Clock::now();
        editor.Draw(window.Width(), window.Height(), window.DpiScale());
        for (;;)
        {
            if (!window.Poll())
            {
                if (!window.CloseRequested())
                {
                    editor.Close();
                    return 0;
                }
                if (editor.ConfirmClose())
                    break;
                window.CancelClose();
                continue;
            }
            const auto now = Clock::now();
            editor.DropFiles(window.TakeDroppedFiles());
            editor.Input(Render::Sample(window, std::chrono::duration<float>(now - last).count()));
            last = now;
            if (!window.Width() || !window.Height())
            {
                editor.DrawPlayWindow();
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }
            editor.Draw(window.Width(), window.Height(), window.DpiScale());
            device.Present();
            if (!window.Focused() && !editor.PanelsFocused())
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        editor.SaveSession();
        return 0;
    }
}
