#include <GraphRuntime/ActorEvents.h>
#include <GraphRuntime/Session.h>

#include <cmath>

namespace Ace::Graph
{
    void RegisterActorEvents(Reflect::Registry& types)
    {
        using A = ActorEvents;
        Reflect::Schema<A> schema(A::Type, 1, Reflect::Kind::Component, "ActorEvents", "Actor events");
        schema.Add(Reflect::Field{A::Highlighted, "highlighted", "Highlighted", "Appearance", "", true, true, true,
            {}, 0}, &A::highlighted);
        schema.Add(Reflect::Field{A::Color, "color", "Highlight color", "Appearance", "RGB", true, true, true,
            Reflect::Range{0, 0xffffff}, 0}, &A::color);
        schema.Add(Reflect::Field{A::InputEnabled, "inputEnabled", "Input enabled", "Events", "", true, true, true,
            {}, 0}, &A::inputEnabled);
        schema.Add(Reflect::Field{A::Interval, "intervalMs", "Timer interval", "Events", "ms", true, true, true,
            Reflect::Range{0, 3600000}, 0}, &A::intervalMs);
        schema.Add({A::Construct, "OnConstruct", "Construction", true, true}, &A::OnConstruct);
        schema.Add({A::Begin, "OnBegin", "Begin play", true, true}, &A::OnBegin);
        schema.Add({A::Activate, "OnActivate", "Activate", true, true}, &A::OnActivate);
        schema.Add({A::Timer, "OnTimer", "Timer elapsed", true, true}, &A::OnTimer);
        schema.Add({A::Toggle, "ToggleHighlight", "Toggle highlight", true, false}, &A::ToggleHighlight);
        types.Register(std::move(schema));

        using P = PawnMovement;
        Reflect::Schema<P> movement(P::Type, 1, Reflect::Kind::Component, "PawnMovement", "Pawn movement");
        movement.Add(Reflect::Field{P::Speed, "speed", "Current speed", "Movement", "m/s", true, true, true,
            Reflect::Range{0, 1000}, 0}, &P::speed);
        movement.Add(Reflect::Field{P::Grounded, "grounded", "Ground movement", "Movement", "", true, true, true,
            {}, 0}, &P::grounded);
        types.Register(std::move(movement));
    }

    const PawnMovement* Movement(const Scene::Actor& actor)
    {
        for (const auto& part : actor.components)
            if (const auto* object = std::get_if<Reflect::Object>(&part.data);
                object && object->Describe().id == PawnMovement::Type)
                return &object->Read<PawnMovement>();
        return nullptr;
    }

    std::optional<unsigned> Highlight(const Scene::Actor& actor)
    {
        for (const auto& part : actor.components)
        {
            const auto* object = std::get_if<Reflect::Object>(&part.data);
            if (object && object->Describe().id == ActorEvents::Type)
            {
                const auto& events = object->Read<ActorEvents>();
                if (events.highlighted)
                    return unsigned(events.color);
            }
        }
        return {};
    }

    void Session::Broadcast(Reflect::Id event)
    {
        for (const auto& listener : listeners)
            if (listener.event == event && world.Alive(listener.owner))
                Signal(listener.owner, listener.component, event);
    }

    std::unique_ptr<Scene::World> Session::BuildPreview(const Scene::Map& cooked)
    {
        auto result = std::make_unique<Scene::World>(Scene::Mode::Play);
        result->Mount(cooked.Bake());
        Session preview(*result, cooked);
        preview.Broadcast(ActorEvents::Construct);
        preview.Run();
        if (!preview.Debug().fault.empty())
            throw std::runtime_error(preview.Debug().fault);
        return result;
    }

    void Session::BeginPlay()
    {
        if (started)
            throw std::logic_error("This graph session has already started");
        started = true;
        Broadcast(ActorEvents::Construct);
        Broadcast(ActorEvents::Begin);
    }

    void Session::Activate(const std::set<Id>& selection)
    {
        for (const auto& listener : listeners)
        {
            if (listener.event != ActorEvents::Activate || !world.Alive(listener.owner)
                || (!selection.empty() && !selection.contains(listener.owner.actor)))
                continue;
            const auto& events = world.Object(listener.owner, listener.component).Read<ActorEvents>();
            if (events.inputEnabled)
                Signal(listener.owner, listener.component, listener.event, !events.highlighted);
        }
    }

    void Session::Timers(double seconds)
    {
        if (!std::isfinite(seconds) || seconds < 0)
            throw std::invalid_argument("Invalid graph timer interval");
        if (!started || Busy() || !seconds)
            return;
        for (auto& listener : listeners)
        {
            if (listener.event != ActorEvents::Timer || !world.Alive(listener.owner))
                continue;
            const auto& events = world.Object(listener.owner, listener.component).Read<ActorEvents>();
            if (!events.intervalMs)
            {
                listener.elapsed = 0;
                continue;
            }
            // Coalesce missed periods instead of flooding input after a stall.
            // Keep the remainder so ordinary frame jitter does not cause drift.
            const double interval = events.intervalMs / 1000.;
            listener.elapsed += seconds;
            if (listener.elapsed >= interval)
            {
                listener.elapsed = std::fmod(listener.elapsed, interval);
                Signal(listener.owner, listener.component, listener.event);
            }
        }
    }
}
