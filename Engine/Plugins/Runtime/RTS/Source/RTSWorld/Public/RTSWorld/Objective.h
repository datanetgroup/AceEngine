#pragma once

#include <Gameplay/Timeline.h>
#include <RTSSim/Units.h>

#include <filesystem>

namespace Ace::RTS
{
    struct Zone
    {
        Point center;
        int halfWidth;
        unsigned required;
    };
    struct Occupancy
    {
        unsigned allies{}, enemies{};
    };
    struct ObjectiveView
    {
        Occupancy units;
        Sim::Tick deadline{}, wonAt{};
        int points{};
    };

    // The sample level and benchmark both feed one aggregate into the
    // graph. Positions, hit points and steering stay in native arrays.
    Occupancy Survey(Zone zone, std::span<const UnitSnapshot> units);
    std::string ReadObjective(const std::filesystem::path& path);
    Scene::Map BeaconScene();
    Graph::Policy BeaconRules();

    class Objective
    {
    public:
        static constexpr Scene::Id Actor = 901, Prefab = 9101;
        Objective(const std::string& code, unsigned required, std::uint64_t seed);
        Graph::Dispatch Step(Occupancy units);
        ObjectiveView Inspect() const;
        const Graph::Timeline& Graphs() const;
        std::string Snapshot() const;
        void Restore(std::string_view data);
        std::uint64_t Hash() const;

    private:
        Scene::Map map;
        unsigned threshold;
        std::uint64_t initialSeed;
        std::unique_ptr<Graph::Timeline> logic;
        ObjectiveView state{};
        bool incomplete = false;
        void RequireComplete() const;
        bool Held(Occupancy units) const;
    };
}
