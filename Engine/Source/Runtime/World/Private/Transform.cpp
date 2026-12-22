#include <World/Transform.h>

#include <cmath>
#include <stdexcept>

namespace Ace::Scene
{
    float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    Vec3 Cross(Vec3 a, Vec3 b)
    {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }

    Transform Transform::Local(Vec3 position, Vec3 radians, Vec3 scale)
    {
        const float cx = std::cos(radians.x), sx = std::sin(radians.x);
        const float cy = std::cos(radians.y), sy = std::sin(radians.y);
        const float cz = std::cos(radians.z), sz = std::sin(radians.z);
        const Transform pitch{{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}, {}};
        const Transform yaw{{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}, {}};
        const Transform roll{{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}, {}};
        auto result = yaw * pitch * roll;
        result.x = result.x * scale.x;
        result.y = result.y * scale.y;
        result.z = result.z * scale.z;
        result.position = position;
        result.Validate();
        return result;
    }

    Vec3 Transform::Vector(Vec3 local) const { return x * local.x + y * local.y + z * local.z; }
    Vec3 Transform::Point(Vec3 local) const { return Vector(local) + position; }

    Transform Transform::operator*(const Transform& child) const
    {
        return {Vector(child.x), Vector(child.y), Vector(child.z), Point(child.position)};
    }

    void Transform::Validate() const
    {
        const float determinant = Dot(x, Cross(y, z));
        if (!std::isfinite(determinant) || std::abs(determinant) < 1e-8f ||
            !std::isfinite(Dot(position, position)) || !std::isfinite(Dot(x, x) + Dot(y, y) + Dot(z, z)))
            throw std::invalid_argument("Nonfinite or singular transform");
    }

    Transform Transform::Inverse() const
    {
        Validate();
        const float scale = 1.f / Dot(x, Cross(y, z));
        const auto a = Cross(y, z) * scale, b = Cross(z, x) * scale, c = Cross(x, y) * scale;
        Transform inverse{{a.x, b.x, c.x}, {a.y, b.y, c.y}, {a.z, b.z, c.z}, {}};
        inverse.position = inverse.Vector(position) * -1.f;
        return inverse;
    }
}
