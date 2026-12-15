#pragma once

#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <span>
#include <vector>

namespace Ace::Sim
{
    using Tick = std::uint64_t;

    class FixedStepClock
    {
    public:
        static constexpr std::uint32_t Hz = 20;

        explicit FixedStepClock(Tick initial = 0) : current(initial) {}
        [[nodiscard]] Tick Current() const noexcept { return current; }
        [[nodiscard]] bool Paused() const noexcept { return paused; }
        void SetPaused(bool value) noexcept { paused = value; }

        // Step returns the new tick even while paused. Advance returns the tick count due.
        Tick Step();
        Tick Advance(std::chrono::nanoseconds elapsed);

    private:
        Tick current;
        std::chrono::nanoseconds remainder{};
        bool paused = false;
    };

    class RandomStream
    {
    public:
        explicit RandomStream(std::uint64_t seed) : state(seed) {}
        [[nodiscard]] std::uint64_t State() const noexcept { return state; }
        std::uint32_t Next() noexcept;

    private:
        std::uint64_t state;
    };

    struct Entity
    {
        std::uint32_t slot = 0;
        std::uint32_t generation = 0;
        auto operator<=>(const Entity&) const = default;
        [[nodiscard]] bool CanRecycle() const noexcept { return generation != UINT32_MAX; }
    };

    class EntityPool
    {
    public:
        Entity Create();
        // Move the last dense row into the deleted row. Mirror this in component arrays.
        bool Destroy(Entity entity);
        [[nodiscard]] bool Alive(Entity entity) const noexcept;
        [[nodiscard]] std::size_t Index(Entity entity) const;
        // Borrowed rows are valid only until the next structural change.
        [[nodiscard]] std::span<const Entity> Dense() const & noexcept { return dense; }
        std::span<const Entity> Dense() const && = delete;

        void Write(std::ostream& out) const;
        static EntityPool Read(std::istream& in, std::size_t maxSlots);

    private:
        struct Slot
        {
            std::uint32_t generation = 1;
            std::uint32_t row = UINT32_MAX;
        };
        std::vector<Slot> slots;
        std::vector<Entity> dense;
        std::vector<std::uint32_t> freeSlots;
    };
}
