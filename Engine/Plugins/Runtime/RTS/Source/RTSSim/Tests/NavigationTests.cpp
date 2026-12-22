#include <RTSSim/Navigation.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <stdexcept>

namespace
{
    using namespace Ace::RTS;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    void GridAndZones()
    {
        ExpectThrow<std::invalid_argument>([] { NavGrid invalid(INT32_MAX, 5); }, "Grid overflow accepted");
        NavGrid grid(8, 6, {-400, -300});
        Check(grid.Center({0, 0}) == Point{-350, -250}, "Incorrect world origin");
        Check(grid.ToCell({-401, -301}) == Cell{-1, -1}, "Points below origin rounded into grid");
        Check(grid.ToCell({399, 299}) == Cell{7, 5}, "Upper cell lost its last centimeter");
        Check(!grid.Walkable(grid.ToCell({INT32_MAX, INT32_MIN})), "Outside point mapped onto grid");
        Check(!grid.Walkable({7, 4}, 2) && grid.Walkable({6, 4}, 2), "Clearance extended off map");
        ExpectThrow([&] { grid.SetBlocked({1, 0, INT32_MAX, 5}, true); }, "Invalid footprint accepted");
        ExpectThrow([&] { (void)grid.Request({1, 1}, 3); }, "Invalid clearance accepted");

        grid.SetStartZone(1, {0, 0, 3, 3});
        grid.SetStartZone(2, {3, 0, 3, 3});
        Check(grid.InStartZone(1, {1, 1}, 2) && !grid.InStartZone(1, {2, 1}, 2)
            && !grid.InStartZone(2, {1, 1}), "Incorrect start-zone ownership or clearance");
        ExpectThrow([&] { grid.SetStartZone(2, {2, 2, 2, 2}); }, "Overlapping start zones accepted");
        grid.SetBlocked({2, 2, 1, 1}, true);
        Check(!grid.InStartZone(1, {1, 1}, 2), "Large unit spawned across new blocker");
        ExpectThrow([&] { grid.SetStartZone(1, {0, 0, 3, 3}); }, "Blocked start zone accepted");
    }

    void ClearanceAndInvalidation()
    {
        NavGrid grid(7, 5);
        constexpr Cell start{0, 1};
        constexpr Cell goal{5, 1};
        grid.SetBlocked({3, 0, 1, 5}, true);
        grid.SetBlocked({3, 1, 1, 1}, false);
        const auto narrow = grid.Request(goal);
        const auto wide = grid.Request(goal, 2);
        const auto version = grid.Version();
        grid.SetBlocked({3, 1, 1, 1}, false);
        Check(grid.Version() == version && grid.Pending() == 2, "Unchanged footprint invalidated paths");
        grid.Process(100);
        Check(grid.Distance(narrow, start) == 5 && grid.Status(wide, start) == RouteState::Unreachable,
              "Incorrect one-cell clearance");
        grid.SetBlocked({3, 2, 1, 1}, false);
        Check(grid.Status(narrow, start) == RouteState::Stale && grid.Next(narrow, start) == start,
              "Movement followed a stale path");
        const auto opened = grid.Request(goal, 2);
        grid.Process(100);
        Check(grid.Distance(opened, start) == 5, "Larger unit missed newly opened gate");
        const auto pending = grid.Request(start);
        grid.Process(2);
        grid.SetBlocked({3, 1, 1, 2}, true);
        Check(grid.Pending() == 0 && grid.Status(pending, goal) == RouteState::Stale,
              "Wall closure left obsolete path work queued");
        Check(grid.Status(grid.Request({3, 1}), start) == RouteState::Unreachable && !grid.Pending(),
              "Blocked goal queued work");

        NavGrid corner(2, 2);
        corner.SetBlocked({1, 0, 1, 1}, true);
        corner.SetBlocked({0, 1, 1, 1}, true);
        const auto isolated = corner.Request({1, 1});
        Check(corner.Process(10) == 1 && corner.Status(isolated, {0, 0}) == RouteState::Unreachable,
              "Route cut through blocked corners");
    }

    void RectangleReference()
    {
        NavGrid grid(7, 6);
        for (const bool blocked : {true, false})
        {
            grid.SetBlocked({2, 1, 2, 3}, blocked);
            grid.SetBlocked({0, 5, 5, 1}, blocked);
            for (int size : {1, 2})
                for (int a = 0; a < 42; ++a)
                    for (int b = 0; b < 42; ++b)
                    {
                        const Cell first{a % 7, a / 7}, last{b % 7, b / 7};
                        bool expected = true;
                        for (int x = std::min(first.x, last.x); x <= std::max(first.x, last.x); ++x)
                            for (int z = std::min(first.z, last.z); z <= std::max(first.z, last.z); ++z)
                                expected &= grid.Walkable({x, z}, size);
                        Check(grid.ClearRectangle(first, last, size) == expected, "Incorrect shortcut clearance");
                    }
        }
        Check(!grid.ClearRectangle({-1, 1}, {2, 2}), "Shortcut allowed an endpoint outside the grid");
    }

    void SharedBudget()
    {
        NavGrid grid(7, 5);
        grid.SetBlocked({3, 0, 1, 4}, true);
        const auto east = grid.Request({6, 0});
        const auto shared = grid.Request({6, 0});
        const auto west = grid.Request({0, 0});
        Check(east != shared && grid.Pending() == 2, "Identical goals duplicated field work");
        grid.Cancel(east);
        Check(grid.Status(east, {0, 0}) == RouteState::Cancelled && grid.Pending() == 2,
              "One cancellation affected a shared route");
        const auto before = grid.Hash();
        Check(grid.Process(0) == 0 && grid.Hash() == before, "Zero budget changed search state");
        auto replay = grid;
        Check(grid.Process(1) == 1 && grid.Hash() != before && grid.Distance(shared, {5, 0}) == 1
            && grid.Status(west, {1, 0}) == RouteState::Pending, "Work exceeded first budget");
        Check(grid.Process(1) == 1 && grid.Distance(west, {1, 0}) == 1, "Second field starved");
        Check(replay.Process(2) == 2 && replay.Hash() == grid.Hash(), "Budget batching changed work order");
        replay.Cancel(west);
        grid.Cancel(west);
        Check(grid.Pending() == 1 && grid.Process(100) == 30, "Cancelled field still consumed work");
        while (replay.Pending())
            Check(replay.Process(1) == 1, "Queue stopped progressing");
        Check(replay.Hash() == grid.Hash(), "Different node budgets changed result");
        Cell current{0, 0};
        for (int remaining = 14; remaining > 0; --remaining)
        {
            Check(grid.Distance(shared, current) == remaining && grid.Walkable(current),
                  "Route crossed a wall or missed shortest detour");
            current = grid.Next(shared, current);
        }
        Check(current == Cell{6, 0} && grid.Next(shared, current) == current, "Route missed its goal");
    }
}

void RunNavigationTests()
{
    GridAndZones();
    ClearanceAndInvalidation();
    SharedBudget();
    RectangleReference();
}
