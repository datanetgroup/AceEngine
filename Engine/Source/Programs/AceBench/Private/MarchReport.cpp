#include "March.h"
#include <AceBench/ReplayLab.h>
#include <Core/BuildInfo.h>
#include <Core/Diagnostics.h>
#include <RTSSim/SpatialGrid.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace Ace::Bench
{
    namespace
    {
        namespace fs = std::filesystem;

        std::uint64_t Number(std::string_view text, std::uint64_t min, std::uint64_t max)
        {
            std::uint64_t n;
            const auto end = text.data() + text.size();
            const auto [pos, error] = std::from_chars(text.data(), end, n);
            if (error != std::errc{} || pos != end || n < min || n > max)
                throw std::invalid_argument("Expected " + std::to_string(min) + ".." + std::to_string(max)
                    + ", got " + std::string(text));
            return n;
        }

        MarchOptions Options(const Arguments& args)
        {
            MarchOptions options;
            for (const auto& [key, value] : args)
            {
                if (key == "--scenario") continue;
                if (key == "--seed") options.seed = Number(value, 0, UINT64_MAX);
                else if (key == "--units") options.units = static_cast<std::uint32_t>(Number(value, 1, RTS::MaxUnits));
                else if (key == "--warmup-ticks") options.warmup = static_cast<std::uint32_t>(Number(value, 0, 100'000));
                else if (key == "--ticks") options.ticks = static_cast<std::uint32_t>(Number(value, 1, 100'000));
                else if (key == "--runs") options.runs = static_cast<std::uint32_t>(Number(value, 1, 100));
                else if (key == "--hz") Number(value, Sim::FixedStepClock::Hz, Sim::FixedStepClock::Hz);
                else if (key == "--output") options.output = value;
                else if (key == "--pace" && (value == "realtime" || value == "fast")) options.realtime = value == "realtime";
                else if (key == "--layout" && (value == "lanes" || value == "crowd")) options.crowd = value == "crowd";
                else if (key == "--report" && (value == "text" || value == "json")) options.json = value == "json";
                else throw std::invalid_argument("Invalid March option: " + std::string(key) + " " + value);
            }
            if (options.output.empty())
                options.output = fs::path("Engine/Saved/Benchmarks") /
                    ("March-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
            return options;
        }

        void Write(const fs::path& path, const std::string& data)
        {
            std::ofstream file(path);
            file << data;
            file.close();
            if (!file)
                throw std::runtime_error("Could not write March report " + path.string());
        }

        struct Summary
        {
            double p95, p99;
            std::uint64_t allocations;
            std::size_t missed;
        };

        Summary Summarize(const MarchRun& run, const fs::path& csv, std::ostream& json)
        {
            std::ostringstream trace;
            trace << "tick,orders,deferred_groups,commands_ms,movement_ms,grid_ms,queries_ms,deferred_ms,snapshot_ms,validation_ms,"
                     "total_ms,late_ms,overdue_ms,allocations,bytes,neighbors,hash\n"
                  << std::fixed << std::setprecision(6);
            std::vector<double> times;
            times.reserve(run.samples.size());
            double commands = 0, movement = 0, grid = 0, queries = 0, deferred = 0, snapshot = 0, validation = 0;
            double maxLate = 0, maxOverdue = 0, maxOrder = 0;
            std::size_t missed = 0;
            std::uint64_t allocations = 0, bytes = 0;
            for (const auto& s : run.samples)
            {
                trace << s.tick << ',' << s.orders << ',' << s.deferredGroups << ',' << s.commands << ',' << s.movement << ','
                      << s.grid << ',' << s.queries << ',' << s.deferred << ',' << s.snapshot << ',' << s.validation << ','
                      << s.total << ',' << s.late << ',' << s.overdue << ',' << s.allocations << ','
                      << s.bytes << ',' << s.neighbors << ',' << Hex(s.hash) << '\n';
                times.push_back(s.total);
                commands += s.commands;
                movement += s.movement;
                grid += s.grid;
                queries += s.queries;
                deferred += s.deferred;
                snapshot += s.snapshot;
                validation += s.validation;
                allocations += s.allocations;
                bytes += s.bytes;
                missed += s.overdue > 0;
                maxLate = std::max(maxLate, s.late);
                maxOverdue = std::max(maxOverdue, s.overdue);
                if (s.orders) maxOrder = std::max(maxOrder, s.total);
            }
            Write(csv, trace.str());
            ACE_ASSERT(!times.empty());
            std::sort(times.begin(), times.end());
            const auto percentile = [&](std::size_t p) { return times[(p * times.size() + 99) / 100 - 1]; };
            const auto n = static_cast<double>(times.size());
            json << "    {\"p50_ms\":" << percentile(50) << ",\"p95_ms\":" << percentile(95)
                 << ",\"p99_ms\":" << percentile(99) << ",\"max_ms\":" << times.back()
                 << ",\"max_order_tick_ms\":" << maxOrder << ",\"wall_ms\":" << run.wallMs
                 << ",\"missed_deadlines\":" << missed << ",\"max_late_ms\":" << maxLate
                 << ",\"max_overdue_ms\":" << maxOverdue << ",\"end_debt_ms\":" << run.samples.back().overdue
                 << ",\"allocations\":" << allocations << ",\"allocated_bytes\":" << bytes
                 << ",\"setup_allocations\":" << run.setupAllocations << ",\"setup_bytes\":" << run.setupBytes
                 << ",\"neighbor_hits_per_tick\":" << run.samples.back().neighbors
                 << ",\"mean_ms\":{\"commands\":" << commands/n << ",\"movement\":" << movement/n
                 << ",\"grid\":" << grid/n << ",\"queries\":" << queries/n << ",\"deferred\":" << deferred/n
                 << ",\"snapshot\":" << snapshot/n
                 << ",\"validation\":" << validation/n << "},\"final_hash\":\"" << Hex(run.samples.back().hash) << "\"}";
            return {percentile(95), percentile(99), allocations, missed};
        }
    }

    int RunMarch(const Arguments& args)
    {
        const auto o = Options(args);
        if (!fs::create_directories(o.output))
            throw std::invalid_argument("Use a new March output directory: " + o.output.string());
        const auto layout = o.crowd ? "crowd" : "lanes";
        const auto pace = o.realtime ? "realtime" : "fast";
        std::ostringstream json;
        json << std::fixed << std::setprecision(6) << std::boolalpha
             << "{\n  \"scenario\":\"March\", \"version\":1, \"build\":\"" << GetBuildIdentifier()
             << "\", \"workers\":1, \"units\":" << o.units << ", \"seed\":\"" << o.seed << "\",\n"
             << "  \"hz\":" << Sim::FixedStepClock::Hz << ", \"warmup_ticks\":" << o.warmup
             << ", \"ticks\":" << o.ticks << ", \"layout\":\"" << layout << "\", \"pace\":\"" << pace
             << "\", \"group_size\":" << GroupSize << ", \"leg_ticks\":" << LegTicks
             << ", \"radius_cm\":" << RTS::SpatialGrid::Radius << ", \"snapshot_bytes\":" << o.units * sizeof(RTS::UnitSnapshot)
             << ", \"fixed_population\":true,\n  \"runs\":[\n";

        std::ostream& log = o.json ? std::cerr : std::cout;
        log << "March " << layout << " " << o.units << " units, " << pace << " -> " << o.output << std::endl;
        std::vector<std::uint64_t> reference;
        reference.reserve(o.ticks);
        bool match = true;
        double worstP95 = 0;
        for (std::uint32_t i = 1; i <= o.runs; ++i)
        {
            const auto run = MeasureMarch(o);
            if (i > 1) json << ",\n";
            const auto stats = Summarize(run, o.output / ("run-" + std::to_string(i) + ".csv"), json);
            for (std::size_t row = 0; row < run.samples.size(); ++row)
            {
                const auto& s = run.samples[row];
                if (i == 1) reference.push_back(s.hash);
                else if (match && s.hash != reference[row])
                {
                    log << "First divergence in run " << i << " tick " << s.tick << '\n';
                    match = false;
                }
            }
            worstP95 = std::max(worstP95, stats.p95);
            log << "Run " << i << '/' << o.runs << " p95=" << stats.p95 << " ms p99=" << stats.p99
                << " ms allocations=" << stats.allocations << " missed=" << stats.missed
                << " final=" << Hex(run.samples.back().hash) << std::endl;
        }
        json << "\n  ], \"hashes_match\":";
        if (o.runs == 1) json << "null";
        else json << match;
        json << ", \"worst_p95_ms\":" << worstP95 << "\n}\n";
        Write(o.output / "summary.json", json.str());
        log << "Worst p95=" << worstP95 << " ms, hashes "
            << (o.runs == 1 ? "not compared" : match ? "consistent" : "differ") << '\n';
        if (o.json) std::cout << json.str();
        return match ? 0 : 1;
    }
}
