#include "Workspace.h"
#include <GraphRuntime/ActorEvents.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Helper(std::vector<Render::Item>& result, const Scene::World& world, Scene::Handle actor,
                    const Scene::Component& part)
        {
            const auto pose = world.Global(actor, part.id);
            const auto pivot = world.Global(actor);
            const auto add = [&](Scene::Vec3 p, Scene::Vec3 size, Color tint, Id shape = Render::Box) {
                result.push_back({actor.actor, shape, pose * Scene::Transform::Local(p, {}, size),
                    {tint, Render::White, 1, 1, true}, false, pivot});
            };
            if (const auto* box = std::get_if<Scene::Volume>(&part.data))
            {
                const auto tint = !box->enabled ? 0x667380u : box->trigger ? 0xfcb661u : 0x6dadf7u;
                const auto half = box->size * .5f;
                const auto line = std::min({.025f, half.x, half.y, half.z});
                for (const float a : {-1.f, 1.f})
                    for (const float b : {-1.f, 1.f})
                    {
                        add({0, half.y * a, half.z * b}, {box->size.x, line, line}, tint);
                        add({half.x * a, 0, half.z * b}, {line, box->size.y, line}, tint);
                        add({half.x * a, half.y * b, 0}, {line, line, box->size.z}, tint);
                    }
            }
            else if (const auto* light = std::get_if<Scene::Light>(&part.data))
            {
                add({}, {.24f, .24f, .24f}, light->color, Render::Spindle);
                for (const float side : {-1.f, 1.f})
                {
                    add({side * .23f, 0, 0}, {.1f, .027f, .027f}, 0xffc460);
                    add({0, side * .23f, 0}, {.027f, .1f, .027f}, 0xffc460);
                    add({0, 0, side * .23f}, {.027f, .027f, .1f}, 0xffc460);
                }
            }
            else if (std::holds_alternative<Scene::Camera>(part.data))
            {
                add({}, {.46f, .29f, .24f}, 0x647ea4);
                add({0, .17f, 0}, {.2f, .1f, .15f}, 0x8cbbec);
                add({0, 0, -.2f}, {.17f, .16f, .18f}, 0x85e2cf);
                add({0, 0, -.32f}, {.3f, .21f, .07f}, 0x8cbbec);
            }
            else
                add({}, {.24f, .24f, .24f}, 0x58dec5, Render::Spindle);
        }
    }

    std::vector<Render::Item> Workspace::ClassItems()
    {
        std::unique_ptr<Scene::World> constructed;
        classes.previewError.clear();
        if (classes.actorEvents && document->Map().scripts.contains(1))
        {
            try
            {
                const auto source = document->Script(1);
                if (std::ranges::any_of(source.nodes, [](const auto& pair) {
                    const auto& a = pair.second.action;
                    return a.op == Graph::Op::Event && a.target.type == Graph::ActorEvents::Type
                        && a.target.member == Graph::ActorEvents::Construct;
                }))
                    constructed = Graph::Session::BuildPreview(Graph::Cook(document->Map()));
            }
            catch (const std::exception& e) { classes.previewError = e.what(); }
        }
        classes.constructed = bool(constructed);
        // A class preview uses component IDs for picking. Every submesh and every
        // helper shape uses the world-space pivot of its component.
        const auto& world = constructed ? *constructed : document->Editor();
        const auto actor = world.Find(1);
        const auto tint = Graph::Highlight(world.Read(actor));
        std::vector<Render::Item> result;
        for (const auto& component : world.Read(actor).components)
        {
            const auto pose = world.Global(actor, component.id);
            if (const auto* mesh = std::get_if<Scene::Mesh>(&component.data))
            {
                Render::Item object{component.id, mesh->asset, pose, {tint.value_or(mesh->color)}, false, pose};
                object.material.unlit = tint.has_value();
                const auto expanded = gallery.Expand({&object, 1});
                result.insert(result.end(), expanded.begin(), expanded.end());
            }
            else
            {
                const auto first = result.size();
                Helper(result, world, actor, component);
                for (auto i = first; i < result.size(); ++i)
                {
                    result[i].id = component.id;
                    result[i].pivot = pose;
                }
            }
        }
        return result;
    }

    std::vector<Render::Item> Workspace::EditorItems(const Scene::World& world) const
    {
        auto result = gallery.Expand(project.extract(world));
        if (world.Purpose() != Scene::Mode::Edit)
            return result;
        // Actors without geometry need a manipulable editor representation.
        // Never introduce these shapes to play, scene extraction or cooking.
        std::set<Id> drawn;
        for (const auto& item : result)
            drawn.insert(item.id);
        for (const auto actor : world.Actors())
        {
            const auto& parts = world.Read(actor).components;
            if (drawn.contains(actor.actor) || parts.empty())
                continue;
            const auto first = std::ranges::find_if(parts, [](const auto& component) {
                return !std::holds_alternative<Reflect::Object>(component.data);
            });
            Helper(result, world, actor, first == parts.end() ? parts.front() : *first);
        }
        return result;
    }

    void Workspace::StartClassPlace(Id id)
    {
        placement = {};
        placement.palette = true;
        placement.visualClass = id;
        placement.name = classes.library.At(id).name;
        placement.models = EditorItems(Document(classes.library.Preview(id)).Editor());
        placement.lowest = renderer.LowestPoint(placement.models);
        placement.offsets.emplace_back();
    }

    void Workspace::StartActorPlace(std::size_t index)
    {
        const auto choice = placer.choices.at(index);
        placement = {};
        placement.palette = true;
        placement.name = choice.name;
        auto& source = placement.source;
        const auto component = [&](Scene::Data data, Scene::Group group = Scene::Group::Presentation) {
            placement.parts.push_back({1, 0, group, {}, std::move(data)});
        };
        switch (choice.type)
        {
        case ActorKind::Mesh: component(Scene::Mesh{choice.key, 0xffffff}); break;
        case ActorKind::Camera: component(Scene::Camera{}); break;
        case ActorKind::Light: component(Scene::Light{0xffe6a3, 1}); break;
        case ActorKind::Trigger:
        case ActorKind::Volume:
            component(Scene::Volume{{2, 2, 2}, choice.type == ActorKind::Trigger}, Scene::Group::Simulation);
            break;
        case ActorKind::Component: component(registry.Create(Reflect::Id(choice.key)), Scene::Group::Simulation); break;
        case ActorKind::Prefab: placement.prefab = choice.key; break;
        case ActorKind::VisualClass:
            placement.visualClass = choice.key;
            placement.parts = classes.library.Prototype(choice.key).components;
            break;
        case ActorKind::Provider:
        {
            const auto& type = project.actors.at(choice.key);
            placement.prefab = type.prefab;
            if (!document->Map().library.contains(type.prefab))
                type.define(source, project.File(root).parent_path(), registry);
            break;
        }
        }
        if (placement.prefab)
        {
            const auto& library = source.library.empty() ? document->Map().library : source.library;
            placement.parts = library.at(placement.prefab).components;
        }
        Scene::World world(Scene::Mode::Edit);
        world.Mount({1, {{1, 0, 0, {}, placement.parts}}});
        const auto single = EditorItems(world);
        placement.lowest = renderer.LowestPoint(single);
        for (int i = 0; i < placer.count; ++i)
        {
            const float dx = (float(i) - .5f * float(placer.count - 1)) * placer.spacing;
            const auto offset = Scene::Transform::Local({dx, 0, 0});
            placement.offsets.push_back(offset);
            for (auto item : single)
            {
                item.transform = offset * item.transform;
                placement.models.push_back(item);
            }
        }
    }

    void Workspace::PlaceActors(const Scene::Transform& pose)
    {
        std::vector<Scene::Transform> poses;
        for (const auto& offset : placement.offsets)
            poses.push_back(pose * offset);
        const auto placed = placement.visualClass
            ? document->PlaceClass(classes.library, placement.visualClass, poses)
            : placement.prefab
            ? document->PlaceBatch(placement.prefab, poses, &placement.source)
            : document->PlaceParts(placement.name, placement.parts, poses);
        selectedAsset = document->Map().At(*placed.begin()).prefab;
        defaults = false;
    }
}
