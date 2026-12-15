#include <RTSSim/Units.h>

#include <algorithm>
#include <istream>
#include <ostream>
#include <stdexcept>

namespace Ace::RTS
{
    namespace
    {
        constexpr std::int32_t MaxHealth = 100;

        Point NextVelocity(Point position, Point destination)
        {
            // Both inputs are in [-MapLimit, MapLimit], so their difference fits in int32.
            return {std::clamp(destination.x - position.x, -StepLimit, StepLimit),
                    std::clamp(destination.z - position.z, -StepLimit, StepLimit)};
        }
    }

    Sim::Entity Units::Spawn(std::uint32_t owner, Point position)
    {
        if (owner < 1 || owner > 2)
            throw std::invalid_argument("Invalid unit owner");
        if (!InBounds(position))
            throw std::invalid_argument("Spawn position outside map");
        if (positions.size() >= MaxUnits)
            throw std::length_error("Unit limit reached");

        // Allocate first so a failed growth cannot leave a partial row.
        const auto ensureSpace = [](auto& column)
        {
            if (column.size() == column.capacity())
                column.reserve(std::min(MaxUnits, 2 * column.size() + 1));
        };
        ensureSpace(positions);
        ensureSpace(velocities);
        ensureSpace(destinations);
        ensureSpace(owners);
        ensureSpace(health);

        const auto unit = entities.Create();
        positions.push_back(position);
        velocities.push_back({});
        destinations.push_back(position);
        owners.push_back(owner);
        health.push_back(MaxHealth);
        return unit;
    }

    void Units::Remove(Sim::Entity unit)
    {
        const auto index = entities.Index(unit);
        entities.Destroy(unit);
        // Mirror the pool's swap removal across every component.
        const auto remove = [index](auto& column)
        {
            column[index] = column.back();
            column.pop_back();
        };
        remove(positions);
        remove(velocities);
        remove(destinations);
        remove(owners);
        remove(health);
    }

    void Units::Move(Sim::Entity unit, Point target)
    {
        if (!InBounds(target))
            throw std::invalid_argument("Move destination outside map");
        const auto index = entities.Index(unit);
        destinations[index] = target;
        velocities[index] = NextVelocity(positions[index], target);
    }

    void Units::Stop(Sim::Entity unit)
    {
        const auto index = entities.Index(unit);
        destinations[index] = positions[index];
        velocities[index] = {};
    }

    void Units::Step()
    {
        for (std::size_t i = 0; i < positions.size(); ++i)
        {
            auto& position = positions[i];
            position.x += velocities[i].x;
            position.z += velocities[i].z;
            velocities[i] = NextVelocity(position, destinations[i]);
        }
    }

    void Units::WriteSnapshot(std::span<UnitSnapshot> output) const
    {
        static_assert(StepLimit <= INT16_MAX && MaxHealth <= UINT16_MAX);
        if (output.size() != positions.size())
            throw std::invalid_argument("Snapshot requires one row per live unit");
        const auto ids = Dense();
        for (std::size_t row = 0; row < output.size(); ++row)
        {
            output[row] = {ids[row], positions[row],
                static_cast<std::int16_t>(velocities[row].x), static_cast<std::int16_t>(velocities[row].z),
                static_cast<std::uint16_t>(owners[row]), static_cast<std::uint16_t>(health[row])};
        }
    }

    void Units::Write(std::ostream& out) const
    {
        entities.Write(out);
        for (std::size_t i = 0; i < positions.size(); ++i)
        {
            out << owners[i] << ' ' << health[i] << ' '
                << positions[i].x << ' ' << positions[i].z << ' '
                << destinations[i].x << ' ' << destinations[i].z << ' '
                << velocities[i].x << ' ' << velocities[i].z << '\n';
        }
    }

    Units Units::Read(std::istream& in)
    {
        Units units;
        units.entities = Sim::EntityPool::Read(in, MaxUnits);
        const auto count = units.Dense().size();
        units.positions.reserve(count);
        units.velocities.reserve(count);
        units.destinations.reserve(count);
        units.owners.reserve(count);
        units.health.reserve(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            std::int32_t owner, hp;
            Point position, destination, velocity;
            if (!(in >> owner >> hp >> position.x >> position.z
                     >> destination.x >> destination.z >> velocity.x >> velocity.z))
                throw std::runtime_error("Missing or malformed unit components");
            if (owner < 1 || owner > 2 || hp < 1 || hp > MaxHealth ||
                !InBounds(position) || !InBounds(destination) ||
                velocity != NextVelocity(position, destination))
                throw std::runtime_error("Invalid unit component state");

            units.positions.push_back(position);
            units.velocities.push_back(velocity);
            units.destinations.push_back(destination);
            units.owners.push_back(static_cast<std::uint32_t>(owner));
            units.health.push_back(hp);
        }
        return units;
    }
}
