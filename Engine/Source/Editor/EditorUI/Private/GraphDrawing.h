#pragma once

#include "Canvas.h"
#include <GraphCanvas/Graph.h>

#include <algorithm>
#include <cmath>

namespace Ace::Edit::Drawing
{
    inline int Pixels(int length, float zoom) { return int(std::lround(float(length) * zoom)); }

    inline void Wire(Canvas& c, Point start, Point end, Color color, float zoom, bool active)
    {
        const int dx = end.x - start.x;
        const auto weight = active ? 3.2f : 2.f;
        const int reach = std::clamp(std::abs(dx) / 2, 18, 110);
        if (dx > Pixels(380, zoom))
        {
            const int r = Pixels(27, zoom);
            const int low = std::max(start.y, end.y) + Pixels(145, zoom);
            c.Curve(start, {start.x + r, start.y}, {start.x + r, low}, {start.x + r * 2, low}, color, weight);
            c.Line({start.x + r * 2, low}, {end.x - r * 2, low}, color, weight);
            c.Curve({end.x - r * 2, low}, {end.x - r, low}, {end.x - r, end.y}, end, color, weight);
        }
        else
            c.Curve(start, {start.x + reach, start.y}, {end.x - reach, end.y}, end, color, weight);
    }

    inline void Grid(Canvas& c, Rect area, Point origin, float zoom)
    {
        c.Fill(area, 0x0e141b);
        const auto step = std::max(11, Pixels(28, zoom));
        for (int x = area.x + (origin.x - area.x) % step; x < area.x + area.w; x += step)
            for (int y = area.y + (origin.y - area.y) % step; y < area.y + area.h; y += step)
                c.Fill({x, y, 2, 2}, 0x24303b);
    }

    struct Surface
    {
        Rect area;
        GraphCanvas::View view;

        Point Position(int x, int y) const
        {
            const auto local = view.Screen({x, y});
            return {area.x + local.x, area.y + local.y};
        }

        Rect Box(int x, int y, int w, int h) const
        {
            const auto [left, top] = Position(x, y);
            return {left, top, Pixels(w, view.zoom), Pixels(h, view.zoom)};
        }

        void Grid(Canvas& c) const { Drawing::Grid(c, area, Position(0, 0), view.zoom); }
    };
}
