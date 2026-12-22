#pragma once

#include <RHI/Geometry.h>
#include <World/Transform.h>

#include <array>
#include <optional>

namespace Ace::Render
{
    using Scene::Vec3;
    using Scene::Transform;

    float Length(Vec3 vector);
    Vec3 Unit(Vec3 vector);
    struct Pixel { float x{}, y{}; };
    struct Ray { Vec3 origin, direction; };
    struct Bounds
    {
        Vec3 low, high;
        Vec3 Center() const { return (low + high) * .5f; }
        std::array<Vec3, 8> Corners() const;
        Bounds Apply(const Transform& transform) const;
        void Include(Vec3 point);
    };

    // Planes are computed once when traversing many items with the same camera.
    struct Frustum
    {
        std::array<RHI::Float4, 6> planes;
        bool Intersects(Bounds box) const;
    };

    enum class Projection { Perspective, Orthographic };
    enum class AxisView { Front, Back, Left, Right, Top, Bottom };
    struct Camera
    {
        Vec3 pivot{0, 1, 0};
        float yaw = -.55f, tilt = .5f; // Radians, positive tilt looks down.
        float distance = 14, span = 10, verticalDegrees = 40;
        float nearPlane = .05f, farPlane = 5000;
        Projection projection = Projection::Perspective;
    };

    // Camera navigation stays independent of frame rate, device and selection.
    // Pixel coordinates are physical client pixels, with (0,0) at top left.
    class View
    {
    public:
        View(int width, int height, float dpi = 1);
        void Resize(int width, int height, float dpi = 1);
        int Width() const { return width; }
        int Height() const { return height; }
        float Dpi() const { return dpi; }
        bool Ready() const { return width && height; }
        Pixel Physical(Pixel logical) const { return {logical.x * dpi, logical.y * dpi}; }

        const Camera& State() const { return camera; }
        void Set(const Camera& camera);
        void SetProjection(Projection projection);
        void Axis(AxisView axis);
        // Look turns about the eye. Orbit turns about the framing pivot.
        void Look(float yaw, float tilt);
        void Orbit(float yaw, float tilt);
        void Pan(Pixel delta);
        void Fly(Vec3 rightUpForward);
        void Zoom(float steps);
        void Focus(Bounds bounds);
        void Bookmark(unsigned slot);
        bool Restore(unsigned slot);

        Vec3 Eye() const;
        Vec3 Forward() const;
        Vec3 Right() const;
        Vec3 Up() const;
        std::array<RHI::Float4, 4> Clip() const;
        std::optional<Pixel> Project(Vec3 point) const;
        Ray ScreenRay(Pixel pixel) const;
        float MetersPerPixel(Vec3 point) const;
        Frustum Volume() const;
        bool Visible(Bounds bounds) const { return Ready() && Volume().Intersects(bounds); }

    private:
        void SetPose(const Camera& state, Vec3 position);
        float HalfSpan(float depth) const;
        int width{}, height{};
        float dpi{};
        Camera camera;
        Vec3 eye; // Keep the eye exact through repeated turns at long viewing distances.
        std::array<std::optional<Camera>, 10> bookmarks;
    };
}
