#include <LevelEditor/Project.h>
#include <GraphRuntime/ActorEvents.h>
#include <RTSWorld/Army.h>
#include <RTSWorld/Objective.h>

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        Scene::Map Markers(const fs::path& game, const Reflect::Registry& types)
        {
            const auto directory = game / "Content/Maps";
            std::ifstream source(directory / "Army.aceprefab"), placements(directory / "Armies.acelevel");
            if (!source || !placements)
                throw std::runtime_error("Missing army editor fixtures");
            auto asset = Scene::Prefab::Load(source, types);
            Scene::Map scene;
            scene.prefabNames.emplace(asset.id, "Army marker");
            scene.library.emplace(asset.id, std::move(asset));
            scene.level = Scene::Level::Load(placements);
            scene.actorNames = {{201, "North company"}, {202, "South company"}, {RTS::Objective::Actor, "Capture beacon"}};
            auto beacon = RTS::BeaconScene();
            scene.library.merge(beacon.library);
            scene.prefabNames.merge(beacon.prefabNames);
            scene.level.placements.push_back(beacon.level.placements.front());
            auto text = RTS::ReadObjective(game / "Content/Graphs/Hold.acegraph");
            scene.scripts.emplace(RTS::Objective::Prefab, Graph::Source::Decode(text).Encode());
            return scene;
        }

        void Visit(const Scene::World& world, auto operation)
        {
            for (auto handle : world.Actors())
                for (const auto& part : world.Read(handle).components)
                    if (const auto* object = std::get_if<Reflect::Object>(&part.data);
                        object && object->Describe().id == 5101)
                        operation(handle, part.id, object->Read<RTS::Army>());
        }

        std::vector<Render::Item> Extract(const Scene::World& world)
        {
            auto items = Render::Extract(world);
            for (auto& item : items)
                if (const auto tint = Graph::Highlight(world.Read(world.Find(item.id))))
                    item.material.tint = *tint;
            for (const auto actor : world.Actors())
                for (const auto& part : world.Read(actor).components)
                    if (const auto* object = std::get_if<Reflect::Object>(&part.data);
                        object && object->Describe().id == 5102)
                    {
                        const auto pose = world.Global(actor, part.id);
                        const auto marker = [&](Scene::Vec3 p, Scene::Vec3 size, unsigned tint) {
                            items.push_back({actor.actor, Render::Box, pose * Scene::Transform::Local(p, {}, size),
                                {tint}, false, world.Global(actor)});
                        };
                        marker({0, 2, 0}, {35, 4, 35}, 0x384555);
                        marker({0, 22, 0}, {7, 42, 7}, 0xffc767);
                        marker({0, 50, 0}, {16, 16, 16}, 0xffdf7c);
                    }
            Visit(world, [&](Scene::Handle owner, Scene::Id part, const RTS::Army& army) {
                const auto pivot = world.Global(owner);
                const auto origin = world.Global(owner, part);
                const auto color = army.team == 1 ? 0x54cdffu : 0xff735eu;
                const float spacing = float(army.spacing) * .01f;
                const float width = float(std::min(army.columns, army.count)) * spacing;
                const float length = float((army.count + army.columns - 1) / army.columns) * spacing;
                const auto block = [&](Scene::Vec3 p, Scene::Vec3 scale, unsigned tint) {
                    items.push_back({owner.actor, Render::Box, origin * Scene::Transform::Local(p, {}, scale),
                        {tint}, false, pivot});
                };
                // A fixed number of tiles previews the authored footprint.
                // Rendering never creates a world object for each simulation unit.
                const float cx = (width - spacing) / 2, cz = (length - spacing) / 2;
                const auto base = army.team == 1 ? 0x173e58u : 0x5b2a34u;
                block({cx, 1, cz}, {width, 2, length}, base);
                const int cols = std::min({25, army.count, army.columns});
                const int rows = std::min(10, (army.count + army.columns - 1) / army.columns);
                const float dx = width / float(cols), dz = length / float(rows);
                for (int j = 0; j < rows; ++j)
                    for (int i = 0; i < cols; ++i)
                    {
                        const float x = dx * (float(i) + .5f) - spacing * .5f;
                        const float z = dz * (float(j) + .5f) - spacing * .5f;
                        block({x, 5, z}, {dx * .75f, 6, dz * .75f}, color);
                    }
                block({0, 40, 0}, {6, 80, 6}, 0xffffff);
                block({32, 68, 0}, {60, 25, 4}, color);
            });
            return items;
        }
    }

    void BindRTSEditor(Project& project)
    {
        project.level = "Armies";
        project.ruleFile = "Hold.acecode";
        project.ruleAsset = RTS::Objective::Prefab;
        project.checkRule = [](const std::string& bytecode) {
            RTS::Objective validated(bytecode, 10, 42);
        };
        project.registerTypes = [](Reflect::Registry& types) {
            Reflect::RegisterRTSWorld(types);
            Graph::RegisterActorEvents(types);
        };
        project.actionName = "Activate";
        project.use = [](Scene::World&, const Selection& actors, Graph::Session& scripts) {
            scripts.Activate(actors);
        };
        project.initial = Markers;
        project.extract = Extract;
        project.camera.yaw = -.2f;
        project.camera.tilt = .86f;
        project.camera.distance = 940;
        project.camera.nearPlane = 2;
        project.grid = true;
        project.report = [](const Scene::World& world) {
            std::uint64_t total = 0;
            Visit(world, [&](Scene::Handle, Scene::Id, const RTS::Army& army) {
                total += static_cast<unsigned>(army.count);
            });
            return std::to_string(total) + " units from army markers";
        };
    }
}
