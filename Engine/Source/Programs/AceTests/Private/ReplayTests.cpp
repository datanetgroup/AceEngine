#include <AceBench/ReplayLab.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <stdexcept>

namespace
{
    using namespace Ace;
    using namespace Ace::Bench;
    using namespace std::chrono_literals;

    using Test::Check;

    void ExpectError(auto action, std::string_view diagnostic)
    {
        try { action(); }
        catch (const std::exception& e)
        {
            if (std::string_view(e.what()).find(diagnostic) != std::string_view::npos)
                return;
            throw;
        }
        throw std::runtime_error("Missing error: " + std::string(diagnostic));
    }
}

void RunReplayTests()
{
    const auto scenario = ReplayLab(42);
    const std::array invalidFrame{std::chrono::milliseconds::max()};
    ExpectError([&] { Run(scenario, nullptr, {}, invalidFrame); }, "fit in nanoseconds");
    const auto direct = Run(scenario);
    Check(direct.finalUnits == 100 && direct.hashes[100] == 0x0c04d73c6bb4bc81ULL
          && direct.hashes[200] == 0xa27367e050c666a8ULL && direct.hashes[300] == 0xfc07d3d75f429d37ULL
          && direct.hashes[400] == 0x6c168c608494ca7dULL, "ReplayLab reference checkpoints changed");
    const auto bytes = EncodeReplay(scenario, direct.hashes);
    auto record = DecodeReplay(bytes);
    const std::array smooth{16ms, 17ms, 17ms};
    const std::array uneven{2ms, 198ms, 85ms, 15ms, 350ms};
    for (const auto frames : {std::span<const std::chrono::milliseconds>(smooth),
                              std::span<const std::chrono::milliseconds>(uneven)})
    {
        const auto replay = Run(record.scenario, &record.expected, {}, frames);
        Check(replay.hashes == direct.hashes && replay.halfway == direct.halfway,
              "Replay depends on frame timing");
    }
    const auto save = EncodeSave(42, direct.halfway);
    const auto state = DecodeSave(42, save);
    auto match = RTS::Match::Restore(state);
    Check(match.Current() == Halfway && match.Army().Dense().size() == 99, "Wrong halfway state");
    Sim::FixedStepClock clock(Halfway);
    clock.SetPaused(true);
    Check(clock.Advance(10s) == 0 && match.Snapshot() == state, "Paused match advanced");
    clock.SetPaused(false);
    Check(clock.Advance(50ms) == 1 && match.Step().empty() && match.Army().Alive({0, 2})
          && !match.Army().Alive({0, 1}) && Digest(match.Snapshot()) == direct.hashes[201],
          "Lost queued spawn, allocator or random state");
    const auto resumed = Run(record.scenario, &record.expected, state, uneven);
    Check(resumed.finalUnits == 100 && std::equal(resumed.hashes.begin() + Halfway,
          resumed.hashes.end(), direct.hashes.begin() + Halfway), "Restored timeline differs");

    record.scenario.inputs[250].front().target.x += 1;
    ExpectError([&] { Run(record.scenario, &record.expected); }, "diverged at tick 250:");
    ExpectError([&] { Run(record.scenario, &record.expected, state); }, "diverged at tick 250:");
    ExpectError([&] { DecodeSave(43, save); }, "seed mismatch");
    ExpectError([&] { RTS::Match::Restore("AceMatch 2\n"); }, "schema");
    ExpectError([&] { RTS::Match::Restore(state + "x"); }, "trailing");
    ExpectError([&] { RTS::Match::Restore(state.substr(0, state.size() - 15)); }, "command");
    ExpectError([&] { DecodeReplay(bytes + "x"); }, "trailing");
    ExpectError([&] { DecodeReplay(bytes.substr(0, bytes.size() - 25)); }, "frame");
    const auto corrupt = [&](std::string_view marker, std::string_view error) {
        auto bad = bytes;
        bad.at(bad.find(marker) + marker.size()) = 'X';
        ExpectError([&] { DecodeReplay(bad); }, error);
    };
    corrupt("AceReplay ", "schema");
    corrupt("build ", "build");
    corrupt("commands ", "command version");
    corrupt("content ", "digest");
}
