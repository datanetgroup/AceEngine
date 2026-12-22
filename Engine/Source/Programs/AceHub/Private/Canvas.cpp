#include "Canvas.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <stdexcept>
#include <vector>

namespace Ace::Hub
{
    namespace
    {
        using namespace Gdiplus;
        Color Tone(Ink value) { return Color(0xff000000u | value); }

        void Rounded(GraphicsPath& path, Box box, int radius)
        {
            if (!radius)
            {
                path.AddRectangle(Rect(box.x, box.y, box.w, box.h));
                return;
            }
            const auto size = (std::min)({radius * 2, box.w, box.h});
            const int right = box.x + box.w - size, bottom = box.y + box.h - size;
            path.AddArc(box.x, box.y, size, size, 180.f, 90.f);
            path.AddArc(right, box.y, size, size, 270.f, 90.f);
            path.AddArc(right, bottom, size, size, 0.f, 90.f);
            path.AddArc(box.x, bottom, size, size, 90.f, 90.f);
            path.CloseFigure();
        }

        void Shape(Graphics& g, Ink ink, std::initializer_list<Point> points)
        {
            SolidBrush brush(Tone(ink));
            g.FillPolygon(&brush, points.begin(), static_cast<int>(points.size()));
        }

        void Disk(Graphics& g, int x, int y, int size, Ink ink)
        {
            SolidBrush brush(Tone(ink));
            g.FillEllipse(&brush, x, y, size, size);
        }
    }

    bool Box::Contains(int px, int py) const
    {
        return px >= x && py >= y && px < x + w && py < y + h;
    }

    Box Box::Inset(int pad) const
    {
        return {x + pad, y + pad, w - pad * 2, h - pad * 2};
    }

