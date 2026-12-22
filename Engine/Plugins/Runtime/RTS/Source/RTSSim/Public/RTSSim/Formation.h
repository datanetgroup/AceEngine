#pragma once

#include <RTSSim/Navigation.h>

#include <deque>

namespace Ace::RTS
{
    enum class Facing { East, West, North, South };
    using GroupId = std::uint32_t;
    enum class WaitReason { Idle, Pending, Unreachable, Moving, Yielding, Stuck, Arrived };

    struct MotionTrace
    {
        Point desired{}, slot{};
        RouteId route{};
        WaitReason reason{};
        std::uint32_t stationary{};
    };

    struct MotionStats
    {
        std::uint64_t candidates{}, neighbors{};
        std::uint32_t peakOccupancy{}, stuck{};
        std::size_t expanded{};
    };

    // Owns the group's orders. The army and map must outlive the controller.
    class Formations
    {
    public:
        Formations(Units& army, NavGrid& grid);
        Formations(const Formations&) = delete;
        Formations& operator=(const Formations&) = delete;
        ~Formations();

        GroupId Select(std::span<const Sim::Entity> ids, int columns, Facing facing,
                       int spacing = 100, int speed = 15, int size = 1);
        void Order(GroupId id, Point frontCenter, bool append = false);
        void Stop(GroupId id);
        // Advances the army once, including units outside formations.
        void Step(std::size_t nodeBudget);
        [[nodiscard]] const MotionTrace& Trace(Sim::Entity id) const;
        [[nodiscard]] const MotionStats& Stats() const { return stats; }
        [[nodiscard]] std::uint64_t Hash() const;

    private:
        struct Group
        {
            std::vector<Sim::Entity> members;
            std::deque<Point> orders;
            RouteId route{};
            Point forward;
            int columns, spacing, speed, size;
            Cell entrance{};
            int lanes = -1; // -1 until evaluated, zero for ordinary field following.
        };
        struct Member
        {
            Sim::Entity id{};
            GroupId group{};
            MotionTrace trace{};
            Point position{};
            int next{};
            int column{};
            Point checkpoint{};
            unsigned ticksWithoutProgress{};
            std::vector<Cell> exitPath{};
        };
        struct Bucket { int head = -1; std::uint32_t count{}; };

        void Start(Group& group);
        void UpdateGroups();
        void IndexPositions();
        void FindEntrance(Group& group);
        Point Approach(const Group& group, Member& member) const;
        void Advance(Group& group, Member& member);
        Units& army;
        NavGrid& grid;
        std::vector<Group> groups;
        std::vector<Member> members;
        std::vector<Bucket> buckets;
        std::vector<int> touched;
        MotionStats stats;
    };
}
