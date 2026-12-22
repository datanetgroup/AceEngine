#include <LevelEditor/VisualClasses.h>

#include <GraphCompiler/Source.h>

#include <algorithm>
#include <cctype>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        using Scene::Id;

        void Require(bool good, const std::string& message)
        {
            if (!good)
                throw std::invalid_argument(message);
        }

        unsigned Advance(unsigned revision)
        {
            if (revision == std::numeric_limits<unsigned>::max())
                throw std::length_error("Visual class revision limit reached");
            return revision + 1;
        }

        Scene::Map PreviewMap(const std::string& name, const Scene::Prefab& root, const std::string& script)
        {
            Scene::Map map;
            map.library.emplace(1, root);
            map.prefabNames.emplace(1, name);
            map.level = {1, {{1, 0, 0, 1, root.revision, {}, {}}}};
            if (!script.empty())
                map.scripts.emplace(1, script);
            return map;
        }

        std::string Key(std::string name)
        {
            Require(!name.empty() && name.size() <= 48 && name.front() != ' ' && name.back() != ' '
                && std::ranges::all_of(name, [](unsigned char ch) {
                    return ch < 128 && (std::isalnum(ch) || ch == ' ' || ch == '_' || ch == '-');
                }), "Use 1 to 48 letters, digits, spaces, underscores or hyphens for the class name");
            std::ranges::transform(name, name.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            return name;
        }
    }

    const ClassLibrary::Asset& ClassLibrary::At(Id id) const
    {
        const auto it = assets.find(id);
        if (it == assets.end())
            throw std::invalid_argument("Missing visual class #" + std::to_string(id));
        return it->second;
    }

    const Scene::Prefab& ClassLibrary::Prototype(Id id) const
    {
        return resolved.at(At(id).id).prefab;
    }

    const std::string& ClassLibrary::Script(Id id) const
    {
        return resolved.at(At(id).id).script;
    }

    bool ClassLibrary::UsesMesh(Id id, Scene::Id mesh) const
    {
        return std::ranges::any_of(Prototype(id).components, [&](const auto& part) {
            const auto* model = std::get_if<Scene::Mesh>(&part.data);
            return model && model->asset == mesh;
        });
    }

    void ClassLibrary::Validate(const std::set<Id>& meshes) const
    {
        for (const auto& [id, entry] : resolved)
            for (const auto& part : entry.prefab.components)
                if (const auto* model = std::get_if<Scene::Mesh>(&part.data); model && !meshes.contains(model->asset))
                    throw std::invalid_argument(At(id).name + " is missing mesh " + std::to_string(model->asset));
    }

    Scene::Map ClassLibrary::Preview(Id id) const
    {
        const auto& asset = At(id);
        auto map = PreviewMap(asset.name, Prototype(asset.parent ? asset.parent : id), Script(id));
        map.At(1).changes = asset.changes;
        return map;
    }

    void ClassLibrary::Build()
    {
        resolved.clear();
        std::set<std::string> names;
        std::set<Id> visiting;
        const auto visit = [&](auto&& self, Id id) -> const Definition& {
            if (const auto found = resolved.find(id); found != resolved.end())
                return found->second;
            const auto& asset = At(id);
            Require(asset.id && asset.revision && asset.revision <= serial, "Invalid class identity or revision");
            Require(visiting.insert(id).second, "Circular parent link in visual class " + asset.name);
            Require(visiting.size() <= 64, "Visual class inheritance is too deep");
            Require(names.insert(Key(asset.name)).second, "A class called " + asset.name + " already exists");
            Definition result;
            if (asset.parent)
            {
                const auto& parent = self(self, asset.parent);
                // Cached parents are no longer in the recursion stack.
                result.depth = parent.depth + 1;
                Require(result.depth <= 64, "Visual class inheritance is too deep");
                auto map = PreviewMap(asset.name, parent.prefab, {});
                map.At(1).changes = asset.changes;
                const auto baked = map.Bake();
                result.prefab = {1, std::max(parent.prefab.revision, asset.revision), baked.actors.front().components};
                result.script = asset.script.empty() ? parent.script : asset.script;
            }
            else
            {
                result.prefab = asset.root;
                result.prefab.id = 1;
                result.prefab.revision = asset.revision;
                result.script = asset.script;
            }
            result.prefab.Validate();
            if (!result.script.empty())
            {
                const auto source = Graph::Source::Decode(result.script);
                for (const auto& [node, data] : source.nodes)
                    Require(!data.action.target.actor, "Class " + asset.name + " node " + std::to_string(node)
                        + " targets a level actor. Bind the graph to Self.");
                Graph::Cook(PreviewMap(asset.name, result.prefab, result.script));
            }
            visiting.erase(id);
            return resolved.emplace(id, std::move(result)).first->second;
        };
        for (const auto& [id, asset] : assets)
            visit(visit, id);
    }

    void ClassLibrary::Resolve(Scene::Map& scene) const
    {
        if (scene.classes.empty())
            return;
        for (const auto& [local, id] : scene.classes)
        {
            const auto& prototype = Prototype(id);
            auto& prefab = scene.library.at(local);
            Require(prototype.revision >= prefab.revision, "Restore the newer class library for " + At(id).name);
            prefab = prototype;
            prefab.id = local;
            scene.prefabNames.at(local) = At(id).name;
            if (Script(id).empty())
                scene.scripts.erase(local);
            else
                scene.scripts[local] = Script(id);
        }
        scene.Bake();
        // Validate exposed variable overrides without requiring unrelated
        // work-in-progress graphs in this document to compile.
        std::map<Id, Graph::Program> programs;
        for (const auto& [key, text] : scene.arguments)
        {
            const auto local = scene.At(key.first).prefab;
            if (!scene.classes.contains(local))
                continue;
            if (!programs.contains(local))
                programs.emplace(local, Graph::Compile(Graph::Source::Decode(scene.scripts.at(local)), scene, local));
            programs.at(local).Argument(key.second, text, key.first);
        }
    }

    ClassLibrary::Id ClassLibrary::Insert(Asset draft)
    {
        Require(assets.size() < 4096, "Too many visual classes");
        ClassLibrary next = *this;
        std::random_device random;
        Id id{};
        do { id = (Id(random()) << 32) | Id(random()); } while (!id || assets.contains(id));
        draft.id = id;
        draft.revision = next.serial = Advance(serial);
        next.assets.emplace(id, std::move(draft));
        next.Build();
        *this = std::move(next);
        return id;
    }

    ClassLibrary::Id ClassLibrary::Create(std::string name, std::vector<Scene::Component> components, std::string graph)
    {
        return Insert({0, 0, std::move(name), 0, {1, 1, std::move(components)}, {}, std::move(graph)});
    }

    ClassLibrary::Id ClassLibrary::FromActor(std::string name, const Scene::Map& level, Id actor)
    {
        const auto prefab = level.At(actor).prefab;
        const auto world = level.Bake();
        const auto& owner = *std::ranges::find(world.actors, actor, &Scene::Actor::id);
        const auto script = level.scripts.find(prefab);
        return Create(std::move(name), owner.components, script == level.scripts.end() ? "" : script->second);
    }

    ClassLibrary::Id ClassLibrary::Child(std::string name, Id parent)
    {
        At(parent);
        return Insert({0, parent, std::move(name), 0, {}, {}, {}});
    }

    void ClassLibrary::Update(Id id, const Scene::Map& preview)
    {
        preview.Bake();
        Require(preview.library.size() == 1 && preview.level.id == 1 && preview.level.placements.size() == 1
            && preview.At(1).prefab == 1 && !preview.At(1).target && preview.At(1).local == Scene::Transform{}
            && preview.arguments.empty() && preview.classes.empty(), "Expected an isolated class preview");
        ClassLibrary next = *this;
        auto& asset = next.assets.at(id);
        asset.revision = next.serial = Advance(serial);
        const auto graph = preview.scripts.contains(1) ? preview.scripts.at(1) : std::string{};
        if (asset.parent)
        {
            std::ostringstream inherited, proposed;
            Prototype(asset.parent).Save(inherited);
            preview.library.at(1).Save(proposed);
            Require(inherited.view() == proposed.view(), "Edit inherited components on the parent class");
            asset.changes = preview.At(1).changes;
            asset.script = graph == Script(asset.parent) ? std::string{} : graph;
        }
        else
        {
            Require(preview.At(1).changes.empty(), "Edit class defaults in the root preview");
            asset.root = preview.library.at(1);
            asset.root.revision = asset.revision;
            asset.script = graph;
        }
        next.Build();
        *this = std::move(next);
    }
}
