#include <LevelEditor/Document.h>
#include <GraphRuntime/ActorEvents.h>

#include <algorithm>
#include <limits>

namespace Ace::Edit
{
    namespace
    {
        auto Find(Scene::Prefab& asset, Id id)
        {
            auto it = std::ranges::find(asset.components, id, &Scene::Component::id);
            if (it == asset.components.end())
                throw std::invalid_argument("Unknown component " + std::to_string(id));
            return it;
        }

        bool Approved(const Reflect::Type& type)
        {
            return type.kind == Reflect::Kind::Component
                && (std::ranges::any_of(type.properties, [](const auto& p) { return p.info.script; })
                    || std::ranges::any_of(type.functions, [](const auto& f) { return f.info.script; }));
        }

        Id NextPart(const Scene::Prefab& asset, const Graph::Source& script)
        {
            // Never reuse a removed script target within this prefab.
            Id part = asset.revision;
            for (const auto& entry : asset.components)
                part = std::max(part, entry.id);
            for (const auto& [key, node] : script.nodes)
                if (!node.action.target.actor)
                    part = std::max(part, node.action.target.component);
            if (part == std::numeric_limits<Id>::max())
                throw std::length_error("Component ID limit reached");
            return part + 1;
        }
    }

    Graph::Source Document::Script(Id prefab) const
    {
        const auto it = Map().scripts.find(prefab);
        return it == Map().scripts.end() ? Graph::Source{} : Graph::Source::Decode(it->second);
    }

    void Document::Script(Id prefab, const Graph::Source& source, std::string action)
    {
        CheckLocal(prefab);
        const auto data = source.Encode();
        Change(std::move(action), [&](Scene::Map& map, Selection&) {
            const auto& asset = map.library.at(prefab);
            if (!map.scripts.contains(prefab) && !std::ranges::any_of(asset.components, [](const auto& part) {
                const auto* object = std::get_if<Reflect::Object>(&part.data);
                return object && Approved(object->Describe());
            }))
                throw std::invalid_argument("Add a scriptable native component first");
            map.scripts[prefab] = data;
            std::erase_if(map.arguments, [&](const auto& item) {
                const auto [actor, key] = item.first;
                return map.At(actor).prefab == prefab && (!source.variables.contains(key)
                    || !source.variables.at(key).data.exposed);
            });
        });
    }

    void Document::Argument(Id actor, Graph::Key variable, std::optional<Reflect::Value> value)
    {
        const auto source = Script(Map().At(actor).prefab);
        const auto& decl = source.variables.at(variable);
        if (!decl.data.exposed || (value && Graph::TypeOf(decl.data.initial) != Graph::TypeOf(*value)))
            throw std::invalid_argument("Incompatible or private script variable");
        Change("Changed instance variable", [&](Scene::Map& map, Selection&) {
            if (value)
            {
                Graph::CheckValue(*value);
                map.arguments[{actor, variable}] = Reflect::Format(*value);
            }
            else
                map.arguments.erase({actor, variable});
        });
    }

    std::size_t Document::ApplyData(const std::map<std::string, Reflect::Value>& fields)
    {
        if (Selected().empty())
            throw std::invalid_argument("Select at least one actor to apply data");
        std::size_t count{};
        Change("Applied data asset", [&](Scene::Map& map, Selection& selection) {
            std::map<Id, Graph::Source> sources;
            for (const auto actor : selection)
            {
                const auto prefab = map.At(actor).prefab;
                if (!sources.contains(prefab))
                    sources.emplace(prefab, Script(prefab));
                const auto before = count;
                for (const auto& [key, decl] : sources.at(prefab).variables)
                {
                    if (!decl.data.exposed || !fields.contains(decl.name))
                        continue;
                    const auto& value = fields.at(decl.name);
                    if (Graph::TypeOf(decl.data.initial) != Graph::TypeOf(value))
                        throw std::invalid_argument("Wrong data type for exposed variable " + decl.name);
                    Graph::CheckValue(value);
                    map.arguments[{actor, key}] = Reflect::Format(value);
                    ++count;
                }
                if (before == count)
                    throw std::invalid_argument("No matching exposed variables on actor " + std::to_string(actor));
            }
        });
        return count;
    }

    Id Document::AddComponent(Id prefab, Id parent, Reflect::Object component)
    {
        return AddPart(prefab, parent, std::move(component));
    }

