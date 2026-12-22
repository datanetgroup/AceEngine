#pragma once

#include "Canvas.h"
#include <Renderer/View.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace Ace::Edit::Style
{
    struct Colors
    {
        const char* name;
        Color paper, top, deep, tile, edge, text, subtle, dim, accent, active, orange, red;
    };
    inline constexpr std::array Themes{
        Colors{"Slate", 0x171d24, 0x11161c, 0x0d1218, 0x202832, 0x303a44, 0xe7edf3, 0xa2afbd, 0x778698,
            0x58dec5, 0x1d3f40, 0xffb06a, 0xff7777},
        Colors{"Ember", 0x221f21, 0x171519, 0x111013, 0x312c2e, 0x464044, 0xf6f1ed, 0xc3b7ae, 0x9e918a,
            0xffbb75, 0x533926, 0xe4c774, 0xff7d88},
        Colors{"High contrast", 0x10141b, 0x080c10, 0x030507, 0x202935, 0x617489, 0xffffff, 0xdce9fa, 0xa7b9d1,
            0x8ecfff, 0x173c62, 0xffd186, 0xff908e}};
    // Each UI thread draws one workspace and its floating panels at a time.
    extern thread_local Colors editorPalette;
    extern thread_local const Color &Paper, &Top, &Deep, &Tile, &Edge, &Text, &Subtle, &Dim, &Mint, &Active, &Orange, &Red;

    inline bool Match(std::string name, std::string filter)
    {
        const auto fold = [](unsigned char ch) { return char(std::tolower(ch)); };
        std::ranges::transform(name, name.begin(), fold);
        std::ranges::transform(filter, filter.begin(), fold);
        return name.find(filter) != name.npos;
    }

    inline std::string Decimal(double number, int precision = 2)
    {
        std::ostringstream stream;
        stream << std::fixed << std::setprecision(precision) << number;
        return stream.str();
    }

    inline std::string Lens(const Render::View& view)
    {
        if (view.State().projection == Render::Projection::Perspective)
            return "Perspective";
        const auto v = view.Forward();
        if (std::abs(v.y) > .9999f) return v.y < 0 ? "Top" : "Bottom";
        if (std::abs(v.z) > .9999f) return v.z < 0 ? "Front" : "Back";
        if (std::abs(v.x) > .9999f) return v.x < 0 ? "Right" : "Left";
        return "Orthographic";
    }

    inline void Rule(Canvas& c, int x, int y, int width) { c.Fill({x, y, width, 1}, Edge); }
    inline void Separator(Canvas& c, int x, int y, int height) { c.Fill({x, y, 1, height}, Edge); }

    inline void Pill(Canvas& c, Rect r, const std::string& label, Color bg = Tile, Color fg = Text)
    {
        c.Fill(r, bg, 5);
        c.Text(r, label, fg, 12, true, Align::Center);
    }

    inline void Scrollbar(Canvas& c, Rect area, int offset, int rows, int total)
    {
        if (total <= rows || total <= 0)
            return;
        const int length = std::max(16, area.h * rows / total);
        c.Fill({area.x + area.w - 6, area.y + (area.h - length) * offset / (total - rows), 3, length}, Edge, 1);
    }
}
