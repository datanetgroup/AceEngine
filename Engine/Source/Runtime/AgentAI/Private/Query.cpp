#include <AgentAI/Session.h>
#include <GraphRuntime/ActorEvents.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::AI
{
    std::vector<Candidate> Snapshot(const Scene::World& world, const std::map<Id, Id>& assignments)
    {
        std::vector<Candidate> result;
        result.reserve(world.Size());
        for (const auto handle : world.Actors())
            result.push_back({handle, world.Global(handle).position, Graph::Movement(world.Read(handle)) != nullptr,
                assignments.contains(handle.actor)});
        return result;
    }

    std::vector<Match> Evaluate(const Query& query, Handle owner, Vec3 origin, std::span<const Candidate> candidates,
                                std::size_t limit)
    {
        query.Validate();
        if (!owner || !std::isfinite(Scene::Dot(origin, origin)))
            throw std::invalid_argument("Select an actor to run the Environment Query");
        const auto better = [&](const Match& a, const Match& b) {
            if (a.distance == b.distance)
                return a.actor.actor < b.actor.actor;
            return query.rank == Rank::Nearest ? a.distance < b.distance : a.distance > b.distance;
        };
        std::vector<Match> result;
        for (const auto& item : candidates)
        {
            if (!item.actor || item.actor.world != owner.world || item.actor.actor == owner.actor ||
                (query.candidates != Candidates::Actors && !item.pawn) ||
                (query.candidates == Candidates::FreePawns && item.assigned))
                continue;
            const auto delta = item.position - origin;
            const auto distance = std::sqrt(Scene::Dot(delta, delta));
            if (!std::isfinite(distance) || distance < query.minimum || distance > query.maximum)
                continue;
            const Match match{item.actor, item.position, distance};
            if (limit == 1 && !result.empty())
            {
                if (better(match, result.front()))
                    result.front() = match;
            }
            else
                result.push_back(match);
        }
        if (limit != 1)
        {
            std::ranges::sort(result, better);
            if (limit && result.size() > limit)
                result.resize(limit);
        }
        return result;
    }
}
