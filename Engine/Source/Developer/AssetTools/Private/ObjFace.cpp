#include "ObjFace.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace Ace::AssetTools
{
    namespace
    {
        struct Point { double x, y; };

        double Turn(Point a, Point b, Point c)
        {
            return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        }

        bool OnEdge(Point a, Point b, Point c)
        {
            return c.x >= std::min(a.x, b.x) && c.x <= std::max(a.x, b.x)
                && c.y >= std::min(a.y, b.y) && c.y <= std::max(a.y, b.y);
        }

        bool Intersect(Point a, Point b, Point c, Point d)
        {
            const auto u = Turn(a, b, c), v = Turn(a, b, d);
            const auto s = Turn(c, d, a), t = Turn(c, d, b);
            if ((!u && OnEdge(a, b, c)) || (!v && OnEdge(a, b, d))
                || (!s && OnEdge(c, d, a)) || (!t && OnEdge(c, d, b)))
                return true;
            return ((u < 0 && v > 0) || (u > 0 && v < 0)) && ((s < 0 && t > 0) || (s > 0 && t < 0));
        }
    }

    ObjFace Triangulate(std::span<const Scene::Vec3> polygon)
    {
        const auto count = polygon.size();
        if (count < 3 || count > ObjFace::MaxCorners)
            throw std::invalid_argument("Expected a face with 3 to 128 corners");
        ObjFace face;
        for (std::size_t i = 2; i < count; ++i)
            face.area = face.area + Cross(polygon[i - 1] - polygon.front(), polygon[i] - polygon.front());
        const auto x = std::abs(face.area.x), y = std::abs(face.area.y), z = std::abs(face.area.z);
        const auto major = std::max({x, y, z});
        if (!std::isfinite(major) || major == 0)
            throw std::invalid_argument("Degenerate OBJ polygon");
        if (count == 3)
        {
            face.corners = {0, 1, 2};
            return face;
        }

        // Project onto the dominant plane. Choose axes in cyclic order to keep the sign.
        std::vector<Point> points;
        points.reserve(count);
        for (const auto p : polygon)
            points.push_back(x == major ? Point{p.y, p.z} : y == major ? Point{p.z, p.x} : Point{p.x, p.y});
        const auto sign = (x == major ? face.area.x : y == major ? face.area.y : face.area.z) < 0 ? -1 : 1;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto next = (i + 1) % count;
            for (std::size_t j = i + 2; j < count; ++j)
            {
                const auto end = (j + 1) % count;
                if (end != i && Intersect(points[i], points[next], points[j], points[end]))
                    throw std::invalid_argument("Self-intersecting OBJ polygon");
            }
        }

        // Clip ears instead of using a fan through concave corners. Points on an
        // ear's diagonal belong to the remaining polygon and must not be skipped.
        std::vector<std::uint32_t> ring(count);
        std::iota(ring.begin(), ring.end(), 0u);
        face.corners.reserve(3 * (count - 2));
        while (ring.size() >= 3)
        {
            bool clipped = false;
            const auto n = ring.size();
            for (std::size_t i = 0; i < n; ++i)
            {
                const auto a = ring[(i + n - 1) % n], b = ring[i], c = ring[(i + 1) % n];
                if (sign * Turn(points[a], points[b], points[c]) <= 0)
                    continue;
                const auto inside = [&](std::uint32_t v) {
                    return v != a && v != b && v != c && sign * Turn(points[a], points[b], points[v]) >= 0
                        && sign * Turn(points[b], points[c], points[v]) >= 0
                        && sign * Turn(points[c], points[a], points[v]) >= 0;
                };
                if (std::ranges::any_of(ring, inside))
                    continue;
                face.corners.insert(face.corners.end(), {a, b, c});
                ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(i));
                clipped = true;
                break;
            }
            if (!clipped)
                throw std::invalid_argument("Cannot triangulate OBJ polygon. Check repeated or collinear corners");
        }
        return face;
    }
}
