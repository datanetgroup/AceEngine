#include <RTSSim/Formation.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <string>

namespace
{
    using namespace Ace::RTS;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    void Membership()
    {
        Units army;
        NavGrid map(20, 20);
        Formations groups(army, map);
        const auto a = army.Spawn(1, {150, 150});
        const auto b = army.Spawn(1, {150, 250});
        const auto c = army.Spawn(1, {150, 350});
        ExpectThrow([&] { groups.Select(std::array{a, a}, 1, Facing::East); }, "Duplicate accepted");
        ExpectThrow([&] { groups.Select(std::array{a}, 0, Facing::East); }, "Zero columns accepted");
        const auto first = groups.Select(std::array{a, b, c}, 2, Facing::South);
        groups.Order(first, {750, 850});
        Check(groups.Trace(a).slot == Point{800, 850} && groups.Trace(c).slot == Point{800, 750},
              "Incorrect orientation");
        const auto hash = groups.Hash();
        groups.Order(first, {1250, 1550}, true);
        Check(groups.Hash() != hash, "Queued waypoint missing from hash");
        groups.Step(1);
        Check(groups.Trace(a).reason == WaitReason::Moving && groups.Stats().expanded == 1,
              "Unobstructed movement waited for search or exceeded budget");
        const auto second = groups.Select(std::array{b}, 1, Facing::West);
        groups.Order(second, {350, 1250});
        army.Remove(a);
        const auto replacement = army.Spawn(1, {50, 50});
        ExpectThrow([&] { (void)groups.Trace(a); }, "Dead trace available");
        bool visited = false;
        for (int tick = 0; tick < 200; ++tick)
        {
            groups.Step(1000);
            visited |= groups.Trace(c).reason == WaitReason::Arrived && groups.Trace(c).slot == Point{800, 850};
        }
        Check(visited && groups.Trace(c).slot == Point{1300, 1550}
              && groups.Trace(c).reason == WaitReason::Arrived, "Queued waypoint lost after removal");
        Check(groups.Trace(b).reason == WaitReason::Arrived && groups.Trace(b).slot == Point{350, 1250},
              "Reassigned unit followed former group");
        Check(army.Position(replacement) == Point{50, 50}, "Reused slot inherited order");
        groups.Order(first, {250, 250});
        groups.Step(20);
        const auto pos = army.Position(c);
        groups.Stop(first);
        groups.Step(100);
        Check(army.Position(c) == pos && groups.Trace(c).reason == WaitReason::Idle, "Stop failed");
        army.Remove(b);
        groups.Step(0);
        Check(!map.Pending(), "Orphaned route pending");
    }

    void Detour()
    {
        Units army;
        NavGrid map(15, 10);
        Formations groups(army, map);
        auto a = army.Spawn(1, {250, 150});
        const auto group = groups.Select(std::array{a}, 1, Facing::East, 200, 15, 2);
        groups.Order(group, {1250, 150});
        map.SetBlocked({5, 1, 1, 1}, true);
        groups.Step(3);
        Check(groups.Trace(a).reason == WaitReason::Pending, "Blocked route moved before search");
        const auto old = groups.Trace(a).route;
        map.SetBlocked({5, 0, 1, 9}, true);
        groups.Step(500);
        Check(map.Status(old, {}) == RouteState::Stale && groups.Trace(a).reason == WaitReason::Unreachable,
              "Large unit tried narrow gap");
        map.SetBlocked({5, 8, 1, 1}, false);
        for (int i = 0; i < 250; ++i)
        {
            const auto before = map.ToCell(army.Position(a));
            groups.Step(10);
            Check(map.ClearRectangle(before, map.ToCell(army.Position(a)), 2), "Unit cut corner");
        }
        Check(groups.Trace(a).reason == WaitReason::Arrived, "Unit did not route around wall");
        groups.Order(group, {550, 150});
        groups.Step(20);
        Check(groups.Trace(a).reason == WaitReason::Unreachable, "Blocked destination accepted");
        groups.Order(group, {1050, 150});
        for (int i = 0; i < 20; ++i)
            groups.Step(100);
        Check(groups.Trace(a).reason == WaitReason::Arrived, "Failed to recover after new order");
    }

    void SlotDetour()
    {
        Units army;
        NavGrid map(12, 12);
        Formations groups(army, map);
        const auto a = army.Spawn(1, {250, 550});
        const auto b = army.Spawn(1, {850, 550});
        map.SetBlocked({6, 2, 1, 6}, true);
        const auto group = groups.Select(std::array{a, b}, 1, Facing::East, 400);
        groups.Order(group, {850, 550});
        for (int tick = 0; tick < 200; ++tick)
            groups.Step(100);
        Check(groups.Trace(a).reason == WaitReason::Arrived && groups.Trace(b).reason == WaitReason::Arrived,
              "Slot separated from destination by a wall");
        groups.Order(group, {450, 550});
        for (int tick = 0; tick < 200; ++tick)
            groups.Step(100);
        Check(groups.Trace(a).reason == WaitReason::Arrived && groups.Trace(b).reason == WaitReason::Arrived,
              "Group failed to return");
    }

