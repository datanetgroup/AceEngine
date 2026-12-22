#include <SandboxRTSClient/Client.h>
#include "Scene.h"

#include <Application/Window.h>
#include <Renderer/Renderer.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace Ace::Sandbox
{
    namespace
    {
        constexpr int Escape = 27, SaveKey = 116;
        constexpr int Width = 1280, Height = 720;

        void Control(Scene& scene, Runner& runner, int key, bool control, bool march)
        {
            if (key >= '0' && key <= '9')
            {
                if (control)
                    scene.view.Store(key - '0');
                else
                    scene.view.Recall(key - '0', scene.units);
            }
            else if (control && key == 'A')
                scene.view.All(scene.units);
            else if (key == ' ')
                runner.Pause();
            else if (key == 'N')
                runner.SingleStep();
            else if (key == 'X' && !march && !scene.view.Selection().empty())
                runner.Submit(scene.Order(Action::Stop, {}));
            else if (key == SaveKey && !march)
                runner.Save();
        }

        void Pan(Scene& scene, const App::Window& window, bool edgeScroll, float seconds)
        {
            int x{}, y{};
            scene.inside = window.Cursor(x, y);
            scene.cursor = {float(x), float(y)};
            constexpr char ControlKey = 17;
            int dx = window.Held('D') - (window.Held('A') && !window.Held(ControlKey));
            int dy = window.Held('S') - window.Held('W');
            if (edgeScroll && scene.inside && !scene.drag)
            {
                dx += (x >= window.Width() - 6) - (x < 6);
                dy += (y >= window.Height() - 6) - (y < 6);
            }
            const int spin = window.Held('E') - window.Held('Q');
            scene.view.Move(float(dx) * seconds * .85f, float(dy) * seconds * .85f, float(spin) * seconds * 1.7f, 0);
        }

        Display WaitFor(Runner& runner, Sim::Tick tick)
        {
            const auto deadline = Clock::now() + std::chrono::seconds(5);
            while (Clock::now() < deadline)
            {
                auto display = runner.Read();
                if (display.current->tick >= tick)
                    return display;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            throw std::runtime_error("Simulation worker did not publish a tick");
        }
    }

    void Play(const Project& project, bool march)
    {
        App::Window window(march ? L"Ace Engine / March" : L"Ace Engine / SandboxRTS", Width, Height);
        RHI::Device device(window.Handle(), window.Width(), window.Height());
        std::cout << "D3D11 " << device.Adapter() << std::endl;
        for (;;)
        {
            Runner runner(project, march);
            Scene scene(project, march);
            auto previous = Clock::now();
            std::filesystem::path lastSave;
            bool restart = false;
            while (!restart)
            {
                if (!window.Poll())
                    return;
                const auto now = Clock::now();
                const auto frameMs = Milliseconds(now - previous);
                previous = now;
                const int width = window.Width(), height = window.Height();
                device.Resize(width, height);
                if (!width || !height)
                {
                    scene.drag.reset();
                    std::this_thread::sleep_for(std::chrono::milliseconds(16));
                    continue;
                }
                scene.Resize(width, height);
                for (auto event : window.Events())
                {
                    const RTS::Pixel p{float(event.x), float(event.y)};
                    switch (event.input)
                    {
                    case App::Input::Text:
                        break;
                    case App::Input::Down:
                        scene.drag = p;
                        break;
                    case App::Input::Up:
                        scene.Input(p, event.shift);
                        break;
                    case App::Input::Cancel:
                        scene.drag.reset();
                        break;
                    case App::Input::Wheel:
                        scene.view.Move(0, 0, 0, -.001f * float(event.value));
                        break;
                    case App::Input::Right:
                        if (!march && !scene.view.Selection().empty())
                            runner.Submit(scene.Order(event.shift ? Action::Append : Action::Move, p));
                        break;
                    case App::Input::Key:
                        if (event.value == Escape)
                            return;
                        if (event.value == 'R')
                            restart = true;
                        else
                            Control(scene, runner, event.value, event.control, march);
                        break;
                    }
                }
                Pan(scene, window, project.edgeScroll, std::min(.05f, float(frameMs) * .001f));
                const auto display = runner.Read();
                if (display.saved != lastSave)
                {
                    lastSave = display.saved;
                    std::cout << "Replay saved " << lastSave << std::endl;
                }
                scene.Draw(device, display, width, height, frameMs);
                device.Present();
            }
        }
    }

    void Exercise(const Project& project, const std::filesystem::path& output)
    {
        Session session(project);
        Scene scene(project, false);
        scene.Resize(Width, Height);
        scene.units = session.Current().units;
        scene.drag = scene.view.Project({1550, 3550});
        scene.Input(scene.view.Project({2850, 4850}), false);
        if (scene.view.Selection().size() != 100)
            throw std::runtime_error("Exercise requires 100 player units on Pass");
        const auto move = scene.Order(Action::Move, scene.view.Project({9000, 4200}));
        if (session.Step(std::array{move}))
            throw std::runtime_error("Wall exercise order rejected");
        const auto arrived = [&] {
            return std::ranges::count_if(session.Current().traces, [](const auto& trace) {
                return trace.reason == RTS::WaitReason::Arrived;
            });
        };
        while (arrived() != 100 && session.Current().tick < 2000)
            session.Step();
        if (arrived() != 100)
            throw std::runtime_error("Wall exercise failed to arrive");
        if (session.Current().objective)
        {
            const auto& view = *session.Current().objective;
            if (!view.wonAt || !view.points)
                throw std::runtime_error("Scripted beacon did not complete");
            std::cout << "Beacon captured tick=" << view.wonAt << " points=" << view.points << '\n';
        }
        WriteLog(session, output);
        std::ifstream in(output);
        const auto hash = Session::Replay(project, in);
        if (hash != session.Current().hash)
            throw std::runtime_error("Exercise replay mismatch");
        std::cout << "Pass selected=100 arrived=100 tick=" << session.Current().tick << " hash=" << hash << '\n';
    }

    void CheckRates(const Project& project)
    {
        constexpr int width = 576, height = 324;
        constexpr unsigned ticks = 800;
        RHI::Device device(nullptr, width, height);
        std::vector<std::uint64_t> expected;
        for (const unsigned hz : {30u, 60u})
        {
            Session session(project);
            Scene view(project, false);
            view.Resize(width, height);
            view.view.All(session.Current().units);
            const Command order{Action::Move, {view.view.Selection().begin(), view.view.Selection().end()}, PassBeacon.center};
            Display display;
            display.current = display.previous = std::make_shared<Frame>(session.Current());
            unsigned rendered = 0;
            while (session.Current().tick < ticks)
            {
                ++rendered;
                const auto due = rendered * Sim::FixedStepClock::Hz / hz;
                while (session.Current().tick < due)
                {
                    if (!session.Current().tick)
                    {
                        if (session.Step(std::array{order}))
                            throw std::runtime_error("Beacon order rejected");
                    }
                    else
                        session.Step();
                    const auto& frame = session.Current();
                    if (hz == 30)
                        expected.push_back(frame.hash);
                    else if (frame.hash != expected.at(frame.tick - 1))
                        throw std::runtime_error("Render rate affected objective at tick " + std::to_string(frame.tick));
                    display.previous = display.current;
                    display.current = std::make_shared<Frame>(frame);
                    display.published = Clock::now();
                }
                view.Draw(device, display, width, height, 1000. / hz);
            }
            const auto& state = session.Current();
            if (!state.objective->wonAt || device.ReadPixel(2, 2) != 0x71edc6)
                throw std::runtime_error("Missing beacon reward or live HUD");
            std::cout << "Rendered Pass at " << hz << " Hz, " << rendered << " frames, "
                << state.tick << " ticks, captured at " << state.objective->wonAt << ", hash=" << state.hash << '\n';
        }
    }

    void CheckViewport(const Project& project)
    {
        App::Window window(L"Ace viewport verification", Width, Height, false);
        RHI::Device device(window.Handle(), Width, Height);
        Scene scene(project, false);
        scene.Resize(Width, Height);
        {
            auto checkProject = project;
            checkProject.root /= "Saved/ViewportChecks";
            Runner runner(checkProject, false, true);
            scene.Draw(device, runner.Read(), Width, Height, 16);
            if (device.ReadPixel(2, 2) != 0xffc767)
                throw std::runtime_error("Paused HUD readback failed");
            device.Present();
            Control(scene, runner, 'A', true, false);
            Control(scene, runner, '4', true, false);
            scene.view.Clear();
            Control(scene, runner, '4', false, false);
            if (scene.view.Selection().size() != 100)
                throw std::runtime_error("Control group lost selection");
            runner.Submit(scene.Order(Action::Move, scene.view.Project({9000, 4200})));
            Control(scene, runner, 'N', false, false);
            const auto display = WaitFor(runner, 1);
            if (!display.paused || display.current->tick != 1 || display.current->traces.front().route == 0)
                throw std::runtime_error("Paused single-step failed");
            Control(scene, runner, SaveKey, false, false);
            const auto deadline = Clock::now() + std::chrono::seconds(5);
            auto saved = runner.Read().saved;
            while (saved.empty() && Clock::now() < deadline)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                saved = runner.Read().saved;
            }
            std::ifstream log(saved);
            if (!log || Session::Replay(project, log) != display.current->hash)
                throw std::runtime_error("Worker snapshot and saved log disagree");
            device.Resize(0, 0);
            device.Present();
            window.SetSize(960, 540);
            if (!window.Poll() || window.Width() != 960 || window.Height() != 540)
                throw std::runtime_error("Window resize failed");
            device.Resize(960, 540);
            scene.Resize(960, 540);
            Control(scene, runner, ' ', false, false);
            const auto running = WaitFor(runner, 4);
            scene.Draw(device, running, 960, 540, 16);
            if (device.ReadPixel(2, 2) != 0x71edc6)
                throw std::runtime_error("Restored HUD readback failed");
            device.Present();
        }
        Runner restarted(project, false, true);
        if (restarted.Read().current->tick || restarted.Read().current->traces.front().route)
            throw std::runtime_error("Restart retained an order");
        std::cout << device.Adapter() << " viewport passed, GPU ms=" << device.GpuMilliseconds() << '\n';
    }

    void Capture(const Project& project, const std::filesystem::path& output)
    {
        if (output.extension() != ".bmp" || std::filesystem::exists(output))
            throw std::invalid_argument("Choose a new .bmp output file");
        Session session(project);
        Scene scene(project, false);
        scene.Resize(Width, Height);
        scene.view.All(session.Current().units);
        if (session.Step(std::array{scene.Order(Action::Move, scene.view.Project({9000, 4200}))}))
            throw std::runtime_error("Cannot capture wall exercise on this map");
        if (project.objectiveCode.empty())
        {
            for (int i = 1; i < 245; ++i)
                session.Step();
        }
        else
        {
            while (session.Current().tick < 1500 && !session.Current().objective->deadline)
                session.Step();
            for (unsigned i = 0; i < 16; ++i)
                session.Step();
        }
        Display display;
        display.paused = true;
        display.current = display.previous = std::make_shared<Frame>(session.Current());
        RHI::Device device(nullptr, Width, Height);
        scene.Draw(device, display, Width, Height, 0);
        device.CaptureBmp(output);
    }

#ifndef ACE_SHIPPING
    void CheckMarch()
    {
        const auto reference = CreateWorkload();
        Project project;
        project.level.width = project.level.height = 1;
        Runner moving(project, true, true);
        Scene scene(project, true);
        scene.Resize(640, 360);
        RHI::Device device(nullptr, 640, 360);
        Render::Renderer renderer(device);
        Render::View overview(400, 240);
        auto second = std::make_unique<RHI::Device>(device, nullptr, overview.Width(), overview.Height());
        std::uint64_t hash = 0;
        for (unsigned tick = 1; tick <= 13; ++tick)
        {
            hash = reference->Step(tick);
            moving.SingleStep();
            const auto display = WaitFor(moving, tick);
            if (display.current->tick != tick || hash != display.current->hash)
                throw std::runtime_error("March camera divergence at tick " + std::to_string(tick));
            if (tick != 1 && tick != 6 && tick != 12)
                continue;
            if (second)
            {
                std::vector<Render::Item> models;
                models.reserve(display.current->units.size());
                Render::Bounds area{};
                for (const auto& unit : display.current->units)
                {
                    const Render::Vec3 p{float(unit.position.x) * .01f, .5f, float(unit.position.z) * .01f};
                    area.Include(p);
                    models.push_back({models.size() + 1, Render::Box, Render::Transform::Local(p),
                        {unit.owner == 1 ? 0x54cdffu : 0xff735eu}});
                }
                if (tick == 6)
                {
                    overview.Resize(576, 196);
                    overview.Orbit(.36f, .27f);
                }
                overview.Focus(area);
                Render::Options options;
                options.unlit = true;
                const auto stats = renderer.Draw(*second, overview, models, options);
                if (stats.visible != 50000 || stats.draws != 1)
                    throw std::runtime_error("March shared view lost a formation");
                std::cout << "Overview " << overview.Width() << "x" << overview.Height()
                          << " instances=" << stats.visible << " draws=" << stats.draws
                          << " uploaded=" << stats.uploadedBytes << '\n';
                if (tick == 6)
                    second.reset();
            }
            if (tick == 6) scene.view.Move(5, 0, 0, 0);
            if (tick == 12) scene.view.Move(-5, 0, 0, 0);
            scene.Draw(device, display, 640, 360, 16);
            if (!std::ranges::equal(display.current->units, reference->Snapshot()))
                throw std::runtime_error("Rendering mutated a snapshot");
            const auto pixels = device.ReadPixels(180, 90, 280, 180);
            // The camera must actually leave the rendered formation and return.
            const auto unitsVisible = std::ranges::any_of(pixels, [](auto color) {
                return color == 0x54cdff || color == 0xff735e;
            });
            if (unitsVisible != (tick != 6))
                throw std::runtime_error("March visibility did not follow camera");
            const auto pixel = pixels[90 * 280 + 140];
            std::cout << "March tick=" << tick << " focus=" << scene.view.Camera().x
                << " center=" << pixel << " hash=" << hash << '\n';
        }
    }
#endif
}
