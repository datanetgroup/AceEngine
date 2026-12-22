#include "March.h"
#include "Allocations.h"

#include <thread>

namespace Ace::Bench
{
    using Scale::Clock;
    using Scale::Period;
    using Scale::Ms;

    MarchRun MeasureMarch(const MarchOptions& options)
    {
        MarchRun result;
        result.samples.resize(options.ticks);
        const auto count = AllocationCount();
        const auto bytes = AllocatedBytes();
        Scale::March march(options.units, options.seed, options.crowd);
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
            const auto beforeCount = AllocationCount();
            const auto beforeBytes = AllocatedBytes();
            auto sample = march.Step(i + 1, release, options.realtime);
            sample.allocations = AllocationCount() - beforeCount;
            sample.bytes = AllocatedBytes() - beforeBytes;
            if (i >= options.warmup)
                result.samples[i - options.warmup] = sample;
        }
        if (options.realtime)
            std::this_thread::sleep_until(measuredStart + Period * options.ticks);
        result.wallMs = Ms(Clock::now() - measuredStart);
        return result;
    }
}
