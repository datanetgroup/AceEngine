#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::runtime_error(std::string("Play check failed - ") + message);
        }
    }

    void Workspace::ExercisePlay()
    {
        using App::Event;
        using App::Input;
        const auto revision = document->Revision();
        const auto before = document->Map().Encode();
        const auto selected = document->Selected();
        Require(!selected.empty(), "missing initial selection");
        const auto id = *selected.begin();
        const auto actor = document->Editor().Find(id);
        const auto original = document->Editor().Global(actor);
        const auto camera = View().view.State();
        const auto render = [&] { Draw(1440, 900, 1); };
        const auto key = [&](int code, bool shift = false) {
            const std::array keys{Event{Input::Key, 0, 0, code, shift}};
            this->Input({true, false, false, 0, {}, {}, keys});
            render();
        };
        const auto current = [&] {
            auto& world = document->World();
            return world.Global(world.Find(id)).position;
        };
        const auto move = [&](bool focus = true) {
            this->Input({focus, false, false, .05f, {1, 0, 1}, {}, {}});
        };
        const auto isolated = [&] {
            Require(!play && !document->PlayActors() && document->Revision() == revision
                && document->Map().Encode() == before && document->Selected() == Selection{id}
                && document->Editor().Global(actor) == original && View().view.State().pivot == camera.pivot,
                "play changed the level, editor camera or selection");
        };

        Select({id});
        key(VK_F5);
        Require(play && !play->window, "F5 should use the current viewport");
        move();
        Require(View().view.State().pivot == camera.pivot, "edit navigation leaked into play");
        key(VK_F4);
        Require(play->controlled.actor == id && View().view.State().pivot == original.position, "possess selection");
        move(false);
        Require(current() == original.position, "unfocused input moved the actor");
        move();
        const auto moved = current();
        Require(std::abs(Render::Length(moved - original.position) - View().flySpeed * .05f) < .001f
            && moved == View().view.State().pivot && document->Editor().Global(actor) == original,
            "movement speed, follow or isolation");
        key(VK_F7);
        move();
        Require(current() == moved, "paused input moved the actor");
        key(VK_F7);
        key(VK_F4);
        move();
        Require(!play->controlled && play->freeCamera && current() == moved && View().view.State().pivot != moved,
            "ejection did not transfer movement to the free camera");
        key(VK_F5);
        isolated();

        Select({id});
        key(VK_F5, true);
        Require(play && play->window && play->device && play->device->SharesResources(target)
            && !IsWindowVisible(static_cast<HWND>(play->window->Handle())), "missing hidden play swap chain");
        play->window->SetSize(720, 420);
        this->Input({true, false, false, .01f, {}, {}, {}});
        render();
        Require(play->camera.view.Width() == 720 && play->camera.view.Height() == 420, "play resize");
        const auto input = [&](int code) {
            const std::array keys{Event{Input::Key, 0, 0, code}};
            PlayWindowInput({true, false, false, 0, {}, {}, keys});
        };
        input(VK_F4);
        move();
        Require(current() == original.position, "editor input leaked into the separate window");
        PlayWindowInput({true, false, false, .05f, {0, 1, 0}, {}, {}});
        input(VK_F7);
        const auto tick = document->Steps();
        input(VK_F8);
        this->Input({true, false, false, .05f, {}, {}, {}});
        Require(current().y > original.position.y && play->camera.view.State().pivot == current()
            && View().view.State().pivot == camera.pivot && document->Paused() && document->Steps() == tick + 1,
            "separate camera, pause or single step");
        const auto window = static_cast<HWND>(play->window->Handle());
        Require(PostMessageW(window, WM_CLOSE, 0, 0) != FALSE, "could not close play window");
        this->Input({true, false, false, 0, {}, {}, {}});
        Require(!IsWindow(window), "closing the play window left a live handle");
        isolated();
        Select(selected);
        render();
        std::cout << "Viewport and window play, possession, ejection, pause, resize and close passed\n";
    }
}
