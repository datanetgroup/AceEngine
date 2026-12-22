#pragma once

namespace Ace::Scene
{
    struct Vec3
    {
        float x{}, y{}, z{};
        bool operator==(const Vec3&) const = default;
        Vec3 operator+(Vec3 b) const { return {x + b.x, y + b.y, z + b.z}; }
        Vec3 operator-(Vec3 b) const { return {x - b.x, y - b.y, z - b.z}; }
        Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    };

    float Dot(Vec3 a, Vec3 b);
    Vec3 Cross(Vec3 a, Vec3 b);

    // Column vectors, meters, +Y up, camera forward -Z. Keeping all three
    // basis columns preserves shear when reparenting under nonuniform scales.
    struct Transform
    {
        Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, position{};
        bool operator==(const Transform&) const = default;

        static Transform Local(Vec3 position, Vec3 radians = {}, Vec3 scale = {1, 1, 1});
        Vec3 Vector(Vec3 local) const;
        Vec3 Point(Vec3 local) const;
        Transform operator*(const Transform& child) const;
        Transform Inverse() const;
        void Validate() const;
    };
}
