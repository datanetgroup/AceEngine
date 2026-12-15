#include <RTSSim/SpatialGrid.h>
#include <TestSupport/Checks.h>

#include <array>
#include <stdexcept>
#include <utility>

namespace
{
    using namespace Ace::RTS;

    void CompareToBruteForce(SpatialGrid& grid, std::span<const Point> points)
    {
        grid.Rebuild(points);
        if (grid.Size() != points.size())
            throw std::runtime_error("Incorrect spatial grid size after rebuild");
        std::vector<std::uint32_t> neighbors(points.size(), 999);
        grid.CountAllNearby(neighbors);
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
            if (grid.CountNearby(row) != expected || neighbors[row] != expected)
                throw std::runtime_error("Spatial grid disagrees with brute-force distance test");
        }
    }

    using Ace::Test::ExpectThrow;

    void TestSnapshotOwnership(SpatialGrid& grid)
    {
        {
            Point source[]{{0, 0}, {100, 0}, {300, 0}};
            grid.Rebuild(source);
            source[1] = {5000, 5000};
            if (grid.CountNearby(0) != 1)
                throw std::runtime_error("Grid changed when the source positions changed");
        }

        auto copy = grid;
        grid.Rebuild({});
        auto moved = std::move(copy);
        const Point outside[]{{0, -200001}};
        ExpectThrow<std::out_of_range>([&] { moved.Rebuild(outside); }, "Accepted off-map position");
        std::array<std::uint32_t, 3> counts{};
        ExpectThrow<std::invalid_argument>([&] { moved.CountAllNearby(std::span(counts).first(2)); },
                                           "Accepted undersized count buffer");
        moved.CountAllNearby(counts);
        if (counts != std::array<std::uint32_t, 3>{1, 2, 1} || moved.CountNearby(1) != 2)
            throw std::runtime_error("Copied grid lost its snapshot after a failed rebuild");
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
    ExpectThrow<std::out_of_range>([&] { (void)grid.CountNearby(0); }, "Accepted unknown row");
    TestSnapshotOwnership(grid);
    const std::array<Point, 513> overflow{};
    ExpectThrow<std::length_error>([&] { grid.Rebuild(overflow); }, "Accepted oversize rebuild");
    CompareToBruteForce(grid, edges);
}
