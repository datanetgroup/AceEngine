#pragma once

#include <SandboxRTS/Project.h>
#include <RTSSim/Formation.h>
#include <RTSWorld/Objective.h>

#include <iosfwd>
#include <map>
#include <optional>

namespace Ace::Sandbox
{
    inline constexpr RTS::Zone PassBeacon{{9000, 4200}, 800, 10};
    enum class Action { Move, Append, Stop };
    struct Command
    {
        Action action{};
        std::vector<Sim::Entity> selection;
        RTS::Point target{};
    };

    struct Layout
    {
        int columns;
        RTS::Facing facing;
        RTS::Point front;
        [[nodiscard]] RTS::Point Slot(int index) const;
    };

    // The target is the center of the formation. Use the same layout for previews and simulation.
    Layout Arrange(int count, RTS::Point center);

    struct Frame
    {
        Sim::Tick tick{};
        std::uint64_t hash{};
        std::vector<RTS::UnitSnapshot> units;
        std::vector<RTS::MotionTrace> traces;
        std::size_t pending{};
        RTS::MotionStats stats{};
        std::optional<RTS::ObjectiveView> objective{};
    };

    class Session
    {
    public:
        explicit Session(const Project& project);
        // Input order is the sequence within one tick for local player one.
        // Rejected orders leave the simulation unchanged.
        std::size_t Step(std::span<const Command> commands = {});
        [[nodiscard]] const Frame& Current() const & { return frame; }
        const Frame& Current() const && = delete;
        void Record(std::ostream& out) const;
        static std::uint64_t Replay(const Project& project, std::istream& in);

    private:
        bool Apply(const Command& command);
        void Publish();
        struct Entry { Sim::Tick tick; Command command; };
        std::uint64_t digest;
        int speed, budget;
        std::unique_ptr<RTS::Objective> objective;
        RTS::Units units;
        RTS::NavGrid grid;
        RTS::Formations groups;
        std::map<std::vector<Sim::Entity>, RTS::GroupId> selections;
        std::vector<Entry> log;
        std::vector<std::uint64_t> hashes;
        Frame frame;
    };
}
