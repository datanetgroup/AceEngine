#include "Allocations.h"

#include <atomic>
#include <cstdlib>
#include <new>

#if defined(_WIN32)
#include <malloc.h>
#endif

namespace
{
    std::atomic<std::uint64_t> count{0};
    std::atomic<std::uint64_t> bytes{0};

    void* AllocateAligned(std::size_t size, std::size_t alignment)
    {
#if defined(_WIN32)
        return _aligned_malloc(size, alignment);
#else
        // aligned_alloc requires a whole number of alignment units.
        if (size > SIZE_MAX - (alignment - 1))
            return nullptr;
        return std::aligned_alloc(alignment, (size + alignment - 1) & ~(alignment - 1));
#endif
    }

    void* Allocate(std::size_t requested, std::size_t alignment = 0)
    {
        const auto size = requested == 0 ? 1 : requested;
        for (;;)
        {
            void* ptr = alignment ? AllocateAligned(size, alignment) : std::malloc(size);
            if (ptr)
            {
                count.fetch_add(1, std::memory_order_relaxed);
                bytes.fetch_add(requested, std::memory_order_relaxed);
                return ptr;
            }
            if (auto handler = std::get_new_handler())
                handler();
            else
                throw std::bad_alloc();
        }
    }

    void* TryAllocate(std::size_t size, std::size_t alignment = 0) noexcept
    {
        try { return Allocate(size, alignment); }
        catch (...) { return nullptr; }
    }

    void FreeAligned(void* ptr) noexcept
    {
#if defined(_WIN32)
        _aligned_free(ptr);
#else
        std::free(ptr);
#endif
    }
}

namespace Ace::Bench
{
    std::uint64_t AllocationCount() noexcept { return count.load(std::memory_order_relaxed); }
    std::uint64_t AllocatedBytes() noexcept { return bytes.load(std::memory_order_relaxed); }
}

// Define all replaceable forms locally. A shared runtime can otherwise route
// array or nothrow calls through its own uninstrumented allocation functions.
using Size = std::size_t;
using Align = std::align_val_t;
using NoThrow = const std::nothrow_t&;

void* operator new(Size n) { return Allocate(n); }
void* operator new[](Size n) { return Allocate(n); }
void* operator new(Size n, Align a) { return Allocate(n, static_cast<Size>(a)); }
void* operator new[](Size n, Align a) { return Allocate(n, static_cast<Size>(a)); }
void* operator new(Size n, NoThrow) noexcept { return TryAllocate(n); }
void* operator new[](Size n, NoThrow) noexcept { return TryAllocate(n); }
void* operator new(Size n, Align a, NoThrow) noexcept { return TryAllocate(n, static_cast<Size>(a)); }
void* operator new[](Size n, Align a, NoThrow) noexcept { return TryAllocate(n, static_cast<Size>(a)); }

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, Size) noexcept { std::free(p); }
void operator delete[](void* p, Size) noexcept { std::free(p); }
void operator delete(void* p, NoThrow) noexcept { std::free(p); }
void operator delete[](void* p, NoThrow) noexcept { std::free(p); }
void operator delete(void* p, Align) noexcept { FreeAligned(p); }
void operator delete[](void* p, Align) noexcept { FreeAligned(p); }
void operator delete(void* p, Size, Align) noexcept { FreeAligned(p); }
void operator delete[](void* p, Size, Align) noexcept { FreeAligned(p); }
void operator delete(void* p, Align, NoThrow) noexcept { FreeAligned(p); }
void operator delete[](void* p, Align, NoThrow) noexcept { FreeAligned(p); }
