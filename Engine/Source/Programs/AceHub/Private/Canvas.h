#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <filesystem>
#include <memory>
#include <string>

namespace Ace::Hub
{
    using Ink = unsigned;
    namespace Palette
    {
        constexpr Ink Background = 0x12161c, Rail = 0x191e26, Field = 0x101419;
        constexpr Ink Card = 0x202731, Hover = 0x29323e, Border = 0x343e4a;
        constexpr Ink Text = 0xf0f4f8, Secondary = 0xb1bdcb, Muted = 0x93a2b4;
        constexpr Ink Accent = 0x70e2c3, AccentHover = 0x98f1d8, Dark = 0x092e29;
        constexpr Ink Selected = 0x203733, Issue = 0xffba83, Error = 0xff9595;
    }

    struct Box
    {
        int x{}, y{}, w{}, h{};
        bool Contains(int px, int py) const;
        Box Inset(int pad) const;
    };

    enum class Icon { None, Projects, Engines, Plugins, Log, Add, Folder, Play, Back, Check, Arrow, Close, Link };
    enum class Art { Blank, Room, Landscape };
    using Picture = std::shared_ptr<Gdiplus::Bitmap>;
    Picture LoadPicture(const std::filesystem::path& project);

    // All layout coordinates are device-independent pixels, including mouse
    // hit boxes. The offscreen surface uses physical pixels for crisp type.
    class Canvas
    {
    public:
        Canvas(int width, int height, float scale);
        void Fill(Box area, Ink color, int radius = 0, Ink edge = 0);
        void Line(int ax, int ay, int bx, int by, Ink color, float weight = 1.0f);
        void Text(const std::wstring& label, Box area, int size, Ink color, bool bold = false,
            bool center = false, bool path = false);
        void Glyph(Icon icon, int x, int y, Ink color);
        void Logo(int x, int y);
        void Cover(Box area, Art art, const Picture& image = {});
        void PrintControl(HWND child, HWND parent);
        void Present(HDC target);
        void Save(const std::filesystem::path& file);
    private:
        Gdiplus::Bitmap image;
        Gdiplus::Graphics draw;
        Gdiplus::FontFamily normal, strong;
    };
}
