#include <Simulation/Simulation.h>
#include <Core/Diagnostics.h>

#include <istream>
#include <ostream>
#include <stdexcept>

namespace Ace::Sim
{
    Tick FixedStepClock::Step()
    {
        if (current == UINT64_MAX)
            throw std::overflow_error("Simulation tick overflow");
        return ++current;
    }

    Tick FixedStepClock::Advance(std::chrono::nanoseconds elapsed)
    {
        if (elapsed.count() < 0)
            throw std::invalid_argument("Negative frame time");
        if (paused)
            return 0;

        constexpr std::chrono::nanoseconds interval{1'000'000'000 / Hz};
        // Combine only fractional ticks so even a maximum-duration frame is safe.
        const auto fraction = remainder + elapsed % interval;
        const auto due = static_cast<Tick>(elapsed / interval + fraction / interval);
        if (due > UINT64_MAX - current)
            throw std::overflow_error("Simulation tick overflow");
        remainder = fraction % interval;
        current += due;
        return due;
    }

    std::uint32_t RandomStream::Next() noexcept
    {
        // SplitMix64, high 32 bits. The entire stream can resume from state alone.
        auto value = (state += 0x9e3779b97f4a7c15ULL);
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        return static_cast<std::uint32_t>((value ^ (value >> 31)) >> 32);
    }

    Entity EntityPool::Create()
    {
        if (freeSlots.empty())
        {
            if (slots.size() == UINT32_MAX)
                throw std::overflow_error("Entity slots exhausted");
            const auto index = static_cast<std::uint32_t>(slots.size());
            slots.push_back({1, index});
            try
            {
                dense.push_back({index, 1});
            }
            catch (...)
            {
                slots.pop_back();
                throw;
            }
        }
        else
        {
            const auto index = freeSlots.back();
            ACE_ASSERT(index < slots.size() && slots[index].row == UINT32_MAX);
            dense.push_back({index, slots[index].generation});
            slots[index].row = static_cast<std::uint32_t>(dense.size() - 1);
            freeSlots.pop_back();
        }
        return dense.back();
    }

    bool EntityPool::Destroy(Entity entity)
    {
        if (!Alive(entity))
            return false;
        auto& slot = slots[entity.slot];
        ACE_ASSERT(slot.row < dense.size() && dense[slot.row] == entity);
        if (!entity.CanRecycle())
            throw std::overflow_error("Entity generation exhausted");
        freeSlots.push_back(entity.slot);
        dense[slot.row] = dense.back();
        slots[dense.back().slot].row = slot.row;
        dense.pop_back();
        ++slot.generation;
        slot.row = UINT32_MAX;
        return true;
    }

    bool EntityPool::Alive(Entity entity) const noexcept
    {
        return entity.slot < slots.size() && slots[entity.slot].row != UINT32_MAX
            && slots[entity.slot].generation == entity.generation;
    }

    std::size_t EntityPool::Index(Entity entity) const
    {
        if (!Alive(entity))
            throw std::out_of_range("Stale or unknown entity");
        return slots[entity.slot].row;
    }

    void EntityPool::Write(std::ostream& out) const
    {
        // The dense and free lists together form a permutation of all allocated slots.
        out << slots.size() << ' ' << dense.size();
        for (const auto& slot : slots)
            out << ' ' << slot.generation;
        for (const auto entity : dense)
            out << ' ' << entity.slot;
        for (const auto index : freeSlots)
            out << ' ' << index;
        out << '\n';
    }

    EntityPool EntityPool::Read(std::istream& in, std::size_t maxSlots)
    {
        const auto readNumber = [&in]() {
            std::int64_t value;
            if (!(in >> value) || value < 0 || value > UINT32_MAX)
                throw std::runtime_error("Invalid entity pool integer");
            return static_cast<std::uint32_t>(value);
        };

        const auto count = readNumber();
        const auto active = readNumber();
        if (count > maxSlots || active > count)
            throw std::runtime_error("Invalid entity pool size");

        EntityPool pool;
        pool.slots.resize(count);
        for (auto& slot : pool.slots)
        {
            slot.generation = readNumber();
            if (slot.generation == 0)
                throw std::runtime_error("Invalid entity generation");
        }

        pool.dense.reserve(active);
        pool.freeSlots.reserve(count - active);
        std::vector<bool> seen(count);
        for (std::uint32_t row = 0; row < count; ++row)
        {
            const auto index = readNumber();
            if (index >= count || seen[index])
                throw std::runtime_error("Invalid or duplicate entity slot");
            seen[index] = true;
            auto& slot = pool.slots[index];
            if (row < active)
            {
                slot.row = row;
                pool.dense.push_back({index, slot.generation});
            }
            else
            {
                if (slot.generation == 1)
                    throw std::runtime_error("Invalid free slot generation");
                pool.freeSlots.push_back(index);
            }
        }
        return pool;
    }
}