    void ObstacleCourses()
    {
        Ace::Sim::RandomStream rng(42);
        for (int course = 0; course < 128; ++course)
        {
            NavGrid map(14, 14);
            const int size = 1 + course % 2;
            const Cell start{1, 1}, goal{11, 11};
            for (int z = 0; z < 14; ++z)
                for (int x = 0; x < 14; ++x)
                    if (rng.Next() % 100 < (size == 1 ? 28u : 10u))
                        map.SetBlocked({x, z, 1, 1}, true);
            map.SetBlocked({start.x, start.z, size, size}, false);
            map.SetBlocked({goal.x, goal.z, size, size}, false);
            const auto route = map.Request(goal, size);
            map.Process(196);
            const int distance = map.Distance(route, start);
            map.Cancel(route);

            Units army;
            Formations groups(army, map);
            const auto unit = army.Spawn(1, map.Center(start));
            const auto id = groups.Select(std::array{unit}, 1, Facing::East, 200, 15, size);
            groups.Order(id, map.Center(goal));
            for (int i = 0; i < 100 + 12 * distance; ++i)
            {
                const auto before = map.ToCell(army.Position(unit));
                groups.Step(5);
                Check(map.ClearRectangle(before, map.ToCell(army.Position(unit)), size),
                      "Obstacle course clipped a corner");
                if (groups.Trace(unit).reason == WaitReason::Arrived)
                    break;
            }
            Check(groups.Trace(unit).reason == (distance < 0 ? WaitReason::Unreachable : WaitReason::Arrived),
                  "Obstacle course " + std::to_string(course) + " did not follow its field");
        }
    }

    void GroupCourses()
    {
        // Course 8 used to push the last rank out of the clear approach to
        // its slot on every other tick. Check all four cardinal orientations.
        Ace::Sim::RandomStream rng(42);
        constexpr std::array<Point, 4> fronts{{{2150, 2100}, {1850, 2100}, {2000, 1950}, {2000, 2250}}};
        for (int course = 0; course < 32; ++course)
        {
            NavGrid map(24, 24);
            for (int z = 0; z < 24; ++z)
                for (int x = 0; x < 24; ++x)
                    if (rng.Next() % 100 < 25)
                        map.SetBlocked({x, z, 1, 1}, true);
            map.SetBlocked({1, 1, 4, 4}, false);
            map.SetBlocked({18, 19, 4, 4}, false);
            Units army;
            Formations groups(army, map);
            for (int i = 0; i < 16; ++i)
                army.Spawn(1, map.Center({4 - i / 4, 1 + i % 4}));
            const auto group = groups.Select(army.Dense(), 4, static_cast<Facing>(course % 4));
            groups.Order(group, fronts[course % 4]);
            for (int tick = 0; tick < 1100; ++tick)
            {
                groups.Step(32);
                if (std::ranges::all_of(army.Dense(), [&](auto id) {
                    return groups.Trace(id).reason == WaitReason::Arrived;
                }))
                    break;
            }
            const auto route = groups.Trace(army.Dense().front()).route;
            const auto reachable = map.Status(route, {1, 1}) == RouteState::Ready;
            for (auto id : army.Dense())
                Check(groups.Trace(id).reason == (reachable ? WaitReason::Arrived : WaitReason::Unreachable),
                      "Group course " + std::to_string(course) + " failed to resolve");
        }
    }

    void OpenOrder()
    {
        Units army;
        NavGrid map(500, 300);
        Formations groups(army, map);
        for (int rank = 0; rank < 200; ++rank)
            for (int column = 0; column < 250; ++column)
                army.Spawn(1, map.Center({200 - rank, column + 1}));
        const auto group = groups.Select(army.Dense(), 250, Facing::East);
        groups.Order(group, {45050, 12600});
        groups.Step(32);
        Check(groups.Stats().expanded == 32 && map.Pending() == 1, "Unbounded route search");
        for (auto id : army.Dense())
        {
            const auto& trace = groups.Trace(id);
            Check(trace.reason == WaitReason::Moving && trace.desired == Point{15, 0}
                && army.Position(id).x % 100 == 65, "Unobstructed movement missed the first tick");
        }
        groups.Stop(group);
        Check(map.Pending() == 0, "Stop kept the search alive");
    }

    void DetourLanes()
    {
        NavGrid map(60, 32);
        map.SetBlocked({30, 0, 1, 26}, true);
        Units army;
        Formations groups(army, map);
        for (int z = 2; z < 22; ++z)
            army.Spawn(1, map.Center({4, z}));
        const auto group = groups.Select(army.Dense(), 20, Facing::East);
        groups.Order(group, {5550, 1200});
        int lanes = 0;
        std::array<bool, 32> seen{};
        for (int tick = 0; tick < 650; ++tick)
        {
            groups.Step(300);
            for (auto p : army.Positions())
            {
                const auto cell = map.ToCell(p);
                Check(map.Walkable(cell), "Entrance steering entered blocker");
                if (cell.x == 30 && !seen[cell.z])
                {
                    seen[cell.z] = true;
                    ++lanes;
                }
            }
        }
        Check(lanes >= 4, "Formation collapsed onto a single opening cell");
        for (auto id : army.Dense())
            Check(groups.Trace(id).reason == WaitReason::Arrived, "Formation failed to clear detour");
    }

    void Separation()
    {
        Units army;
        NavGrid map(15, 10);
        Formations groups(army, map);
        auto a = army.Spawn(1, {250, 250});
        auto b = army.Spawn(2, {250, 250});
        groups.Order(groups.Select(std::array{a}, 1, Facing::East), {1250, 250});
        groups.Order(groups.Select(std::array{b}, 1, Facing::East), {1250, 250});
        groups.Step(1000);
        Check(groups.Stats().peakOccupancy == 2 && groups.Stats().neighbors == 2
            && groups.Stats().candidates == 2 && army.Position(a) != army.Position(b), "Separation failed");
    }
}

void RunFormationTests()
{
    Membership();
    Detour();
    SlotDetour();
    Separation();
    OpenOrder();
    ObstacleCourses();
    GroupCourses();
    DetourLanes();
}
