#include <AceBench/ReplayLab.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::Bench
{
    Scenario ReplayLab(std::uint64_t seed)
    {
        using RTS::Action;
        Scenario lab{seed, {}};
        for (std::uint32_t slot = 0; slot < 100; ++slot)
        {
            const auto player = slot / 50 + 1;
            const auto x = (static_cast<int>(slot % 10) - 5) * 200;
            const auto z = (static_cast<int>(slot / 10) - 5) * 200;
            const auto direction = player == 1 ? 1 : -1;
            lab.inputs[1].push_back({1, player, slot + 1, Action::Spawn, {}, {x, z}});
            lab.inputs[2].push_back({2, player, slot + 101, Action::Move, {slot, 1},
                                     {x + direction * 12'000, z}});
        }
        lab.inputs[100].push_back({100, 2, 201, Action::Stop, {99, 1}});
        lab.inputs[180].push_back({180, 1, 202, Action::Remove, {0, 1}});
        // Save with a free slot, a queued spawn and both random streams already advanced.
        lab.inputs[195].push_back({201, 1, 203, Action::Spawn, {}, {-2'000, 1'000}});
        lab.inputs[202].push_back({202, 1, 204, Action::Move, {0, 2}, {6'000, 1'000}});
        lab.inputs[250].push_back({250, 2, 205, Action::Move, {99, 1}, {0, -6'000}});
        lab.inputs[325].push_back({325, 1, 206, Action::Stop, {0, 2}});
        return lab;
    }

    Result Run(const Scenario& scenario, const Hashes* expected, std::string_view halfway,
               std::span<const std::chrono::milliseconds> frames)
    {
        // Check before converting to the clock's finer units to avoid signed overflow.
        constexpr auto maxFrame = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::nanoseconds::max());
        if (std::ranges::any_of(frames, [maxFrame](auto dt) { return dt.count() <= 0 || dt > maxFrame; }))
            throw std::invalid_argument("Frame intervals must be positive and fit in nanoseconds");
        auto match = halfway.empty() ? RTS::Match(scenario.seed, SpawnSpread) : RTS::Match::Restore(halfway);
        Result result;
        const auto checkpoint = [&] {
            const auto tick = match.Current();
            auto snapshot = match.Snapshot();
            const auto hash = Digest(snapshot);
            result.hashes[tick] = hash;
            if (expected && (*expected)[tick] != hash)
                throw std::runtime_error("Replay diverged at tick " + std::to_string(tick)
                    + ": expected " + Hex((*expected)[tick]) + ", got " + Hex(hash));
            if (tick == Halfway)
                result.halfway = std::move(snapshot);
        };
        if (!halfway.empty())
        {
            if (match.Current() != Halfway || !expected)
                throw std::invalid_argument("Resume requires a tick 200 save and matching replay");
            checkpoint();
        }

        Sim::FixedStepClock pacing(match.Current());
        std::size_t frame = 0;
        while (match.Current() < Duration)
        {
            auto ticks = frames.empty() ? 1 : pacing.Advance(frames[frame++ % frames.size()]);
            for (; ticks > 0 && match.Current() < Duration; --ticks)
            {
                const auto tick = match.Current() + 1;
                for (const auto& command : scenario.inputs[tick])
                    match.Submit(command);
                if (const auto rejected = match.Step(); !rejected.empty())
                    throw std::runtime_error("Command rejected at tick " + std::to_string(tick)
                        + ": " + std::string(rejected.front().reason));
                checkpoint();
            }
        }
        result.finalUnits = match.Army().Dense().size();
        return result;
    }
}
