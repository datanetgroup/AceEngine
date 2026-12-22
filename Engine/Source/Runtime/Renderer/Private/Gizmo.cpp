#include <Renderer/Gizmo.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace Ace::Render
{
    namespace
    {
        constexpr float Pi = std::numbers::pi_v<float>;
        constexpr std::array axes{Axis::X, Axis::Y, Axis::Z};
        constexpr std::array colors{0xff5d55u, 0x66ed9du, 0x58abffu};

        Vec3 Direction(const Transform& transform, Axis axis, bool local)
        {
            const Transform identity;
            const auto& basis = local ? transform : identity;
            switch (axis)
            {
            case Axis::X: return Unit(basis.x);
            case Axis::Y: return Unit(basis.y);
            case Axis::Z: return Unit(basis.z);
            }
            throw std::invalid_argument("Invalid axis");
        }

        Vec3 Rotate(Vec3 v, Vec3 axis, float angle)
        {
            const float s = std::sin(angle), c = std::cos(angle);
            return v * c + Cross(axis, v) * s + axis * (Dot(axis, v) * (1 - c));
        }

        // Hit testing and drawing deliberately use the same line segments.
        template<class F>
        void Segments(Tool tool, Axis channel, bool local, const View& view, const Item& item, F draw)
        {
            const Vec3 origin = item.transform.position;
            const Vec3 axis = Direction(item.transform, channel, local);
            const float radius = 86 * view.Dpi() * view.MetersPerPixel(origin);
            const auto normal = std::abs(axis.y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            const auto u = Unit(Cross(axis, normal)), v = Cross(axis, u);
            if (tool == Tool::Rotate)
            {
                auto from = origin + u * radius;
                for (int i = 1; i <= 64; ++i)
                {
                    const float t = float(i) * Pi / 32;
                    const auto to = origin + (u * std::cos(t) + v * std::sin(t)) * radius;
                    draw(from, to);
                    from = to;
                }
                return;
            }
            const auto tip = origin + axis * radius;
            const auto base = tip - axis * (.15f * radius);
            draw(origin, tip);
            const float size = .055f * radius;
            for (float sign : {-1.f, 1.f})
                for (const auto& pair : {std::pair{u, v}, std::pair{v, u}})
                {
                    const auto edge = base + pair.first * (size * sign);
                    draw(edge - pair.second * size, edge + pair.second * size);
                    if (tool == Tool::Move)
                    {
                        draw(edge - pair.second * size, tip);
                        draw(edge, tip);
                    }
                    else
                    {
                        const auto top = tip + pair.first * (size * sign);
                        draw(top - pair.second * size, top + pair.second * size);
                        draw(edge - pair.second * size, top - pair.second * size);
                    }
                }
        }

        float Distance(Pixel cursor, Pixel a, Pixel b)
        {
            const float x = b.x - a.x, y = b.y - a.y;
            const float px = cursor.x - a.x, py = cursor.y - a.y;
            const float t = std::clamp((px * x + py * y) / std::max(.0001f, x * x + y * y), 0.f, 1.f);
            return std::hypot(px - x * t, py - y * t);
        }
    }

    Lines Gizmo::Draw(const View& view, const Item& item) const
    {
        Lines lines;
        if (!view.Project(item.transform.position))
            return lines;
        for (auto channel : axes)
        {
            const auto color = drag && drag->channel == channel ? 0xffdc62u : colors[static_cast<unsigned>(channel)];
            Segments(tool, channel, local, view, item, [&](Vec3 a, Vec3 b) { Line(lines, a, b, color); });
        }
        return lines;
    }

    std::optional<Axis> Gizmo::HitTest(const View& view, const Item& item, Pixel cursor) const
    {
        std::optional<Axis> hit;
        float best = 7 * view.Dpi();
        if (!view.Project(item.transform.position))
            return {};
        for (auto channel : axes)
            Segments(tool, channel, local, view, item, [&](Vec3 a, Vec3 b) {
                const auto p = view.Project(a), q = view.Project(b);
                if (!p || !q)
                    return;
                const auto distance = Distance(cursor, *p, *q);
                if (distance < best)
                {
                    best = distance;
                    hit = channel;
                }
            });
        return hit;
    }

    void Gizmo::Begin(const View& view, const Item& item, Axis channel, Pixel cursor)
    {
        if (drag)
            throw std::logic_error("A transform is already in progress");
        const auto axis = Direction(item.transform, channel, local);
        const auto origin = item.transform.position;
        const auto projected = view.Project(origin);
        if (!projected)
            throw std::invalid_argument("Object outside the depth range");
        auto motion = axis;
        if (tool == Tool::Rotate)
        {
            // The screen-space tangent gives continuous rotation even when
            // the projection of the ring is almost edge-on.
            const auto ray = view.ScreenRay(cursor);
            const float denominator = Dot(axis, ray.direction);
            if (std::abs(denominator) > .02f)
            {
                const auto radius = ray.origin + ray.direction * (Dot(origin - ray.origin, axis) / denominator) - origin;
                if (Length(radius) > 1e-5f)
                    motion = Unit(Cross(axis, radius));
            }
        }
        const float meters = view.MetersPerPixel(origin);
        const auto end = view.Project(origin + motion * (10 * meters));
        Pixel delta{end ? end->x - projected->x : 0, end ? end->y - projected->y : 0};
        const auto length = std::hypot(delta.x, delta.y);
        if (length < 1.f)
            delta = {0, -1};
        else
            delta = {delta.x / length, delta.y / length};
        drag = Stroke{item.id, item.transform, axis, cursor, delta, (length < 1.f ? 1.f : length / 10) / meters,
            view.Dpi(), tool, channel, local};
    }

    void Gizmo::Drag(Item& item, Pixel cursor) const
    {
        if (!drag || item.id != drag->id)
            throw std::logic_error("Wrong transform target");
        const auto& state = *drag;
        auto next = state.before;
        const float pixels = (cursor.x - state.start.x) * state.direction.x + (cursor.y - state.start.y) * state.direction.y;
        const auto snap = [&](float value, float step) {
            return snapping && step > 0 ? std::round(value / step) * step : value;
        };
        if (state.tool == Tool::Move)
            next.position = next.position + state.axis * snap(pixels / state.pixelsPerMeter, steps.meters);
        else if (state.tool == Tool::Rotate)
        {
            const float angle = snap(pixels / state.dpi, steps.degrees) * Pi / 180.f;
            next.x = Rotate(next.x, state.axis, angle);
            next.y = Rotate(next.y, state.axis, angle);
            next.z = Rotate(next.z, state.axis, angle);
        }
        else
        {
            const float amount = std::max(-.95f, snap(.01f * pixels / state.dpi, steps.scale));
            const auto scale = [&](Vec3 vector, Axis channel) {
                if (state.local)
                    return channel == state.channel ? vector * (1 + amount) : vector;
                return vector + state.axis * (amount * Dot(vector, state.axis));
            };
            next.x = scale(next.x, Axis::X);
            next.y = scale(next.y, Axis::Y);
            next.z = scale(next.z, Axis::Z);
        }
        next.Validate();
        item.transform = next;
    }

    void Gizmo::Cancel(Item& item)
    {
        if (!drag || drag->id != item.id)
            throw std::logic_error("Wrong transform target");
        item.transform = drag->before;
        drag.reset();
    }
}
