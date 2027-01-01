#include <LevelEditor/Project.h>
#include <GraphRuntime/ActorEvents.h>
#include <Mechanisms/Door.h>
#include <Workshop/Room.h>

#include <fstream>
#include <sstream>

namespace Ace::Edit
{
    void BindWorkshopTools(Project& project)
    {
        project.level = "Studio";
        project.actionName = "Activate";
        project.inspectors.Add({"workshop.surfaces", "Surface list", AssetsUI::Subject::Mesh,
            [](const AssetsUI::Snapshot& mesh) {
                using namespace AssetsUI;
                Panel rows{Heading{mesh.name}, Note{"Choose a material slot to inspect."}};
                for (std::size_t i = 0; i < mesh.slots.size(); ++i)
                {
                    const auto& slot = mesh.slots[i];
                    rows.emplace_back(Controls{{{Preview::SelectSlot, slot.name, "Select this mesh slot", i,
                        i == mesh.selected}}, slot.texture ? "Textured" : "Solid"});
                }
                return rows;
            }});
        project.meshes.insert(Workshop::DoorMesh);
        project.meshes.insert(Workshop::SignalMesh);
        project.registerTypes = [](Reflect::Registry& types) {
            Reflect::RegisterMechanisms(types);
            Graph::RegisterActorEvents(types);
        };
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
        project.supportsAgents = true;
        project.camera.yaw = -.5585f;
        project.camera.tilt = .5585f;
        project.camera.pivot.y = .78f;
        project.camera.distance = 14.5f;
        project.report = [](const Scene::World& world) {
            return std::to_string(world.Size()) + " actors in the studio";
        };
    }
}
