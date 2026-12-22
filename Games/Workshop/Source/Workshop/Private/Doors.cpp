#include "Studio.h"

#include <World/Prefab.h>

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace Ace::Workshop
{
    namespace
    {
        constexpr std::array<Scene::Id, 2> PanelIds{101, 102};

        void Verify(Scene::Level level, Scene::Library library, Scene::GameInstance& game)
        {
            // Edit a copy of the real assets. The source files stay unchanged.
            auto& prefab = library.at(level.placements.at(0).prefab);
            level.Set(library, 101, 1, 11, 42.f);
            std::stringstream save;
            level.Save(save);
            ++prefab.revision;
            auto& mesh = std::get<Scene::Mesh>(prefab.components.at(1).data);
            mesh.asset = 9002;
            const auto reopened = Scene::Level::Load(save);
            auto& editor = game.Editor();
            editor.Mount(reopened.Bake(library));
            for (auto id : PanelIds)
            {
                const auto actor = editor.Find(id);
                const auto angle = editor.Object(actor, 1).Read<Mechanisms::Door>().angle;
                if (std::get<Scene::Mesh>(editor.Read(actor).Part(2).data).asset != 9002
                    || angle != (id == 101 ? 42.f : 80.f))
                    throw std::runtime_error("Door override or inherited mesh changed on reopen");
            }
            auto& play = game.StartPlay();
            const auto removed = play.Find(102);
            play.Object(play.Find(101), 1).Call(21);
            play.Destroy(removed);
            if (play.Size() != 1 || play.Alive(removed) || play.Target(play.Find(101)))
                throw std::runtime_error("Deleted actor still referenced in play");
            game.StopPlay();
            if (editor.Size() != 2 || editor.Alive(removed) || editor.Target(editor.Find(101)) != editor.Find(102)
                || editor.Object(editor.Find(101), 1).Read<Mechanisms::Door>().open)
                throw std::runtime_error("Play changed the editable level");
            std::cout << "Workshop prefab verified, two doors, shared mesh 9002, angles 42 and 80, play isolated\n";
        }
    }

    void OpenLevel(const Projects::Project& project, Scene::Engine& engine, Scene::GameInstance& game, bool verify)
    {
        const auto directory = project.scene.parent_path();
        auto levelPath = project.scene;
        levelPath.replace_extension(".acelevel");
        std::ifstream source(directory / "Door.aceprefab"), placements(levelPath);
        if (!source || !placements)
            throw std::runtime_error("Expected Door.aceprefab and " + levelPath.string());
        auto prefab = Scene::Prefab::Load(source, engine.Types());
        const auto id = prefab.id;
        const Scene::Library library{{id, std::move(prefab)}};
        auto level = Scene::Level::Load(placements);
        if (verify)
        {
            Verify(level, library, game);
            return;
        }
        game.Editor().Mount(level.Bake(library));
        auto& world = game.StartPlay();
        for (auto panel : PanelIds)
            world.Object(world.Find(panel), 1).Set(13, project.values.at("DoorOpen") == 1);
    }

    void Studio::Sync(Scene::World& world)
    {
        for (std::size_t i = 0; i < panels.size(); ++i)
        {
            const auto handle = world.Find(PanelIds[i]);
            panels[i] = {handle, world.Global(handle, 2).position,
                std::get<Scene::Mesh>(world.Read(handle).Part(2).data),
                world.Object(handle, 1).Read<Mechanisms::Door>()};
        }
    }

    void Studio::Switch(Scene::World& world, std::size_t panel, bool open)
    {
        auto& view = panels.at(panel);
        auto& object = world.Object(view.owner, 1);
        object.Call(23, std::array{Reflect::Value{open}});
        view.door = object.Read<Mechanisms::Door>();
    }

    Travel Studio::Target() const
    {
        return {panels[0].door.open ? 1.f : 0.f, panels[1].door.open ? 1.f : 0.f};
    }
}
