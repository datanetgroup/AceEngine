#include "Canvas.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <map>
#include <stdexcept>

namespace Ace::Edit
{
    namespace G = Gdiplus;
    namespace
    {
        class Drawing
        {
        public:
            Drawing()
            {
                G::GdiplusStartupInput input;
                if (G::GdiplusStartup(&token, &input, nullptr) != G::Ok)
                    throw std::runtime_error("Cannot initialize GDI+");
            }
            ~Drawing() { G::GdiplusShutdown(token); }

        private:
            ULONG_PTR token{};
        };

        G::Color Paint(Color rgb) { return G::Color(0xff000000u | rgb); }

        void Round(G::GraphicsPath& path, Rect area, int radius)
        {
            const int d = std::min({radius * 2, area.w, area.h});
            const int right = area.x + area.w - d, bottom = area.y + area.h - d;
            path.AddArc(area.x, area.y, d, d, 180.f, 90.f);
            path.AddArc(right, area.y, d, d, 270.f, 90.f);
            path.AddArc(right, bottom, d, d, 0.f, 90.f);
            path.AddArc(area.x, bottom, d, d, 90.f, 90.f);
            path.CloseFigure();
        }

        std::wstring Wide(const std::string& value)
        {
            const int length = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, nullptr, 0);
            std::wstring result(static_cast<std::size_t>(length), L'\0');
            if (length)
            {
                MultiByteToWideChar(CP_UTF8, 0, value.c_str(), -1, result.data(), length);
                result.pop_back();
            }
            return result;
        }
    }

    struct Canvas::Impl
    {
        std::vector<std::uint32_t> data;
        G::Bitmap bitmap;
        G::Graphics graphics;
        std::map<int, std::unique_ptr<G::Font>> faces;

        Impl(int width, int height, float dpi)
            : data(std::size_t(width) * std::size_t(height)),
              bitmap(width, height, width * 4, PixelFormat32bppRGB, reinterpret_cast<BYTE*>(data.data())),
              graphics(&bitmap)
        {
            if (bitmap.GetLastStatus() != G::Ok || graphics.GetLastStatus() != G::Ok)
                throw std::runtime_error("Cannot create editor canvas");
            graphics.SetPageUnit(G::UnitPixel);
            graphics.ScaleTransform(dpi, dpi);
            graphics.SetSmoothingMode(G::SmoothingModeAntiAlias);
            graphics.SetTextRenderingHint(G::TextRenderingHintAntiAliasGridFit);
        }
    };

    Canvas::Canvas(int width, int height, float dpi)
    {
        static Drawing drawing;
        impl = std::make_unique<Impl>(width, height, dpi);
    }

    Canvas::~Canvas() = default;

    std::span<const std::uint32_t> Canvas::Pixels()
    {
        impl->graphics.Flush(G::FlushIntentionSync);
        return impl->data;
    }

    void Canvas::Fill(Rect area, Color color, int radius)
    {
        if (area.w <= 0 || area.h <= 0)
            return;
        G::SolidBrush brush(Paint(color));
        if (radius)
        {
            G::GraphicsPath path;
            Round(path, area, radius);
            impl->graphics.FillPath(&brush, &path);
        }
        else
            impl->graphics.FillRectangle(&brush, area.x, area.y, area.w, area.h);
    }

    void Canvas::Stroke(Rect area, Color color, int radius)
    {
        if (area.w <= 0 || area.h <= 0)
            return;
        G::Pen pen(Paint(color), 1.f);
        if (radius)
        {
            G::GraphicsPath path;
            Round(path, area, radius);
            impl->graphics.DrawPath(&pen, &path);
        }
        else
            impl->graphics.DrawRectangle(&pen, area.x, area.y, area.w, area.h);
    }

    void Canvas::Line(Point a, Point b, Color color, float weight)
    {
        G::Pen pen(Paint(color), weight);
        impl->graphics.DrawLine(&pen, a.x, a.y, b.x, b.y);
    }

    void Canvas::Curve(Point a, Point b, Point c, Point d, Color color, float weight)
    {
        G::Pen pen(Paint(color), weight);
        impl->graphics.DrawBezier(&pen, a.x, a.y, b.x, b.y, c.x, c.y, d.x, d.y);
    }

    void Canvas::Dot(Point center, int radius, Color color)
    {
        G::SolidBrush brush(Paint(color));
        impl->graphics.FillEllipse(&brush, center.x - radius, center.y - radius, radius * 2, radius * 2);
    }

    void Canvas::Text(Rect area, const std::string& text, Color color, int size, bool bold, Align align)
    {
        if (text.empty() || area.w <= 1 || area.h <= 1)
            return;
        auto& font = impl->faces[bold ? -size : size];
        if (!font)
            font.reset(new G::Font(bold ? L"Segoe UI Semibold" : L"Segoe UI", float(size), G::FontStyleRegular, G::UnitPixel));
        G::SolidBrush brush(Paint(color));
        G::StringFormat layout(G::StringFormat::GenericTypographic());
        layout.SetFormatFlags(G::StringFormatFlagsNoWrap);
        layout.SetAlignment(align == Align::Center ? G::StringAlignmentCenter
            : align == Align::Right ? G::StringAlignmentFar : G::StringAlignmentNear);
        layout.SetLineAlignment(G::StringAlignmentCenter);
        layout.SetTrimming(G::StringTrimmingEllipsisCharacter);
        impl->graphics.DrawString(Wide(text).c_str(), -1, font.get(),
            G::RectF(float(area.x), float(area.y), float(area.w), float(area.h)), &layout, &brush);
    }

    void Canvas::Picture(Rect area, const Thumbnail& image)
    {
        if (image.pixels.empty())
            return;
        G::Bitmap picture(image.width, image.height, image.width * 4, PixelFormat32bppRGB,
            reinterpret_cast<BYTE*>(const_cast<Color*>(image.pixels.data())));
        impl->graphics.DrawImage(&picture, area.x, area.y, area.w, area.h);
    }

    void Canvas::Clip(Rect area) { impl->graphics.SetClip(G::Rect(area.x, area.y, area.w, area.h)); }
    void Canvas::Unclip() { impl->graphics.ResetClip(); }

    void Canvas::Mark(Icon icon, Rect area, Color color)
    {
        const auto center = area.Center();
        const int x = center.x, y = center.y;
        const auto draw = [&](std::initializer_list<Point> points, float weight = 1.6f) {
            auto a = *points.begin();
            for (auto it = points.begin() + 1; it != points.end(); ++it)
            {
                Line({x + a.x, y + a.y}, {x + it->x, y + it->y}, color, weight);
                a = *it;
            }
        };
        const auto solid = [&](std::initializer_list<Point> points) {
            std::vector<G::Point> shape;
            for (const auto& p : points)
                shape.emplace_back(x + p.x, y + p.y);
            G::SolidBrush brush(Paint(color));
            impl->graphics.FillPolygon(&brush, shape.data(), int(shape.size()));
        };
        switch (icon)
        {
        case Icon::Logo:
            solid({{-14, 11}, {-3, -12}, {3, -12}, {14, 11}, {7, 11}, {0, -4}, {-7, 11}});
            solid({{-3, 10}, {0, 3}, {3, 10}});
            break;
        case Icon::Save:
            draw({{-6, -6}, {3, -6}, {6, -3}, {6, 6}, {-6, 6}, {-6, -6}});
            draw({{-3, 6}, {-3, 1}, {3, 1}, {3, 6}});
            draw({{-2, -6}, {-2, -3}, {2, -3}, {2, -6}});
            break;
        case Icon::Undo: case Icon::Redo:
        {
            const int s = icon == Icon::Undo ? 1 : -1;
            draw({{-3 * s, -6}, {-7 * s, -2}, {-3 * s, 2}});
            draw({{-7 * s, -2}, {3 * s, -2}, {6 * s, 1}, {6 * s, 3}, {4 * s, 5}, {-1 * s, 5}});
            break;
        }
        case Icon::Play: solid({{-4, -7}, {7, 0}, {-4, 7}}); break;
        case Icon::Simulate: draw({{-6, 6}, {-6, -6}, {5, 0}, {-6, 6}}); break;
        case Icon::Pause:
            Fill({x - 5, y - 6, 3, 12}, color);
            Fill({x + 2, y - 6, 3, 12}, color);
            break;
        case Icon::Stop: Fill({x - 5, y - 5, 11, 11}, color, 1); break;
        case Icon::Next:
            solid({{-6, -6}, {3, 0}, {-6, 6}});
            Fill({x + 4, y - 6, 2, 12}, color);
            break;
        case Icon::Launch:
            draw({{-1, -6}, {6, -6}, {6, 1}});
            draw({{6, -6}, {-2, 2}});
            draw({{-3, -5}, {-6, -5}, {-6, 6}, {5, 6}, {5, 3}});
            break;
        case Icon::Search:
            Stroke({x - 6, y - 6, 10, 10}, color, 5);
            draw({{2, 2}, {7, 7}});
            break;
        case Icon::Down: draw({{-4, -2}, {0, 2}, {4, -2}}); break;
        case Icon::Right: draw({{-2, -4}, {2, 0}, {-2, 4}}); break;
        case Icon::Plus: draw({{0, -6}, {0, 6}}); draw({{-6, 0}, {6, 0}}); break;
        case Icon::Close: draw({{-5, -5}, {5, 5}}); draw({{-5, 5}, {5, -5}}); break;
        case Icon::Settings:
            for (int i = -1; i <= 1; ++i)
            {
                draw({{-7, i * 5}, {7, i * 5}}, 1);
                Dot({x + (i == 0 ? 3 : -3), y + i * 5}, 2, color);
            }
            break;
        case Icon::Check: draw({{-6, 0}, {-2, 4}, {6, -5}}, 2); break;
        case Icon::Cube: case Icon::Boxes:
            draw({{0, -7}, {6, -4}, {6, 4}, {0, 7}, {-6, 4}, {-6, -4}, {0, -7}}, 1.3f);
            draw({{-6, -4}, {0, -1}, {6, -4}}, 1.3f);
            draw({{0, -1}, {0, 7}}, 1.3f);
            if (icon == Icon::Boxes)
                solid({{0, -7}, {6, -4}, {0, -1}, {-6, -4}});
            break;
        case Icon::Folder: draw({{-7, -5}, {-2, -5}, {0, -3}, {7, -3}, {7, 6}, {-7, 6}, {-7, -5}}); break;
        case Icon::Link:
            Stroke({x - 7, y - 1, 8, 7}, color, 3);
            Stroke({x - 1, y - 6, 8, 7}, color, 3);
            draw({{-3, 3}, {3, -3}});
            break;
        case Icon::List:
            for (int i = -1; i <= 1; ++i)
            {
                Dot({x - 6, y + i * 5}, 1, color);
                draw({{-2, 5 * i}, {6, 5 * i}});
            }
            break;
        case Icon::Cursor: solid({{-5, -7}, {7, 1}, {2, 2}, {5, 7}, {2, 8}, {-1, 3}, {-5, 7}}); break;
        case Icon::Move:
            draw({{-8, 0}, {8, 0}});
            draw({{0, -8}, {0, 8}});
            for (int i : {-1, 1})
            {
                draw({{-3, 5 * i}, {0, 8 * i}, {3, 5 * i}});
                draw({{5 * i, -3}, {8 * i, 0}, {5 * i, 3}});
            }
            break;
        case Icon::Reset: case Icon::Rotate:
        {
            G::Pen pen(Paint(color), 1.6f);
            impl->graphics.DrawArc(&pen, x - 6, y - 6, 12, 12, -48.f, 295.f);
            draw({{-7, -6}, {-2, -6}, {-3, -1}});
            break;
        }
        case Icon::Scale:
            Stroke({x - 6, y + 1, 5, 5}, color);
            draw({{-1, 1}, {6, -6}});
            draw({{0, -6}, {6, -6}, {6, 0}});
            break;
        case Icon::Grid: case Icon::Snap:
            for (int i = -1; i <= 1; ++i)
            {
                draw({{-6, 6 * i}, {6, 6 * i}}, 1);
                draw({{6 * i, -6}, {6 * i, 6}}, 1);
            }
            if (icon == Icon::Snap)
                Dot(center, 3, color);
            break;
        case Icon::Camera:
            Stroke({x - 7, y - 4, 10, 9}, color, 2);
            draw({{3, -1}, {7, -4}, {7, 5}, {3, 2}});
            break;
        case Icon::Focus:
            for (int i : {-1, 1})
                for (int j : {-1, 1})
                    draw({{i * 3, j * 7}, {i * 7, j * 7}, {i * 7, j * 3}});
            Dot(center, 2, color);
            break;
        case Icon::Eye:
            draw({{-7, 0}, {-3, -4}, {3, -4}, {7, 0}, {3, 4}, {-3, 4}, {-7, 0}}, 1.2f);
            Dot(center, 2, color);
            break;
        case Icon::Lock: case Icon::Unlock:
            Stroke({x - 5, y - 1, 10, 8}, color, 2);
            if (icon == Icon::Lock)
                draw({{-3, -1}, {-3, -5}, {-1, -7}, {1, -7}, {3, -5}, {3, -1}}, 1.3f);
            else
                draw({{-3, -1}, {-3, -5}, {-1, -7}, {1, -7}, {3, -5}}, 1.3f);
            Dot({x, y + 3}, 1, color);
            break;
        case Icon::Group:
            Stroke({x - 7, y - 7, 9, 9}, color, 1);
            Stroke({x - 2, y - 2, 9, 9}, color, 1);
            break;
        case Icon::Terminal:
            draw({{-6, -4}, {-2, 0}, {-6, 4}});
            draw({{0, 4}, {6, 4}});
            break;
        }
    }
}
