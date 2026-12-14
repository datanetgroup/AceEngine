#include <RTSSim/SpatialGrid.h>

#include <stdexcept>

namespace Ace::RTS
{
    SpatialGrid::SpatialGrid(std::size_t capacity)
    {
        if (capacity > MaxUnits)
            throw std::length_error("Spatial grid capacity exceeds unit limit");
        heads.resize(Width * Width, -1);
        cells.resize(capacity);
        next.resize(capacity);
    }

    void SpatialGrid::Rebuild(std::span<const Point> points)
    {
        if (points.size() > cells.size())
            throw std::length_error("Spatial grid capacity exceeded");
        for (const Point p : points)
            if (p.x < -HalfExtent || p.x > HalfExtent || p.z < -HalfExtent || p.z > HalfExtent)
                throw std::out_of_range("Position outside spatial grid");

        // Only reset cells occupied last tick, even on a nearly empty map.
        for (std::size_t row = 0; row < positions.size(); ++row)
            heads[cells[row]] = -1;

        positions = points;
        for (std::size_t row = 0; row < points.size(); ++row)
        {
            const int x = (points[row].x + HalfExtent) / Radius + 1;
            const int z = (points[row].z + HalfExtent) / Radius + 1;
            const int cell = z * Width + x;
            cells[row] = cell;
            next[row] = heads[cell];
            heads[cell] = static_cast<int>(row);
        }
    }

    std::uint32_t SpatialGrid::CountNearby(std::size_t row) const
    {
        if (row >= positions.size())
            throw std::out_of_range("Invalid spatial grid row");

        const Point center = positions[row];
        const int cell = cells[row];
        std::uint32_t count = 0;
        for (int z = cell - Width; z <= cell + Width; z += Width)
        {
            for (int c = z - 1; c <= z + 1; ++c)
            {
                for (int i = heads[c]; i != -1; i = next[i])
                {
                    // Adjacent cells bound both deltas to less than 2 * Radius.
                    const int dx = positions[i].x - center.x;
                    const int dz = positions[i].z - center.z;
                    count += dx * dx + dz * dz <= Radius * Radius;
                }
            }
        }
        return count - 1; // Exclude the queried row, preserving coincident neighbors.
    }
}
