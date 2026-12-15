#pragma once

#include <RTSSim/Units.h>

namespace Ace::RTS
{
    class SpatialGrid
    {
    public:
        static constexpr std::int32_t HalfExtent = 200'000;
        static constexpr std::int32_t Radius = 200;

        explicit SpatialGrid(std::size_t capacity);

        // Capture the positions at a tick boundary. Input storage may then change.
        void Rebuild(std::span<const Point> positions);
        [[nodiscard]] std::uint32_t CountNearby(std::size_t row) const;
        // Writes one count per input row, testing each candidate pair only once.
        void CountAllNearby(std::span<std::uint32_t> result) const;
        [[nodiscard]] std::size_t Size() const { return positions.size(); }

    private:
        // One empty cell on each side lets every query visit a full 3 x 3 neighborhood.
        static constexpr int Width = 2 * HalfExtent / Radius + 1 + 2;
        std::vector<Point> positions;
        std::vector<int> heads;
        std::vector<int> cells;
        std::vector<int> next;
    };
}
