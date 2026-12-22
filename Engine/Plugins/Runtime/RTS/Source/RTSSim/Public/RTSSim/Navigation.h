#pragma once

#include <RTSSim/Units.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Ace::RTS
{
    struct Cell
    {
        int x, z;
        bool operator==(const Cell&) const = default;
    };

    struct Footprint
    {
        int x, z, width, height;
    };

    using RouteId = std::uint32_t;
    enum class RouteState { Pending, Ready, Unreachable, Cancelled, Stale };

    class NavGrid
    {
    public:
        static constexpr int CellSize = 100; // centimeters
        NavGrid(int width, int height, Point origin = {});
        [[nodiscard]] int Width() const { return width; }
        [[nodiscard]] int Height() const { return height; }
        [[nodiscard]] Cell ToCell(Point point) const;
        [[nodiscard]] Point Center(Cell cell) const;
        // The cell anchors the minimum X and Z of a 1x1 or 2x2 square.
        [[nodiscard]] bool Walkable(Cell cell, int size = 1) const;
        // Conservative shortcut for steering. Includes both endpoints and clearance.
        [[nodiscard]] bool ClearRectangle(Cell a, Cell b, int size = 1) const;
        void SetBlocked(Footprint area, bool blocked);
        void SetStartZone(std::uint32_t team, Footprint area);
        [[nodiscard]] bool InStartZone(std::uint32_t team, Cell cell, int size = 1) const;
        [[nodiscard]] std::uint64_t Version() const { return version; }

        // Separate handles share one reverse search per goal and clearance size.
        [[nodiscard]] RouteId Request(Cell goal, int size = 1);
        void Cancel(RouteId route);
        std::size_t Process(std::size_t budget);
        [[nodiscard]] std::size_t Pending() const { return queue.size(); }
        [[nodiscard]] RouteState Status(RouteId route, Cell from) const;
        // Distance is -1 without a route. Next returns from if stalled or already at the goal.
        [[nodiscard]] int Distance(RouteId route, Cell from) const;
        [[nodiscard]] Cell Next(RouteId route, Cell from) const;
        [[nodiscard]] std::uint64_t Hash() const;

    private:
        struct Field
        {
            Cell goal{};
            int size{};
            std::size_t users{};
            std::vector<int> distances;
            std::vector<int> frontier;
            std::size_t head{};
            std::uint64_t digest{};
            void Visit(int index, int distance);
        };

        void CheckArea(Footprint area) const;
        [[nodiscard]] int Index(Cell cell) const { return cell.z * width + cell.x; }
        [[nodiscard]] const Field* Lookup(RouteId route) const;
        void Dequeue(std::size_t index);

        int width, height;
        Point origin;
        std::vector<std::uint8_t> blocked;
        mutable std::vector<int> obstacleCounts;
        std::array<Footprint, 2> zones{};
        std::uint64_t version = 1;
        std::uint64_t terrainDigest = 0;
        RouteId firstRoute = 1;
        std::vector<std::uint32_t> handles;
        std::vector<Field> fields;
        std::vector<std::size_t> queue;
        std::size_t nextField = 0;
    };
}
