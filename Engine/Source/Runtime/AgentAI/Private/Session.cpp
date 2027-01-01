#include <AgentAI/Session.h>
#include <GraphRuntime/ActorEvents.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::AI
{
    namespace
    {
        constexpr float Interval = .05f;

        bool Passes(const Test& test, const Blackboard& memory, unsigned ticks)
        {
            using C = Condition;
            switch (test.kind)
            {
            case C::Always: return true;
            case C::HasTarget: return bool(memory.target);
            case C::NoTarget: return !memory.target;
            case C::Remembered: return !memory.target && memory.lastSeen.has_value();
            case C::Forgotten: return !memory.target && !memory.lastSeen;
            case C::Near: return memory.target && memory.distance <= test.value;
            case C::Far: return memory.target && memory.distance > test.value;
            case C::Elapsed: return float(ticks) * Interval >= test.value;
            case C::True:
            case C::False: return std::get<bool>(memory.fields.at(test.field).value) == (test.kind == C::True);
            case C::HasText: return !std::get<std::string>(memory.fields.at(test.field).value).empty();
            case C::Below:
            case C::AtLeast:
            {
                const auto& value = memory.fields.at(test.field).value;
                const auto number = std::get_if<int>(&value);
                return ((number ? double(*number) : double(std::get<float>(value))) < test.value) == (test.kind == C::Below);
            }
            }
            return false;
        }

        // Try siblings in authored order. A selector with no matching child
        // fails, allowing the preceding parent to try its next branch.
        bool Descend(const StateTree& tree, const Blackboard& memory, const State& state, std::vector<Key>& path)
        {
            if (!Passes(state.enter, memory, 0))
                return false;
            path.push_back(state.id);
            bool selector = false;
            for (const auto& child : tree.states)
                if (child.parent == state.id)
                {
                    selector = true;
                    if (Descend(tree, memory, child, path))
                        return true;
                }
            if (!selector)
                return true;
            path.pop_back();
            return false;
        }

        bool Select(Agent& agent, const StateTree& tree, Key target, const char* reason)
        {
            std::vector<Key> path;
            for (auto parent = tree.At(target).parent; parent; parent = tree.At(parent).parent)
            {
                if (!Passes(tree.At(parent).enter, agent.memory, 0))
                    return false;
                path.push_back(parent);
            }
            std::ranges::reverse(path);
            if (!Descend(tree, agent.memory, tree.At(target), path))
                return false;
            // Re-enter the destination's whole branch, even when it selects
            // the same leaf again. Only sustained ancestors keep their timers.
            std::map<Key, unsigned> elapsed;
            bool entering = false;
            for (auto id : path)
            {
                entering = entering || id == target;
                const auto it = agent.elapsed.find(id);
                elapsed[id] = !entering && it != agent.elapsed.end() ? it->second : 0;
            }
            agent.elapsed = std::move(elapsed);
            agent.path = std::move(path);
            agent.reason = reason;
            ++agent.changes;
            return true;
        }

        void Decide(Agent& agent, const StateTree& tree)
        {
            if (agent.path.empty())
            {
                if (!Select(agent, tree, tree.states.front().id, "Initial selection"))
                    agent.reason = "No matching state";
                return;
            }
            // One transition per fixed decision step also bounds self-transitions.
            for (std::size_t n = agent.path.size(); n > 0; --n)
            {
                const auto id = agent.path[n - 1];
                for (const auto& link : tree.At(id).transitions)
                    if (Passes(link.when, agent.memory, agent.elapsed.at(id))
                        && Select(agent, tree, link.target, Name(link.when.kind)))
                        return;
            }
        }

        struct Motion { Handle actor; Vec3 goal; float stop{}; };

        std::optional<Motion> Execute(Agent& agent, const StateTree& tree)
        {
            auto& memory = agent.memory;
            std::optional<Motion> move;
            for (const auto id : agent.path)
            {
                const auto& state = tree.At(id);
                switch (state.task)
                {
                case Task::Wait: break;
                case Task::Follow:
                    if (memory.target && memory.lastSeen)
                        move = Motion{agent.owner, *memory.lastSeen, tree.stopDistance};
                    break;
                case Task::Investigate:
                    if (memory.lastSeen)
                        move = Motion{agent.owner, *memory.lastSeen};
                    break;
                case Task::ReturnHome: move = Motion{agent.owner, agent.home}; break;
                case Task::SetTrue:
                case Task::SetFalse: memory.fields.at(state.write).value = state.task == Task::SetTrue; break;
                }
                ++agent.elapsed.at(id);
            }
            return move;
        }

        void Move(Scene::World& world, Handle owner, Vec3 goal, float stop)
        {
            const auto& actor = world.Read(owner);
            const auto* movement = Graph::Movement(actor);
            if (!movement || movement->speed <= 0)
                return;
            auto delta = goal - world.Global(owner).position;
            if (movement->grounded)
                delta.y = 0;
            const auto distance = std::sqrt(Scene::Dot(delta, delta));
            if (!std::isfinite(distance) || distance <= stop || distance < .00001f)
                return;
            delta = delta * (std::min(distance - stop, movement->speed * Interval) / distance);
            if (actor.parent)
                delta = world.Global(world.Find(actor.parent)).Inverse().Vector(delta);
            auto pose = actor.local;
            pose.position = pose.position + delta;
            world.Move(owner, pose);
        }
    }

    Session::Session(Scene::World& simulation, const Scene::Map& cooked)
        : world(simulation), assignments(cooked.agentTrees)
    {
        for (const auto& [id, data] : cooked.treePrograms)
            programs.emplace(id, Program::Decode(data));
        for (const auto& [actor, tree] : assignments)
        {
            if (!programs.contains(tree))
                throw std::invalid_argument("Missing cooked State Tree for actor #" + std::to_string(actor));
            Agent agent;
            agent.owner = world.Find(actor);
            if (!agent.owner || !Graph::Movement(world.Read(agent.owner)))
                throw std::invalid_argument("State Tree needs a Pawn or Character on actor #" + std::to_string(actor));
            agent.home = world.Global(agent.owner).position;
            agent.tree = tree;
            agent.memory.fields = programs.at(tree).fields;
            agents.emplace(actor, std::move(agent));
        }
    }

    const Agent* Session::Find(Id actor) const
    {
        const auto it = agents.find(actor);
        return it != agents.end() && world.Alive(it->second.owner) ? &it->second : nullptr;
    }

    void Session::Advance(float seconds, Handle possessed)
    {
        if (!std::isfinite(seconds) || seconds < 0)
            throw std::invalid_argument("Invalid AI time step");
        if (agents.empty())
            return;
        // Real-time character control only. Limit catch-up to five steps per frame.
        accumulated += std::min(double(seconds), .25);
        while (accumulated + 1e-8 >= .05)
        {
            accumulated = std::max(0., accumulated - .05);
            Step(possessed);
        }
    }

    void Session::Step(Handle possessed)
    {
        std::erase_if(agents, [&](const auto& pair) {
            if (world.Alive(pair.second.owner))
                return false;
            assignments.erase(pair.first);
            return true;
        });
        if (agents.empty())
            return;
        const auto candidates = Snapshot(world, assignments);
        std::vector<Motion> moves;
        for (auto& [id, agent] : agents)
        {
            agent.suspended = agent.owner == possessed;
            auto& memory = agent.memory;
            if (agent.suspended)
            {
                if (memory.target && !world.Alive(memory.target))
                    memory.target = {};
                continue;
            }

            const auto& plan = programs.at(agent.tree);
            const auto hits = Evaluate(plan.query, agent.owner, world.Global(agent.owner).position, candidates, 1);
            if (!hits.empty())
            {
                const auto& hit = hits.front();
                memory.target = hit.actor;
                memory.lastSeen = hit.position;
                memory.distance = hit.distance;
                memory.remaining = plan.tree.memorySeconds;
                agent.missed = 0;
            }
            else
            {
                memory.target = {};
                memory.distance = 0;
                if (memory.lastSeen)
                {
                    memory.remaining = std::max(0.f, plan.tree.memorySeconds - float(++agent.missed) * Interval);
                    if (memory.remaining <= 0)
                        memory.lastSeen.reset();
                }
            }
            Decide(agent, plan.tree);
            if (const auto move = Execute(agent, plan.tree))
                moves.push_back(*move);
        }
        // Every agent saw the same positions, even if an earlier agent is its target.
        for (const auto& move : moves)
            Move(world, move.actor, move.goal, move.stop);
    }
}
