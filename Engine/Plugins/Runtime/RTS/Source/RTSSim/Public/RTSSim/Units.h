#pragma once

#include <Simulation/Simulation.h>

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <span>
#include <vector>

namespace Ace::RTS
{
    struct Point
    {
        std::int32_t x, z;
        bool operator==(const Point&) const = default;
    };

    inline constexpr std::size_t MaxUnits = 100'000;
    inline constexpr std::int32_t MapLimit = 1'000'000; // centimeters from the origin
    inline constexpr std::int32_t StepLimit = 25;       // centimeters per axis per tick

    constexpr bool InBounds(Point p)
    {
        return p.x >= -MapLimit && p.x <= MapLimit && p.z >= -MapLimit && p.z <= MapLimit;
    }

    class Units
    {
    public:
        Sim::Entity Spawn(std::uint32_t owner, Point position);
        void Remove(Sim::Entity unit);
        void Move(Sim::Entity unit, Point target);
        void Stop(Sim::Entity unit);
        void Step();

        [[nodiscard]] bool Alive(Sim::Entity unit) const { return entities.Alive(unit); }
        [[nodiscard]] std::uint32_t Owner(Sim::Entity unit) const { return owners[entities.Index(unit)]; }
        [[nodiscard]] Point Position(Sim::Entity unit) const { return positions[entities.Index(unit)]; }
        [[nodiscard]] std::span<const Sim::Entity> Dense() const { return entities.Dense(); }

        void Write(std::ostream& out) const;
        static Units Read(std::istream& in);

    private:
        Sim::EntityPool entities;
        std::vector<Point> positions;
        std::vector<Point> velocities; // displacement for the next tick
        std::vector<Point> destinations; // equal to position when stopped
        std::vector<std::uint32_t> owners;
        std::vector<std::int32_t> health;
    };
}
