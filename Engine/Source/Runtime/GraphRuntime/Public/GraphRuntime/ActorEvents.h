#pragma once

#include <World/World.h>

#include <optional>

namespace Ace::Graph
{
    // Projects opt in by registering this component in their editor and
    // client. No gameplay class or variable is required by the fixed-tick VM.
    struct ActorEvents
    {
        static constexpr Reflect::Id Type = 0xace00001u;
        enum Member : Reflect::Id
        {
            Highlighted = 1, Color, InputEnabled, Interval,
            Construct = 11, Begin, Activate, Timer, Toggle
        };

        bool highlighted{};
        int color{0xffbb60};
        bool inputEnabled{true};
        int intervalMs{};

        void OnConstruct() {}
        void OnBegin() {}
        void OnActivate(bool) {}
        void OnTimer() {}
        void ToggleHighlight() { highlighted = !highlighted; }
    };

    // The local controller reads these reflected values from the current play instance.
    struct PawnMovement
    {
        static constexpr Reflect::Id Type = 0xace00002u;
        enum Member : Reflect::Id { Speed = 1, Grounded };
        float speed = 5.f;
        bool grounded{};
    };

    const PawnMovement* Movement(const Scene::Actor& actor);
    void RegisterActorEvents(Reflect::Registry& types);
    std::optional<unsigned> Highlight(const Scene::Actor& actor);
}
