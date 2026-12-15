#pragma once

#include <RTSSim/Units.h>

#include <array>
#include <set>
#include <string>
#include <string_view>
#include <tuple>

namespace Ace::RTS
{
    enum class Action { Spawn, Move, Stop, Remove };

    struct Command
    {
        Sim::Tick tick;
        std::uint32_t player;
        std::uint32_t sequence;
        Action action;
        Sim::Entity unit{};
        Point target{};

        auto Key() const { return std::tuple{tick, player, sequence}; }
        void Write(std::ostream& out) const;
        static Command Read(std::istream& in);
    };

    struct Rejection
    {
        Command command;
        std::string_view reason;
    };

    class Match
    {
    public:
        explicit Match(std::uint64_t seed, std::int32_t spawnSpread = 0);

        // Validate the envelope now and check ownership and liveness at execution.
        void Submit(Command command);
        // If a tick throws after mutation, discard this match and restore a completed tick.
        [[nodiscard]] std::vector<Rejection> Step();
        [[nodiscard]] Sim::Tick Current() const;
        [[nodiscard]] const Units& Army() const &;
        const Units& Army() const && = delete;

        [[nodiscard]] std::string Snapshot() const;
        static Match Restore(std::string_view snapshot);

    private:
        struct Earlier
        {
            bool operator()(const Command& a, const Command& b) const { return a.Key() < b.Key(); }
        };
        std::string_view Apply(const Command& command);
        void RequireBoundary() const;

        Sim::FixedStepClock clock;
        bool incompleteTick = false;
        Units units;
        std::int32_t spread;
        std::array<Sim::RandomStream, 2> deployment;
        std::set<Command, Earlier> pending;
    };
}
