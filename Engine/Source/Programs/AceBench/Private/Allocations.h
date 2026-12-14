#pragma once

#include <cstdint>

namespace Ace::Bench
{
    // Cumulative successful calls to this executable's global new operators.
    // Bytes are requested sizes, not live memory or allocator overhead.
    [[nodiscard]] std::uint64_t AllocationCount() noexcept;
    [[nodiscard]] std::uint64_t AllocatedBytes() noexcept;
}
