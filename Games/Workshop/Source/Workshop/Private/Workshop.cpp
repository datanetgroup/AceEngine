#include "Preview.h"
#include <GraphRuntime/ActorEvents.h>
#include <Workshop/Room.h>

#include <Application/Window.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace Ace::Workshop
{
    namespace
    {
        constexpr int Width = 1280, Height = 720;

        void Draw(Render::Renderer& renderer, RHI::Device& device, const Studio& room, int width, int height, Travel travel)
        {
            Render::View view(width, height);
            view.Set(Lens(room, Render::Projection::Orthographic, width, height));
            renderer.Draw(device, view, ExtractStudio(room, travel));
        }

        void Check(RHI::Device& device, Studio room, int width, int height)
        {
            Render::Renderer renderer(device);
            const auto view = [&](bool open, bool lamp) {
                for (auto& panel : room.panels)
                    panel.door.open = open;
                room.lamp = lamp;
                Draw(renderer, device, room, width, height, room.Target());
                return device.ReadPixels(0, 0, width, height);
            };
            const auto closed = view(false, true);
            const auto opened = view(true, true);
            const auto unlit = view(true, false);
            const auto restored = view(false, true);
            std::size_t visible = 0, moved = 0, changed = 0;
            for (std::size_t i = 0; i < closed.size(); ++i)
            {
                visible += closed[i] != closed.front();
                moved += closed[i] != opened[i];
                changed += opened[i] != unlit[i];
            }
            if (visible < closed.size() / 20 || moved < 128 || changed < 8 || closed != restored)
                throw std::runtime_error("Workshop scene, door or lamp readback failed");
            std::cout << "Workshop " << width << "x" << height << " on " << device.Adapter()
                      << " visible=" << visible << " door=" << moved << " lamp=" << changed << '\n';
        }

        void Play(const Studio& initial, bool edgeScroll, Scene::World& world)
        {
            App::Window window(L"Ace Workshop   |   A D orbit    W S tilt    Wheel zoom    Space both    1 / 2 panel    L lamp    R reset",
                Width, Height);
            RHI::Device device(window.Handle(), Width, Height);
            Render::Renderer renderer(device);
            auto room = initial;
            auto travel = room.Target();
            using Clock = std::chrono::steady_clock;
            auto last = Clock::now();
            while (window.Poll())
            {
                const auto now = Clock::now();
                const float dt = std::min(.06f, std::chrono::duration<float>(now - last).count());
                last = now;
                for (const auto& event : window.Events())
                {
                    if (event.input == App::Input::Key)
                    {
                        if (event.value == 27)
                            return;
                        if (event.value == ' ')
                        {
                            const bool open = !room.panels[0].door.open || !room.panels[1].door.open;
                            room.Switch(world, 0, open);
                            room.Switch(world, 1, open);
                        }
                        if (event.value == '1' || event.value == '2')
                        {
                            const auto index = static_cast<std::size_t>(event.value - '1');
                            room.Switch(world, index, !room.panels[index].door.open);
                        }
                        if (event.value == 'L')
                            room.lamp = !room.lamp;
                        if (event.value == 'R')
                        {
                            room = initial;
                            for (const auto& panel : room.panels)
                                world.Object(panel.owner, 1).Set(13, panel.door.open);
                        }
                    }
                    if (event.input == App::Input::Wheel)
                        room.span = std::clamp(room.span - float(event.value) / 160.f, 4.f, 22.f);
                }
                const int width = window.Width(), height = window.Height();
                device.Resize(width, height);
                if (!width || !height)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(25));
                    continue;
                }
                int turn = int(window.Held('D')) - int(window.Held('A'));
                int x{}, y{};
                if (edgeScroll && window.Cursor(x, y))
                    turn += int(x >= width - 12) - int(x < 12);
                room.yaw = std::clamp(room.yaw + float(turn) * dt, -1.55f, .05f);
                room.tilt = std::clamp(room.tilt + float(int(window.Held('W')) - int(window.Held('S'))) * dt, .25f, 1.33f);
                world.Tick(dt);
                auto eased = travel;
                for (std::size_t i = 0; i < travel.size(); ++i)
                {
                    travel[i] = std::clamp(travel[i] + (room.panels[i].door.open ? 1.8f : -1.8f) * dt, 0.f, 1.f);
                    eased[i] = travel[i] * travel[i] * (3.f - 2.f * travel[i]);
                }
                Draw(renderer, device, room, width, height, eased);
                device.Present();
            }
        }

        int Run(const Projects::Project& project, std::span<const std::string> args)
        {
            if (!args.empty() && (args.front() == "--gallery" || args.front() == "--check-gallery"))
                return Gallery(args);
            Scene::Engine engine;
            auto& registry = engine.Types();
            Reflect::RegisterLinkedTypes(registry);
            Graph::RegisterActorEvents(registry);
            if (project.scene.extension() == ".acescene")
            {
                Projects::Names staged{project.scene.string()};
                staged.insert(staged.end(), args.begin(), args.end());
                return PlayScene(staged, registry, project.packs);
            }
            if (!args.empty() && args.front() == "--scene")
                return PlayScene(args.subspan(1), registry, project.packs);
            if (!args.empty() && args.front() == "--inspect")
            {
                Reflect::Inspect(registry, args.subspan(1), std::cout);
                return 0;
            }
            auto& game = engine.NewGame();
            const bool verify = args.size() == 1 && args[0] == "--check-prefabs";
            OpenLevel(project, engine, game, verify);
            if (verify)
                return 0;
            auto& world = *game.Playing();
            auto room = Read(project);
            room.Sync(world);
            if (args.size() >= 2 && args.front() == "--door")
            {
                std::ifstream input(args[1]);
                if (!input)
                    throw std::runtime_error("Cannot open door properties " + args[1]);
                auto door = registry.Create(4101);
                door.Load(input);
                for (const auto& panel : room.panels)
                    world.Object(panel.owner, 1) = door;
                room.Sync(world);
                args = args.subspan(2);
            }
            if (args.empty())
                Play(room, project.values.at("EdgeScroll") != 0, world);
            else if (args.size() == 1 && args[0] == "--viewport")
                Preview(room);
            else if (args.size() == 3 && args[0] == "--viewport" && args[1] == "--capture")
                CapturePreview(room, args[2]);
            else if (args.size() == 1 && args[0] == "--check-views")
                CheckViews(room, false);
            else if (args.size() == 1 && args[0] == "--check-viewport")
            {
                App::Window window(L"Workshop test", 800, 450, false);
                RHI::Device device(window.Handle(), 800, 450);
                Check(device, room, 800, 450);
                device.Present();
                window.SetSize(960, 600);
                if (!window.Poll() || window.Width() != 960 || window.Height() != 600)
                    throw std::runtime_error("Workshop window resize failed");
                device.Resize(960, 600);
                Check(device, room, 960, 600);
                device.Present();
                CheckViews(room, true);
            }
            else if (args.size() == 1 && args[0] == "--check-scene")
            {
                RHI::Device device(nullptr, 640, 360);
                Check(device, room, 640, 360);
            }
            else if (args.size() == 2 && args[0] == "--capture")
            {
                RHI::Device device(nullptr, Width, Height);
                Render::Renderer renderer(device);
                Draw(renderer, device, room, Width, Height, room.Target());
                device.CaptureBmp(args[1]);
            }
            else
                throw std::invalid_argument("Invalid Workshop arguments. Use --help");
            return 0;
        }
    }
}

namespace Ace::Projects
{
    void StartWorkshop(Services& services)
    {
#ifdef ACE_SHIPPING
        services.Register({"[--check | --check-graph | --check-ai | --capture FILE.bmp]",
#else
        services.Register({"[--door FILE] [--check-scene | --check-prefabs | --check-viewport | --check-views | "
                           "--viewport [--capture FILE.bmp] | --capture FILE.bmp] "
                           "| --scene FILE.acescene [--check | --check-graph | --check-ai | --capture FILE.bmp] | --gallery FILE.acepack [--capture FILE.bmp] | --check-gallery FILE.acepack "
                           "| --inspect [TYPE [--load FILE] [--edit ID VALUE] [--call ID [VALUE]] [--save FILE]]",
#endif
            {{"ViewSpan", 4, 100}, {"EdgeScroll", 0, 1}, {"DoorOpen", 0, 1}, {"LampOn", 0, 1}}, Workshop::Run});
    }

    void StopWorkshop() noexcept {}
}
