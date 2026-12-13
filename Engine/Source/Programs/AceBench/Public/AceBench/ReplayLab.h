#pragma once

#include <RTSSim/Match.h>

namespace Ace::Bench
{
    inline constexpr Sim::Tick Duration = 400;
    inline constexpr Sim::Tick Halfway = Duration / 2;
    inline constexpr std::int32_t SpawnSpread = 20;

    // Index zero is unused. Input delivery and command execution can be different ticks.
    using Hashes = std::array<std::uint64_t, Duration + 1>;
    struct Scenario
    {
        std::uint64_t seed;
        std::array<std::vector<RTS::Command>, Duration + 1> inputs;
    };

    struct Recording
    {
        Scenario scenario;
        Hashes expected;
    };

    struct Result
    {
        Hashes hashes{};
        std::string halfway;
        std::size_t finalUnits = 0;
    };

    Scenario ReplayLab(std::uint64_t seed);
    Result Run(const Scenario& scenario, const Hashes* expected = nullptr,
               std::string_view halfway = {}, std::span<const std::chrono::milliseconds> frames = {});

    std::uint64_t Digest(std::string_view data);
    std::string Hex(std::uint64_t hash);
    std::string EncodeReplay(const Scenario& scenario, const Hashes& hashes);
    Recording DecodeReplay(std::string_view bytes);
    std::string EncodeSave(std::uint64_t seed, std::string_view snapshot);
    std::string DecodeSave(std::uint64_t seed, std::string_view bytes);
}
