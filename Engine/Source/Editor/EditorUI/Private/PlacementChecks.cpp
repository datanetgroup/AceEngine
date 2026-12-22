#include "Workspace.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::runtime_error(std::string("Place Actors check failed - ") + message);
        }
    }

    void Workspace::ExercisePlacement()
    {
        using App::Event;
        using App::Input;
        const auto initial = document->Map().Encode();
        const auto asset = selectedAsset;
        const auto originalLayout = layout;
        const auto draw = [&] { Draw(1440, 900, 1); };
        const auto find = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing Place Actors control " + std::to_string(int(action)) + "/" +
                std::to_string(value) + " after " + notice);
        };
        const auto frame = [&](Point p, std::initializer_list<Event> events) {
            this->Input({true, false, false, 0, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            draw();
        };
        const auto click = [&](Action action, Id value = 0) {
            const auto p = find(action, value);
            frame(p, {{Input::Down, p.x, p.y}, {Input::Up, p.x, p.y}, {Input::Cancel}});
        };
        const auto enter = [&](Action action, const std::string& value) {
            click(action);
            Require(Editing(action), "field was not active");
            std::vector<Event> events{{Input::Key, 0, 0, 8}};
            for (char ch : value)
                events.push_back({Input::Text, 0, 0, ch});
            events.push_back({Input::Key, 0, 0, 13});
            this->Input({true, false, false, 0, {}, {}, events});
            draw();
        };
        draw();
        click(Action::ShowActors);
        Require(layout.page == Shelf::Actors, "toolbar");
        for (auto type : {ActorKind::Camera, ActorKind::Light, ActorKind::Mesh, ActorKind::Volume,
                          ActorKind::Trigger, ActorKind::Prefab})
            Require(std::ranges::find(placer.choices, type, &ActorOption::type) != placer.choices.end(),
                "actor category unavailable");
        if (!project.actors.empty())
        {
            enter(Action::ActorQuery, "Plugin");
            Require(!placer.choices.empty() && placer.choices.front().type == ActorKind::Provider, "plugin registration");
            click(Action::PlaceRow);
            Require(document->Map().library.contains(project.actors.front().prefab) &&
                document->Validate(knownMeshes).empty(), "plugin source placement");
            Graph::Cook(document->Map());
            click(Action::Undo);
            Require(document->Map().Encode() == initial, "failed to undo plugin actor");
            std::cout << "Plugin actor provider and undo verified\n";
        }
        enter(Action::ActorQuery, "box TRig");
        Require(placer.choices.size() == 1 && placer.choices.front().type == ActorKind::Trigger, "search");
        click(Action::ActorCount, 1);
        click(Action::ActorCount, 1);
        enter(Action::ActorSpacing, "2.75");
        Require(placer.count == 3 && placer.spacing == 2.75f, "copy settings");
        layout.surfaceSnap = false;
        const auto card = find(Action::PickActor);
        const auto p = viewRect.Center();
        frame(card, {{Input::Down, card.x, card.y}});
        frame(p, {});
        Require(placement.offsets.size() == 3 && placement.models.size() == 36 && PlacementCursor() &&
            document->Map().Encode() == initial, "trigger preview touched document");
        frame(p, {{Input::Key, 0, 0, 27}, {Input::Up, p.x, p.y}});
        Require(!pressed && document->Map().Encode() == initial, "cancel created an actor");
        frame(card, {{Input::Down, card.x, card.y}});
        frame(p, {{Input::Up, p.x, p.y}, {Input::Cancel}});
        const auto& ids = document->Selected();
        Require(ids.size() == 3, "multi-placement");
        const auto a = document->Map().At(*ids.begin()).local.position;
        const auto b = document->Map().At(*ids.rbegin()).local.position;
        Require(std::abs(b.x - a.x - 5.5f) < .001f, "row spacing");
        for (const auto id : ids)
        {
            const auto& world = document->Editor();
            Require(world.Contains(world.Find(id), 1, document->Map().At(id).local.position), "trigger center missed");
        }
        enter(Action::ActorQuery, "");
        target.CaptureBmp(folder / "PlaceActors.bmp");
        click(Action::Undo);
        Require(document->Map().Encode() == initial, "multi-placement needed several undos");
        for (const auto& name : {"Camera", "Point light", "Box volume"})
        {
            enter(Action::ActorQuery, name);
            click(Action::PlaceRow);
            Require(document->Selected().size() == 3 && document->Validate(knownMeshes).empty(), "basic actor placement");
            const auto actor = *document->Selected().begin();
            Require(std::ranges::find(items, actor, &Render::Item::id) != items.end(), "missing editor representation");
            const auto visuals = project.extract(document->Editor());
            Require(std::ranges::find(visuals, actor, &Render::Item::id) == visuals.end(), "helper appeared at runtime");
            click(Action::Undo);
            Require(document->Map().Encode() == initial, "actor undo");
        }
        placement = {};
        placer = {};
        selectedAsset = asset;
        layout = originalLayout;
        Draw(1440, 900, 1);
        std::cout << "Place Actors search, editor-only helpers, row preview, cancellation and single undo passed\n";
    }
}
