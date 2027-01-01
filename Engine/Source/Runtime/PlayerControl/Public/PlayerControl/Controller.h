#pragma once

#include <GraphRuntime/ActorEvents.h>
#include <Viewport/Viewport.h>

#include <set>

namespace Ace::Player
{
    // A caller can supply a fallback speed for free movement of a non-pawn in the editor.
    void Move(Scene::World& world, Scene::Handle actor, const Render::View& view,
              const Render::InputFrame& input, float fallback = 0);
    void Follow(const Scene::World& world, Scene::Handle actor, Render::View& view);

    class Controller
    {
    public:
        Scene::Handle Controlled() const { return controlled; }
        std::set<Scene::Id> Targets() const;
        void Update(Scene::World& world, Render::View& view, const Render::InputFrame& input);

    private:
        Scene::Handle controlled{};
        Render::Camera original;
        void Cycle(Scene::World& world, Render::View& view);
        void Eject(Render::View& view);
    };
}
