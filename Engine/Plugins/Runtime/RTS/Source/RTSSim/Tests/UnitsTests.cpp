#include <RTSSim/Units.h>

#include <sstream>
#include <stdexcept>

namespace
{
    using namespace Ace::RTS;

    void Check(bool ok, const char* message)
    {
        if (!ok)
            throw std::runtime_error(message);
    }

    void ExpectFailure(auto action, const char* message)
    {
        try { action(); }
        catch (const std::exception&) { return; }
        throw std::runtime_error(message);
    }

    void TestOrders()
    {
        Units units;
        const auto id = units.Spawn(1, {0, 0});
        units.Move(id, {-48, 7});
        units.Step();
        Check(units.Position(id) == Point{-25, 7}, "Move failed per-axis clamping");
        units.Step();
        units.Step();
        Check(units.Position(id) == Point{-48, 7}, "Unit overshot its destination");
        units.Move(id, {MapLimit, -MapLimit});
        units.Step();
        units.Stop(id);
        units.Step();
        Check(units.Position(id) == Point{-23, -18}, "Stop left a pending movement");
        ExpectFailure([&] { units.Spawn(0, {}); }, "Accepted invalid owner");
        ExpectFailure([&] { units.Spawn(1, {MapLimit + 1, 0}); }, "Accepted invalid spawn");
        ExpectFailure([&] { units.Move(id, {0, -MapLimit - 1}); }, "Accepted invalid move");
        Check(units.Dense().size() == 1, "Invalid spawn changed the unit count");
    }

    void TestReuseAndRestore()
    {
        Units units;
        for (int i = 0; i < 100; ++i)
            units.Spawn(1 + i % 2, {i, -i});
        const auto removed = units.Dense()[10];
        const auto last = units.Dense().back();
        units.Move(last, {200, -200});
        units.Remove(removed);
        Check(units.Dense()[10] == last && units.Owner(last) == 2, "Swapped unit lost identity");

        std::stringstream save;
        units.Write(save);
        auto restored = Units::Read(save);
        const auto replacement = restored.Spawn(1, {5, 6});
        Check(replacement == units.Spawn(1, {5, 6}) && replacement.slot == removed.slot &&
              !restored.Alive(removed), "Restored slot generation mismatch");
        ExpectFailure([&] { restored.Move(removed, {}); }, "Stale move accepted");
        ExpectFailure([&] { restored.Remove(removed); }, "Stale removal accepted");
        restored.Step();
        units.Step();
        Check(restored.Position(replacement) == Point{5, 6}, "Stale command affected replacement");
        Check(restored.Position(last) == Point{124, -124}, "Swapped unit lost its order");
        std::vector<UnitSnapshot> view(restored.Dense().size());
        restored.WriteSnapshot(view);
        Check(view[10] == UnitSnapshot{last, {124,-124}, 25,-25, 2,100}, "Compacted view lost swapped row");
        Check(view.back() == UnitSnapshot{replacement, {5,6}, 0,0, 1,100}, "Snapshot has stale data");
        restored.Step();
        Check(view[10].position == Point{124,-124}, "Snapshot aliased live positions");
        units.Step();
        ExpectFailure([&] { restored.WriteSnapshot({}); }, "Accepted undersized snapshot");
        std::ostringstream direct, resumed;
        units.Write(direct);
        restored.Write(resumed);
        Check(direct.str() == resumed.str(), "Unit snapshots differ after resume");
    }

    void TestInvalidComponents()
    {
        Ace::Sim::EntityPool pool;
        pool.Create();
        for (const auto* row : {"1 100 0", "3 100 0 0 0 0 0 0", "1 0 0 0 0 0 0 0",
                                "1 100 0 0 1000001 0 25 0", "1 100 0 0 25 0 -25 0"})
        {
            std::stringstream save;
            pool.Write(save);
            save << row;
            ExpectFailure([&] { Units::Read(save); }, "Accepted invalid component data");
        }
    }
}

void RunUnitsTests()
{
    TestOrders();
    TestReuseAndRestore();
    TestInvalidComponents();
}
