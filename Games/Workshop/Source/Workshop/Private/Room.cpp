#include <Workshop/Room.h>
#include "Preview.h"
#include <GraphRuntime/ActorEvents.h>

#include <Application/Window.h>
#include <AgentAI/Probe.h>
#include <AgentAI/Session.h>
#include <PlayerControl/Controller.h>
#include <Renderer/Renderer.h>
#include <ScenePlugins/Bindings.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <thread>

namespace Ace::Workshop
{
    namespace
    {
        constexpr Scene::Id TaskLight = 314;
        constexpr Scene::Id LampPart = 20;

        const Mechanisms::Door* Door(const Scene::Actor& actor)
        {
            for (const auto& part : actor.components)
                if (const auto* object = std::get_if<Reflect::Object>(&part.data); object && object->Describe().id == 4101)
                    return &object->Read<Mechanisms::Door>();
            return nullptr;
        }

        void AddFixture(Scene::Map& map, Scene::Id id, const Fixture& fixture, std::span<const Render::Item> parts)
        {
            const auto pose = Scene::Transform::Local(fixture.origin);
            const auto prefab = id + 10000;
            Scene::Prefab asset{prefab, 1, {}};
            for (const auto& part : parts)
            {
                const auto local = pose.Inverse() * part.transform;
                const auto signal = (fixture.name == "Portal" || fixture.name == "Wall switch")
                    && part.material.tint == 0xff9556;
                asset.components.push_back({asset.components.size() + 1, 0, Scene::Group::Presentation,
                    local, Scene::Mesh{signal ? SignalMesh : part.mesh, part.material.tint}});
            }
            map.library.emplace(prefab, std::move(asset));
            map.prefabNames.emplace(prefab, fixture.name);
            map.actorNames.emplace(id, fixture.name);
            map.level.placements.push_back({id, 0, 0, prefab, 1, pose, {}});
        }
    }

    Scene::Map Room(const std::filesystem::path& game, const Reflect::Registry& types)
    {
        const auto maps = game / "Content/Maps";
        std::ifstream source(maps / "Door.aceprefab"), placements(maps / "Studio.acelevel");
        if (!source || !placements)
            throw std::runtime_error("Missing Workshop sources in " + maps.string());
        Scene::Map map;
        auto door = Scene::Prefab::Load(source, types);
        map.prefabNames.emplace(door.id, "Pivot door");
        map.library.emplace(door.id, std::move(door));
        map.level = Scene::Level::Load(placements);
        map.actorNames = {{101, "Door left"}, {102, "Door right"}};

        Scene::World world(Scene::Mode::Edit);
        world.Mount(map.Bake());
        Projects::Project project;
        project.scene = maps / "Studio.acemap";
        project.values = {{"ViewSpan", 10}, {"LampOn", 1}};
        auto studio = Read(project);
        studio.Sync(world);
        std::vector<Fixture> groups;
        const auto count = studio.Draw(studio.Target(), &groups).size();
        const auto items = ExtractStudio(studio, studio.Target());
        groups.push_back({"Copper spool", count, items.at(count).transform.position});
        groups.push_back({"Jade spool", count + 1, items.at(count + 1).transform.position});
        for (std::size_t i = 0; i < groups.size(); ++i)
        {
            const auto& group = groups[i];
            if (group.name.empty())
                continue;
            const auto end = i + 1 < groups.size() ? groups[i + 1].first : items.size();
            const auto id = group.name == "Task lamp" ? TaskLight : 300 + i;
            AddFixture(map, id, group, std::span(items).subspan(group.first, end - group.first));
            if (group.name == "Task lamp")
                map.library.at(map.At(id).prefab).components.push_back(
                    {LampPart, 0, Scene::Group::Simulation, {}, types.Create(4201)});
        }
        // Both leaves use the same local hinge geometry.
        map.At(102).local.x = map.At(102).local.x * -1;
        map.Bake();
        return map;
    }

