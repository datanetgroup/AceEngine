#include <LevelEditor/VisualClasses.h>

#include <GraphCompiler/Source.h>
#include <GraphRuntime/ActorEvents.h>
#include <Renderer/Renderer.h>

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace Ace::Edit
{
    ClassLibrary::Id ClassLibrary::NewClass(AssetsUI::Kind base, std::string folder, std::string name,
                                           const Reflect::Registry& types)
    {
        using AssetsUI::Kind;
        using Scene::Group;
        using Scene::Transform;
        using A = Graph::ActorEvents;
        if (!AssetsUI::Describe(base).placeable)
            throw std::invalid_argument("Choose a placeable visual class");
        std::vector<Scene::Component> parts;
        const auto mesh = [&](Id shape, unsigned color, Scene::Vec3 p, Scene::Vec3 size) {
            parts.push_back({parts.size() + 1, 0, Group::Presentation,
                Transform::Local(p, {}, size), Scene::Mesh{shape, color}});
        };
        if (base == Kind::Character)
        {
            mesh(Render::Box, 0x36968b, {0, 1.12f, 0}, {.54f, .72f, .32f});
            mesh(Render::Box, 0xffc486, {0, 1.67f, 0}, {.34f, .36f, .34f});
            for (const float side : {-1.f, 1.f})
            {
                mesh(Render::Box, 0x263e60, {.14f * side, .39f, 0}, {.22f, .78f, .28f});
                mesh(Render::Box, 0x52bbaf, {.355f * side, 1.1f, 0}, {.14f, .66f, .24f});
            }
        }
        else if (base == Kind::Pawn)
            mesh(Render::Spindle, 0x56b9f1, {0, .45f, 0}, {.8f, .9f, .8f});
        else if (base == Kind::Actor)
            mesh(Render::Box, 0xb9cadd, {0, .5f, 0}, {1, 1, 1});
        else if (base == Kind::Light)
            mesh(Render::Spindle, 0xffce73, {}, {.2f, .28f, .2f});
        else
            mesh(Render::Box, 0x768ba5, {}, {.36f, .22f, .24f});

        const auto add = [&](Group group, Scene::Data data, Scene::Vec3 p = {}) {
            parts.push_back({parts.size() + 1, 0, group, Transform::Local(p), std::move(data)});
            return parts.back().id;
        };
        Id movementPart{};
        if (AssetsUI::IsA(base, Kind::Pawn))
        {
            auto movement = types.Create(Graph::PawnMovement::Type);
            movement.Set(Graph::PawnMovement::Grounded, base == Kind::Character);
            movementPart = add(Group::Input, std::move(movement));
            add(Group::Presentation, Scene::Camera{}, {0, base == Kind::Character ? 1.67f : .95f, -.21f});
        }
        if (base == Kind::Camera)
            add(Group::Presentation, Scene::Camera{});
        if (base == Kind::Light)
            add(Group::Presentation, Scene::Light{0xffd694, 2.f});
        if (base == Kind::Trigger)
            add(Group::Simulation, Scene::Volume{{2, 2, 2}, true, true}, {0, 1, 0});

        const auto events = add(Group::Input, types.Create(A::Type));
        Graph::Source graph;
        const auto activate = graph.Add({Graph::Op::Event, Graph::Pin::Bool, {0, events, A::Type, A::Activate}}, 0, 0);
        const auto set = graph.Add({Graph::Op::Write, Graph::Pin::Bool, {0, events, A::Type, A::Highlighted}}, 300, 0);
        graph.nodes.at(activate).next = set;
        graph.nodes.at(set).input = activate;
        if (movementPart)
        {
            const auto speed = graph.Declare("Move speed", 5.f);
            const auto begin = graph.Add({Graph::Op::Event, Graph::Pin::None, {0, events, A::Type, A::Begin}}, 0, 170);
            const auto get = graph.Add({Graph::Op::Load, Graph::Pin::Float, {}, speed}, 0, 312);
            const auto write = graph.Add({Graph::Op::Write, Graph::Pin::Float,
                {0, movementPart, Graph::PawnMovement::Type, Graph::PawnMovement::Speed}}, 300, 204);
            graph.nodes.at(begin).next = write;
            graph.nodes.at(write).input = get;
        }
        return Insert({0, 0, std::move(name), 0, {1, 1, std::move(parts)}, {}, graph.Encode(), base, std::move(folder)});
    }

    void ClassLibrary::Move(Id id, std::string folder, std::string name)
    {
        auto draft = *this;
        auto& asset = draft.assets.at(id);
        asset.name = std::move(name);
        asset.folder = std::move(folder);
        // Only the label changed. Existing level links and override revisions stay valid.
        draft.Build();
        *this = std::move(draft);
    }

    void ClassLibrary::Remove(Id id)
    {
        At(id);
        for (const auto& [key, asset] : assets)
            if (asset.parent == id)
                throw std::invalid_argument("The class is a parent of " + asset.name);
        assets.erase(id);
        resolved.erase(id);
    }
}
