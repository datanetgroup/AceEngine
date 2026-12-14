#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace Ace::Bench
{
    using Arguments = std::map<std::string_view, std::string>;

    struct MarchOptions
    {
        std::uint32_t units = 50'000;
        std::uint64_t seed = 42;
        std::uint32_t warmup = 200;
        std::uint32_t ticks = 2400;
        std::uint32_t runs = 3;
        bool crowd = false;
        bool realtime = true;
        bool json = false;
        std::filesystem::path output;
    };

    struct TickSample
    {
        std::uint32_t tick{}, orders{}, deferredGroups{};
        std::uint64_t hash{}, neighbors{}, allocations{}, bytes{};
        double commands{}, movement{}, grid{}, queries{}, deferred{}, snapshot{}, validation{}, total{};
        double late{}, overdue{};
    };

    struct MarchRun
    {
        std::vector<TickSample> samples;
        double wallMs{};
        std::uint64_t setupBytes{}, setupAllocations{};
    };

    constexpr int GroupSize = 1000;
    constexpr int LegTicks = 400;
    MarchRun MeasureMarch(const MarchOptions& options);
    int RunMarch(const Arguments& args);
}
