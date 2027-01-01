#include <LevelEditor/Project.h>

#include <Projects/Descriptor.h>

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    void Project::CheckClient(const Scene::Map& scene) const
    {
        if (!scene.agentTrees.empty() && !supportsAgents)
            throw std::invalid_argument("State Trees work in editor play. Enable AgentAI in the game's client before launching or packaging.");
    }

    std::vector<std::string> ProjectsIn(const fs::path& root)
    {
        std::vector<std::string> names;
        for (const auto& game : fs::directory_iterator(root / "Games"))
        {
            const auto directory = game.path();
            const auto path = directory / (directory.filename().string() + ".aceproject");
            if (fs::is_regular_file(path))
            {
                const auto descriptor = Projects::ReadProject(path);
                if (!descriptor.editorModules.empty())
                    names.push_back(descriptor.name);
            }
        }
        std::ranges::sort(names);
        return names;
    }

    void AddModel(Scene::Map& scene, Id id)
    {
        if (scene.library.contains(id))
            throw std::runtime_error("Prefab and model ID collision " + std::to_string(id));
        Scene::Prefab asset{id, 1, {{1, 0, Scene::Group::Presentation, {}, Scene::Mesh{id, 0xffffff}}}};
        scene.library.emplace(id, std::move(asset));
        const auto name = id == 501 ? "Meter cube" : id == 502 ? "Block figure"
            : id == 503 ? "Signal" : "Mesh " + std::to_string(id);
        scene.prefabNames.emplace(id, name);
    }

    void AddGallery(Scene::Map& scene, const Assets::Package& package)
    {
        for (const auto& model : package.models)
            AddModel(scene, model.id);
    }

    void CheckDocument(const Project& project, const fs::path& root, const fs::path& scratch,
        const std::set<Id>& meshes)
    {
        Reflect::Registry registry;
        project.registerTypes(registry);
        auto map = project.initial(project.File(root).parent_path(), registry);
        Document document(std::move(map));
        if (const auto issues = document.Validate(meshes); !issues.empty())
            throw std::runtime_error("Initial level contains unresolved resources: " + issues.front());
        const auto initial = document.Map().Encode();
        bool found = false;
        for (const auto& placement : document.Map().level.placements)
        {
            document.Select({placement.id});
            if (!document.Details().empty())
            {
                found = true;
                break;
            }
        }
        if (document.Selected().empty())
            throw std::runtime_error("The test level needs an actor");
        const auto actor = *document.Selected().begin();
        const auto modify = [&](const Reflect::Value& value) {
            if (std::holds_alternative<float>(value))
                return Reflect::Value{37.f};
            if (std::holds_alternative<int>(value))
                return Reflect::Value{std::get<int>(value) == 1 ? 2 : 1};
            return Reflect::Value{!std::get<bool>(value)};
        };
        if (found)
        {
            const auto detail = document.Details().front();
            document.Set(detail.component, detail.field.id, modify(detail.value));
        }
        else
            document.Translate({.25f, 0, 0});
        if (!document.Undo() || document.Map().Encode() != initial || !document.Redo())
            throw std::runtime_error("Project property undo or redo lost state");
        const auto prefab = document.MakePrefab("Test variant");
        document.Place(prefab, Scene::Transform::Local({1, 0, 1}));
        const auto save = scratch / "Cycle.acescene";
        const auto expected = document.Map().Encode();
        document.Save(save);
        document.Reload(save, registry);
        if (document.Map().Encode() != expected)
            throw std::runtime_error("Scene reload changed overrides");
        document.Select({actor});
        document.Translate({.5f, 0, 0});
        const auto pose = document.Editor().Global(document.Editor().Find(actor));
        const auto edits = document.Map().Encode();
        const auto count = document.Editor().Size();
        for (int i = 0; i < 10; ++i)
        {
            document.Start(i % 2 ? Mode::Simulate : Mode::Play);
            auto& play = document.World();
            if (document.PlayActors() != count || play.Global(play.Find(actor)).position != pose.position)
                throw std::runtime_error("Play omitted an unsaved transform");
            if (project.use)
            {
                project.use(play, document.Selected(), document.Scripts());
                document.Scripts().Run();
                if (!document.Scripts().Debug().fault.empty())
                    throw std::runtime_error(document.Scripts().Debug().fault);
            }
            document.Pause();
            document.Step();
            play.Destroy(play.Find(actor));
            document.Stop();
            if (document.PlayActors() || document.Editor().Size() != count || document.Map().Encode() != edits
                || !document.Dirty() || document.Steps() != 1)
                throw std::runtime_error("Stopped play affected edits or retained actors");
        }
        std::cout << project.name << " editor verified, " << count << " actors, 10 play cycles, no live play actors\n";
    }
}
