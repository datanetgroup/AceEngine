#include "March.h"
#include "Allocations.h"

#include <RTSSim/SpatialGrid.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <thread>

namespace Ace::Bench
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using RTS::Point;
        constexpr auto Period = std::chrono::milliseconds(1000 / Sim::FixedStepClock::Hz);
        constexpr int LaneWidth = 40;
        constexpr int CrowdSideCm = 30'000;

        double Ms(Clock::duration d)
        {
            return std::chrono::duration<double, std::milli>(d).count();
        }

        std::uint64_t Pair(std::uint32_t a, std::uint32_t b)
        {
            return (std::uint64_t{a} << 32) | b;
        }

        class March
        {
        public:
            explicit March(const MarchOptions& options)
                : grid(options.units), origins(options.units), expected(options.units),
                  nearby(options.units), view(options.units)
            {
                Sim::RandomStream rng(options.seed);
                direction = rng.Next() % 2 ? 1 : -1;
                const int width = options.crowd ? static_cast<int>(std::ceil(std::sqrt(options.units))) : LaneWidth;
                const int spacing = options.crowd ? CrowdSideCm / width : 150;
                const int count = static_cast<int>(options.units);
                const int depth = (count + width - 1) / width;
                const int x0 = static_cast<int>(rng.Next() % 1001) - 500 - width * spacing / 2;
                const int z0 = static_cast<int>(rng.Next() % 1001) - 500 - depth * spacing / 2;
                for (int i = 0; i < count; ++i)
                {
                    const int col = i % width;
                    const int row = i / width;
                    origins[i] = {x0 + col * spacing, z0 + row * spacing};
                    army.Spawn(1 + (i / GroupSize) % 2, origins[i]);

                    // A translating lattice preserves all pairwise distances. Compute
                    // its expected local population without consulting the index.
                    constexpr int radius = RTS::SpatialGrid::Radius;
                    const int reach = radius / spacing;
                    for (int dz = -reach; dz <= reach; ++dz)
                        for (int dx = -reach; dx <= reach; ++dx)
                        {
                            const int other = i + dz * width + dx;
                            if (other >= 0 && other < count && col + dx >= 0 && col + dx < width &&
                                other != i && (dx*dx + dz*dz) * spacing * spacing <= radius * radius)
                                ++expected[i];
                        }
                }
                pending.reserve((origins.size() + GroupSize - 1) / GroupSize);
                QueueOrders(direction);
            }

            TickSample Step(std::uint32_t tick, Clock::time_point release, bool realtime)
            {
                TickSample sample;
                sample.tick = tick;
                const auto start = Clock::now();
                const auto count = AllocationCount();
                const auto bytes = AllocatedBytes();
                const int sign = ((tick - 1) / LegTicks) % 2 == 0 ? direction : -direction;
                const auto ids = army.Dense();
                for (const auto& order : pending)
                {
                    for (auto i = order.first; i < order.end; ++i)
                        army.Move(ids[i], {origins[i].x + order.offset, origins[i].z});
                    sample.orders += static_cast<std::uint32_t>(order.end - order.first);
                }
                pending.clear();
                const auto ordered = Clock::now();
                army.Step();
                const auto moved = Clock::now();
                grid.Rebuild(army.Positions());
                const auto indexed = Clock::now();
                for (std::size_t i = 0; i < nearby.size(); ++i)
                    nearby[i] = grid.CountNearby(i);
                const auto queried = Clock::now();
                if (tick % LegTicks == 0)
                    QueueOrders(-sign);
                sample.deferredGroups = static_cast<std::uint32_t>(pending.size());
                const auto queued = Clock::now();
                army.WriteSnapshot(view);
                const auto copied = Clock::now();
                Validate(sample, sign);
                const auto finish = Clock::now();
                sample.allocations = AllocationCount() - count;
                sample.bytes = AllocatedBytes() - bytes;
                sample.commands = Ms(ordered - start);
                sample.movement = Ms(moved - ordered);
                sample.grid = Ms(indexed - moved);
                sample.queries = Ms(queried - indexed);
                sample.deferred = Ms(queued - queried);
                sample.snapshot = Ms(copied - queued);
                sample.validation = Ms(finish - copied);
                sample.total = Ms(finish - start);
                if (realtime)
                {
                    sample.late = std::max(0.0, Ms(start - release));
                    sample.overdue = std::max(0.0, Ms(finish - (release + Period)));
                }
                return sample;
            }

        private:
            // Membership stays fixed in March. Store one range per group and expand
            // the next leg's orders only at the following tick boundary.
            struct GroupOrder { std::size_t first, end; int offset; };
            std::vector<GroupOrder> pending;

            void QueueOrders(int sign)
            {
                for (std::size_t first = 0; first < origins.size(); first += GroupSize)
                    pending.push_back({first, std::min(origins.size(), first + GroupSize), sign * 30'000});
            }

            void Validate(TickSample& sample, int sign) const
            {
                if (grid.Size() != origins.size() || army.Dense().size() != origins.size())
                    throw std::runtime_error("March population changed");
                const int phase = static_cast<int>(sample.tick % (2 * LegTicks));
                const int shift = direction * RTS::StepLimit * std::min(phase, 2 * LegTicks - phase);
                const auto goals = army.Destinations();
                // Mix explicit fields as words, independent of padding and endianness.
                auto hash = 14695981039346656037ULL;
                const auto mix = [&](std::uint64_t word) { hash = (hash ^ word) * 1099511628211ULL; };
                mix(sample.tick);
                for (const auto& order : pending)
                {
                    mix(order.first);
                    mix(order.end);
                    mix(static_cast<std::uint32_t>(order.offset));
                }
                for (std::size_t i = 0; i < view.size(); ++i)
                {
                    const auto& row = view[i];
                    if (row.id.slot != i || row.id.generation != 1 || row.owner != 1 + (i / GroupSize) % 2 ||
                        row.health != 100 || row.position != Point{origins[i].x + shift, origins[i].z} ||
                        row.dx != sign * RTS::StepLimit || row.dz != 0 || nearby[i] != expected[i] ||
                        goals[i] != Point{origins[i].x + sign * 30'000, origins[i].z})
                        throw std::runtime_error("March invariant failed at tick " + std::to_string(sample.tick)
                            + " row " + std::to_string(i));
                    sample.neighbors += nearby[i];
                    mix(Pair(row.id.slot, row.id.generation));
                    mix(Pair(row.position.x, row.position.z));
                    mix(Pair(goals[i].x, goals[i].z));
                    mix(Pair(row.dx, row.dz));
                    mix(Pair(row.owner, row.health));
                    mix(nearby[i]);
                }
                sample.hash = hash;
            }

            RTS::Units army;
            RTS::SpatialGrid grid;
            std::vector<Point> origins;
            std::vector<std::uint32_t> expected, nearby;
            std::vector<RTS::UnitSnapshot> view;
            int direction;
        };
    }

    MarchRun MeasureMarch(const MarchOptions& options)
    {
        MarchRun result;
        result.samples.resize(options.ticks);
        const auto count = AllocationCount();
        const auto bytes = AllocatedBytes();
        March march(options);
        result.setupAllocations = AllocationCount() - count;
        result.setupBytes = AllocatedBytes() - bytes;
        const auto start = Clock::now();
        auto measuredStart = start;
        for (std::uint32_t i = 0; i < options.warmup + options.ticks; ++i)
        {
            const auto release = start + Period * i;
            if (i == options.warmup)
                measuredStart = options.realtime ? release : Clock::now();
            if (options.realtime)
                std::this_thread::sleep_until(release);
            const auto sample = march.Step(i + 1, release, options.realtime);
            if (i >= options.warmup)
                result.samples[i - options.warmup] = sample;
        }
        if (options.realtime)
            std::this_thread::sleep_until(measuredStart + Period * options.ticks);
        result.wallMs = Ms(Clock::now() - measuredStart);
        return result;
    }
}