    std::vector<Render::Item> DrawRoom(const Scene::World& world)
    {
        std::vector<Render::Item> items;
        bool open = false;
        for (auto item : Render::Extract(world))
        {
            if (item.mesh != DoorMesh)
            {
                if (item.material.tint == 0xfff1a8)
                {
                    for (const auto& part : world.Read(world.Find(item.id)).components)
                        if (const auto* lamp = std::get_if<Reflect::Object>(&part.data);
                            lamp && lamp->Describe().id == 4201 && !lamp->Read<Mechanisms::Lamp>().lit)
                            item.material.tint = 0x526576;
                }
                if (item.mesh == Render::Spindle && item.material.tint == 0xff8251)
                    item.material = {0xff8251, Render::Checker, 6, 1};
                items.push_back(item);
                continue;
            }
            const auto* door = Door(world.Read(world.Find(item.id)));
            if (!door)
                throw std::invalid_argument("Door mesh requires a door component");
            open |= door->open;
            const float angle = door->open ? -door->angle * std::numbers::pi_v<float> / 180.f : 0;
            std::vector<RHI::Instance> boxes;
            Leaf(boxes, {}, -1, angle, item.material.tint);
            for (auto part : Render::Extract(boxes))
            {
                part.id = item.id;
                part.pivot = item.pivot;
                part.transform = item.transform * part.transform;
                items.push_back(part);
            }
        }
        for (auto& item : items)
            if (item.mesh == SignalMesh)
            {
                item.mesh = Render::Box;
                item.material.tint = open ? 0x70ffe5 : 0xff9556;
            }
        Finish(items);
        for (auto& item : items)
            if (const auto tint = Graph::Highlight(world.Read(world.Find(item.id))))
                item.material.tint = *tint;
        Scene::PresentPlugins(world, items);
        return items;
    }

    void Toggle(Scene::World& world, const std::set<Scene::Id>& actors, Graph::Session& scripts)
    {
        scripts.Activate(actors);
        Scene::ActivatePlugins(world, actors, scripts);
        const auto handles = world.Actors();
        const bool selected = std::ranges::any_of(handles, [&](auto handle) {
            if (!actors.contains(handle.actor))
                return false;
            const auto& actor = world.Read(handle);
            return Door(actor) || std::ranges::any_of(actor.components, [](const auto& part) {
                const auto* object = std::get_if<Reflect::Object>(&part.data);
                return object && object->Describe().id == Graph::ActorEvents::Type;
            });
        });
        for (const auto handle : handles)
        {
            if (selected && !actors.contains(handle.actor))
                continue;
            for (const auto& part : world.Read(handle).components)
                if (const auto* object = std::get_if<Reflect::Object>(&part.data); object && object->Describe().id == 4101)
                {
                    const bool enabled = !object->Read<Mechanisms::Door>().open;
                    if (!scripts.Signal(handle, part.id, 23, enabled))
                        world.Object(handle, part.id).Call(enabled ? 21 : 22);
                }
        }
    }

