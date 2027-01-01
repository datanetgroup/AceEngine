#include <PlayerControl/Controller.h>

#include <algorithm>
#include <cmath>

namespace Ace::Player
{
    void Move(Scene::World& world, Scene::Handle actor, const Render::View& view,
              const Render::InputFrame& input, float fallback)
    {
        if (!input.focused || !input.movementEnabled || !world.Alive(actor) || input.fly == Scene::Vec3{} ||
            !std::isfinite(input.seconds) || input.seconds <= 0)
            return;
        const auto& current = world.Read(actor);
        const auto* movement = Graph::Movement(current);
        const float speed = movement ? movement->speed : fallback;
        if (speed <= 0)
            return;
        const auto lateral = view.Right();
        const Scene::Vec3 forward{lateral.z, 0, -lateral.x};
        const auto vertical = movement && movement->grounded ? 0.f : input.fly.y;
        const auto motion = lateral * input.fly.x + forward * input.fly.z + Scene::Vec3{0, vertical, 0};
        const auto length = Render::Length(motion);
        if (!std::isfinite(length) || !length)
            return;
        auto delta = motion * (speed * std::min(input.seconds, .08f) / std::max(1.f, length));
        // Speed is in world meters, including beneath a nonuniformly scaled parent.
        if (current.parent)
            delta = world.Global(world.Find(current.parent)).Inverse().Vector(delta);
        auto pose = current.local;
        pose.position = pose.position + delta;
        world.Move(actor, pose);
    }

    void Follow(const Scene::World& world, Scene::Handle actor, Render::View& view)
    {
        const auto& owner = world.Read(actor);
        auto state = view.State();
        state.pivot = world.Global(actor).position;
        if (Graph::Movement(owner))
            for (const auto& part : owner.components)
                if (std::holds_alternative<Scene::Camera>(part.data))
                {
                    state.pivot = world.Global(actor, part.id).position;
                    break;
                }
        view.Set(state);
    }

    std::set<Scene::Id> Controller::Targets() const
    {
        return controlled ? std::set<Scene::Id>{controlled.actor} : std::set<Scene::Id>{};
    }

    void Controller::Eject(Render::View& view)
    {
        if (!controlled)
            return;
        controlled = {};
        view.Set(original);
    }

    void Controller::Cycle(Scene::World& world, Render::View& view)
    {
        auto pawns = world.Actors();
        std::erase_if(pawns, [&](auto actor) { return !Graph::Movement(world.Read(actor)); });
        if (pawns.empty())
        {
            Eject(view);
            return;
        }
        if (!controlled)
            original = view.State();
        auto it = std::ranges::find(pawns, controlled);
        controlled = it == pawns.end() || ++it == pawns.end() ? pawns.front() : *it;
    }

    void Controller::Update(Scene::World& world, Render::View& view, const Render::InputFrame& input)
    {
        if (controlled && !world.Alive(controlled))
            Eject(view);
        if (input.focused)
            for (const auto& event : input.events)
            {
                if (event.input != App::Input::Key)
                    continue;
                constexpr int tab = 9, f4 = 0x73;
                if (event.value == f4 && controlled)
                    Eject(view);
                else if (event.value == f4 || event.value == tab)
                    Cycle(world, view);
            }
        if (!controlled)
            return;
        Move(world, controlled, view, input);
        Follow(world, controlled, view);
    }
}
