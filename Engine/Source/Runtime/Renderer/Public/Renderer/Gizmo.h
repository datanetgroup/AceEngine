#pragma once

#include <Renderer/Renderer.h>

namespace Ace::Render
{
    enum class Tool { Move, Rotate, Scale };
    enum class Axis { X, Y, Z };

    struct Snap
    {
        float meters = .25f, degrees = 15, scale = .1f;
    };

    class Gizmo
    {
    public:
        Tool tool = Tool::Move;
        bool local = false, snapping = true;
        Snap steps;

        Lines Draw(const View& view, const Item& item) const;
        std::optional<Axis> HitTest(const View& view, const Item& item, Pixel cursor) const;
        void Begin(const View& view, const Item& item, Axis axis, Pixel cursor);
        void Drag(Item& item, Pixel cursor) const;
        void Commit() { drag.reset(); }
        void Cancel(Item& item);
        bool Active() const { return drag.has_value(); }

    private:
        struct Stroke
        {
            Id id;
            Transform before;
            Vec3 axis;
            Pixel start, direction;
            float pixelsPerMeter, dpi;
            Tool tool;
            Axis channel;
            bool local;
        };
        std::optional<Stroke> drag;
    };
}
