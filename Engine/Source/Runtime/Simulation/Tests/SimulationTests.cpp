#include <Simulation/Simulation.h>

#include <sstream>
#include <stdexcept>

namespace
{
    using namespace Ace::Sim;
    using namespace std::chrono_literals;

    void Check(bool success, const char* message)
    {
        if (!success)
            throw std::runtime_error(message);
    }

    template<class Exception>
    void ExpectThrow(auto operation, const char* message)
    {
        try
        {
            operation();
        }
        catch (const Exception&)
        {
            return;
        }
        throw std::runtime_error(message);
    }

    void ClockAndStreams()
    {
        FixedStepClock clock;
        Check(clock.Advance(49ms) == 0, "Partial frame consumed a tick");
        clock.SetPaused(true);
        Check(clock.Advance(1s) == 0 && clock.Step() == 1, "Paused clock advanced incorrectly");
        clock.SetPaused(false);
        Check(clock.Advance(101ms) == 3 && clock.Current() == 4, "Lost remainder or catch-up ticks");
        ExpectThrow<std::invalid_argument>([&] { clock.Advance(-1ns); }, "Accepted negative time");
        FixedStepClock end(UINT64_MAX - 1);
        ExpectThrow<std::overflow_error>([&] { end.Advance(100ms); }, "Tick counter wrapped");
        Check(end.Step() == UINT64_MAX, "Failed advance modified the clock");
        ExpectThrow<std::overflow_error>([&] { end.Step(); }, "Step counter wrapped");

        RandomStream first(0);
        Check(first.Next() == 0xe220a839u, "Random stream sequence changed");
        RandomStream restored(first.State());
        RandomStream other(42);
        for (int i = 0; i < 100; ++i)
        {
            other.Next();
            Check(first.Next() == restored.Next(), "Random streams interfered or failed to resume");
        }
    }

    void PoolRoundTrip()
    {
        EntityPool pool;
        for (std::uint32_t slot = 0; slot < 100; ++slot)
            Check(pool.Create() == Entity{slot, 1}, "Unexpected allocation order");
        Check(pool.Destroy({3, 1}) && pool.Destroy({80, 1}), "Could not remove entities");
        Check(pool.Index({99, 1}) == 3 && pool.Index({98, 1}) == 80, "Swap-remove left stale rows");
        Check(!pool.Alive({3, 2}) && !pool.Alive({999, 1}), "Invalid entity is live");

        std::stringstream saved;
        pool.Write(saved);
        EntityPool restored = EntityPool::Read(saved, 100);
        Check(restored.Dense().size() == 98, "Wrong restored population");
        for (std::size_t row = 0; row < restored.Dense().size(); ++row)
            Check(restored.Index(pool.Dense()[row]) == row, "Dense order changed on restore");
        Check(restored.Create() == Entity{80, 2} && restored.Create() == Entity{3, 2},
              "Free-list order or slot generation changed");
        Check(!restored.Destroy({3, 1}) && restored.Alive({3, 2}), "Stale handle affected replacement");
        ExpectThrow<std::out_of_range>([&] { (void)restored.Index({3, 1}); }, "Stale index accepted");
        while (!restored.Dense().empty())
            Check(restored.Destroy(restored.Dense().back()), "Failed to remove final row");
        Check(restored.Create() == Entity{0, 2}, "Empty pool forgot released slots");
    }

    void InvalidPools()
    {
        for (const char* text : {
                 "-1 0", "4 0", "0 1", "1 1 0 0", "1 1 -1 0", "1 1 4294967296 0",
                 "1 0 1 0", "1 1 1 1", "2 2 1 1 0 0", "2 1 2 2 0 0", "2 0 2 2 1"})
        {
            std::istringstream input(text);
            ExpectThrow<std::runtime_error>([&] { EntityPool::Read(input, 3); }, "Invalid pool accepted");
        }
    }
}

void RunSimulationTests()
{
    ClockAndStreams();
    PoolRoundTrip();
    InvalidPools();
}
