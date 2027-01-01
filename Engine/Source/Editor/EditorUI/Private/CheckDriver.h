#pragma once

#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    // Use real layout, input routing and rendering for the asset workflow checks.
    struct CheckDriver
    {
        Workspace& editor;
        bool capture;

        void Require(bool passed, const std::string& reason) const
        {
            if (!passed)
                throw std::runtime_error("Asset creation check failed - " + reason + " after " + editor.notice);
        }

        void Draw() const
        {
            editor.Draw(1440, 900, 1);
        }

        void Screenshot(const std::string& name) const
        {
            if (capture)
                editor.target.CaptureBmp(editor.folder / (name + ".bmp"));
        }

        Point Find(Action action, Id value = 0) const
        {
            for (const auto& button : editor.buttons)
                if (button.action == action && button.value == value && button.rect.h > 0 && button.rect.w > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing creation control " + std::to_string(int(action)) +
                "/" + std::to_string(value) + " after " + editor.notice);
        }

        void Frame(Point p, const std::vector<App::Event>& events) const
        {
            editor.Input({true, false, false, 0, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            Draw();
        }

        void Tap(Point p, bool twice = false) const
        {
            Frame(p, {{App::Input::Down, p.x, p.y, twice ? 2 : 1}, {App::Input::Up, p.x, p.y}, {App::Input::Cancel}});
        }

        void Click(Action action, Id value = 0) const
        {
            Tap(Find(action, value));
        }

        void Key(int key, bool control = false) const
        {
            Frame({}, {{App::Input::Key, 0, 0, key, false, control}});
        }

        void Drag(Point p, Point q) const
        {
            Frame(p, {{App::Input::Down, p.x, p.y}});
            Frame(q, {});
            Frame(q, {{App::Input::Up, q.x, q.y}, {App::Input::Cancel}});
        }

        void Type(const std::string& label, bool replace = true) const
        {
            std::vector<App::Event> events;
            if (replace)
                events.push_back({App::Input::Key, 0, 0, VK_BACK});
            for (const char ch : label)
                events.push_back({App::Input::Text, 0, 0, ch});
            events.push_back({App::Input::Key, 0, 0, VK_RETURN});
            Frame({}, events);
        }

        void Enter(Action action, const std::string& label, Id field = 0) const
        {
            Click(action, field);
            Require(editor.Editing(action, field), "field was not active");
            Type(label);
        }

        void Context(Point point) const
        {
            Frame(point, {{App::Input::Right, point.x, point.y}});
            Require(editor.menu.Open(), "no context menu");
        }

        void Choose(Action action, Id id = 0) const
        {
            const auto match = std::ranges::find_if(editor.menu.items, [&](const auto& option) {
                return option.action == action && option.value == id;
            });
            Require(match != editor.menu.items.end(), "missing menu action " + std::to_string(int(action)));
            const int index = int(match - editor.menu.items.begin());
            for (int i = 0; i < index; ++i)
                Frame({}, {{App::Input::Key, 0, 0, VK_DOWN}});
            Frame({}, {{App::Input::Key, 0, 0, VK_RETURN}});
        }
    };
}
