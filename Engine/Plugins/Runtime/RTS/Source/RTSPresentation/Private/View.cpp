#include <RTSPresentation/View.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::RTS
{
    View::View(Footprint area, float span) : bounds(area),
        camera{float(area.x) + 0.5f * float(area.width), float(area.z) + 0.5f * float(area.height), 0, 0.98f, span}
    {
        if (area.width < 1 || area.height < 1 || !(span > 0))
            throw std::invalid_argument("Invalid view bounds");
    }

    void View::Resize(int w, int h)
    {
        if (w <= 0 || h <= 0)
            throw std::invalid_argument("Invalid viewport");
        width = float(w);
        height = float(h);
    }

    void View::Move(float horizontal, float vertical, float yaw, float zoom)
    {
        camera.yaw = std::remainder(camera.yaw + yaw, 6.28318531f);
        camera.span = std::clamp(camera.span * std::exp(zoom), 8.f, 4096.f);
        const float c = std::cos(camera.yaw), s = std::sin(camera.yaw);
        camera.x = std::clamp(camera.x + (horizontal * c - vertical * s) * camera.span,
                              float(bounds.x), float(bounds.x + bounds.width));
        camera.z = std::clamp(camera.z + (horizontal * s + vertical * c) * camera.span,
                              float(bounds.z), float(bounds.z + bounds.height));
    }

    Pixel View::Project(Point p, float elevation) const
    {
        const float x = float(p.x) * .01f - camera.x, z = float(p.z) * .01f - camera.z;
        const float c = std::cos(camera.yaw), s = std::sin(camera.yaw);
        const float scale = height / camera.span;
        return {width / 2 + scale * (x * c + z * s),
            height / 2 + scale * ((z * c - x * s) * std::sin(camera.tilt) - elevation * std::cos(camera.tilt))};
    }

    Point View::Ground(Pixel pixel) const
    {
        const float scale = camera.span / height;
        const float right = (pixel.x - width / 2) * scale;
        const float down = (pixel.y - height / 2) * scale / std::sin(camera.tilt);
        const float c = std::cos(camera.yaw), s = std::sin(camera.yaw);
        // A very wide, one-pixel-high window can project far outside the
        // representable world. Preserve an invalid point for order rejection.
        const auto cm = [](float meters) {
            const float edge = float(MapLimit + 1);
            return int(std::round(std::clamp(meters * 100, -edge, edge)));
        };
        return {cm(camera.x + right * c - down * s), cm(camera.z + right * s + down * c)};
    }

    bool View::Selected(Sim::Entity id) const
    {
        return std::ranges::binary_search(selection, id);
    }

    void View::Select(std::span<const UnitSnapshot> units, Pixel from, Pixel to, bool additive)
    {
        if (!additive)
            selection.clear();
        const bool point = std::abs(from.x - to.x) < 4 && std::abs(from.y - to.y) < 4;
        const auto radius = std::max(6.f, .6f * height / camera.span);
        float best = radius * radius;
        Sim::Entity closest{};
        for (const auto& unit : units)
        {
            if (unit.owner != 1)
                continue;
            const auto p = Project(unit.position, .45f);
            if (point)
            {
                const float dx = to.x - p.x, dy = to.y - p.y;
                const float distance = dx * dx + dy * dy;
                if (distance < best || (distance == best && unit.id < closest))
                {
                    best = distance;
                    closest = unit.id;
                }
            }
            else if (p.x >= std::min(from.x, to.x) && p.x <= std::max(from.x, to.x)
                && p.y >= std::min(from.y, to.y) && p.y <= std::max(from.y, to.y))
                selection.push_back(unit.id);
        }
        if (closest.generation)
            selection.push_back(closest);
        std::sort(selection.begin(), selection.end());
        selection.erase(std::unique(selection.begin(), selection.end()), selection.end());
    }

    void View::All(std::span<const UnitSnapshot> units)
    {
        selection.clear();
        for (const auto& unit : units)
            if (unit.owner == 1)
                selection.push_back(unit.id);
        std::sort(selection.begin(), selection.end());
    }

    void View::Store(unsigned key)
    {
        saved.at(key) = selection;
    }

    void View::Recall(unsigned key, std::span<const UnitSnapshot> units)
    {
        selection.clear();
        for (const auto& unit : units)
            if (unit.owner == 1 && std::ranges::binary_search(saved.at(key), unit.id))
                selection.push_back(unit.id);
        std::sort(selection.begin(), selection.end());
    }

    void Interpolate(std::span<const UnitSnapshot> previous, std::span<const UnitSnapshot> current,
                     float alpha, std::vector<UnitSnapshot>& output)
    {
        alpha = std::clamp(alpha, 0.f, 1.f);
        output.assign(current.begin(), current.end());
        for (std::size_t i = 0; i < std::min(previous.size(), current.size()); ++i)
        {
            if (previous[i].id != current[i].id)
                continue;
            const auto a = previous[i].position, b = current[i].position;
            output[i].position = {a.x + int(std::round(alpha * float(b.x - a.x))),
                                  a.z + int(std::round(alpha * float(b.z - a.z)))};
        }
    }
}
