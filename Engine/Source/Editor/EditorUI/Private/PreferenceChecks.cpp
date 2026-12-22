#include "Workspace.h"
#include "PanelStyle.h"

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
                throw std::runtime_error("Preference check failed - " + message);
        }
    }

    void Workspace::ExercisePreferences()
    {
        using App::Event;
        using App::Input;
        const auto initial = layout;
        const auto before = document->Map().Encode();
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
            throw std::runtime_error("Missing preference control " + std::to_string(int(action)) +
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
        const auto control = [&](int key) {
            const std::array events{Event{Input::Key, 0, 0, key, false, true}};
            this->Input({true, false, false, 0, {}, {}, events});
            draw();
        };
        layout.left = 255;
        draw();
        click(Action::Settings);
        click(Action::PreferenceTab, 1);
        const auto accent = Style::Mint;
        click(Action::Theme);
        click(Action::InvertOrbit);
        click(Action::ReverseZoom);
        enter(Action::OrbitSpeed, "1.75");
        enter(Action::RecoveryTime, "12");
        Require(Style::Mint != accent && preferences.theme == 1 && preferences.interval == 12 &&
            views[0].invertY && views[1].reverseZoom && views[1].orbitSensitivity == 1.75f, "viewport preferences");
        target.CaptureBmp(folder / "Preferences.bmp");
        enter(Action::RecoveryTime, "0");
        Require(conflict && preferences.interval == 12, "invalid delay applied");
        click(Action::Theme, 1);
        Require(Style::Mint == accent && layout.left == 255 && preferences.interval == 12 && preferences.invertY,
            "reset of one setting affected others");
        click(Action::PreferenceTab, 2);
        const auto index = std::size_t(std::ranges::find(preferences.keys, Action::ShowAssets, &Shortcut::action)
            - preferences.keys.begin());
        click(Action::BindShortcut, index);
        control('S');
        Require(conflict && preferenceStatus.find("Save level") != std::string::npos
            && preferences.Resolve('S', false) == Action::Save && preferences.Resolve('B', false) == Action::ShowAssets,
            "conflicting shortcut displaced a command");
        click(Action::BindShortcut, index);
        control('8');
        Require(conflict && preferenceStatus.find("bookmark") != std::string::npos, "camera bookmark conflict");
        click(Action::BindShortcut, index);
        control('I');
        Require(!conflict && preferences.Resolve('I', false) == Action::ShowAssets
            && preferences.Resolve('B', false) == Action::None, "shortcut change");
        Preferences fresh;
        fresh.Load(preferencesFile);
        Require(fresh.KeyName(Action::ShowAssets) == "Ctrl+I" && fresh.orbit == 1.75f && fresh.interval == 12
            && fresh.invertY && fresh.reverseZoom, "preferences lost on reload");
        const auto bad = folder / "BrokenPreferences.ini";
        std::ofstream(bad) << "AcePreferences 1 1 1 5 1 0 0\nassets 83\nend\n";
        bool refused{};
        try { fresh.Load(bad); }
        catch (const std::invalid_argument&) { refused = true; }
        Require(refused && fresh.Resolve('I', false) == Action::ShowAssets, "invalid shortcut file changed live bindings");
        const auto bounds = View().options.bounds;
        canvasFocus = true;
        control('B');
        Require(layout.page == Shelf::Preferences && View().options.bounds == bounds, "old binding still worked");
        control('I');
        Require(layout.page == Shelf::Browser, "new shortcut did not open the browser");
        click(Action::Settings);
        click(Action::PreferenceTab, 2);
        click(Action::ResetShortcut, index);
        Require(preferences.KeyName(Action::ShowAssets) == "Ctrl+B" && layout.left == 255
            && document->Map().Encode() == before, "reset changed the document or layout");
        UpdatePreferences({});
        preferencePage = 0;
        layout = initial;
        ApplyPreferences();
        draw();
        std::cout << "Personal theme, orbit, recovery, shortcut conflicts, rebind, reset and restart passed\n";
    }
}
