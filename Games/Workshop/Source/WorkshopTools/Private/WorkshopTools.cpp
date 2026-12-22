#include <LevelEditor/Project.h>
#include <Mechanisms/Door.h>
#include <Workshop/Room.h>

#include <fstream>
#include <sstream>

namespace Ace::Edit
{
    void BindWorkshopTools(Project& project)
    {
        project.level = "Studio";
        project.actionName = "Toggle doors";
        project.meshes.insert(Workshop::DoorMesh);
        project.meshes.insert(Workshop::SignalMesh);
        project.registerTypes = Reflect::RegisterMechanisms;
        project.initial = [](const fs::path& game, const Reflect::Registry& types) {
            auto scene = Workshop::Room(game, types);
            const auto path = game / "Content/Graphs/Switch.acegraph";
            std::ifstream input(path);
            if (!input)
                throw std::runtime_error("Missing visual script " + path.string());
            std::ostringstream data;
            data << input.rdbuf();
            scene.scripts.emplace(scene.At(101).prefab, Graph::Source::Decode(data.str()).Encode());
            return scene;
        };
        project.extract = Workshop::DrawRoom;
        project.use = Workshop::Toggle;
        project.standalone = true;
        project.camera.yaw = -.5585f;
        project.camera.tilt = .5585f;
        project.camera.pivot.y = .78f;
        project.camera.distance = 14.5f;
        project.report = [](const Scene::World& world) {
            return std::to_string(world.Size()) + " actors in the studio";
        };
    }
}
