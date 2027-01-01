#include <AgentAI/Probe.h>
#include <AgentAI/Session.h>

#include <sstream>
#include <stdexcept>

namespace Ace::AI
{
    std::string Probe(Scene::World& world, const Scene::Map& cooked)
    {
        if (world.Purpose() != Scene::Mode::Play || cooked.agentTrees.empty())
            throw std::invalid_argument("Run --check-ai on a cooked level with an assigned State Tree");
        Session session(world, cooked);
        std::ostringstream result;
        const auto id = cooked.agentTrees.begin()->first;
        const auto& agent = *session.Find(id);
        const auto& program = session.Plan(agent.tree);
        const auto start = world.Global(agent.owner).position;
        unsigned changes{};
        const auto advance = [&](unsigned count) {
            for (unsigned step = 0; step < count; ++step)
            {
                session.Advance(.05f);
                if (agent.changes == changes)
                    continue;
                changes = agent.changes;
                result << "State Tree #" << id;
                for (auto key : agent.path)
                    result << " / " << program.tree.At(key).name;
                result << "    target " << agent.memory.target.actor << "    memory " << agent.memory.remaining << '\n';
            }
        };
        advance(20);
        if (agent.path.empty())
            throw std::runtime_error("No State Tree branch matched");
        if (world.Global(agent.owner).position != start)
            result << "Agent moved\n";
        // Withdraw the target from this isolated simulation and return it later.
        if (const auto target = agent.memory.target)
        {
            const auto pose = world.Read(target).local;
            auto away = pose;
            away.position.x += program.query.maximum * 2 + 10.f;
            world.Move(target, away);
            advance(60);
            world.Move(target, pose);
            advance(10);
        }
        result << "AI checked " << session.Size() << " agents, " << changes << " selections\n";
        return result.str();
    }
}
