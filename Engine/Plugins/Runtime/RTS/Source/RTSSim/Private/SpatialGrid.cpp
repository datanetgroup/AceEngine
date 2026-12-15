#include <RTSSim/SpatialGrid.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::RTS
{
    namespace
    {
        bool WithinRadius(Point a, Point b)
        {
            // Same or adjacent cells bound both deltas to less than 2 * Radius.
            const int dx = a.x - b.x;
            const int dz = a.z - b.z;
            return dx * dx + dz * dz <= SpatialGrid::Radius * SpatialGrid::Radius;
        }
    }

    SpatialGrid::SpatialGrid(std::size_t capacity)
    {
        if (capacity > MaxUnits)
            throw std::length_error("Spatial grid capacity exceeds unit limit");
        positions.reserve(capacity);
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

        positions.assign(points.begin(), points.end());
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
                    count += WithinRadius(positions[i], center);
            }
        }
        return count - 1; // Exclude the queried row, preserving coincident neighbors.
    }

    void SpatialGrid::CountAllNearby(std::span<std::uint32_t> result) const
    {
        if (result.size() != positions.size())
            throw std::invalid_argument("Spatial grid needs one count per position");
        std::fill(result.begin(), result.end(), 0);

        for (std::size_t row = 0; row < positions.size(); ++row)
        {
            const Point center = positions[row];
            const int cell = cells[row];
            std::uint32_t count = 0;
            const auto collect = [&](int head)
            {
                for (int i = head; i != -1; i = next[i])
                {
                    if (WithinRadius(positions[i], center))
                    {
                        ++count;
                        ++result[i];
                    }
                }
            };

            // Visit the rest of this list, then only the four forward cells.
            // Each hit contributes to both endpoints, including coincident units.
            collect(next[row]);
            collect(heads[cell + 1]);
            collect(heads[cell + Width - 1]);
            collect(heads[cell + Width]);
            collect(heads[cell + Width + 1]);
            result[row] += count;
        }
    }
}
