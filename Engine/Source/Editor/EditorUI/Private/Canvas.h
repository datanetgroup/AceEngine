#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Ace::Edit
{
    struct Point { int x{}, y{}; };
    struct Rect
    {
        int x{}, y{}, w{}, h{};
        bool Has(Point p) const { return x <= p.x && p.x < x + w && y <= p.y && p.y < y + h; }
        Rect Inset(int n) const { return {x + n, y + n, w - 2 * n, h - 2 * n}; }
        Point Center() const { return {x + w / 2, y + h / 2}; }
    };
    struct Thumbnail
    {
        int width{}, height{};
        std::vector<std::uint32_t> pixels;
    };

    using Color = std::uint32_t;
    enum class Align { Left, Center, Right };
    enum class Icon
    {
        Logo, Save, Undo, Redo, Play, Simulate, Pause, Stop, Next, Launch, Search,
        Down, Right, Plus, Close, Settings, Check, Cube, Boxes, Folder, Link, List,
        Cursor, Move, Rotate, Scale, Grid, Snap, Camera, Focus, Eye, Lock, Unlock, Group, Reset, Terminal
    };

    class Canvas
    {
    public:
        Canvas(int width, int height, float dpi);
        ~Canvas();
        std::span<const std::uint32_t> Pixels();
        void Fill(Rect area, Color color, int radius = 0);
        void Stroke(Rect area, Color color, int radius = 0);
        void Line(Point a, Point b, Color color, float weight = 1);
        void Curve(Point a, Point b, Point c, Point d, Color color, float weight = 2);
        void Dot(Point center, int radius, Color color);
        void Mark(Icon icon, Rect area, Color color);
        void Text(Rect area, const std::string& text, Color color, int size = 13, bool bold = false,
                  Align align = Align::Left);
        void Picture(Rect area, const Thumbnail& image);
        void Clip(Rect area);
        void Unclip();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