    Picture LoadPicture(const std::filesystem::path& project)
    {
        // Detach from the backing file so reimport and project moves remain possible.
        const auto root = project.parent_path();
        for (const auto& file : {root / "Saved/Editor/Thumbnail.png", root / "Saved/Editor/Thumbnail.bmp",
                                 root / (project.stem().wstring() + L".png")})
        {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(file, ec) || std::filesystem::file_size(file, ec) > 16 * 1024 * 1024)
                continue;
            Gdiplus::Bitmap source(file.c_str());
            const auto w = source.GetWidth(), h = source.GetHeight();
            if (source.GetLastStatus() != Gdiplus::Ok || !w || !h || w > 8192 || h > 8192)
                continue;
            auto copy = std::make_shared<Gdiplus::Bitmap>(400, 200, PixelFormat32bppPARGB);
            Gdiplus::Graphics paint(copy.get());
            paint.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            const int sw = static_cast<int>((std::min)(w, h * 2)), sh = static_cast<int>((std::min)(h, w / 2));
            if (paint.DrawImage(&source, Gdiplus::Rect(0, 0, 400, 200), (static_cast<int>(w) - sw) / 2,
                    (static_cast<int>(h) - sh) / 2, sw, sh, Gdiplus::UnitPixel) == Gdiplus::Ok)
                return copy;
        }
        return {};
    }

    Canvas::Canvas(int width, int height, float scale)
        : image(width, height, PixelFormat32bppPARGB), draw(&image), normal(L"Segoe UI"), strong(L"Segoe UI Semibold")
    {
        draw.SetPageUnit(Gdiplus::UnitPixel);
        draw.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        draw.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        draw.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        draw.ScaleTransform(scale, scale);
        draw.Clear(Tone(Palette::Background));
    }

    void Canvas::Fill(Box area, Ink color, int radius, Ink edge)
    {
        if (area.w < 1 || area.h < 1)
            return;
        Gdiplus::GraphicsPath path;
        Rounded(path, area, radius);
        Gdiplus::SolidBrush brush(Tone(color));
        draw.FillPath(&brush, &path);
        if (edge)
        {
            Gdiplus::Pen outline(Tone(edge));
            draw.DrawPath(&outline, &path);
        }
    }

    void Canvas::Line(int ax, int ay, int bx, int by, Ink color, float weight)
    {
        Gdiplus::Pen pen(Tone(color), weight);
        pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        draw.DrawLine(&pen, ax, ay, bx, by);
    }

    void Canvas::Text(const std::wstring& label, Box area, int size, Ink color, bool bold, bool center, bool path)
    {
        if (label.empty() || area.w <= 0 || area.h <= 0)
            return;
        using namespace Gdiplus;
        Font font(bold ? &strong : &normal, static_cast<float>(size), FontStyleRegular, UnitPixel);
        SolidBrush brush(Tone(color));
        StringFormat format(StringFormatFlagsNoWrap);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
        format.SetTrimming(path ? StringTrimmingEllipsisPath : StringTrimmingEllipsisCharacter);
        const RectF rect(static_cast<float>(area.x), static_cast<float>(area.y),
            static_cast<float>(area.w), static_cast<float>(area.h));
        draw.DrawString(label.c_str(), static_cast<int>(label.size()), &font, rect, &format, &brush);
    }

    void Canvas::Glyph(Icon icon, int x, int y, Ink color)
    {
        const auto stroke = [&](int a, int b, int c, int d) { Line(x + a, y + b, x + c, y + d, color, 1.65f); };
        switch (icon)
        {
        case Icon::Projects:
            for (int i = 0; i < 4; ++i)
                Fill({x + (i % 2) * 10, y + (i / 2) * 10, 7, 7}, color, 2);
            break;
        case Icon::Engines:
            stroke(0, 4, 9, 0); stroke(9, 0, 18, 4); stroke(18, 4, 9, 8); stroke(9, 8, 0, 4);
            stroke(0, 9, 9, 13); stroke(9, 13, 18, 9); stroke(0, 14, 9, 18); stroke(9, 18, 18, 14);
            break;
        case Icon::Plugins:
            stroke(5, 0, 5, 5); stroke(13, 0, 13, 5); stroke(1, 5, 17, 5); stroke(3, 5, 3, 11);
            stroke(3, 11, 6, 14); stroke(6, 14, 12, 14); stroke(12, 14, 15, 11); stroke(15, 11, 15, 5);
            stroke(9, 14, 9, 18);
            break;
        case Icon::Log:
            stroke(1, 3, 7, 9); stroke(7, 9, 1, 15); stroke(10, 15, 17, 15);
            break;
        case Icon::Add:
            stroke(9, 2, 9, 16); stroke(2, 9, 16, 9);
            break;
        case Icon::Folder:
            stroke(0, 15, 0, 2); stroke(0, 2, 6, 2); stroke(6, 2, 9, 5); stroke(9, 5, 17, 5);
            stroke(17, 5, 17, 15); stroke(17, 15, 0, 15); stroke(0, 7, 17, 7);
            break;
        case Icon::Play:
            Shape(draw, color, {{x + 3, y + 1}, {x + 16, y + 9}, {x + 3, y + 17}});
            break;
        case Icon::Back:
            stroke(9, 2, 2, 9); stroke(2, 9, 9, 16); stroke(2, 9, 17, 9);
            break;
        case Icon::Check:
            stroke(1, 9, 7, 15); stroke(7, 15, 17, 3);
            break;
        case Icon::Arrow:
            stroke(6, 3, 12, 9); stroke(12, 9, 6, 15);
            break;
        case Icon::Close:
            stroke(3, 3, 15, 15); stroke(15, 3, 3, 15);
            break;
        case Icon::Link:
            stroke(2, 4, 2, 16); stroke(2, 16, 14, 16); stroke(2, 4, 6, 4); stroke(14, 12, 14, 16);
            stroke(8, 10, 17, 1); stroke(10, 1, 17, 1); stroke(17, 1, 17, 8);
            break;
        case Icon::None:
            break;
        }
    }

    void Canvas::Logo(int x, int y)
    {
        Shape(draw, Palette::Accent, {{x, y + 30}, {x + 17, y}, {x + 22, y + 9}, {x + 10, y + 30}});
        Shape(draw, 0x35b9ab, {{x + 14, y + 30}, {x + 24, y + 13}, {x + 34, y + 30}});
    }

    void Canvas::Cover(Box area, Art art, const Picture& picture)
    {
        using namespace Gdiplus;
        const auto state = draw.Save();
        GraphicsPath clip;
        Rounded(clip, area, 6);
        draw.SetClip(&clip);
        if (picture)
            draw.DrawImage(picture.get(), area.x, area.y, area.w, area.h);
        else
        {
            // Small vector covers distinguish the bundled templates even with
            // an empty content cache or a relocated project.
            const bool room = art == Art::Room, landscape = art == Art::Landscape;
            draw.TranslateTransform(static_cast<float>(area.x), static_cast<float>(area.y));
            draw.ScaleTransform(static_cast<float>(area.w) / 240.f, static_cast<float>(area.h) / 110.f);
            LinearGradientBrush sky(Point(0, 0), Point(240, 110),
                Tone(room ? 0x503635 : landscape ? 0x313865 : 0x163f44),
                Tone(room ? 0xdb8550 : landscape ? 0x9681cd : 0x358880));
            draw.FillRectangle(&sky, -1, -1, 242, 112);
            if (landscape)
            {
                Disk(draw, 153, 10, 52, 0xffc89f);
                Shape(draw, 0x8c86c6, {{0, 55}, {33, 30}, {73, 62}, {123, 16}, {183, 63},
                    {223, 35}, {240, 53}, {240, 110}, {0, 110}});
                Shape(draw, 0x52578f, {{0, 72}, {52, 40}, {98, 71}, {124, 54}, {172, 78},
                    {207, 48}, {240, 65}, {240, 110}, {0, 110}});
                Shape(draw, 0x383e6a, {{0, 60}, {50, 85}, {103, 76}, {142, 83}, {240, 55}, {240, 110}, {0, 110}});
                Shape(draw, 0x252c4e, {{0, 83}, {99, 65}, {137, 83}, {205, 98}, {240, 82}, {240, 110}, {0, 110}});
                for (int x : {26, 42, 75, 186, 212, 224})
                {
                    const int y = x > 150 ? 96 : 80;
                    Shape(draw, 0x252c4e, {{x - 9, y}, {x, y - (x % 3 + 2) * 10}, {x + 9, y}});
                }
                Line(94, 21, 94, 71, 0x212849, 3.f);
                Shape(draw, 0xff9677, {{96, 21}, {134, 30}, {124, 35}, {134, 44}, {96, 39}});
            }
            else if (room)
            {
                Shape(draw, 0x42343a, {{0, 0}, {97, 0}, {97, 64}, {0, 98}});
                Shape(draw, 0x312932, {{0, 98}, {97, 64}, {240, 89}, {240, 110}, {0, 110}});
                Shape(draw, 0x322c34, {{120, 10}, {172, 18}, {172, 78}, {120, 69}});
                Shape(draw, 0xffcf82, {{126, 16}, {166, 22}, {166, 77}, {126, 69}});
                Shape(draw, 0xf3a861, {{126, 69}, {166, 77}, {130, 110}, {42, 110}});
                Shape(draw, 0x703e37, {{126, 16}, {149, 7}, {149, 79}, {126, 69}});
                Disk(draw, 140, 45, 4, 0xffcf82);
                Shape(draw, 0xd88750, {{35, 57}, {54, 51}, {77, 56}, {58, 64}});
                Shape(draw, 0x834c39, {{35, 57}, {58, 64}, {58, 90}, {35, 82}});
                Shape(draw, 0xab5e3d, {{58, 64}, {77, 56}, {77, 83}, {58, 90}});
                Line(203, 0, 203, 27, 0x352d35, 2.f);
                Disk(draw, 196, 30, 14, 0xffdf98);
                Shape(draw, 0x352d35, {{186, 36}, {197, 23}, {209, 23}, {220, 36}});
            }
            else
            {
                for (int i = -240; i <= 420; i += 28)
                {
                    Line(i, 110, i + 224, 0, 0x438681, 0.6f);
                    Line(i, 110, i - 224, 0, 0x438681, 0.6f);
                }
                Shape(draw, 0x194847, {{40, 85}, {85, 63}, {155, 74}, {120, 98}});
                Shape(draw, 0xc3ffed, {{83, 33}, {120, 15}, {157, 33}, {120, 52}});
                Shape(draw, 0x52cfb4, {{83, 33}, {120, 52}, {120, 95}, {83, 75}});
                Shape(draw, 0x28a38e, {{120, 52}, {157, 33}, {157, 75}, {120, 95}});
            }
        }
        draw.Restore(state);
    }

    void Canvas::PrintControl(HWND child, HWND parent)
    {
        // Paint the real Win32 edit control, including its font, wrapping and
        // current scroll position, into the same surface used for inspection.
        RECT area{};
        GetWindowRect(child, &area);
        MapWindowPoints(nullptr, parent, reinterpret_cast<POINT*>(&area), 2);
        const int w = area.right - area.left, h = area.bottom - area.top;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* bits{};
        const auto dc = CreateCompatibleDC(nullptr);
        const auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap || !dc)
        {
            if (bitmap)
                DeleteObject(bitmap);
            if (dc)
                DeleteDC(dc);
            throw std::runtime_error("Cannot capture the text field.");
        }
        const auto previous = SelectObject(dc, bitmap);
        const auto background = CreateSolidBrush(RGB(16, 20, 25));
        RECT rect{0, 0, w, h};
        FillRect(dc, &rect, background);
        DeleteObject(background);
        SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_ERASEBKGND);
        GdiFlush();
        {
            Gdiplus::Bitmap rendered(w, h, 4 * w, PixelFormat32bppRGB, static_cast<BYTE*>(bits));
            const auto state = draw.Save();
            draw.ResetTransform();
            draw.DrawImage(&rendered, area.left, area.top, w, h);
            draw.Restore(state);
        }
        SelectObject(dc, previous);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }

    void Canvas::Present(HDC target)
    {
        Gdiplus::Graphics surface(target);
        surface.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        surface.DrawImage(&image, 0, 0, static_cast<int>(image.GetWidth()), static_cast<int>(image.GetHeight()));
    }

    void Canvas::Save(const std::filesystem::path& file)
    {
        UINT count{}, size{};
        Gdiplus::GetImageEncodersSize(&count, &size);
        std::vector<unsigned char> data(size);
        auto* encoders = reinterpret_cast<Gdiplus::ImageCodecInfo*>(data.data());
        if (Gdiplus::GetImageEncoders(count, size, encoders) == Gdiplus::Ok)
            for (UINT i = 0; i < count; ++i)
                if (wcscmp(encoders[i].MimeType, L"image/png") == 0
                    && image.Save(file.c_str(), &encoders[i].Clsid, nullptr) == Gdiplus::Ok)
                    return;
        throw std::runtime_error("Cannot save the Hub image.");
    }
}
