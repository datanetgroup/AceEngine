#pragma once

#include <AgentAI/StateTree.h>
#include <World/Map.h>

#include <optional>
#include <set>
#include <span>

namespace Ace::AI
{
    using Scene::Id, Scene::Handle, Scene::Vec3;

    struct Candidate
    {
        Handle actor;
        Vec3 position;
        bool pawn{}, assigned{};
    };
    struct Match
    {
        Handle actor;
        Vec3 position;
        float distance{};
    };

    // One immutable input for every query in a decision step. Ranking falls back
    // to the persistent actor ID, never container order or an address.
    std::vector<Candidate> Snapshot(const Scene::World& world, const std::map<Id, Id>& assignments);
    std::vector<Match> Evaluate(const Query& query, Handle owner, Vec3 origin,
                                std::span<const Candidate> candidates, std::size_t limit = 0);

    struct Blackboard
    {
        Defaults fields;
        Handle target{};
        std::optional<Vec3> lastSeen;
        float distance{}, remaining{};
    };

    struct Agent
    {
        Handle owner;
        Id tree{};
        Vec3 home;
        Blackboard memory;
        std::vector<Key> path;
        std::map<Key, unsigned> elapsed;
        unsigned changes{}, missed{};
        bool suspended{};
        std::string reason;
    };

    // Each world gets fresh memory. Hold handles across ticks, never references
    // into the world's component arrays. A player possession suspends that AI.
    class Session
    {
    public:
        Session(Scene::World& world, const Scene::Map& cooked);
        void Advance(float seconds, Handle possessed = {});
        const Agent* Find(Id actor) const;
        const Program& Plan(Id tree) const { return programs.at(tree); }
        std::size_t Size() const { return agents.size(); }

    private:
        Scene::World& world;
        std::map<Id, Id> assignments;
        std::map<Id, Program> programs;
        std::map<Id, Agent> agents;
        double accumulated{};
        void Step(Handle possessed);
    };
}
