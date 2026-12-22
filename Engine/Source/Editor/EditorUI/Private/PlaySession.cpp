#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    void Workspace::Play(Mode mode, bool newWindow)
    {
        if (Playing())
            return;
        if (!document->Validate(knownMeshes).empty())
        {
            Report();
            return;
        }

        auto session = std::make_unique<PlaySession>();
        session->tab = layout.tab;
        session->freeCamera = mode == Mode::Simulate;
        for (unsigned i = 0; i < views.size(); ++i)
        {
            views[i].Cancel(items);
            session->original[i] = views[i].view.State();
        }
        if (newWindow)
        {
            session->camera = View();
            session->camera.options.selected.clear();
            session->camera.options.grid = false;
            session->camera.options.bounds = false;
            auto& window = session->window;
            window = std::make_unique<App::Window>(
                L"Ace Play   /   Space activate    F4 possess or eject    F7 pause    F8 step    Esc stop", 960, 540, false);
            session->device = std::make_unique<RHI::Device>(target, window->Handle(), window->Width(), window->Height());
        }

        // A failed compile must leave neither a visible window nor a play world.
        document->Start(mode);
        play = std::move(session);
        defaults = false;
        canvasFocus = true;
        if (play->window && mainWindow)
            ShowWindow(static_cast<HWND>(play->window->Handle()), SW_SHOW);
        Log(newWindow ? "Playing the current level in a new window." :
            mode == Mode::Play ? "Playing a copy of the scene." : "Simulating. Camera controls remain active.");
        if (document->Scripts().Busy())
            DebugGraph(false);
        Refresh();
    }

    void Workspace::StopPlay()
    {
        if (!play)
            return;
        document->Stop();
        for (unsigned i = 0; i < views.size(); ++i)
        {
            views[i].Cancel(items);
            views[i].view.Set(play->original[i]);
        }
        Activate(play->tab);
        play.reset();
        if (graphOpen && document->Selected().size() == 1)
            graph.Open(*document, *document->Selected().begin());
        else
            graphOpen = false;
        dirtyItems = true;
        Refresh();
        Log("Stopped. The edit world is active.");
    }

    void Workspace::Possess()
    {
        if (!play)
            throw std::invalid_argument("Start play or simulate to possess an actor");
        if (play->controlled)
        {
            play->controlled = {};
            play->freeCamera = true;
            Log("Ejected. Hold right mouse and use WASD to fly.");
            return;
        }
        const auto& selection = document->Selected();
        if (selection.size() != 1)
            throw std::invalid_argument("Select a single live actor in the Outliner");
        const auto actor = document->World().Find(*selection.begin());
        if (!actor)
            throw std::invalid_argument("The selected actor is no longer active");
        play->controlled = actor;
        play->freeCamera = false;
        canvasFocus = true;
        FollowActor();
        Log("Controlling " + document->Map().Name(actor.actor) + ". Move with WASD, Q and E. F4 ejects.");
    }

    void Workspace::FollowActor()
    {
        if (!play || !play->controlled)
            return;
        auto& world = document->World();
        if (!world.Alive(play->controlled))
        {
            play->controlled = {};
            play->freeCamera = true;
            Log("Released the inactive actor.");
            return;
        }
        auto& view = play->window ? play->camera.view : View().view;
        auto state = view.State();
        state.pivot = world.Global(play->controlled).position;
        view.Set(state);
    }

    void Workspace::ControlActor(const Render::InputFrame& input)
    {
        if (!input.focused || !play->controlled || document->Paused() || document->Scripts().Busy())
            return;
        auto& world = document->World();
        const auto actor = play->controlled;
        if (!world.Alive(actor) || input.fly == Scene::Vec3{})
            return;
        const auto& camera = play->window ? play->camera : View();
        const auto lateral = camera.view.Right();
        const Scene::Vec3 forward{lateral.z, 0, -lateral.x};
        const auto motion = lateral * input.fly.x + forward * input.fly.z + Scene::Vec3{0, input.fly.y, 0};
        const auto distance = camera.flySpeed * std::clamp(input.seconds, 0.f, .08f);
        auto delta = motion * (distance / std::max(1.f, Render::Length(motion)));
        const auto& current = world.Read(actor);
        // Keep a parent's non-uniform scale and shear out of world-space speed.
        if (current.parent)
            delta = world.Global(world.Find(current.parent)).Inverse().Vector(delta);
        auto moved = current.local;
        moved.position = moved.position + delta;
        world.Move(actor, moved);
    }

    void Workspace::PollPlayWindow(float seconds)
    {
        if (!play || !play->window)
            return;
        if (!play->window->Poll())
        {
            StopPlay();
            return;
        }
        PlayWindowInput(Render::Sample(*play->window, seconds));
    }

    void Workspace::PlayWindowInput(Render::InputFrame frame)
    {
        if (!frame.focused)
            return;
        std::vector<App::Event> navigation;
        for (const auto& event : frame.events)
        {
            if (event.input == App::Input::Wheel || event.input == App::Input::Right)
                navigation.push_back(event);
            if (event.input != App::Input::Key)
                continue;
            switch (event.value)
            {
            case VK_ESCAPE:
            case VK_F5: StopPlay(); return; // Closing the window also releases its event buffer.
            case VK_F4: Possess(); break;
            case VK_F7: Execute(Action::Pause); break;
            case VK_F8: Execute(Action::Step); break;
            case VK_F10: Execute(Action::GraphStep); break;
            case VK_F11: Execute(Action::GraphResume); break;
            case VK_SPACE: Execute(Action::Use); break;
            default: break;
            }
        }
        ControlActor(frame);
        if (!play->freeCamera)
        {
            frame.pan = false;
            frame.movementEnabled = false;
        }
        frame.events = navigation;
        play->camera.Update(renderer, items, frame);
    }

    void Workspace::DrawPlayWindow()
    {
        if (!play || !play->window)
            return;
        const auto& window = *play->window;
        const auto widthPx = window.Width(), heightPx = window.Height();
        auto& device = *play->device;
        device.Resize(widthPx, heightPx);
        play->camera.view.Resize(widthPx, heightPx, window.DpiScale());
        if (!widthPx || !heightPx)
            return;
        play->camera.Draw(renderer, device, items);
        device.Present();
    }
}