    int PlayScene(std::span<const std::string> args, const Reflect::Registry& types,
                  std::span<const std::filesystem::path> packs)
    {
        const bool graphCheck = args.size() == 2 && args[1] == "--check-graph";
        const bool aiCheck = args.size() == 2 && args[1] == "--check-ai";
        const bool verify = graphCheck || aiCheck || (args.size() == 2 && args[1] == "--check");
        const bool capture = args.size() == 3 && args[1] == "--capture";
        if (!verify && !capture && args.size() != 1)
            throw std::invalid_argument("Expected --scene FILE.acescene [--check | --check-graph | --check-ai | --capture FILE.bmp]");
        const std::filesystem::path path(args.front());
        const auto map = Scene::Map::Load(path, types);
        Scene::GameInstance game;
        game.Editor().Mount(map.Bake());
        auto& world = game.StartPlay();
        Graph::Session scripts(world, map);
        scripts.BeginPlay();
        scripts.Run();
        if (!scripts.Debug().fault.empty())
            throw std::runtime_error(scripts.Debug().fault);
        if (aiCheck)
        {
            std::cout << AI::Probe(world, map);
            return 0;
        }
        AI::Session agents(world, map);
        const auto use = [&](const std::set<Scene::Id>& actors) {
            Toggle(world, actors, scripts);
            scripts.Run();
            if (!scripts.Debug().fault.empty())
                throw std::runtime_error(scripts.Debug().fault);
        };
        constexpr int width = 1280, height = 720;
        std::optional<App::Window> window;
        if (!verify && !capture)
            window.emplace(L"Ace Workshop   |   Space activate    F4 possess    Tab next pawn    WASD move    Wheel zoom    Esc exit", width, height);
        RHI::Device device(window ? window->Handle() : nullptr, width, height);
        Render::Renderer renderer(device);
        Render::Library library;
        Assets::Package package;
        const auto gallery = path.parent_path() / "Gallery.acepack";
        if (std::filesystem::is_regular_file(gallery))
            package = Assets::Load(gallery);
        for (const auto& pack : packs)
            package = Assets::Merge(std::move(package), Assets::Load(pack));
        library.Load(renderer, device, package);
        Render::View view(width, height);
        Render::Camera lens;
        lens.pivot.y = .78f;
        lens.distance = 14.5f;
        view.Set(lens);
        const auto draw = [&] {
            auto items = DrawRoom(world);
            for (const auto& item : items)
                if (!library.Contains(item.mesh))
                    throw std::runtime_error("Unresolved mesh " + std::to_string(item.mesh) + " in " + path.string());
            return renderer.Draw(device, view, library.Expand(items));
        };
        if (capture)
        {
            const auto stats = draw();
            device.CaptureBmp(args[2]);
            std::cout << "Captured Workshop, " << world.Size() << " actors, " << stats.visible << " visible parts\n";
            return 0;
        }
        if (verify)
        {
            const auto stats = draw();
            const auto before = device.ReadPixels(0, 0, width, height);
            use({});
            world.Tick(.05f);
            draw();
            if (!stats.visible || before == device.ReadPixels(0, 0, width, height))
                throw std::runtime_error("Standalone interaction did not change the view");
            if (graphCheck)
            {
                const auto angle = std::get<float>(world.Object(world.Find(101), 1).Get(11));
                const auto lit = [&] { return world.Object(world.Find(TaskLight), LampPart).Read<Mechanisms::Lamp>().lit; };
                if (scripts.Size() < 2 || !lit() || !Door(world.Read(world.Find(101)))->open
                    || std::get<float>(scripts.Get(101, 1)) != angle || !scripts.Debug().steps)
                    throw std::runtime_error("Door graph failed to read the override or illuminate the lamp");
                use({101});
                if (lit() || Door(world.Read(world.Find(101)))->open)
                    throw std::runtime_error("Switch off event failed");
                std::cout << "AceGraph standalone passed, " << scripts.Size() << " instances, angle "
                    << angle << " deg, switch on and off, " << scripts.Debug().steps << " instructions\n";
            }
            std::cout << "Standalone Workshop scene passed, " << world.Size() << " actors, "
                      << stats.visible << " visible parts\n";
            return 0;
        }
        Player::Controller player;
        using Clock = std::chrono::steady_clock;
        auto last = Clock::now();
        while (window->Poll())
        {
            const auto now = Clock::now();
            const auto dt = std::min(.06f, std::chrono::duration<float>(now - last).count());
            last = now;
            view.Resize(window->Width(), window->Height(), window->DpiScale());
            player.Update(world, view, Render::Sample(*window, dt));
            for (const auto& event : window->Events())
            {
                if (event.input == App::Input::Key && event.value == 27)
                    return 0;
                if (event.input == App::Input::Key && event.value == ' ')
                    use(player.Targets());
                if (event.input == App::Input::Wheel)
                    view.Zoom(float(event.value) / 120);
            }
            if (!view.Ready())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }
            if (!player.Controlled())
                view.Orbit(dt * float(int(window->Held('D')) - int(window->Held('A'))), 0);
            scripts.Timers(dt);
            scripts.Run();
            if (!scripts.Debug().fault.empty())
                throw std::runtime_error(scripts.Debug().fault);
            agents.Advance(dt, player.Controlled());
            world.Tick(dt);
            draw();
            device.Present();
        }
        return 0;
    }
}
