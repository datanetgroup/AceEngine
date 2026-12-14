#include <RTSSim/SpatialGrid.h>

#include <array>
#include <stdexcept>

namespace
{
    using namespace Ace::RTS;

    void CompareToBruteForce(SpatialGrid& grid, std::span<const Point> points)
    {
        grid.Rebuild(points);
        if (grid.Size() != points.size())
            throw std::runtime_error("Incorrect spatial grid size after rebuild");
        for (std::size_t row = 0; row < points.size(); ++row)
        {
            std::uint32_t expected = 0;
            for (std::size_t other = 0; other < points.size(); ++other)
            {
                if (row == other)
                    continue;
                const std::int64_t dx = points[other].x - points[row].x;
                const std::int64_t dz = points[other].z - points[row].z;
                expected += dx * dx + dz * dz <= 200 * 200;
            }
            if (grid.CountNearby(row) != expected)
                throw std::runtime_error("Spatial grid disagrees with brute-force distance test");
        }
    }

    template<class Error>
    void ExpectFailure(auto action)
    {
        try { action(); }
        catch (const Error&) { return; }
        throw std::runtime_error("Spatial grid accepted invalid input");
    }
}

void RunSpatialGridTests()
{
    constexpr Point edges[]{
        {-200000, -200000}, {-199800, -200000}, {-200000, 200000}, {200000, -200000},
        {200000, 200000}, {199999, 199999}, {199999, -199801}, {-199880, 199840},
        {-201, -1}, {-200, -1}, {-1, -1}, {0, 0}, {0, 0}, {0, 0},
        {120, 160}, {-120, -160}, {121, 160}, {200, 0}, {200, 1}, {0, -201}
    };
    std::array<Point, 512> cloud;
    SpatialGrid grid(cloud.size());
    CompareToBruteForce(grid, edges);
    Ace::Sim::RandomStream random(42);
    for (auto& point : cloud)
        point = {static_cast<int>(random.Next() % 2401) - 1200,
                 static_cast<int>(random.Next() % 2401) - 1200};
    CompareToBruteForce(grid, cloud);
    for (auto& point : cloud)
        point = {point.x + 450, point.z - 200};
    CompareToBruteForce(grid, cloud);
    CompareToBruteForce(grid, std::span(cloud).first(1));
    CompareToBruteForce(grid, {});
    ExpectFailure<std::out_of_range>([&] { (void)grid.CountNearby(0); });
    const Point outside[]{{0, -200001}};
    ExpectFailure<std::out_of_range>([&] { grid.Rebuild(outside); });
    const std::array<Point, 513> overflow{};
    ExpectFailure<std::length_error>([&] { grid.Rebuild(overflow); });
    CompareToBruteForce(grid, edges);
}
