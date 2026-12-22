#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::runtime_error(std::string("Docking check failed - ") + message);
        }
    }

    void Workspace::ExerciseDocking()
    {
        using App::Event;
        using App::Input;
        const auto initial = layout;
        const auto revision = document->Revision();
        const auto selected = document->Selected();
        const auto original = document->Map().Encode();
        const auto render = [&] { Draw(1440, 900, 1); };
        const auto find = [&](Action action, Id value = 0, Dock owner = Dock::Main) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.host == owner && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing docking control " + std::to_string(int(action)));
        };
        const auto gesture = [&](Point from, Point to) {
            const std::array events{Event{Input::Down, from.x, from.y}, Event{Input::Up, to.x, to.y}, Event{Input::Cancel}};
            this->Input({true, false, false, 0, {}, Render::Pixel{float(to.x), float(to.y)}, events});
            render();
        };
        const auto click = [&](Action action, Id value = 0) {
            const auto p = find(action, value);
            gesture(p, p);
        };
        const auto name = [&](const std::string& value) {
            click(Action::LayoutName);
            std::vector<Event> events;
            for (char c : value)
                events.push_back({Input::Text, 0, 0, c});
            events.push_back({Input::Key, 0, 0, 13});
            this->Input({true, false, false, 0, {}, {}, events});
            render();
            Require(layoutName == value, "layout name was not accepted");
        };

        render();
        const auto scene = find(Action::DockHead);
        const auto details = find(Action::DockHead, Id(Pane::Details));
        const std::array cancel{Event{Input::Down, scene.x, scene.y}, Event{Input::Key, 0, 0, 27},
            Event{Input::Up, details.x, details.y}};
        this->Input({true, false, false, 0, {}, {}, cancel});
        Require(layout.Where(Pane::Scene) == Dock::Left && !pressed, "Escape did not cancel drag");
        gesture(scene, details);
        Require(layout.Count(Dock::Right) == 2 && !left.w && layout.Active(Dock::Right) == Pane::Scene,
            "unable to group tabs");
        click(Action::DockHead, Id(Pane::Details));
        Require(layout.Active(Dock::Right) == Pane::Details, "tab activation");
        gesture(find(Action::ShowLog), {8, center.y + 74});
        Require(layout.Where(Pane::Output) == Dock::Left && left.w != 0, "empty edge did not reopen");
        gesture(find(Action::ShowLog), shelf.Center());
        Require(layout.Where(Pane::Output) == Dock::Shelf && !left.w, "return to shelf");
        click(Action::ShowContent);
        gesture(find(Action::DockHead), viewRect.Center());
        const auto dock = layout.Where(Pane::Scene);
        Require(Floating(dock) && windows[Index(dock)].canvas, "missing detached scene");
        const auto handle = static_cast<HWND>(windows[Index(dock)].window->Handle());
        Require(!IsWindowVisible(handle), "offscreen checks opened a visible window");
        const auto filter = find(Action::ActorFilter, 0, dock);
        const auto scale = windows[Index(dock)].scale;
        const auto where = MAKELPARAM(std::lround(float(filter.x) * scale), std::lround(float(filter.y) * scale));
        PostMessageW(handle, WM_LBUTTONDOWN, MK_LBUTTON, where);
        PostMessageW(handle, WM_LBUTTONUP, 0, where);
        PostMessageW(handle, WM_CHAR, 'Z', 0);
        auto& detached = *windows[Index(dock)].window;
        Require(detached.Poll(), "floating event pump");
        pointerHost = dock;
        HandleInput({true, false, false, 0, {}, {}, detached.Events()});
        Require(Editing(Action::ActorFilter) && actorFilter == "Z", "independent floating input or DPI conversion");
        typing.reset();
        actorFilter.clear();
        pointerHost = Dock::Main;
        layout.Move(Pane::Output, dock);
        layout.Show(Pane::Scene);
        render();
        click(Action::Settings);
        name("Studio A");
        click(Action::SaveLayout);
        Require(savedLayouts == std::vector<std::string>{"Studio A"}, "named layout missing");
        const auto file = folder / "Layouts/Layout-Studio A.ini";
        Layout stored;
        auto cameras = views;
        stored.Restore(file, cameras);
        Require(stored.Count(dock) == 2 && stored.Active(dock) == Pane::Scene
            && stored.Active(Dock::Shelf) == Pane::Content, "group or shelf lost in layout");
        stored.windows[Index(dock)] = {{-22000, -6000, 850, 1020}, 192};
        stored.Save(file, cameras);
        const auto fitted = stored.windows[Index(dock)].Fit({0, 30, 1280, 690}, 144);
        Require(fitted.x == 0 && fitted.y == 30 && fitted.w == 638 && fitted.h == 690,
            "missing monitor at a different DPI");
        const auto negative = Placement{{-1800, 100, 500, 300}, 96}.Fit({-1920, 0, 1920, 1080}, 144);
        Require(negative.x == -1800 && negative.y == 100 && negative.w == 750 && negative.h == 450,
            "valid secondary monitor coordinates changed");
        click(Action::ResetLayout);
        Require(left.w && !windows[Index(dock)].window, "reset did not restore main docks");
        click(Action::Settings);
        click(Action::AutoSave);
        name("Studio B");
        click(Action::SaveLayout);
        click(Action::CycleLayout);
        Require(layoutName == "Studio A", "unable to choose saved layout");
        click(Action::LoadLayout);
        Draw(1152, 720, 1.5f);
        Require(layout.autosave != initial.autosave && layout.Count(dock) == 2
            && layout.Active(dock) == Pane::Scene && windows[Index(dock)].canvas,
            "loading a layout changed preferences or dropped a tab");
        const auto restored = static_cast<HWND>(windows[Index(dock)].window->Handle());
        MONITORINFO display{};
        display.cbSize = sizeof(display);
        RECT bounds{};
        Require(GetWindowRect(restored, &bounds)
            && GetMonitorInfoW(MonitorFromWindow(restored, MONITOR_DEFAULTTONULL), &display)
            && display.rcWork.left <= bounds.left && display.rcWork.right >= bounds.right
            && display.rcWork.top <= bounds.top && display.rcWork.bottom >= bounds.bottom,
            "floating group restored outside the work area");
        PostMessageW(restored, WM_CLOSE, 0, 0);
        this->Input({true, false, false, 0, {}, {}, {}});
        render();
        Require(!windows[Index(dock)].window && layout.Where(Pane::Scene) == Dock::Left
            && layout.Where(Pane::Output) == Dock::Shelf, "closing a group lost a tab");

        std::ifstream saved(file);
        std::string header, firstCamera, secondCamera;
        Require(bool(std::getline(saved, header) && std::getline(saved, firstCamera) && std::getline(saved, secondCamera)),
            "incomplete layout");
        const auto legacy = folder / "Legacy.ini";
        std::ofstream(legacy) << "AceWorkspace 1 257 303 188 1 0 0 1 1\n" << firstCamera << '\n' << secondCamera << '\n';
        Layout previous;
        previous.Restore(legacy, cameras);
        Require(previous.Where(Pane::Scene) == Dock::Right && previous.Active(Dock::Shelf) == Pane::Output
            && previous.tab == 1 && previous.left == 257 && !previous.autosave, "version 1 compatibility");
        const auto broken = folder / "Layouts/Layout-Broken.ini";
        std::ofstream(broken) << header << '\n' << firstCamera << '\n' << secondCamera << "\n88 88 88 88\n";
        for (const auto& invalid : {"Broken", "../Outside"})
        {
            layoutName = invalid;
            bool rejected = false;
            try { NamedLayout(invalid[0] == '.' ? Action::SaveLayout : Action::LoadLayout, 0); }
            catch (const std::invalid_argument&) { rejected = true; }
            Require(rejected && layout.Where(Pane::Scene) == Dock::Left && layout.Active(Dock::Shelf) == Pane::Output,
                "invalid layout partially applied");
        }

        layout.autosave = initial.autosave;
        ApplyLayout(initial);
        render();
        Require(document->Revision() == revision && document->Map().Encode() == original && document->Selected() == selected,
            "layout changed scene or selection");
        std::cout << "Workspace tabs, floating input, named layouts, DPI recovery and legacy layout passed\n";
    }
}
