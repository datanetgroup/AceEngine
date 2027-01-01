#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        std::optional<fs::file_time_type> Stamp(const fs::path& path)
        {
            if (!fs::exists(path))
                return {};
            if (!fs::is_regular_file(path) || fs::is_symlink(path))
                throw std::invalid_argument("Invalid scene file " + path.filename().string());
            return fs::last_write_time(path);
        }

        bool Newer(const fs::path& path, const std::optional<fs::file_time_type>& saved)
        {
            return Stamp(path) > saved;
        }

        fs::path ChooseLevel(void* owner)
        {
            std::wstring name(32768, L'\0');
            OPENFILENAMEW dialog{};
            dialog.lStructSize = sizeof(dialog);
            dialog.hwndOwner = static_cast<HWND>(owner);
            dialog.lpstrTitle = L"Copy an existing scene into this project";
            dialog.lpstrFilter = L"Ace scenes\0*.acescene\0\0";
            dialog.lpstrFile = name.data();
            dialog.nMaxFile = static_cast<DWORD>(name.size());
            dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            if (GetOpenFileNameW(&dialog))
                return name.c_str();
            if (CommDlgExtendedError())
                throw std::runtime_error("Cannot open level chooser");
            return {};
        }
    }

    void Workspace::InitLevels(fs::path authoring)
    {
        if (authoring.empty())
            authoring = project.File(root).parent_path();
        auto& files = levels.files;
        files = {std::move(authoring), folder, project.level};
        levels.startup = levels.active = project.level;
        try
        {
            levels.startup = files.Startup();
            const auto open = fs::exists(files.project / "Config/StartupLevel.ini") ? levels.startup : files.Last();
            if (open != project.level && !fs::is_regular_file(files.File(open)))
                throw std::invalid_argument("Startup level unavailable. Choose a level under Levels.");
            levels.active = open;
            levels.names = files.Names();
        }
        catch (const std::exception& e) { Log(e.what()); }
        levels.tabs.push_back(levels.active);
        scenePath = files.File(levels.active);
        recoveryPath = files.Recovery(levels.active);
        levels.stamp = Stamp(scenePath);
    }

    Scene::Map Workspace::ReadScene(const fs::path& path) const
    {
        auto scene = Scene::Map::Load(path, registry);
        classes.library.Resolve(scene);
        return scene;
    }

    Scene::Map Workspace::DefaultLevel() const
    {
        auto initial = project.initial(project.File(root).parent_path(), registry);
        for (const auto id : galleryModels)
            AddModel(initial, id);
        return initial;
    }

    void Workspace::SaveLevel()
    {
        if (savedError || Playing())
            throw std::runtime_error("Resolve loading errors and stop play before saving");
        if (const auto issues = document->Validate(knownMeshes); !issues.empty())
            throw std::runtime_error(issues.front());
        if (levels.files.File(levels.active) != scenePath || Stamp(scenePath) != levels.stamp)
            throw std::runtime_error("Scene changed on disk. Save As to preserve both versions.");
        document->Save(scenePath);
        levels.stamp = Stamp(scenePath);
        hasRecovery = false;
        Log("Saved " + scenePath.filename().string());
        SaveThumbnail();
    }

    void Workspace::SaveAll()
    {
        // Catch stale and missing inputs before writing any of the tabs.
        for (const auto& [name, tab] : levels.inactive)
        {
            if (!tab.doc->Dirty())
                continue;
            if (tab.unresolved || Stamp(levels.files.File(name)) != tab.stamp)
                throw std::runtime_error("Cannot overwrite " + name + ". Switch to that level and use Save As.");
            if (const auto issues = tab.doc->Validate(knownMeshes); !issues.empty())
                throw std::runtime_error(name + " - " + issues.front());
        }
        if (document->Dirty())
            SaveLevel();
        for (auto& [name, tab] : levels.inactive)
        {
            if (!tab.doc->Dirty())
                continue;
            const auto path = levels.files.File(name);
            tab.doc->Save(path);
            tab.stamp = Stamp(path);
            tab.recovery = false;
        }
        Log("All open levels saved");
    }

    bool Workspace::ConfirmClose()
    {
        try
        {
            LeaveField();
            if (surfaceEditor.doc && !CloseMaterial())
                return false;
            if (classes.active && !CloseClass())
                return false;
        }
        catch (const std::exception& e)
        {
            Log(e.what());
            return false;
        }
        std::string names;
        const auto append = [&](const std::string& name, const Document& doc) {
            if (doc.Dirty())
                names += "\n    " + name;
        };
        append(levels.active, *document);
        for (const auto& [name, tab] : levels.inactive)
            append(name, *tab.doc);
        if (names.empty())
            return PrepareClose(false);
        std::wstring message = L"Save changes before closing?\n";
        message.append(names.begin(), names.end());
        message += layout.autosave ? L"\n\nNo keeps recovery copies only." :
            L"\n\nRecovery is off. No closes without saving these changes.";
        const auto answer = MessageBoxW(static_cast<HWND>(mainWindow), message.c_str(),
            L"Ace Editor", MB_YESNOCANCEL | MB_ICONQUESTION);
        return (answer == IDYES || answer == IDNO) && PrepareClose(answer == IDYES);
    }

    bool Workspace::PrepareClose(bool save)
    {
        try
        {
            if (Playing())
                Execute(Action::Stop);
            if (save)
                SaveAll();
            else
                WriteRecovery();
            return true;
        }
        catch (const std::exception& e)
        {
            Log(e.what());
            layout.Show(Pane::Output);
            return false;
        }
    }

    void Workspace::WriteRecovery() const
    {
        if (!layout.autosave)
            return;
        if (!savedError && document->Dirty())
            document->Autosave(recoveryPath);
        for (const auto& [name, tab] : levels.inactive)
            if (!tab.unresolved && tab.doc->Dirty())
                tab.doc->Autosave(levels.files.Recovery(name));
    }

    std::string Workspace::StartupData() const
    {
        const auto name = levels.files.Startup();
        const auto path = levels.files.File(name);
        const Document saved(name == project.level && !fs::exists(path) ? DefaultLevel() : ReadScene(path));
        if (const auto issues = saved.Validate(knownMeshes); !issues.empty())
            throw std::runtime_error(issues.front());
        project.CheckClient(saved.Map());
        return saved.Cook(&created.library).Encode();
    }

    void Workspace::RequestLevel(std::string name, bool create)
    {
        if (Playing())
            throw std::logic_error("Stop play before switching levels");
        if (create)
            levels.files.RequireNew(name);
        if (name == levels.active)
            return;
        if (document->Dirty() && !savedError)
        {
            levels.pending = std::move(name);
            levels.create = create;
            layout.page = Shelf::Levels;
            layout.collapsed = false;
            return;
        }
        OpenLevel(name, create);
    }

    void Workspace::OpenLevel(const std::string& name, bool create)
    {
        // Resolve the new document completely before retiring the current one.
        const auto path = levels.files.File(name);
        const auto recovery = levels.files.Recovery(name);
        LevelTab next;
        const auto it = levels.inactive.find(name);
        if (it == levels.inactive.end())
        {
            if (create)
            {
                levels.files.RequireNew(name);
                Scene::Map blank;
                blank.level.id = 1;
                next.doc = std::make_unique<Document>(std::move(blank));
                next.doc->Save(path);
            }
            else
                next.doc = std::make_unique<Document>(name == project.level && !fs::exists(path)
                    ? DefaultLevel() : ReadScene(path));
            next.stamp = Stamp(path);
            next.recovery = Newer(recovery, next.stamp);
        }
        if (!savedError && document->Dirty() && layout.autosave)
            document->Autosave(recoveryPath);
        if (it == levels.inactive.end())
            levels.tabs.push_back(name);
        else
        {
            next = std::move(it->second);
            levels.inactive.erase(it);
        }
        levels.inactive.emplace(levels.active, LevelTab{std::move(document), levels.stamp, savedError, hasRecovery});
        document = std::move(next.doc);
        levels.stamp = next.stamp;
        savedError = next.unresolved;
        hasRecovery = next.recovery;
        scenePath = path;
        recoveryPath = recovery;
        levels.active = name;
        levels.pending.clear();
        levels.offset = int(std::ranges::find(levels.tabs, name) - levels.tabs.begin());
        levels.names = levels.files.Names();
        graphOpen = defaults = false;
        graph = {};
        graph.ruleAsset = project.ruleAsset;
        graph.checkRule = project.checkRule;
        inspector = {};
        outliner = {};
        actorFilter.clear();
        actorScroll = detailScroll = assetScroll = 0;
        pendingRevision = 0;
        selectedAsset = document->Selected().empty() ? 0 : document->Map().At(*document->Selected().begin()).prefab;
        for (auto& view : views)
            view.Cancel(items);
        dirtyItems = true;
        Refresh(true);
        if (browser.selected)
            InspectAsset(browser.selected);
        Log("Opened " + name + (hasRecovery ? ". A newer autosave is available." : ""));
    }

    void Workspace::LevelCopy(const std::string& name, const Scene::Map& map)
    {
        levels.files.RequireNew(name);
        Document copy(map);
        if (const auto issues = copy.Validate(knownMeshes); !issues.empty())
            throw std::invalid_argument("Cannot copy this level. " + issues.front());
        copy.Save(levels.files.File(name));
        levels.names = levels.files.Names();
        Log("Created a separate copy in Content/Levels/" + name + ".acescene");
    }

    void Workspace::LevelAction(Action action, Id value)
    {
        if (Playing())
            throw std::logic_error("Stop play before editing levels");
        graphOpen = false;
        layout.page = Shelf::Levels;
        layout.collapsed = false;
        const auto begin = [&](const std::string& initial) { Begin({{}, action, 0, {}}, initial); };
        switch (action)
        {
        case Action::ShowLevels:
            levels.names = levels.files.Names();
            break;
        case Action::OpenLevel: RequestLevel(levels.names.at(value)); break;
        case Action::SaveAll: SaveAll(); break;
        case Action::SwitchLevel: RequestLevel(levels.tabs.at(value)); break;
        case Action::NewLevel: begin("New level"); break;
        case Action::CopyLevel:
        case Action::SaveLevelAs:
            if (savedError)
                throw std::runtime_error("Resolve the current scene before saving a copy");
            begin(levels.active + " copy");
            break;
        case Action::ImportLevel:
        {
            const auto source = ChooseLevel(mainWindow);
            if (source.empty())
                break;
            const auto name = source.stem().string();
            const auto map = ReadScene(source);
            LevelCopy(name, map);
            RequestLevel(name);
            break;
        }
        case Action::CancelSwitch: levels.pending.clear(); break;
        case Action::SaveSwitch:
        case Action::KeepSwitch:
        {
            const auto name = levels.pending;
            if (name.empty())
                return;
            if (action == Action::SaveSwitch)
                SaveLevel();
            OpenLevel(name, levels.create);
            break;
        }
        case Action::CloseLevel:
        {
            const auto name = levels.tabs.at(value);
            if (levels.tabs.size() <= 1)
                return;
            const auto& doc = name == levels.active ? *document : *levels.inactive.at(name).doc;
            if (doc.Dirty())
                throw std::invalid_argument("Save the level before closing its tab");
            if (name == levels.active)
                OpenLevel(levels.tabs[value ? 0 : 1], false);
            levels.inactive.erase(name);
            std::erase(levels.tabs, name);
            break;
        }
        case Action::StartupLevel:
            if (savedError || document->Dirty())
                throw std::invalid_argument("Save the level before making it the startup level");
            levels.files.Startup(levels.active);
            levels.startup = levels.active;
            Log("Startup level set to " + levels.startup);
            break;
        case Action::LaunchStartup: LaunchStartup(); break;
        case Action::WorldSun: begin(Reflect::Format(document->Map().settings.intensity)); break;
        case Action::RotateSun:
        case Action::ResetWorld:
        {
            auto settings = document->Map().settings;
            if (action == Action::ResetWorld)
                settings = {};
            else
            {
                const auto sun = settings.sun;
                const float k = value ? .70710678f : -.70710678f;
                settings.sun.x = .70710678f * sun.x + k * sun.z;
                settings.sun.z = .70710678f * sun.z - k * sun.x;
            }
            if (document->Map().settings != settings)
            {
                document->SetWorld(settings);
                AfterEdit();
            }
            break;
        }
        default: break;
        }
    }

    void Workspace::LevelCommit(Action action)
    {
        switch (action)
        {
        case Action::NewLevel: RequestLevel(text, true); break;
        case Action::CopyLevel: LevelCopy(text, document->Map()); break;
        case Action::SaveLevelAs:
        {
            levels.files.RequireNew(text);
            if (const auto issues = document->Validate(knownMeshes); !issues.empty())
                throw std::invalid_argument(issues.front());
            const auto path = levels.files.File(text);
            const auto recovery = levels.files.Recovery(text);
            document->Save(path);
            std::ranges::replace(levels.tabs, levels.active, text);
            levels.active = text;
            scenePath = path;
            recoveryPath = recovery;
            levels.stamp = Stamp(path);
            levels.names = levels.files.Names();
            hasRecovery = false;
            levels.pending.clear();
            SaveThumbnail();
            Log("Saved a new level in Content/Levels/" + text + ".acescene");
            break;
        }
        case Action::WorldSun:
        {
            auto settings = document->Map().settings;
            const auto end = text.data() + text.size();
            const auto parsed = std::from_chars(text.data(), end, settings.intensity);
            if (parsed.ec != std::errc{} || parsed.ptr != end || !(settings.intensity >= 0 && settings.intensity <= 100))
                throw std::invalid_argument("Enter a sunlight intensity from 0 to 100");
            if (document->Map().settings != settings)
            {
                document->SetWorld(settings);
                AfterEdit();
            }
            break;
        }
        default: break;
        }
    }
}
