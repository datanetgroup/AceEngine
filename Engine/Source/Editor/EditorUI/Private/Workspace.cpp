#include "Workspace.h"

#include <AssetTools/Cook.h>
#include <Core/Path.h>
#include <GraphRuntime/ActorEvents.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Publish(const fs::path& path, const std::string& data)
        {
            AssetTools::Publish(path, Assets::Bytes(data.begin(), data.end()));
        }

        void Open(const fs::path& executable, const std::wstring& arguments = {})
        {
            if (!fs::is_regular_file(executable))
                throw std::runtime_error("Build the target first. Missing " + executable.string());
            const auto code = ShellExecuteW(nullptr, L"open", executable.c_str(),
                arguments.empty() ? nullptr : arguments.c_str(), executable.parent_path().c_str(), SW_SHOWNORMAL);
            if (reinterpret_cast<std::intptr_t>(code) <= 32)
                throw std::runtime_error("Could not launch " + executable.string());
        }

        fs::path FindHub(const fs::path& root, const fs::path& bin)
        {
            if (fs::is_regular_file(root / "Ace.install"))
            {
                const auto installed = root / "Bin/AceHub.exe";
                return fs::is_regular_file(installed) ? installed : fs::path{};
            }
            if (!fs::is_regular_file(root / "Engine/Build/Distribution.json"))
                return {};
            const auto builds = root / "Engine/Binaries/Windows";
            for (const auto& path : {bin, builds / "windows-debug", builds / "windows-release",
                                     builds / "workshop-debug", builds / "workshop-release"})
                if (fs::is_regular_file(path / "AceHub.exe"))
                    return path / "AceHub.exe";
            return {};
        }

        std::string Lower(std::string text)
        {
            std::ranges::transform(text, text.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            return text;
        }

        void Position(Scene::Vec3& p, Id axis, float value)
        {
            if (axis == 0) p.x = value;
            if (axis == 1) p.y = value;
            if (axis == 2) p.z = value;
        }
    }

    Workspace::Workspace(const Project& bindings, const fs::path& base, fs::path storage, fs::path binary,
                         RHI::Device& device, void* owner, fs::path authoring)
        : project(bindings), root(base), folder(std::move(storage)), bin(std::move(binary)),
          scenePath(folder / (bindings.level + ".acescene")), recoveryPath(folder / (bindings.level + ".autosave.acescene")),
          configPath(folder / "Layout.ini"), hub(FindHub(root, bin)),
          projects(bindings.external.empty() ? ProjectsIn(root) : std::vector<std::string>{bindings.name}), target(device),
          surface(target, nullptr, 800, 600), secondary(target, nullptr, 0, 0), preview(target, nullptr, 144, 96),
          renderer(device), mainWindow(owner)
    {
        project.registerTypes(registry);
        const auto types = registry.Types();
        classes.actorEvents = std::ranges::find(types, Graph::ActorEvents::Type) != types.end();
        graph.ruleAsset = project.ruleAsset;
        graph.checkRule = project.checkRule;
        InitLevels(std::move(authoring));
        try { classes.library = ClassLibrary::Open(levels.files.project, registry); }
        catch (const std::exception& e)
        {
            classes.error = e.what();
            Log("Visual classes unavailable. " + classes.error);
        }
        try { created.library = AssetsUI::Definitions::Open(levels.files.project); }
        catch (const std::exception& e)
        {
            created.error = e.what();
            Log("Data, animation and AI assets unavailable. " + created.error);
        }
        browser.directory = levels.files.project / "Content/Assets";
        Reimport(true);
        LoadLevel();
        views[0].view.Set(project.camera);
        views[0].options.grid = project.grid;
        views[1].view.Set(project.camera);
        views[1].view.Axis(Render::AxisView::Top);
        views[1].options.grid = true;
        try { layout.Restore(configPath, views); }
        catch (const std::exception& e) { Log(e.what()); }
        InitPreferences();
        if (layout.page == Shelf::Tools && project.panels.empty())
            layout.ResumeShelf();
        if (savedError)
        {
            layout.Show(Pane::Output);
            layout.collapsed = false;
        }
        for (const auto& actor : document->Map().level.placements)
        {
            document->Select({actor.id});
            if (!document->Details().empty())
                break;
        }
        if (!document->Selected().empty())
            selectedAsset = document->Map().At(*document->Selected().begin()).prefab;
        commands = {{Action::Save, "Save scene  Ctrl+S"}, {Action::Validate, "Validate references"},
            {Action::Reimport, "Reimport gallery"}, {Action::Recover, "Recover autosave"}, {Action::NewPrefab, "Make prefab"},
            {Action::ShowDefaults, "Edit prefab defaults"}, {Action::Duplicate, "Duplicate  Ctrl+D"},
            {Action::Remove, "Delete selection"}, {Action::Play, "Play  F5"}, {Action::Simulate, "Simulate  F6"},
            {Action::PlayWindow, "Play in a new window    Shift+F5"}, {Action::Possess, "Possess selected actor or eject    F4"},
            {Action::Pause, "Pause or resume"}, {Action::Step, "Step one frame"}, {Action::Stop, "Stop  Esc"},
            {Action::Focus, "Frame selection  F"}, {Action::FrameAll, "Frame scene"}, {Action::SwitchDock, "Swap side panels"},
            {Action::Settings, "Preferences"}, {Action::ShowProjects, "Open project browser"},
            {Action::ResetLayout, "Reset layout"}, {Action::Grid, "Toggle grid"}, {Action::Wire, "Toggle wireframe"},
            {Action::Shadows, "Toggle shadows"}, {Action::Bounds, "Toggle bounds"}, {Action::Local, "World or local axes"}};
        commands.emplace_back(Action::ShowContent, "Show prefabs");
        commands.emplace_back(Action::ShowAssets, "Open Content Browser    Ctrl+B");
        commands.emplace_back(Action::ShowClasses, "Open visual classes");
        commands.emplace_back(Action::ShowActors, "Place actors    Ctrl+Shift+A");
        commands.emplace_back(Action::ShowLevels, "Open levels and world settings    Ctrl+O");
        commands.emplace_back(Action::NewLevel, "New level    Ctrl+N");
        commands.emplace_back(Action::SaveLevelAs, "Save level as    Ctrl+Shift+S");
        commands.emplace_back(Action::CopyLevel, "Duplicate level");
        commands.emplace_back(Action::SaveAll, "Save all open levels");
        commands.emplace_back(Action::ImportLevel, "Import existing .acescene");
        if (project.standalone)
            commands.emplace_back(Action::LaunchStartup, "Launch saved startup level");
        commands.emplace_back(Action::ImportAsset, "Import texture or model");
        commands.emplace_back(Action::ActorFilter, "Search World Outliner    Ctrl+F");
        commands.emplace_back(Action::FolderName, "Move actors to folder");
        commands.emplace_back(Action::GroupName, "Group or ungroup selected actors");
        commands.emplace_back(Action::RevealAll, "Show all hidden actors");
        commands.emplace_back(Action::UnlockAll, "Unlock all actors");
        commands.emplace_back(Action::DetailFilter, "Search Details");
        commands.emplace_back(Action::Parts, "Manage prefab components");
        commands.emplace_back(Action::ToggleMeshes, "Show meshes or prefabs in Content");
        commands.emplace_back(Action::ShowLog, "Show output log    Ctrl+L");
        commands.emplace_back(Action::SplitViews, "Toggle split view    Ctrl+Space");
        commands.emplace_back(Action::SurfaceSnap, "Toggle surface snapping for asset drops");
        commands.emplace_back(Action::FlySpeed, "Increase fly speed    +");
        commands.emplace_back(Action::Lighting, "Cycle lit, unlit and world normals");
        commands.emplace_back(Action::Settings, "Save or open a named layout");
        commands.emplace_back(Action::GraphTab, "Open AceGraph    Ctrl+G");
        if (!hub.empty())
            commands.emplace_back(Action::OpenHub, "Open Ace Hub");
        if (project.checkRule)
            commands.emplace_back(Action::ExportRule, "Export " + project.ruleFile);
        if (!project.panels.empty())
            commands.emplace_back(Action::ShowTools, "Open plugin tools");
        commands.emplace_back(Action::ShowPackage, "Package Windows game");
        if (project.standalone)
            commands.emplace_back(Action::Launch, "Launch standalone");
        if (project.use)
            commands.emplace_back(Action::Use, project.actionName);
        if (hasRecovery && !savedError)
        {
            layout.collapsed = false;
            layout.page = Shelf::Preferences;
            ListLayouts();
            Log("A newer autosave is available. Recover it in Preferences.");
        }
        if (!savedError)
            Log(levels.active + " opened. " + project.report(document->Editor()));
        Refresh();
    }

    void Workspace::LoadLevel()
    {
        if (fs::exists(scenePath))
        {
            try { document = std::make_unique<Document>(ReadScene(scenePath)); }
            catch (const std::exception& error)
            {
                savedError = true;
                layout.Show(Pane::Output);
                Log("Unresolved scene. Check enabled plugins and rebuild. " + std::string(error.what()));
            }
        }
        if (!document)
            document = std::make_unique<Document>(DefaultLevel());
        hasRecovery = fs::exists(recoveryPath) && (!fs::exists(scenePath)
            || fs::last_write_time(recoveryPath) > fs::last_write_time(scenePath));
    }

    void Workspace::Reimport(bool starting, AssetTools::Content* candidate)
    {
        const auto path = folder / "Gallery.acepack";
        AssetTools::Result result;
        AssetTools::Content content;
        bool imported = false;
        try
        {
            const auto base = *project.catalog.begin() == "Engine" ? root : project.File(root).parent_path();
            const auto catalog = AssetTools::ReadCatalog(base / project.catalog);
            if (!Within(browser.directory, browser.directory.parent_path().parent_path()))
                throw std::invalid_argument("Project content is outside the project folder");
            if (!candidate)
                content = AssetTools::Content::Open(browser.directory);
            const auto& library = candidate ? *candidate : content;
            result = AssetTools::Cook(catalog, folder / "Cache", folder / "Cache/Base.acepack");
            auto custom = library.Build(folder / "Cache/Assets");
            if (!custom.actions.empty())
            {
                result.package = Assets::Merge(std::move(result.package), std::move(custom.package));
                result.actions.insert(result.actions.end(), custom.actions.begin(), custom.actions.end());
            }
            for (const auto& [relative, source] : project.packs)
            {
                if (source.extension() == ".acecatalog")
                {
                    auto plugin = AssetTools::Cook(AssetTools::ReadCatalog(source), folder / "Cache", folder / "Cache" / relative);
                    result.package = Assets::Merge(std::move(result.package), std::move(plugin.package));
                    result.actions.insert(result.actions.end(), plugin.actions.begin(), plugin.actions.end());
                }
                else
                    result.package = Assets::Merge(std::move(result.package), Assets::Load(source));
            }
            imported = true;
        }
        catch (const std::exception& e)
        {
            // A failed manual import must leave the live resources intact.
            if (!starting)
                throw;
            Log(e.what());
            layout.Show(Pane::Output);
            knownMeshes = project.meshes;
            try
            {
                result.package = Assets::Load(path);
                Log("Using the last successful gallery import.");
            }
            catch (const std::exception& missing)
            {
                Log(missing.what());
                Log("Gallery unavailable. Restore its sources and reopen the editor.");
                return;
            }
        }
        Render::Renderer fresh(target);
        Render::Library next;
        next.Load(fresh, target, result.package);
        if (imported)
        {
            if (candidate)
                candidate->Save();
            else
            {
                // Reloading the index can replace other tabs' sources outside this session.
                browser.tabs.clear();
                assetView = {};
            }
            browser.library = std::move(candidate ? *candidate : content);
            browser.available = true;
            if (!browser.library.Entries().contains(browser.selected))
                browser.selected = 0;
            if (!browser.library.Folders().contains(browser.location))
                browser.location.clear();
            try
            {
                if (fs::exists(path))
                {
                    std::ifstream existing(path, std::ios::binary);
                    char magic[4]{};
                    if (!existing.read(magic, 4) || std::string_view(magic, 4) != "ACEA")
                        throw std::invalid_argument("Unrecognized Gallery.acepack");
                }
                AssetTools::Publish(path, Assets::Encode(result.package));
            }
            catch (const std::exception& e) { Log("Cannot update offline cache. " + std::string(e.what())); }
            const auto rebuilt = std::ranges::count(result.actions, true, &AssetTools::Action::rebuilt);
            Log("Asset import complete. " + std::to_string(rebuilt) + " rebuilt.");
        }
        browser.images.clear();
        for (const auto& texture : result.package.textures)
            if (browser.library.Entries().contains(texture.id))
                browser.images.emplace(texture.id, TextureImage(texture));
        renderer = std::move(fresh);
        gallery = std::move(next);
        knownMeshes = project.meshes;
        galleryModels.clear();
        for (const auto& model : result.package.models)
        {
            knownMeshes.insert(model.id);
            if (!browser.library.Entries().contains(model.id))
                galleryModels.insert(model.id);
        }
        if (assetView.id)
        {
            if (browser.library.Entries().contains(assetView.id))
                assetView.Load(browser.library.At(assetView.id), result.package);
            else
                assetView = {};
        }
        thumbnails.clear();
        meshThumbnails.clear();
        dirtyItems = true;
    }

    void Workspace::Log(std::string message)
    {
        if (output.size() == 100)
            output.pop_front();
        output.push_back(message);
        logScroll = 0;
        notice = std::move(message);
        noticeUntil = Clock::now() + std::chrono::seconds(4);
    }

    void Workspace::Refresh(bool assets)
    {
        outlineDirty = true;
        if (assets)
        {
            thumbnails.clear();
            meshThumbnails.clear();
            classes.images.clear();
        }
        if (dirtyItems || Playing())
        {
            items = classes.active ? ClassItems() : EditorItems(document->World());
            if (!Playing() && !classes.active)
                for (auto& item : items)
                {
                    const auto& info = document->Map().Info(item.id);
                    item.hidden = item.hidden || info.hidden;
                    item.selectable = item.selectable && !info.locked;
                }
            status = classes.active ? std::to_string(document->Map().library.at(1).components.size()) +
                " components" : project.report(document->World());
            dirtyItems = false;
        }
        fields = document->Details(defaults, true);
        inspector.variables.clear();
        if (!Playing() && !defaults && !classes.active && document->Selected().size() == 1)
        {
            const auto prefab = document->Map().At(*document->Selected().begin()).prefab;
            if (document->Map().classes.contains(prefab))
                inspector.variables = document->Script(prefab).variables;
        }
        inspector.tint.reset();
        inspector.mesh.reset();
        if (document->Selected().size() != 1 || (!defaults && !classes.active) || Playing())
        {
            inspector.parts = false;
            inspector.component = 0;
        }
        for (auto& v : views)
        {
            v.options.selected = Playing() ? Selection{} : document->Selected();
            v.options.sun = document->Map().settings.sun;
            v.options.intensity = document->Map().settings.intensity;
        }
        if (classes.active)
            SelectClassPart(inspector.component);
    }

    void Workspace::AfterEdit()
    {
        if (graphOpen)
        {
            if (document->Selected().size() == 1 && *document->Selected().begin() == graph.actor)
                graph.Sync(*document);
            else
                graphOpen = false;
        }
        dirtyItems = true;
        autoAt = Clock::now() + std::chrono::seconds(preferences.interval);
        pendingRevision = document->Revision();
        Log(document->LastEdit());
        Refresh(true);
    }

    void Workspace::Select(Selection ids)
    {
        if (Playing() || classes.active)
            return;
        if (ids != document->Selected())
            defaults = false;
        document->Select(std::move(ids));
        if (!document->Selected().empty())
            selectedAsset = document->Map().At(*document->Selected().begin()).prefab;
        detailScroll = 0;
        Refresh();
    }

    std::vector<Render::Item> Workspace::Preview(Id id) const
    {
        Scene::World world(Scene::Mode::Edit);
        const auto& prefab = document->Map().library.at(id);
        world.Mount({1, {{1, 0, 0, {}, prefab.components}}});
        return EditorItems(world);
    }

    void Workspace::Snapshot(const fs::path& path) const
    {
        project.CheckClient(document->Map());
        Publish(path, document->Cook(&created.library).Encode());
    }

    void Workspace::Standalone()
    {
        if (!project.standalone || Playing())
            return;
        const auto issues = document->Validate(knownMeshes);
        if (!issues.empty())
            throw std::runtime_error(issues.front());
        const auto path = folder / "Standalone.acescene";
        Snapshot(path);
        Open(bin / "AceLauncher.exe", L"--scene \"" + path.wstring() + L"\"");
        Log("Standalone launched from the current edits.");
    }

    void Workspace::LaunchStartup()
    {
        if (!project.standalone || Playing())
            return;
        const auto path = folder / "Startup.acescene";
        Publish(path, StartupData());
        Open(bin / "AceLauncher.exe", L"--scene \"" + path.wstring() + L"\"");
        Log("Launched saved startup level " + levels.startup);
    }

    void Workspace::SaveThumbnail()
    {
        // A preview is derived from the edit world. Never include a selected
        // object outline, a transform handle or changes made during play.
        if (Playing())
            return;
        const auto temporary = folder / ("Thumbnail-" + std::to_string(Clock::now().time_since_epoch().count()) + ".bmp");
        try
        {
            RHI::Device image(target, nullptr, 400, 200);
            auto camera = View().view;
            camera.Resize(400, 200);
            Render::Options options;
            options.shadows = View().options.shadows;
            options.sun = document->Map().settings.sun;
            options.intensity = document->Map().settings.intensity;
            renderer.Draw(image, camera, items, options);
            image.CaptureBmp(temporary);
            if (!MoveFileExW(temporary.c_str(), (folder / "Thumbnail.bmp").c_str(), MOVEFILE_REPLACE_EXISTING))
            {
                std::error_code ec;
                fs::remove(temporary, ec);
                throw std::runtime_error("Cannot update the project thumbnail.");
            }
        }
        catch (const std::exception& e) { Log("Thumbnail skipped. " + std::string(e.what())); }
    }

    void Workspace::SwitchProject(std::size_t index)
    {
        const auto& name = projects.at(index);
        if (name == project.name)
        {
            layout.Show(Pane::Content);
            return;
        }
        const auto binaries = root / "Engine/Binaries/Windows";
        for (const auto* config : {"Debug", "Release"})
        {
            const auto build = binaries / "AceBuild" / name / config;
            for (const auto* path : {"Native/Editor/AceEditor.exe", "Native/AceEditor.exe", "AceEditor.exe"})
                if (fs::is_regular_file(build / path))
                {
                    Open(build / path);
                    return;
                }
        }
        for (const auto& entry : fs::directory_iterator(binaries))
        {
            const auto dir = entry.path();
            const auto file = dir / "AceEditor.exe";
            if (!fs::is_regular_file(file))
                continue;
            const auto cache = root / "Engine/Intermediate/Build" / dir.filename() / "CMakeCache.txt";
            std::ifstream input(cache);
            for (std::string line; std::getline(input, line);)
                if (line == "ACE_PROJECT:STRING=" + name || line == "ACE_PROJECT:UNINITIALIZED=" + name)
                {
                    Open(file);
                    return;
                }
        }
        throw std::runtime_error("Build the other project with AceBuild build --project " + name);
    }

    void Workspace::Report()
    {
        graphOpen = false;
        layout.Show(Pane::Output);
        layout.collapsed = false;
        auto errors = document->Validate(knownMeshes);
        try
        {
            project.CheckClient(document->Map());
            const auto cooked = document->Cook(&created.library);
            if (project.checkRule)
                project.checkRule(cooked.scripts.at(project.ruleAsset));
        }
        catch (const std::exception& e) { errors.push_back(e.what()); }
        for (const auto& message : errors)
            Log(message);
        Log("Validation complete. " + std::to_string(errors.size()) + " issues. " + status);
    }

    std::vector<std::pair<Action, std::string>> Workspace::FindCommands() const
    {
        std::vector<std::pair<Action, std::string>> found;
        for (const auto& [action, title] : commands)
        {
            auto label = preferences.Hint(action, title);
            if (label.find("Ctrl+") == label.npos)
                if (const auto key = preferences.KeyName(action); !key.empty())
                    label += "    " + key;
            if (Lower(label).find(Lower(query)) != std::string::npos)
                found.emplace_back(action, std::move(label));
        }
        return found;
    }

    bool Workspace::Editing(Action action, Id value) const
    {
        return typing && typing->action == action && typing->value == value;
    }

    void Workspace::Begin(Button field, std::string initial)
    {
        typing = std::move(field);
        canvasFocus = false;
        replaceText = true;
        text = std::move(initial);
    }

    void Workspace::Commit()
    {
        if (!typing)
            return;
        const auto field = *typing;
        typing.reset();
        const auto previous = document->Revision();
        if (field.action >= Action::MatOpen && field.action < Action::EndMaterial)
        {
            MaterialCommit(field.action, field.value);
            return;
        }
        if (field.action >= Action::AddAsset && field.action < Action::EndCreated)
        {
            CreatedCommit(field.action, field.value);
            return;
        }
        if (field.action >= Action::ShowClasses && field.action <= Action::ClassRecover)
        {
            ClassCommit(field.action, field.value);
            return;
        }
        if (field.action == Action::RecoveryTime || field.action == Action::OrbitSpeed)
        {
            PreferenceCommit(field.action);
            return;
        }
        if (field.action >= Action::ShowLevels && field.action <= Action::ResetWorld)
        {
            LevelCommit(field.action);
            return;
        }
        if (field.action >= Action::ShowAssets && field.action <= Action::ConfirmDelete)
        {
            BrowserCommit(field.action);
            return;
        }
        if (field.action >= Action::GraphTab)
        {
            CommitGraph(field);
            if (document->Revision() != previous)
                AfterEdit();
            return;
        }
        switch (field.action)
        {
        case Action::Property:
        {
            const auto& info = fields.at(field.value);
            document->Set(info.component, info.field.id, Reflect::Parse(info.value, text), defaults);
            break;
        }
        case Action::Rename: document->Rename(text); break;
        case Action::FolderName:
            document->MoveToFolder(text);
            outliner.closed.clear();
            actorScroll = 0;
            break;
        case Action::GroupName: document->Group(text); break;
        case Action::HexColor: SetHex(); break;
        case Action::Axis:
        {
            std::map<Id, Scene::Transform> poses;
            const float value = std::get<float>(Reflect::Parse(0.f, text));
            for (auto id : document->Selected())
            {
                auto pose = document->Editor().Global(document->Editor().Find(id));
                Position(pose.position, field.value, value);
                poses[id] = pose;
            }
            document->Move(poses);
            break;
        }
        case Action::SetTarget:
        {
            std::size_t pos{};
            const auto targetId = std::stoull(text, &pos);
            if (pos != text.size() || text.starts_with('-'))
                throw std::invalid_argument("Enter a nonnegative actor ID");
            document->Link(targetId);
            break;
        }
        case Action::LayoutName:
            layoutName = text;
            break;
        case Action::ActorSpacing: SetActorSpacing(); break;
        case Action::Search:
        {
            const auto choices = FindCommands();
            if (!choices.empty())
                Execute(choices[std::min<std::size_t>(std::size_t(commandScroll), choices.size() - 1)].first);
            return;
        }
        default: break;
        }
        if (document->Revision() != previous)
            AfterEdit();
    }

    void Workspace::Execute(Action action, Id value)
    {
        if (action >= Action::MatOpen && action < Action::EndMaterial)
        {
            MaterialAction(action, value);
            return;
        }
        if (action >= Action::AddAsset && action < Action::EndCreated)
        {
            CreatedAction(action, value);
            return;
        }
        if (action >= Action::ShowClasses && action <= Action::ClassRecover)
        {
            ClassAction(action, value);
            return;
        }
        if (classes.active && !AllowClassAction(action, value))
            return;
        const auto previous = document->Revision();
        auto& port = View();
        if (action == Action::AutoSave || (action >= Action::PreferenceTab && action <= Action::ResetShortcut))
        {
            PreferenceAction(action, value);
            return;
        }
        if (action >= Action::ShowLevels && action <= Action::ResetWorld)
        {
            LevelAction(action, value);
            return;
        }
        if (action >= Action::ShowActors && action <= Action::PlaceRow)
        {
            ActorChoice(action, value);
            if (document->Revision() != previous)
                AfterEdit();
            return;
        }
        if (action >= Action::ShowAssets && action <= Action::ConfirmDelete)
        {
            Browse(action, value);
            if (document->Revision() != previous)
                AfterEdit();
            return;
        }
        if (action >= Action::DetailFilter && action <= Action::RemovePart)
        {
            DetailAction(action, value);
            if (document->Revision() != previous)
                AfterEdit();
            return;
        }
        if (action >= Action::GraphTab)
        {
            GraphAction(action, value);
            if (document->Revision() != previous)
                AfterEdit();
            return;
        }
        const auto show = [&](Shelf page) {
            graphOpen = false;
            layout.collapsed = false;
            layout.page = page;
        };
        switch (action)
        {
        case Action::Save:
            if (savedError)
                throw std::runtime_error("Original scene failed to load. Resolve it before saving.");
            if (!document->Validate(knownMeshes).empty())
            {
                Report();
                return;
            }
            SaveLevel();
            break;
        case Action::Undo: document->Undo(); defaults = false; break;
        case Action::Redo: document->Redo(); defaults = false; break;
        case Action::Play: Play(Mode::Play); break;
        case Action::PlayWindow: Play(Mode::Play, true); break;
        case Action::Possess: Possess(); break;
        case Action::Simulate: Play(Mode::Simulate); break;
        case Action::Pause: document->Pause(); break;
        case Action::Step:
            document->Step(play ? play->controlled : Scene::Handle{});
            if (Playing() && document->Scripts().Busy() && !document->Scripts().Paused())
                DebugGraph(false);
            break;
        case Action::Stop: StopPlay(); break;
        case Action::Launch: Standalone(); break;
        case Action::ExportRule:
            if (project.checkRule && !Playing())
            {
                const auto source = document->Script(project.ruleAsset);
                const auto data = Graph::Compile(source, document->Map(), project.ruleAsset).Encode();
                project.checkRule(data);
                Publish(folder / project.ruleFile, data);
                Log("Exported " + project.ruleFile + " to Saved/Editor.");
            }
            break;
        case Action::Search:
            show(Shelf::Commands);
            query.clear();
            commandScroll = 0;
            Begin({{}, action, 0, {}}, query);
            break;
        case Action::ActorFilter:
        case Action::FolderName:
        case Action::GroupName:
        case Action::FoldActor:
        case Action::FoldFolder:
        case Action::SceneRoot:
        case Action::ToggleHidden:
        case Action::ToggleLock:
        case Action::RevealAll:
        case Action::UnlockAll:
        case Action::Select:
            OutlineAction(action, value);
            break;
        case Action::AssetFilter: Begin({{}, action, 0, {}}, assetFilter); break;
        case Action::Settings:
            show(Shelf::Preferences);
            preferencePage = 0;
            preferenceStatus.clear();
            ListLayouts();
            break;
        case Action::LayoutName: Begin({{}, action, 0, {}}, layoutName); break;
        case Action::SaveLayout:
        case Action::LoadLayout:
        case Action::CycleLayout: NamedLayout(action, value); break;
        case Action::FloatPane: Float(Pane(value)); break;
        case Action::DockPane: layout.Move(Pane(value), Home(Pane(value))); break;
        case Action::DockHead: layout.Show(Pane(value)); break;
        case Action::Validate: Report(); break;
        case Action::Recover:
            document->Recover(ReadScene(recoveryPath));
            defaults = false;
            hasRecovery = false;
            break;
        case Action::ShowPackage: show(Shelf::Package); break;
        case Action::ShowTools:
            if (project.panels.empty())
                throw std::runtime_error("No plugin panels registered");
            show(Shelf::Tools);
            break;
        case Action::NextPanel:
            activePanel = (activePanel + 1) % project.panels.size();
            break;
        case Action::ApplyPanel:
            if (!Playing() && !savedError)
                project.panels.at(activePanel).apply(*document, project.File(root).parent_path(), registry);
            break;
        case Action::Profile:
            if (!stage.process)
                stage.shipping = value != 0;
            break;
        case Action::Package: StartPackage(); break;
        case Action::RunPackage:
            if (stage.ready)
                Open(stage.directory / "Game/AceLauncher.exe");
            break;
        case Action::ShowPackageFiles:
            if (!stage.directory.empty())
            {
                const auto directory = stage.ready ? stage.directory : stage.directory.parent_path();
                if (reinterpret_cast<std::intptr_t>(ShellExecuteW(nullptr, L"open", directory.c_str(),
                    nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                    throw std::runtime_error("Cannot show build folder");
            }
            break;
        case Action::ShowProjects: show(Shelf::Projects); break;
        case Action::OpenHub:
            Open(hub, L"\"" + project.File(root).wstring() + L"\"");
            break;
        case Action::OpenProject: SwitchProject(value); break;
        case Action::ShowContent: graphOpen = false; inspector.meshes = false; inspector.mesh.reset(); layout.Show(Pane::Content); break;
        case Action::ShowLog: graphOpen = false; layout.Show(Pane::Output); break;
        case Action::ShowInstance: defaults = false; Refresh(); break;
        case Action::ShowDefaults: defaults = true; Refresh(); break;
        case Action::Duplicate: document->Duplicate(); break;
        case Action::Remove: document->Remove(); defaults = false; break;
        case Action::NewPrefab:
        {
            const auto& selection = document->Selected();
            if (selection.size() != 1)
                throw std::invalid_argument("Select one actor to make a prefab");
            selectedAsset = document->MakePrefab(document->Map().Name(*selection.begin()) + " variant");
            defaults = true;
            inspector.meshes = false;
            assetFilter.clear();
            assetScroll = int(document->Map().library.size()) - 1;
            graphOpen = false;
            layout.Show(Pane::Content);
            break;
        }
        case Action::Place:
        {
            if (!selectedAsset && !value)
                return;
            selectedAsset = value ? value : selectedAsset;
            const auto p = port.view.State().pivot;
            document->Place(selectedAsset, Scene::Transform::Local({p.x, 0, p.z}));
            defaults = false;
            break;
        }
        case Action::Rename:
            Begin({{}, action, 0, {}}, document->Map().Name(value));
            break;
        case Action::Use:
            if (Playing() && !document->Paused() && project.use)
            {
                if (document->Scripts().Busy())
                    throw std::logic_error("Continue the current event with F11");
                if (play->controlled && document->World().Alive(play->controlled))
                    project.use(document->World(), {play->controlled.actor}, document->Scripts());
                else
                    project.use(document->World(), document->Selected(), document->Scripts());
                DebugGraph(false);
            }
            break;
        case Action::SetTarget: Begin({{}, action, value, {}}, std::to_string(value)); break;
        case Action::Follow: Select({value}); break;
        case Action::Inspect: selectedAsset = value; break;
        case Action::Property:
        {
            const auto& info = fields.at(value);
            if (std::holds_alternative<bool>(info.value))
                document->Set(info.component, info.field.id, !std::get<bool>(info.value), defaults);
            else
                Begin({{}, action, value, {}}, Reflect::Format(info.value));
            break;
        }
        case Action::Reset:
        {
            const auto& info = fields.at(value);
            document->Reset(info.component, info.field.id, defaults);
            break;
        }
        case Action::Axis:
        {
            const auto pose = document->Editor().Global(document->Editor().Find(*document->Selected().begin()));
            const auto p = pose.position;
            Begin({{}, action, value, {}}, Reflect::Format(value == 0 ? p.x : value == 1 ? p.y : p.z));
            break;
        }
        case Action::Tool: port.gizmo.tool = Render::Tool(value); break;
        case Action::Grid: port.options.grid = !port.options.grid; break;
        case Action::Snap: port.gizmo.snapping = !port.gizmo.snapping; break;
        case Action::Local: port.gizmo.local = !port.gizmo.local; break;
        case Action::FrameAll: Select({}); [[fallthrough]];
        case Action::Focus:
        {
            const std::array keys{App::Event{App::Input::Key, 0, 0, 'F'}};
            port.Update(renderer, items, {true, false, false, 0, {}, {}, keys});
            break;
        }
        case Action::Camera: graphOpen = false; Activate(unsigned(value)); break;
        case Action::Projection: CycleProjection(unsigned(value)); break;
        case Action::SplitViews: graphOpen = false; layout.splitViews = !layout.splitViews; break;
        case Action::SurfaceSnap: layout.surfaceSnap = !layout.surfaceSnap; break;
        case Action::FlySpeed: ChangeSpeed(value != 0); break;
        case Action::Lighting:
            if (port.options.worldNormals)
                port.options.worldNormals = false;
            else if (port.options.unlit)
            {
                port.options.unlit = false;
                port.options.worldNormals = true;
            }
            else
                port.options.unlit = true;
            break;
        case Action::Wire: port.options.wireframe = !port.options.wireframe; break;
        case Action::Shadows: port.options.shadows = !port.options.shadows; break;
        case Action::Bounds: port.options.bounds = !port.options.bounds; break;
        case Action::SwitchDock: layout.SwapSides(); break;
        case Action::ShelfToggle: layout.collapsed = !layout.collapsed; break;

        case Action::ResetLayout: ApplyLayout({}); break;
        case Action::Reimport: Reimport(); Refresh(); break;
        case Action::Clear: output.clear(); break;
        default: return;
        }
        if (previous != document->Revision())
            AfterEdit();
    }

}
