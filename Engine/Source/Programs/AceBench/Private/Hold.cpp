#include <AceBench/Hold.h>

#include <GraphCompiler/Source.h>
#include <RTSWorld/Objective.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace Ace::Bench
{
    namespace
    {
        namespace fs = std::filesystem;
        using Clock = std::chrono::steady_clock;
        using Sim::Tick;
        using Options = std::map<std::string_view, std::string>;
        constexpr Tick Duration = 160, SaveTick = 100;
        constexpr int Columns = 250, Half = 8000;

        void Require(bool good, const std::string& message)
        {
            if (!good)
                throw std::invalid_argument(message);
        }

        double Ms(Clock::time_point from, Clock::time_point to)
        {
            return std::chrono::duration<double, std::milli>(to - from).count();
        }

        std::uint64_t Number(const Options& options, std::string_view key, std::uint64_t fallback)
        {
            if (!options.contains(key))
                return fallback;
            const auto& text = options.at(key);
            std::uint64_t n{};
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), n);
            Require(error == std::errc{} && end == text.data() + text.size(), "Invalid " + std::string(key));
            return n;
        }

        void WriteNew(const fs::path& path, const std::string& bytes)
        {
            Require(!fs::exists(path), "Choose a new output file " + path.string());
            if (path.has_parent_path())
                fs::create_directories(path.parent_path());
            std::ofstream out(path, std::ios::binary);
            out << bytes;
            out.close();
            Require(bool(out), "Cannot write " + path.string());
        }

        // All members receive a formation order together. Only this input,
        // never timer firings or rewards, appears in the replay.
        struct Scenario
        {
            std::uint64_t seed = 42;
            unsigned count = 100;
            std::map<Tick, int> orders{{1, 600}, {55, -800}, {77, 600}, {143, 900}};
            std::map<Tick, std::uint64_t> hashes;
            std::uint64_t identity{};

            void Check() const
            {
                Require(count >= 2 && count <= RTS::MaxUnits && count % 2 == 0, "Use an even unit count from 2 to 100000");
                for (auto [tick, target] : orders)
                    Require(tick && tick <= Duration && target >= -2000 && target <= 2000, "Invalid formation order");
            }

            std::string Encode() const
            {
                std::ostringstream out;
                out.imbue(std::locale::classic());
                out << "AceHold 1 " << identity << ' ' << seed << ' ' << count << ' ' << orders.size() << '\n';
                for (auto [tick, target] : orders)
                    out << "move " << tick << ' ' << target << '\n';
                for (auto [tick, hash] : hashes)
                    out << "tick " << tick << ' ' << hash << '\n';
                return out.str();
            }

            void Read(const fs::path& path)
            {
                std::ifstream input(path);
                input.imbue(std::locale::classic());
                std::string tag;
                unsigned version{}, moves{};
                Require(bool(input >> tag >> version >> identity >> seed >> count >> moves)
                    && tag == "AceHold" && version == 1 && moves <= Duration, "Invalid Hold replay");
                orders.clear();
                for (unsigned i = 0; i < moves; ++i)
                {
                    Tick tick{};
                    int destination{};
                    Require(bool(input >> tag >> tick >> destination) && tag == "move"
                        && orders.emplace(tick, destination).second, "Invalid movement input");
                }
                Check();
                for (Tick t = 1; t <= Duration; ++t)
                {
                    Tick tick{};
                    std::uint64_t hash{};
                    Require(bool(input >> tag >> tick >> hash) && tag == "tick" && tick == t, "Missing Hold hash");
                    hashes[tick] = hash;
                }
                input >> std::ws;
                Require(input.eof() && !input.bad(), "Trailing Hold replay data");
            }
        };

        // Independent expected behavior for the fixture. The sample checks
        // every tick, including the deliberate loss of control on tick 61.
        struct Reference
        {
            explicit Reference(std::uint64_t seed)
                : random(seed ^ (RTS::Objective::Actor * 0x9e3779b97f4a7c15ULL)) {}
            Sim::RandomStream random;
            Tick deadline{}, won{};
            int points{};
            unsigned cancellations{};

            void Step(Tick tick, bool held)
            {
                if (won)
                    return;
                if (!held && deadline)
                {
                    ++cancellations;
                    deadline = 0;
                }
                if (held && !deadline)
                    deadline = tick + 40;
                if (tick == deadline)
                {
                    won = tick;
                    deadline = 0;
                    points = 1 + int(random.Next() % 10);
                }
            }
        };

        struct Trial
        {
            RTS::Units force;
            RTS::Objective objective;
            Reference reference;
            std::vector<RTS::UnitSnapshot> rows;
            RTS::Zone zone;
            std::uint64_t events{}, instructions{}, deferred{}, frames{};
            double motionMs{}, surveyMs{}, scriptMs{}, worstScriptMs{};
            std::vector<double> timings;
            Tick current{};

            Trial(const Scenario& setup, const std::string& code)
                : objective(code, setup.count / 2, setup.seed), reference(setup.seed), rows(setup.count),
                  zone{{0, 0}, Half, setup.count / 2}
            {
                for (unsigned i = 0; i < setup.count; ++i)
                {
                    const bool friendly = i < zone.required;
                    const int index = int(i % zone.required);
                    const int x = friendly ? -Half - 1200 + index / Columns * 50 : Half + 1200 + index / Columns * 50;
                    force.Spawn(friendly ? 1u : 2u, {x, (index % Columns - Columns / 2) * 50});
                }
            }

            std::uint64_t Hash() const
            {
                auto hash = objective.Hash();
                const auto mix = [&](std::uint64_t n) { hash = (hash ^ n) * 1099511628211ULL; };
                const auto destinations = force.Destinations();
                mix(current);
                mix(rows.size());
                for (std::size_t i = 0; i < rows.size(); ++i)
                {
                    const auto& r = rows[i];
                    mix(r.id.slot);
                    mix(r.id.generation);
                    mix(r.owner);
                    mix(r.health);
                    mix(r.position.x);
                    mix(r.position.z);
                    mix(r.dx);
                    mix(r.dz);
                    mix(destinations[i].x);
                    mix(destinations[i].z);
                }
                return hash;
            }

            std::string Save(const Scenario& setup) const
            {
                Require(objective.Inspect().deadline > current, "Expected pending hold timer at save");
                std::ostringstream out;
                out.imbue(std::locale::classic());
                out << "AceHoldSave 1 " << setup.identity << ' ' << setup.seed << ' ' << setup.count << ' '
                    << current << ' ' << Hash() << '\n';
                force.Write(out);
                out << objective.Snapshot();
                return out.str();
            }

            void Restore(const Scenario& setup, const fs::path& path)
            {
                Require(fs::is_regular_file(path) && fs::file_size(path) <= 32 * 1024 * 1024, "Missing or oversized Hold save");
                std::ifstream input(path, std::ios::binary);
                input.imbue(std::locale::classic());
                std::string tag;
                unsigned version{}, count{};
                std::uint64_t identity{}, seed{}, hash{};
                Require(bool(input >> tag >> version >> identity >> seed >> count >> current >> hash)
                    && tag == "AceHoldSave" && version == 1 && identity == setup.identity && seed == setup.seed
                    && count == setup.count && current == SaveTick, "Incompatible Hold save");
                force = RTS::Units::Read(input);
                Require(force.Dense().size() == rows.size() && input.get() == '\n', "Invalid saved army");
                force.WriteSnapshot(rows);
                std::ostringstream remainder;
                remainder << input.rdbuf();
                objective.Restore(remainder.str());
                Require(current == objective.Graphs().Current() && Hash() == hash && hash == setup.hashes.at(current),
                    "Hold checkpoint differs from replay");
                reference.deadline = objective.Inspect().deadline;
                Require(reference.deadline > current, "Missing pending timer");
            }

            void Step(Scenario& setup, bool replay)
            {
                ++current;
                const auto start = Clock::now();
                if (const auto order = setup.orders.find(current); order != setup.orders.end())
                    for (int i = 0; i < int(zone.required); ++i)
                    {
                        const auto id = force.Dense()[std::size_t(i)];
                        force.Move(id, {-Half + order->second + i / Columns * 50, (i % Columns - Columns / 2) * 50});
                    }
                force.Step();
                force.WriteSnapshot(rows);
                const auto moved = Clock::now();
                const auto units = RTS::Survey(zone, rows);
                const auto sampled = Clock::now();
                const auto batch = objective.Step(units);
                const auto done = Clock::now();
                motionMs += Ms(start, moved);
                surveyMs += Ms(moved, sampled);
                scriptMs += Ms(sampled, done);
                worstScriptMs = std::max(worstScriptMs, Ms(sampled, done));
                timings.push_back(Ms(start, done));
                events += batch.events;
                instructions += batch.instructions;
                deferred += batch.deferred;
                reference.Step(current, units.allies == zone.required && !units.enemies);
                const auto view = objective.Inspect();
                Require(view.deadline == reference.deadline && view.wonAt == reference.won && view.points == reference.points,
                    "Graph and native reference disagree at tick " + std::to_string(current));
                const auto hash = Hash();
                if (replay)
                    Require(hash == setup.hashes.at(current), "Hold replay diverged at tick " + std::to_string(current));
                else
                    setup.hashes[current] = hash;
            }

            void Report(const Scenario& setup, unsigned renderHz)
            {
                const auto view = objective.Inspect();
                Require(view.wonAt && view.points, "Capture did not complete");
                std::ranges::sort(timings);
                const double n = static_cast<double>(timings.size());
                std::cout << "Hold tick=" << current << " units=" << rows.size() << " instances=" << objective.Graphs().Instances()
                          << " won=" << view.wonAt << " points=" << view.points << " hash=" << setup.hashes.at(current)
                          << " native=match\n"
                          << "frames=" << frames << " renderHz=" << renderHz << " events=" << events
                          << " instructions=" << instructions << " deferred=" << deferred
                          << " pending=" << objective.Graphs().Pending() << " cancellations=" << reference.cancellations << '\n'
                          << std::fixed << std::setprecision(5)
                          << "movementMeanMs=" << motionMs / n << " surveyMeanMs=" << surveyMs / n
                          << " scriptMeanMs=" << scriptMs / n << " scriptMaxMs=" << worstScriptMs
                          << " tickP99Ms=" << timings[std::size_t(std::ceil(.99 * n)) - 1]
                          << " tickMaxMs=" << timings.back() << '\n';
            }
        };
    }

    int RunHold(const std::map<std::string_view, std::string>& args)
    {
        for (const auto& [key, value] : args)
            Require(key == "--scenario" || key == "--graph" || key == "--cook" || key == "--units" || key == "--seed"
                || key == "--record" || key == "--save" || key == "--replay" || key == "--resume" || key == "--render-hz",
                "Unknown Hold option " + std::string(key));
        const auto replay = args.contains("--replay");
        Require(args.contains("--graph"), "Hold requires --graph FILE.acegraph or FILE.acecode");
        Require(!args.contains("--resume") || replay, "Use --resume with --replay");
        Require(!args.contains("--save") || args.contains("--record"), "Use --save with --record");
        Require(!replay || (!args.contains("--record") && !args.contains("--seed") && !args.contains("--units")),
            "Replay supplies its seed and population");
        const auto hz = Number(args, "--render-hz", 60);
        Require(hz >= 1 && hz <= 1000, "Invalid render frequency");
        auto code = RTS::ReadObjective(args.at("--graph"));
        if (code.starts_with("AceGraph"))
        {
            auto scene = RTS::BeaconScene();
            const auto source = Graph::Source::Decode(code);
            code = Graph::Compile(source, scene, RTS::Objective::Prefab).Encode();
        }
        Scenario setup;
        if (replay)
            setup.Read(args.at("--replay"));
        else
        {
            const auto count = Number(args, "--units", 100);
            Require(count <= RTS::MaxUnits, "Population exceeds the simulation limit");
            setup.count = unsigned(count);
            setup.seed = Number(args, "--seed", 42);
            setup.Check();
        }

        Trial run(setup, code);
        const auto signature = run.objective.Graphs().Signature();
        Require(!replay || setup.identity == signature, "Incompatible gameplay graph or policy");
        setup.identity = signature;
        if (args.contains("--resume"))
            run.Restore(setup, args.at("--resume"));
        const auto begin = run.current;
        std::string save;
        // Exact rational frame boundaries. Rendering only samples completed
        // ticks. No fractional frame time is passed to the gameplay host.
        while (run.current < Duration)
        {
            ++run.frames;
            const auto target = std::min<Tick>(Duration, begin + run.frames * Sim::FixedStepClock::Hz / hz);
            while (run.current < target)
            {
                run.Step(setup, replay);
                if (run.current == SaveTick && args.contains("--save"))
                    save = run.Save(setup);
            }
        }
        run.Report(setup, unsigned(hz));
        if (args.contains("--cook")) WriteNew(args.at("--cook"), code);
        if (args.contains("--record")) WriteNew(args.at("--record"), setup.Encode());
        if (args.contains("--save")) WriteNew(args.at("--save"), save);
        return 0;
    }
}
