#include "NavigationLab.h"
#include "Allocations.h"
#include <Core/BuildInfo.h>
#include <RTSSim/Formation.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace Ace::Bench
{
    namespace
    {
        using namespace RTS;
        using Clock = std::chrono::steady_clock;
        using Ms = std::chrono::duration<double, std::milli>;
        constexpr int Warmup = 200;
        constexpr int Duration = 2400;
        constexpr int Reopen = 180;
        constexpr int Budget = 40000;

        struct Options
        {
            bool blockade{}, wide{}, crowd{}, realtime = true;
            int units = 50000, runs = 3;
            std::filesystem::path output;
        };

        int Number(const std::string& value, int limit)
        {
            int n{};
            auto end = value.data() + value.size();
            auto [p, ec] = std::from_chars(value.data(), end, n);
            if (ec != std::errc{} || p != end || n < 1 || n > limit)
                throw std::invalid_argument("Invalid number: " + value);
            return n;
        }

        Options ParseOptions(const Arguments& args)
        {
            Options options;
            for (const auto& [key, value] : args)
            {
                if (key == "--scenario") options.blockade = value == "Blockade";
                else if (key == "--units") options.units = Number(value, 100000);
                else if (key == "--runs") options.runs = Number(value, 100);
                else if (key == "--output") options.output = value;
                else if (key == "--layout" && (value == "scaled" || value == "crowd"))
                    options.crowd = value == "crowd";
                else if (key == "--pace" && (value == "fast" || value == "realtime"))
                    options.realtime = value == "realtime";
                else if (key == "--opening" && (value == "normal" || value == "wide"))
                    options.wide = value == "wide";
                else throw std::invalid_argument("Invalid navigation option: " + std::string(key));
            }
            if (options.units < 2)
                throw std::invalid_argument("Navigation requires at least two units");
            if (options.crowd && (options.units < 1000 || options.units > 75000))
                throw std::invalid_argument("Fixed-area navigation requires 1000..75000 units");
            if (options.output.empty())
                options.output = std::filesystem::path("Engine/Saved/Benchmarks")
                    / (args.at("--scenario") + "-" + std::to_string(Clock::now().time_since_epoch().count()));
            return options;
        }

        struct Sample
        {
            double movement{}, snapshot{}, validation{}, total{}, overdue{};
            MotionStats stats{};
            std::uint64_t hash{}, allocations{}, bytes{};
            std::size_t queue{};
            int crossed[2]{}, arrived{};
        };

        struct Progress
        {
            Point last{};
            int side{}, first{}, arrival{}, stationary{};
            bool crossed{}, resumed{};
        };

        template<class T>
        T Percentile(std::vector<T> values, std::size_t percent)
        {
            if (values.empty())
                return {};
            std::sort(values.begin(), values.end());
            return values[(values.size() * percent - 1) / 100];
        }

        void Measure(const Options& options, std::vector<std::uint64_t>& hashes, int run, std::ostream& report)
        {
            const int count = options.units;
            const auto columnsFor = [](int population) {
                return std::max(10, int(std::ceil(std::sqrt(double(population)))));
            };
            const auto flankFor = [&](int population) {
                return options.blockade ? population - 1 : (population + 1) / 2;
            };
            const int envelope = options.crowd ? 75000 : count;
            const int columns = columnsFor(envelope);
            const int flank = flankFor(count);
            const int ranks = (flankFor(envelope) + columns - 1) / columns;
            const int half = std::max(30, ranks + 10);
            const int wall = half + ranks + 5;
            const int middle = columns + 15;
            const int opening = (options.wide ? 2 : 1) * std::max(10, columns * 4 / 5);
            const Footprint mainGate{wall, middle - opening / 2, 1, opening};
            const Footprint detour{wall, middle + opening / 2 + 3, 1, std::max(4, columns / 4)};
            NavGrid map(2 * wall + 1, detour.z + detour.height + 5);
            map.SetBlocked({wall, 0, 1, map.Height()}, true);
            map.SetBlocked(mainGate, false);
            map.SetBlocked(detour, false);
            map.SetBlocked({0, 1, 2, 1}, true);
            map.SetBlocked({1, 0, 1, 1}, true);
            Units army;
            Formations groups(army, map);
            std::vector<Progress> progress;
            std::vector<UnitSnapshot> snapshot(count);
            std::vector<Sample> samples(Duration);
            std::vector<GroupId> ids;
            std::vector<Point> goals;
            const int sides = options.blockade ? 1 : 2;
            for (int side = 0; side < sides; ++side)
            {
                const int sign = side ? -1 : 1;
                const int n = side ? count - flank : flank;
                std::vector<Sim::Entity> units;
                const int spawnColumns = columnsFor(count);
                const int spawnRanks = (n + spawnColumns - 1) / spawnColumns;
                for (int i = 0; i < n; ++i)
                {
                    auto p = map.Center({wall - sign * (half + i / columns),
                        middle + sign * (i % columns - columns / 2)});
                    if (options.crowd)
                    {
                        // Same initial rectangle at each population. Only spacing changes.
                        const int depth = options.blockade ? 22400 : 11200;
                        p = map.Center({wall - sign * half, middle});
                        p.x -= sign * ((2 * (i / spawnColumns) + 1) * depth / (2 * spawnRanks));
                        p.z += sign * ((2 * (i % spawnColumns) + 1) * 11200 / spawnColumns - 11200);
                    }
                    units.push_back(army.Spawn(side + 1, p));
                    progress.push_back({p, side});
                }
                ids.push_back(groups.Select(units, columns, side ? Facing::West : Facing::East));
                auto goal = map.Center({wall + sign * half, middle});
                if (columns % 2 == 0)
                    goal.z -= sign * 50;
                goals.push_back(goal);
            }
            if (options.blockade)
            {
                const auto p = map.Center({3, 3});
                const auto isolated = army.Spawn(1, p);
                ids.push_back(groups.Select(std::array{isolated}, 1, Facing::East));
                goals.push_back(map.Center({0, 0}));
                progress.push_back({p, 0});
            }

            int maxStationary = 0, drain = -1, resumed = 0, longestQueue = 0;
            int queued[2]{}, crossed[2]{};
            const auto start = Clock::now();
            for (int tick = 1 - Warmup; tick <= Duration; ++tick)
            {
                Sample sample;
                const auto allocations = AllocationCount();
                const auto bytes = AllocatedBytes();
                const auto begin = Clock::now();
                if (tick == 1)
                    for (std::size_t i = 0; i < ids.size(); ++i)
                        groups.Order(ids[i], goals[i]);
                if (options.blockade)
                {
                    if (tick == 60) map.SetBlocked(mainGate, true);
                    if (tick == 120 || tick == Reopen) map.SetBlocked(detour, tick == 120);
                }
                groups.Step(Budget);
                const auto moved = Clock::now();
                army.WriteSnapshot(snapshot);
                const auto copied = Clock::now();
                sample.stats = groups.Stats();
                sample.queue = map.Pending();
                if (tick >= Reopen && !sample.queue && drain < 0)
                    drain = tick - Reopen;
                auto hash = groups.Hash();
                bool waiting[2]{}, passed[2]{};
                for (int i = 0; i < count; ++i)
                {
                    const auto& row = snapshot[i];
                    const auto p = row.position;
                    auto& unit = progress[i];
                    const auto cell = map.ToCell(p);
                    if (!map.ClearRectangle(map.ToCell(unit.last), cell))
                        throw std::runtime_error("Movement crossed a blocked cell");
                    hash = (hash ^ std::uint32_t(p.x)) * 1099511628211ULL;
                    hash = (hash ^ std::uint32_t(p.z)) * 1099511628211ULL;
                    if (tick <= 0)
                        continue;
                    const auto reason = groups.Trace(row.id).reason;
                    if (options.blockade && i == count - 1)
                    {
                        if (p != unit.last || (!sample.queue && reason != WaitReason::Unreachable))
                            throw std::runtime_error("Isolated target mishandled");
                        continue;
                    }
                    if (options.blockade && tick >= 120 && tick < Reopen && !sample.queue
                        && (p != unit.last || reason != WaitReason::Unreachable))
                        throw std::runtime_error("Closed detour did not stop movement");
                    if (p != unit.last)
                    {
                        if (!unit.first)
                            unit.first = tick;
                        if (tick >= Reopen && !unit.resumed)
                        {
                            unit.resumed = true;
                            ++resumed;
                        }
                        unit.stationary = 0;
                    }
                    else if (reason != WaitReason::Arrived)
                        maxStationary = std::max(maxStationary, ++unit.stationary);
                    if (reason == WaitReason::Arrived)
                    {
                        ++sample.arrived;
                        if (!unit.arrival)
                            unit.arrival = tick;
                    }
                    const int side = unit.side;
                    const int distance = (cell.x - wall) * (side ? -1 : 1);
                    if (!unit.crossed && distance > 0)
                    {
                        unit.crossed = true;
                        passed[side] = true;
                        ++crossed[side];
                    }
                    else if (!unit.crossed && distance >= -2)
                        waiting[side] = true;
                    unit.last = p;
                }
                for (int side = 0; side < sides; ++side)
                {
                    queued[side] = waiting[side] && !passed[side] ? queued[side] + 1 : 0;
                    longestQueue = std::max(longestQueue, queued[side]);
                    sample.crossed[side] = crossed[side];
                }
                const auto done = Clock::now();
                sample.hash = hash;
                sample.allocations = AllocationCount() - allocations;
                sample.bytes = AllocatedBytes() - bytes;
                sample.movement = Ms(moved - begin).count();
                sample.snapshot = Ms(copied - moved).count();
                sample.validation = Ms(done - copied).count();
                sample.total = Ms(done - begin).count();
                if (run == 1)
                    hashes.push_back(hash);
                else if (hashes[tick + Warmup - 1] != hash)
                    throw std::runtime_error("Navigation replay diverged at tick " + std::to_string(tick));
                if (options.realtime)
                {
                    const auto deadline = start + std::chrono::milliseconds(50 * (tick + Warmup));
                    sample.overdue = std::max(0.0, Ms(done - deadline).count());
                    std::this_thread::sleep_until(deadline);
                }
                if (tick > 0)
                    samples[tick - 1] = sample;
            }
            const double wallMs = Ms(Clock::now() - start).count();
            std::ofstream csv(options.output / ("ticks-" + std::to_string(run) + ".csv"));
            csv.exceptions(std::ios::failbit | std::ios::badbit);
            csv << "tick,movement_ms,snapshot_ms,validation_ms,total_ms,overdue_ms,hash,expanded,queue,"
                   "peak,candidates,neighbors,stuck,east,west,arrived,allocations,bytes\n";
            std::vector<double> times;
            std::vector<int> first, arrivals;
            MotionStats totals{};
            int misses = 0;
            std::uint64_t allocations = 0, bytes = 0;
            double worstDebt = 0;
            for (const auto& s : samples)
            {
                times.push_back(s.total);
                misses += s.overdue > 0;
                allocations += s.allocations;
                bytes += s.bytes;
                worstDebt = std::max(worstDebt, s.overdue);
                totals.peakOccupancy = std::max(totals.peakOccupancy, s.stats.peakOccupancy);
                totals.candidates += s.stats.candidates;
                totals.neighbors += s.stats.neighbors;
                totals.expanded += s.stats.expanded;
                csv << times.size() << ',' << s.movement << ',' << s.snapshot << ',' << s.validation << ','
                    << s.total << ',' << s.overdue << ',' << s.hash << ',' << s.stats.expanded << ',' << s.queue
                    << ',' << s.stats.peakOccupancy << ',' << s.stats.candidates << ',' << s.stats.neighbors
                    << ',' << s.stats.stuck << ',' << s.crossed[0] << ',' << s.crossed[1] << ',' << s.arrived << ',' << s.allocations << ',' << s.bytes << '\n';
            }
            csv.close();
            for (const auto& unit : progress)
            {
                if (unit.first) first.push_back(unit.first);
                if (unit.arrival) arrivals.push_back(unit.arrival);
            }
            for (auto* stream : {&std::cout, &report})
                *stream << "run=" << run << " p95_ms=" << Percentile(times, 95) << " p99_ms=" << Percentile(times, 99)
                    << " wall_ms=" << wallMs << " missed=" << misses << " final_debt_ms=" << samples.back().overdue
                    << " max_debt_ms=" << worstDebt << " allocations=" << allocations << " bytes=" << bytes
                    << " peak=" << totals.peakOccupancy << " candidates=" << totals.candidates
                    << " neighbors=" << totals.neighbors << " expanded=" << totals.expanded
                    << " first_p95=" << Percentile(first, 95) << " stationary_max=" << maxStationary
                    << " crossed=" << crossed[0] << "/" << crossed[1] << " queue_gap=" << longestQueue
                    << " resumed=" << resumed << " drain=" << drain << " arrived=" << arrivals.size() << " arrival_p50=" << Percentile(arrivals, 50)
                    << " arrival_p95=" << Percentile(arrivals, 95) << " arrival_max=" << Percentile(arrivals, 100)
                    << " hash=" << samples.back().hash << std::endl;
            if (map.Pending() || drain < 0 || drain > 200 || first.size() != std::size_t(count - options.blockade))
                throw std::runtime_error("Unfinished navigation work");
            if (options.blockade && (resumed != count - 1 || !crossed[0] || (count <= 100 && samples.back().arrived != count - 1)))
                throw std::runtime_error("Army failed to resume");
            if (!options.blockade && (!crossed[0] || !crossed[1] || longestQueue >= 200
                || (count <= 100 && (samples[1199].arrived != count || samples.back().arrived != count))))
                throw std::runtime_error("Crossing throughput or arrival failure");
        }
    }

    int RunNavigation(const Arguments& args)
    {
        const auto options = ParseOptions(args);
        std::filesystem::create_directories(options.output);
        if (!std::filesystem::is_empty(options.output))
            throw std::runtime_error("Use an empty navigation output directory");
        const auto file = options.output / "summary.txt";
        std::ofstream report(file);
        report.exceptions(std::ios::failbit | std::ios::badbit);
        for (auto* stream : {&std::cout, static_cast<std::ostream*>(&report)})
            *stream << GetBuildIdentifier() << " navigation-v1 " << args.at("--scenario") << " units=" << options.units
                << " crowd=" << options.crowd << " wide=" << options.wide << " realtime=" << options.realtime << " runs=" << options.runs
                << " warmup=" << Warmup << " ticks=" << Duration << " budget=" << Budget << std::endl;
        std::vector<std::uint64_t> hashes;
        for (int run = 1; run <= options.runs; ++run)
            Measure(options, hashes, run, report);
        report.close();
        return 0;
    }
}
