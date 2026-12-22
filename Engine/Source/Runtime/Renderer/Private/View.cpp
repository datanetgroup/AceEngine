#include <Renderer/View.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace Ace::Render
{
    namespace
    {
        constexpr float Pi = std::numbers::pi_v<float>;

        Vec3 Direction(const Camera& state)
        {
            const float c = std::cos(state.tilt);
            return {std::sin(state.yaw) * c, -std::sin(state.tilt), -std::cos(state.yaw) * c};
        }

        Camera Turned(Camera state, float yaw, float tilt)
        {
            state.yaw = std::remainder(state.yaw + yaw, 2 * Pi);
            state.tilt = std::clamp(state.tilt + tilt, -Pi / 2, Pi / 2);
            return state;
        }

        RHI::Float4 Plane(Vec3 basis, Vec3 origin, float scale, float offset = 0)
        {
            const auto v = basis * scale;
            return {v.x, v.y, v.z, offset - Dot(v, origin)};
        }

        float Evaluate(RHI::Float4 row, Vec3 point)
        {
            return row.x * point.x + row.y * point.y + row.z * point.z + row.w;
        }
    }

    float Length(Vec3 vector) { return std::sqrt(Dot(vector, vector)); }

    Vec3 Unit(Vec3 vector)
    {
        const float length = Length(vector);
        if (!std::isfinite(length) || length < 1e-8f)
            throw std::invalid_argument("Expected a finite direction");
        return vector * (1.f / length);
    }

    std::array<Vec3, 8> Bounds::Corners() const
    {
        std::array<Vec3, 8> corners{};
        for (unsigned i = 0; i < corners.size(); ++i)
            corners[i] = {i & 1 ? high.x : low.x, i & 2 ? high.y : low.y, i & 4 ? high.z : low.z};
        return corners;
    }

    Bounds Bounds::Apply(const Transform& transform) const
    {
        // Absolute basis columns bound the transformed box, including shear.
        const auto magnitude = [](Vec3 v) { return Vec3{std::abs(v.x), std::abs(v.y), std::abs(v.z)}; };
        const auto half = (high - low) * .5f;
        const auto extent = magnitude(transform.x) * half.x + magnitude(transform.y) * half.y
                          + magnitude(transform.z) * half.z;
        const auto center = transform.Point(Center());
        return {center - extent, center + extent};
    }

    void Bounds::Include(Vec3 p)
    {
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }

    View::View(int w, int h, float scale)
    {
        Resize(w, h, scale);
        Set(camera);
    }

    void View::Resize(int w, int h, float scale)
    {
        if (w < 0 || h < 0 || w > 16384 || h > 16384 || !std::isfinite(scale) || scale <= 0)
            throw std::invalid_argument("Invalid viewport size or DPI scale");
        width = w;
        height = h;
        dpi = scale;
    }

    void View::Set(const Camera& state)
    {
        SetPose(state, state.pivot - Direction(state) * state.distance);
    }

    void View::SetPose(const Camera& state, Vec3 position)
    {
        if (!std::isfinite(Length(state.pivot)) || !std::isfinite(state.yaw) || !std::isfinite(state.tilt)
            || !(state.nearPlane > 0 && state.farPlane > state.nearPlane && std::isfinite(state.farPlane))
            || !(state.distance > 0 && state.span > 0 && std::isfinite(state.distance) && std::isfinite(state.span))
            || !(state.verticalDegrees > 1 && state.verticalDegrees < 175))
            throw std::invalid_argument("Invalid viewport camera");
        camera = state;
        eye = position;
    }

    Vec3 View::Forward() const { return Direction(camera); }
    Vec3 View::Right() const { return {std::cos(camera.yaw), 0, std::sin(camera.yaw)}; }
    Vec3 View::Up() const { return Cross(Right(), Forward()); }
    Vec3 View::Eye() const { return eye; }

    float View::HalfSpan(float depth) const
    {
        return camera.projection == Projection::Perspective
            ? depth * std::tan(camera.verticalDegrees * Pi / 360.f) : .5f * camera.span;
    }

    void View::SetProjection(Projection projection)
    {
        if (projection == camera.projection)
            return;
        // Switching lenses retains apparent size on the pivot plane.
        auto state = camera;
        if (projection == Projection::Orthographic)
            state.span = 2 * HalfSpan(camera.distance);
        else
            state.distance = .5f * camera.span / std::tan(camera.verticalDegrees * Pi / 360.f);
        state.projection = projection;
        Set(state);
    }

    void View::Axis(AxisView axis)
    {
        SetProjection(Projection::Orthographic);
        auto state = camera;
        state.yaw = 0;
        state.tilt = 0;
        switch (axis)
        {
        case AxisView::Front: break;
        case AxisView::Back: state.yaw = Pi; break;
        case AxisView::Right: state.yaw = -Pi / 2; break;
        case AxisView::Left: state.yaw = Pi / 2; break;
        case AxisView::Top: state.tilt = Pi / 2; break;
        case AxisView::Bottom: state.tilt = -Pi / 2; break;
        }
        Set(state);
    }

    void View::Look(float yaw, float tilt)
    {
        auto state = Turned(camera, yaw, tilt);
        state.pivot = eye + Direction(state) * state.distance;
        SetPose(state, eye);
    }

    void View::Orbit(float yaw, float tilt)
    {
        Set(Turned(camera, yaw, tilt));
    }

    void View::Pan(Pixel delta)
    {
        const float scale = MetersPerPixel(camera.pivot);
        Fly({-delta.x * scale, delta.y * scale, 0});
    }

    void View::Fly(Vec3 movement)
    {
        auto state = camera;
        const auto offset = Right() * movement.x + Up() * movement.y + Forward() * movement.z;
        state.pivot = state.pivot + offset;
        SetPose(state, eye + offset);
    }

    void View::Zoom(float steps)
    {
        auto state = camera;
        auto& value = state.projection == Projection::Perspective ? state.distance : state.span;
        value = std::clamp(value * std::exp(-.15f * steps), .1f, 4000.f);
        Set(state);
    }

    void View::Focus(Bounds bounds)
    {
        if (!Ready())
            throw std::logic_error("Cannot frame a selection in a suspended viewport");
        const auto extent = bounds.high - bounds.low;
        if (extent.x < 0 || extent.y < 0 || extent.z < 0)
            throw std::invalid_argument("Inverted selection bounds");
        auto state = camera;
        const float radius = std::max(.05f, .55f * Length(extent));
        const float margin = std::min(1.f, float(width) / float(height));
        state.pivot = bounds.Center();
        state.span = 2 * radius / margin;
        state.distance = radius / std::sin(std::atan(margin * std::tan(state.verticalDegrees * Pi / 360.f)));
        state.distance = std::max(state.distance, radius + 2 * state.nearPlane);
        Set(state);
    }

    void View::Bookmark(unsigned slot) { bookmarks.at(slot) = camera; }

    bool View::Restore(unsigned slot)
    {
        if (!bookmarks.at(slot))
            return false;
        Set(*bookmarks.at(slot));
        return true;
    }

    std::array<RHI::Float4, 4> View::Clip() const
    {
        if (!Ready())
            throw std::logic_error("Suspended viewport");
        const bool perspective = camera.projection == Projection::Perspective;
        const float scale = 1.f / HalfSpan(1.f);
        const float z = (perspective ? camera.farPlane : 1.f) / (camera.farPlane - camera.nearPlane);
        return {Plane(Right(), Eye(), scale * float(height) / float(width)), Plane(Up(), Eye(), scale),
            Plane(Forward(), Eye(), z, -camera.nearPlane * z),
            perspective ? Plane(Forward(), Eye(), 1) : RHI::Float4{0, 0, 0, 1}};
    }

    std::optional<Pixel> View::Project(Vec3 point) const
    {
        if (!Ready())
            return {};
        const auto offset = point - Eye();
        const float depth = Dot(offset, Forward());
        if (depth < camera.nearPlane || depth > camera.farPlane)
            return {};
        const float scale = float(height) / (2 * HalfSpan(depth));
        return Pixel{float(width) * .5f + Dot(offset, Right()) * scale,
            float(height) * .5f - Dot(offset, Up()) * scale};
    }

    Ray View::ScreenRay(Pixel pixel) const
    {
        if (!Ready() || !std::isfinite(pixel.x) || !std::isfinite(pixel.y))
            throw std::invalid_argument("Cannot cast ray from this pixel");
        const float scale = 2 * HalfSpan(1.f) / float(height);
        const auto offset = (Right() * (pixel.x - .5f * float(width)) + Up() * (.5f * float(height) - pixel.y)) * scale;
        if (camera.projection == Projection::Perspective)
            return {Eye(), Unit(Forward() + offset)};
        return {Eye() + offset, Forward()};
    }

    float View::MetersPerPixel(Vec3 point) const
    {
        if (!Ready())
            throw std::logic_error("Suspended viewport");
        return 2 * HalfSpan(std::max(camera.nearPlane, Dot(point - Eye(), Forward()))) / float(height);
    }

    Frustum View::Volume() const
    {
        const auto matrix = Clip();
        const auto side = [&](RHI::Float4 row, float sign) {
            const auto w = matrix[3];
            return RHI::Float4{w.x + sign * row.x, w.y + sign * row.y, w.z + sign * row.z, w.w + sign * row.w};
        };
        // D3D clips x and y to [-w, w] and z to [0, w].
        return {{side(matrix[0], 1), side(matrix[0], -1), side(matrix[1], 1),
                 side(matrix[1], -1), matrix[2], side(matrix[2], -1)}};
    }

    bool Frustum::Intersects(Bounds box) const
    {
        for (auto plane : planes)
        {
            const Vec3 farthest{plane.x < 0 ? box.low.x : box.high.x,
                plane.y < 0 ? box.low.y : box.high.y, plane.z < 0 ? box.low.z : box.high.z};
            if (Evaluate(plane, farthest) < 0)
                return false;
        }
        return true;
    }
}
