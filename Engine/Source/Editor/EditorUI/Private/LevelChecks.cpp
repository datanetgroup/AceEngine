#include "Workspace.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const std::string& message)
        {
            if (!good)
                throw std::runtime_error("Levels check failed - " + message);
        }
    }

    void Workspace::ExerciseLevels(bool reopened)
    {
        using App::Event;
        using App::Input;
        const auto draw = [&] { Draw(1440, 900, 1); };
        const auto click = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                {
                    const auto p = button.rect.Center();
                    const std::array events{Event{Input::Down, p.x, p.y}, Event{Input::Up, p.x, p.y}, Event{Input::Cancel}};
                    this->Input({true, false, false, 0, {}, Render::Pixel{float(p.x), float(p.y)}, events});
                    draw();
                    return;
                }
            throw std::runtime_error("Missing Levels control " + std::to_string(int(action)) +
                "/" + std::to_string(value) + " after " + notice);
        };
        const auto enter = [&](Action action, const std::string& value) {
            click(action);
            Require(Editing(action), "field was not active");
            std::vector<Event> events{{Input::Key, 0, 0, 8}};
            for (char ch : value)
                events.push_back({Input::Text, 0, 0, ch});
            events.push_back({Input::Key, 0, 0, 13});
            this->Input({true, false, false, 0, {}, {}, events});
            draw();
        };
        const auto& files = levels.files;
        const auto open = [&](const std::string& name) {
            const auto pos = std::ranges::find(levels.names, name);
            Require(pos != levels.names.end(), "missing " + name);
            click(Action::OpenLevel, std::size_t(pos - levels.names.begin()));
        };
        draw();
        click(Action::ShowLevels);
        if (reopened)
        {
            Require(levels.active == "Annex" && levels.startup == "Annex" && hasRecovery &&
                !document->Dirty() && document->Map().settings.intensity == 1.25f, "startup or recovery lost");
            const auto before = document->Map().Encode();
            const auto data = StartupData();
            Require(data == Graph::Cook(document->Map()).Encode(), "wrong standalone level");
            AssetTools::Publish(folder / "Expected.acescene", Assets::Bytes(data.begin(), data.end()));
            click(Action::Recover);
            Require(document->Dirty() && document->Map().settings.intensity == 2.5f && StartupData() == data,
                "recovery replaced the startup file");
            click(Action::Undo);
            Require(!document->Dirty() && document->Map().Encode() == before, "undo recovery");
            const auto ids = browser.library.Find("Lighting", "type:mesh");
            Require(ids.size() == 1 && document->UsesMesh(ids.front()) && document->Validate(knownMeshes).empty(),
                "restarted level lost a moved model");
            open("Observatory");
            Require(document->UsesMesh(ids.front()) && document->Validate(knownMeshes).empty(),
                "other saved map lost the shared model");
            const auto changed = scenePath;
            const auto stamp = fs::last_write_time(changed);
            fs::last_write_time(changed, stamp - std::chrono::seconds(5));
            bool rejected{};
            try { SaveLevel(); }
            catch (const std::runtime_error&) { rejected = true; }
            Require(rejected, "stale overwrite");
            enter(Action::WorldSun, "1.5");
            open("Gallery");
            click(Action::KeepSwitch);
            enter(Action::WorldSun, "1.75");
            click(Action::SaveAll);
            Require(document->Dirty() && levels.inactive.at("Observatory").doc->Dirty() &&
                Scene::Map::Load(scenePath, registry).settings.intensity == 1.25f, "a stale tab permitted partial writes");
            Require(!PrepareClose(true) && document->Dirty(), "close ignored a failed Save all");
            fs::last_write_time(changed, stamp);
            click(Action::ShowLevels);
            click(Action::SaveAll);
            Require(!document->Dirty() && !levels.inactive.at("Observatory").doc->Dirty() &&
                Scene::Map::Load(scenePath, registry).settings.intensity == 1.75f &&
                Scene::Map::Load(changed, registry).settings.intensity == 1.5f, "save all tabs");
            click(Action::CloseLevel, 1);
            Require(levels.tabs.size() == 2 && !levels.inactive.contains("Observatory"), "close inactive tab");
            enter(Action::WorldSun, "2");
            const auto prior = recoveryPath;
            std::ofstream(folder / "Blocked") << "Not a directory";
            recoveryPath = folder / "Blocked/Recovery.acescene";
            Require(!PrepareClose(false) && document->Dirty(), "close ignored a failed recovery write");
            recoveryPath = prior;
            Require(PrepareClose(false) && Scene::Map::Load(prior, registry).settings.intensity == 2.f
                && Scene::Map::Load(scenePath, registry).settings.intensity == 1.75f, "close without saving");
            Require(PrepareClose(true) && !document->Dirty() &&
                Scene::Map::Load(scenePath, registry).settings.intensity == 2.f, "save on close");
            std::cout << "Startup level, shared moved asset, stale save, save all, safe close, restart and undoable recovery passed\n";
            return;
        }
        Require(!LevelFiles::Valid("../Escape") && !LevelFiles::Valid("CON") && !LevelFiles::Valid("with.dot"),
            "invalid level name accepted");
        enter(Action::NewLevel, "Observatory");
        Require(levels.active == "Observatory" && document->Editor().Size() == 0 && !document->Dirty(),
            "new blank level " + notice);
        DropFiles({(root / "Engine/Content/Tests/Signal.gltf").wstring()});
        draw();
        const auto model = browser.selected;
        click(Action::BrowsePlace);
        click(Action::ShowLevels);
        enter(Action::WorldSun, "1.25");
        click(Action::RotateSun, 1);
        const auto edited = document->Map().Encode();
        click(Action::Undo);
        Require(edited != document->Map().Encode(), "sun undo");
        click(Action::Redo);
        open(project.level);
        Require(!levels.pending.empty() && levels.active == "Observatory", "no dirty prompt");
        click(Action::CancelSwitch);
        Require(levels.pending.empty() && document->Map().Encode() == edited && document->Dirty(), "cancel lost work");
        open(project.level);
        click(Action::KeepSwitch);
        Require(levels.active == project.level && levels.inactive.at("Observatory").doc->Dirty(), "kept tab lost dirty state");
        click(Action::SwitchLevel, 1);
        Require(document->Map().Encode() == edited && document->CanUndo(), "tab lost its history");
        open(project.level);
        click(Action::SaveSwitch);
        Require(levels.active == project.level && Scene::Map::Load(files.File("Observatory"), registry).Encode() == edited,
            "save before switching");
        open("Observatory");
        enter(Action::CopyLevel, "Gallery");
        Require(levels.active == "Observatory" && fs::exists(files.File("Gallery")), "duplicate switched documents");
        open("Gallery");
        click(Action::ShowAssets);
        enter(Action::NewFolder, "Lighting");
        click(Action::BrowseFolder);
        click(Action::BrowseMesh, model);
        enter(Action::MoveAsset, "Lighting/Lamp.gltf");
        Require(browser.library.At(model).path == "Lighting/Lamp.gltf" && browser.references.size() >= 3, "level references");
        click(Action::ShowLevels);
        document->Select({document->Map().level.placements.front().id});
        document->Translate({1, 0, 0});
        AfterEdit();
        draw();
        enter(Action::SaveLevelAs, "Annex");
        Require(levels.active == "Annex" && !document->Dirty() &&
            Scene::Map::Load(files.File("Gallery"), registry).Encode() == edited, "Save As overwrote its source");
        enter(Action::SaveLevelAs, "Gallery");
        Require(levels.active == "Annex" && notice.find("already exists") != std::string::npos, "replaced a named level");
        click(Action::StartupLevel);
        Require(files.Startup() == "Annex" && StartupData() == Graph::Cook(document->Map()).Encode(), "startup selection");
        enter(Action::WorldSun, "2.5");
        Require(document->Dirty(), "no recovery edit");
        Execute(Action::Focus);
        draw();
        target.CaptureBmp(folder / "Levels.bmp");
        Draw(1040, 660, 1.5f);
        document->Autosave(recoveryPath);
        fs::last_write_time(scenePath, fs::last_write_time(recoveryPath) - std::chrono::seconds(1));
        std::cout << "Named levels, dirty tabs, safe switch, duplicate, Save As and world lighting passed\n";
    }
}