    Id Document::AddInteraction(Id prefab, Id parent, const Reflect::Registry& types)
    {
        using A = Graph::ActorEvents;
        CheckLocal(prefab);
        if (Map().scripts.contains(prefab))
            throw std::invalid_argument("Open AceGraph to extend the existing graph");
        Id part{};
        Change("Added activation graph", [&](Scene::Map& map, Selection&) {
            auto& asset = map.library.at(prefab);
            for (const auto& component : asset.components)
            {
                const auto* object = std::get_if<Reflect::Object>(&component.data);
                if (object && object->Describe().id == A::Type && (!part || component.id == parent))
                    part = component.id;
            }
            Graph::Source source;
            if (!part)
            {
                if (parent)
                    Find(asset, parent);
                part = NextPart(asset, source);
                asset.components.push_back({part, parent, Scene::Group::Input, {}, types.Create(A::Type)});
                ++asset.revision;
            }
            const auto event = source.Add({Graph::Op::Event, Graph::Pin::Bool, {0, part, A::Type, A::Activate}}, 0, 0);
            const auto write = source.Add({Graph::Op::Write, Graph::Pin::Bool, {0, part, A::Type, A::Highlighted}}, 268, 0);
            source.nodes.at(event).next = write;
            source.nodes.at(write).input = event;
            Graph::Compile(source, map, prefab);
            map.scripts.emplace(prefab, source.Encode());
        });
        return part;
    }

    Id Document::AddPart(Id prefab, Id parent, Scene::Data data)
    {
        CheckLocal(prefab);
        if (const auto* component = std::get_if<Reflect::Object>(&data); component && !Approved(component->Describe()))
            throw std::invalid_argument("Only scriptable components can be added");
        Id part{};
        Change("Added component", [&](Scene::Map& map, Selection&) {
            auto& asset = map.library.at(prefab);
            if (parent)
                Find(asset, parent);
            part = NextPart(asset, Script(prefab));
            const auto group = std::holds_alternative<Reflect::Object>(data) || std::holds_alternative<Scene::Volume>(data)
                ? Scene::Group::Simulation : Scene::Group::Presentation;
            asset.components.push_back({part, parent, group, {}, std::move(data)});
            ++asset.revision;
        });
        return part;
    }

    void Document::OffsetPart(Id prefab, Id part, Scene::Vec3 offset)
    {
        const auto& parts = Map().library.at(prefab).components;
        const auto component = std::ranges::find(parts, part, &Scene::Component::id);
        if (component == parts.end())
            throw std::invalid_argument("Unknown component");
        auto local = component->local;
        local.position = offset;
        TransformPart(prefab, part, local);
    }

    void Document::TransformPart(Id prefab, Id part, const Scene::Transform& local)
    {
        CheckLocal(prefab);
        local.Validate();
        Change("Transformed component", [&](Scene::Map& map, Selection&) {
            auto& asset = map.library.at(prefab);
            Find(asset, part)->local = local;
            ++asset.revision;
        });
    }

    void Document::Reparent(Id prefab, Id part, Id parent)
    {
        CheckLocal(prefab);
        Change("Reparented component", [&](Scene::Map& map, Selection&) {
            auto& asset = map.library.at(prefab);
            const auto global = [&](Id id) {
                Scene::Transform pose;
                while (id)
                {
                    const auto component = Find(asset, id);
                    pose = component->local * pose;
                    id = component->parent;
                }
                return pose;
            };
            auto child = Find(asset, part);
            child->local = global(parent).Inverse() * global(part);
            child->parent = parent;
            ++asset.revision;
        });
    }

    void Document::RemoveComponent(Id prefab, Id part)
    {
        CheckLocal(prefab);
        Change("Removed component", [&](Scene::Map& map, Selection&) {
            auto& asset = map.library.at(prefab);
            auto it = Find(asset, part);
            if (it == asset.components.begin())
                throw std::invalid_argument("Keep the first component as the root");
            if (std::ranges::any_of(asset.components, [&](const auto& child) { return child.parent == part; }))
                throw std::invalid_argument("Reparent the children first");
            asset.components.erase(it);
            ++asset.revision;
        });
    }

    Graph::Session& Document::Scripts() const
    {
        if (!scripts)
            throw std::logic_error("Start play to run a graph");
        return *scripts;
    }
}
