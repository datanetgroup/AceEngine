#include <LevelEditor/Document.h>
#include <AssetEditor/Definitions.h>
#include <GraphRuntime/ActorEvents.h>
#include <World/Fields.h>

#include <AssetTools/Cook.h>

#include <algorithm>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        std::unique_ptr<Scene::GameInstance> Mount(const Scene::Map& map)
        {
            auto game = std::make_unique<Scene::GameInstance>();
            game->Editor().Mount(map.Bake());
            return game;
        }

        void Write(const Scene::Map& map, const fs::path& path)
        {
            if (path.extension() != ".acescene")
                throw std::invalid_argument("Expected an .acescene file");
            if (fs::exists(path))
            {
                std::ifstream previous(path, std::ios::binary);
                std::string magic;
                unsigned version{};
                if (!(previous >> magic >> version) || magic != "AceScene" || version < 1 || version > 5)
                    throw std::runtime_error("Preserving unknown file " + path.string());
            }
            const auto data = map.Encode();
            AssetTools::Publish(path, Assets::Bytes(data.begin(), data.end()));
        }

        Id TakeId(Id& next)
        {
            if (next == std::numeric_limits<Id>::max())
                throw std::length_error("Scene ID space exhausted");
            return next++;
        }

        Id Single(const Selection& selection)
        {
            if (selection.size() != 1)
                throw std::invalid_argument("Select exactly one actor");
            return *selection.begin();
        }

        const Scene::Component& Part(const Scene::Map& map, const Scene::World& world, Id actor, Id part, bool defaults)
        {
            if (!defaults)
                return world.Read(world.Find(actor)).Part(part);
            const auto& parts = map.library.at(map.At(actor).prefab).components;
            auto it = std::ranges::find(parts, part, &Scene::Component::id);
            if (it == parts.end())
                throw std::invalid_argument("Missing component");
            return *it;
        }
    }

    Document::Document(Scene::Map map) { Install(std::move(map)); }

    void Document::Install(Scene::Map map)
    {
        CheckEditable();
        auto fresh = Mount(map);
        std::deque<Snapshot> data;
        data.push_back({std::move(map), {}, "Opened scene", ++serial});
        history.swap(data);
        cursor = 0;
        saved = serial;
        game = std::move(fresh);
        ReserveIds();
    }

    void Document::ReserveIds()
    {
        const auto after = [](Id id) { return id + Id(id < std::numeric_limits<Id>::max()); };
        nextActor = std::max(nextActor, Id{1});
        nextPrefab = std::max(nextPrefab, Id{1});
        for (const auto& actor : Map().level.placements)
            nextActor = std::max(nextActor, after(actor.id));
        if (!Map().library.empty())
            nextPrefab = std::max(nextPrefab, after(Map().library.rbegin()->first));
    }

    void Document::CheckEditable() const
    {
        if (mode != Mode::Edit)
            throw std::logic_error("Stop the play session before editing");
    }

    Scene::World& Document::World() const
    {
        return game->Playing() ? *game->Playing() : game->Editor();
    }

    void Document::Select(Selection ids)
    {
        CheckEditable();
        for (auto id : ids)
            Map().At(id);
        std::erase_if(ids, [&](Id id) { return !Map().Info(id).Selectable(); });
        history.at(cursor).selection = std::move(ids);
    }

    void Document::Inspect(Id actor)
    {
        if (mode == Mode::Edit || !World().Alive(World().Find(actor)))
            throw std::invalid_argument("Select an active play instance");
        Map().At(actor);
        inspected = {actor};
    }

    void Document::Change(std::string name, const std::function<void(Scene::Map&, Selection&)>& action)
    {
        CheckEditable();
        auto next = Current();
        action(next.map, next.selection);
        auto fresh = Mount(next.map);
        for (auto id : next.selection)
            next.map.At(id);
        next.action = std::move(name);
        next.revision = ++serial;
        while (history.size() > cursor + 1)
            history.pop_back();
        history.push_back(std::move(next));
        if (history.size() > 100)
            history.pop_front();
        cursor = history.size() - 1;
        game = std::move(fresh);
        ReserveIds();
    }

    void Document::Restore(std::size_t index)
    {
        game = Mount(history.at(index).map);
        cursor = index;
    }

    bool Document::Undo()
    {
        if (!CanUndo())
            return false;
        Restore(cursor - 1);
        return true;
    }

    bool Document::Redo()
    {
        if (!CanRedo())
            return false;
        Restore(cursor + 1);
        return true;
    }

    Id Document::PlaceMesh(Id asset, const std::string& name, const Scene::Transform& transform)
    {
        return *PlaceParts(name, {{1, 0, Scene::Group::Presentation, {}, Scene::Mesh{asset, 0xffffff}}},
            {&transform, 1}).begin();
    }

    Selection Document::PlaceParts(const std::string& name, const std::vector<Scene::Component>& parts,
                                   std::span<const Scene::Transform> poses)
    {
        // Reuse a pristine prototype without adopting edited defaults or scripts.
        for (const auto& [id, label] : Map().prefabNames)
            if (label == name && !Map().scripts.contains(id) && !Map().classes.contains(id))
            {
                std::ostringstream a, b;
                Scene::Prefab{id, 1, parts}.Save(a);
                Map().library.at(id).Save(b);
                if (a.view() == b.view())
                    return PlaceBatch(id, poses);
            }
        Scene::Map source;
        const auto id = TakeId(nextPrefab);
        source.library.emplace(id, Scene::Prefab{id, 1, parts});
        source.prefabNames.emplace(id, name);
        return PlaceBatch(id, poses, &source);
    }

    void Document::SetWorld(Scene::WorldSettings settings)
    {
        if (settings != Map().settings)
            Change("Changed world settings", [&](auto& map, auto&) { map.settings = settings; });
    }

    bool Document::UsesMesh(Id asset) const
    {
        // Deleting content must not make an undo or redo state impossible to render.
        for (const auto& snapshot : history)
        {
            for (const auto& [id, prefab] : snapshot.map.library)
                for (const auto& part : prefab.components)
                    if (const auto* mesh = std::get_if<Scene::Mesh>(&part.data); mesh && mesh->asset == asset)
                        return true;
            for (const auto& actor : snapshot.map.level.placements)
                for (const auto& [key, change] : actor.changes)
                    if (!change.type && key.second == Scene::MeshAsset
                        && std::get<Reflect::AssetRef>(Reflect::Parse(Reflect::AssetRef{}, change.text)).id == asset)
                        return true;
        }
        return false;
    }

    Id Document::Place(Id prefab, const Scene::Transform& transform, const Scene::Map* source)
    {
        return *PlaceBatch(prefab, {&transform, 1}, source).begin();
    }

    Selection Document::PlaceBatch(Id prefab, std::span<const Scene::Transform> poses, const Scene::Map* source)
    {
        if (poses.empty() || poses.size() > 100000)
            throw std::invalid_argument("Invalid number of actors to place");
        Selection placed;
        const auto label = poses.size() == 1 ? "Placed prefab" : "Placed " + std::to_string(poses.size()) + " actors";
        Change(label, [&](auto& map, auto& selection) {
            if (source && !map.library.contains(prefab))
            {
                map.library.emplace(prefab, source->library.at(prefab));
                if (source->prefabNames.contains(prefab))
                    map.prefabNames.emplace(prefab, source->prefabNames.at(prefab));
                if (source->scripts.contains(prefab))
                    map.scripts.emplace(prefab, source->scripts.at(prefab));
                if (source->classes.contains(prefab))
                    map.classes.emplace(prefab, source->classes.at(prefab));
            }
            const auto version = map.library.at(prefab).revision;
            for (const auto& transform : poses)
            {
                const auto actor = TakeId(nextActor);
                map.level.placements.push_back({actor, 0, 0, prefab, version, transform, {}});
                placed.insert(actor);
            }
            selection = placed;
        });
        return placed;
    }

    void Document::Move(const std::map<Id, Scene::Transform>& worldPoses)
    {
        if (worldPoses.empty())
            return;
        Change("Transformed selection", [&](auto& map, auto&) {
            // Derive local coordinates from the new parent pose when both
            // parent and child are part of the same transaction.
            std::map<Id, Scene::Transform> resolved = worldPoses;
            const auto global = [&](auto&& recurse, Id id) -> Scene::Transform {
                if (!id)
                    return {};
                if (auto found = resolved.find(id); found != resolved.end())
                    return found->second;
                const auto& item = Map().At(id);
                const auto value = recurse(recurse, item.parent) * item.local;
                resolved.emplace(id, value);
                return value;
            };
            for (const auto& [id, pose] : worldPoses)
            {
                auto& item = map.At(id);
                item.local = global(global, item.parent).Inverse() * pose;
            }
        });
    }

    void Document::Translate(Scene::Vec3 delta)
    {
        std::map<Id, Scene::Transform> poses;
        for (auto id : Selected())
        {
            auto pose = Editor().Global(Editor().Find(id));
            pose.position = pose.position + delta;
            poses.emplace(id, pose);
        }
        Move(poses);
    }

    void Document::Duplicate()
    {
        if (Selected().empty())
            return;
        Change("Duplicated selection", [&](auto& map, auto& selection) {
            std::map<Id, Id> copies;
            for (auto id : selection)
                copies.emplace(id, TakeId(nextActor));
            selection.clear();
            for (const auto& [source, id] : copies)
            {
                auto clone = Map().At(source);
                clone.id = id;
                if (copies.contains(clone.target))
                    clone.target = copies.at(clone.target);
                if (copies.contains(clone.parent))
                    clone.parent = copies.at(clone.parent);
                else
                    clone.local.position.x += .5f;
                map.level.placements.push_back(std::move(clone));
                if (auto info = Map().Info(source); !info.Empty())
                    map.outliner.emplace(id, std::move(info));
                map.actorNames.emplace(id, Map().Name(source) + " copy");
                if (const auto tree = Map().agentTrees.find(source); tree != Map().agentTrees.end())
                    map.agentTrees.emplace(id, tree->second);
                for (const auto& [key, value] : Map().arguments)
                    if (key.first == source)
                        map.arguments.emplace(std::pair{id, key.second}, value);
                selection.insert(id);
            }
        });
    }

    void Document::Remove()
    {
        if (Selected().empty())
            return;
        Change("Deleted selection", [&](auto& map, auto& selection) {
            std::erase_if(map.level.placements, [&](const auto& item) { return selection.contains(item.id); });
            for (auto& item : map.level.placements)
            {
                if (selection.contains(item.target))
                    item.target = 0;
                if (selection.contains(item.parent))
                {
                    item.local = Editor().Global(Editor().Find(item.id));
                    item.parent = 0;
                }
            }
            std::erase_if(map.arguments, [&](const auto& entry) { return selection.contains(entry.first.first); });
            for (auto id : selection)
            {
                map.actorNames.erase(id);
                map.agentTrees.erase(id);
                map.outliner.erase(id);
            }
            selection.clear();
        });
    }

    void Document::Rename(std::string name)
    {
        Change("Renamed actor", [&](auto& map, const auto& selection) {
            map.actorNames[Single(selection)] = std::move(name);
        });
    }

    void Document::Link(Id target)
    {
        Change("Updated reference", [&](auto& map, const auto& selection) {
            map.At(Single(selection)).target = target;
        });
    }

    Id Document::MakePrefab(std::string name)
    {
        Id prefab{};
        Change("Created prefab", [&](auto& map, const auto& selection) {
            auto& item = map.At(Single(selection));
            const auto& actor = Editor().Read(Editor().Find(item.id));
            prefab = TakeId(nextPrefab);
            map.library.emplace(prefab, Scene::Prefab{prefab, 1, actor.components});
            map.prefabNames.emplace(prefab, std::move(name));
            if (map.scripts.contains(item.prefab))
                map.scripts.emplace(prefab, map.scripts.at(item.prefab));
            item.prefab = prefab;
            item.revision = 1;
            item.changes.clear();
        });
        return prefab;
    }

    std::vector<Detail> Document::Details(bool defaults, bool includeNative) const
    {
        std::vector<Detail> result;
        if (Selected().empty())
            return result;
        const auto& world = World();
        if (std::ranges::any_of(Selected(), [&](Id id) { return !world.Alive(world.Find(id)); }))
            return result;
        const auto first = *Selected().begin();
        const auto& actor = world.Read(world.Find(first));
        for (const auto& part : actor.components)
        {
            const auto native = !std::holds_alternative<Reflect::Object>(part.data);
            if (native && !includeNative)
                continue;
            const auto& source = Part(Map(), world, first, part.id, defaults);
            const auto& type = Scene::DescribePart(source);
            for (const auto& property : type.properties)
            {
                if (!property.info.edit || !property.info.save)
                    continue;
                const auto field = property.info.id;
                Detail detail{part.id, property.info, Scene::ReadField(source, field), false, false, native};
                bool compatible = true;
                for (auto id : Selected())
                {
                    const auto& placement = Map().At(id);
                    const auto& parts = Map().library.at(placement.prefab).components;
                    const auto it = std::ranges::find(parts, part.id, &Scene::Component::id);
                    if (it == parts.end() || it->data.index() != source.data.index() || Scene::DescribePart(*it).id != type.id)
                    {
                        compatible = false;
                        break;
                    }
                    const auto value = Scene::ReadField(Part(Map(), world, id, part.id, defaults), field);
                    detail.mixed |= Reflect::Format(detail.value) != Reflect::Format(value);
                    detail.overridden |= defaults ? Reflect::Format(value) != Reflect::Format(property.initial)
                        : placement.changes.contains({part.id, field});
                }
                if (compatible)
                    result.push_back(std::move(detail));
            }
        }
        std::ranges::stable_partition(result, [](const auto& field) { return !field.native; });
        return result;
    }

    void Document::Property(Id component, Reflect::Id field, const Reflect::Value* value, bool defaults)
    {
        if (Selected().empty())
            throw std::invalid_argument("Select an actor to edit");
        Change(defaults ? "Changed prefab" : "Changed property", [&](Scene::Map& map, auto& selection) {
            std::set<Id> edited;
            for (auto id : selection)
            {
                if (!defaults)
                {
                    if (value)
                        map.level.Set(map.library, id, component, field, *value);
                    else
                        map.level.Reset(id, component, field);
                    continue;
                }
                const auto source = map.At(id).prefab;
                CheckLocal(source);
                if (!edited.insert(source).second)
                    continue;
                auto& prefab = map.library.at(source);
                auto it = std::ranges::find(prefab.components, component, &Scene::Component::id);
                if (it == prefab.components.end())
                    throw std::invalid_argument("Missing component");
                const auto& properties = Scene::DescribePart(*it).properties;
                const auto found = std::ranges::find_if(properties, [&](auto& p) { return p.info.id == field; });
                if (found == properties.end() || !found->info.edit || !found->info.save)
                    throw std::invalid_argument("Field cannot be edited or saved");
                Scene::WriteField(*it, field, value ? *value : found->initial);
                ++prefab.revision;
            }
        });
    }

    void Document::Set(Id component, Reflect::Id field, const Reflect::Value& value, bool defaults)
    {
        Property(component, field, &value, defaults);
    }

    void Document::Reset(Id component, Reflect::Id field, bool defaults)
    {
        Property(component, field, nullptr, defaults);
    }

    void Document::Save(const fs::path& path)
    {
        CheckEditable();
        Write(Map(), path);
        MarkSaved();
    }

    void Document::MarkSaved()
    {
        CheckEditable();
        saved = Revision();
    }

    void Document::Autosave(const fs::path& path) const
    {
        if (mode == Mode::Edit && Dirty())
            Write(Map(), path);
    }

    void Document::Recover(const fs::path& path, const Reflect::Registry& types)
    {
        Recover(Scene::Map::Load(path, types));
    }

    void Document::Recover(Scene::Map recovered)
    {
        Change("Recovered autosave", [&](auto& map, auto& selection) {
            map = std::move(recovered);
            selection.clear();
        });
    }

    void Document::Reload(const fs::path& path, const Reflect::Registry& types)
    {
        Install(Scene::Map::Load(path, types));
    }

    std::vector<std::string> Document::Validate(const std::set<Id>& meshes) const
    {
        std::vector<std::string> report;
        const auto level = Map().Bake();
        for (const auto& actor : level.actors)
            for (const auto& part : actor.components)
                if (const auto* mesh = std::get_if<Scene::Mesh>(&part.data); mesh && !meshes.contains(mesh->asset))
                    report.push_back(Map().Name(actor.id) + " is missing mesh " + std::to_string(mesh->asset));
        return report;
    }

    void Document::AssignTree(Id tree)
    {
        if (Selected().empty())
            throw std::invalid_argument("Select a Pawn or Character in the level");
        Change(tree ? "Assigned State Tree" : "Removed State Tree", [&](Scene::Map& map, const Selection& selection) {
            for (const auto actor : selection)
            {
                if (tree)
                {
                    if (!Graph::Movement(Editor().Read(Editor().Find(actor))))
                        throw std::invalid_argument(map.Name(actor) + " needs a Pawn movement component");
                    map.agentTrees[actor] = tree;
                }
                else
                    map.agentTrees.erase(actor);
            }
        });
    }

    bool Document::UsesTree(Id tree) const
    {
        return std::ranges::any_of(history, [tree](const auto& snapshot) {
            return std::ranges::any_of(snapshot.map.agentTrees, [tree](const auto& pair) { return pair.second == tree; });
        });
    }

    const AI::Agent* Document::Agent(Id actor) const
    {
        return agents ? agents->Find(actor) : nullptr;
    }

    Scene::Map Document::Cook(const AssetsUI::Definitions* definitions) const
    {
        auto cooked = Graph::Cook(Map());
        cooked.treePrograms.clear();
        for (const auto& [actor, tree] : cooked.agentTrees)
        {
            if (!definitions)
                throw std::invalid_argument("Open the State Tree library to cook this level");
            if (!Graph::Movement(Editor().Read(Editor().Find(actor))))
                throw std::invalid_argument(Map().Name(actor) + " needs a Pawn movement component");
            if (!cooked.treePrograms.contains(tree))
                cooked.treePrograms.emplace(tree, definitions->Plan(tree).Encode());
        }
        return cooked;
    }

    void Document::Start(Mode purpose, const AssetsUI::Definitions* definitions)
    {
        CheckEditable();
        if (purpose == Mode::Edit)
            throw std::invalid_argument("Choose a play mode");
        const auto cooked = Cook(definitions);
        auto& world = game->StartPlay();
        try
        {
            scripts = std::make_unique<Graph::Session>(world, cooked);
            scripts->KeepTraces();
            scripts->BeginPlay();
            if (!cooked.agentTrees.empty())
                agents = std::make_unique<AI::Session>(world, cooked);
            inspected = Current().selection;
        }
        catch (...)
        {
            agents.reset();
            scripts.reset();
            game->StopPlay();
            throw;
        }
        mode = purpose;
        paused = false;
        ticks = 0;
    }

    void Document::Stop()
    {
        agents.reset();
        scripts.reset();
        inspected.clear();
        game->StopPlay();
        mode = Mode::Edit;
        paused = false;
    }

    void Document::Pause()
    {
        if (mode != Mode::Edit)
            paused = !paused;
    }

    void Document::Step(Scene::Handle controlled)
    {
        if (mode != Mode::Edit && paused && !scripts->Busy())
        {
            if (agents)
                agents->Advance(.05f, controlled);
            World().Tick(.05f);
            scripts->Timers(.05);
            ++ticks;
        }
    }

    void Document::Tick(float seconds, Scene::Handle controlled)
    {
        if (mode != Mode::Edit && !paused && !scripts->Busy())
        {
            if (agents)
                agents->Advance(seconds, controlled);
            World().Tick(seconds);
            scripts->Timers(seconds);
            ++ticks;
        }
    }
}
