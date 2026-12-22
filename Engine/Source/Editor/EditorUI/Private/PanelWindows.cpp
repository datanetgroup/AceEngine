#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        HWND Native(const PanelWindow& panel)
        {
            return panel.window ? static_cast<HWND>(panel.window->Handle()) : nullptr;
        }

        Placement ReadPlacement(HWND window)
        {
            RECT r{};
            if (!GetWindowRect(window, &r))
                throw std::runtime_error("Cannot read floating panel placement");
            return {{int(r.left), int(r.top), int(r.right - r.left), int(r.bottom - r.top)}, int(GetDpiForWindow(window))};
        }

        void PositionWindow(HWND window, Placement saved)
        {
            auto& box = saved.frame;
            const RECT bounds{box.x, box.y, box.x + box.w, box.y + box.h};
            MONITORINFO monitor{};
            monitor.cbSize = sizeof(monitor);
            if (!GetMonitorInfoW(MonitorFromRect(&bounds, MONITOR_DEFAULTTONEAREST), &monitor))
                throw std::runtime_error("Cannot find the work area for a panel");
            const auto& r = monitor.rcWork;
            const Rect work{int(r.left), int(r.top), int(r.right - r.left), int(r.bottom - r.top)};
            // Windows supplies the destination monitor DPI once the window has moved.
            for (int pass = 0; pass < 2; ++pass)
            {
                const auto density = int(GetDpiForWindow(window));
                const auto fit = saved.Fit(work, density);
                if (!SetWindowPos(window, nullptr, fit.x, fit.y, fit.w, fit.h,
                    SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED))
                    throw std::runtime_error("Cannot position a floating panel");
                if (int(GetDpiForWindow(window)) == density)
                    break;
            }
        }

        void Present(HWND window, Canvas& canvas, int width, int height)
        {
            BITMAPINFO image{};
            image.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            image.bmiHeader.biWidth = width;
            image.bmiHeader.biHeight = -height;
            image.bmiHeader.biPlanes = 1;
            image.bmiHeader.biBitCount = 32;
            image.bmiHeader.biCompression = BI_RGB;
            const auto pixels = canvas.Pixels();
            if (const auto dc = GetDC(window))
            {
                SetDIBitsToDevice(dc, 0, 0, DWORD(width), DWORD(height), 0, 0, 0, UINT(height),
                    pixels.data(), &image, DIB_RGB_COLORS);
                ReleaseDC(window, dc);
            }
        }
    }

    bool Workspace::PanelsFocused() const
    {
        if (play && play->window && play->window->Focused())
            return true;
        return std::ranges::any_of(windows, [](const auto& panel) {
            return panel.window && panel.window->Focused();
        });
    }

    void Workspace::RememberWindows()
    {
        if (rebuildWindows)
            return;
        for (auto dock : FloatingDocks)
        {
            const auto handle = Native(windows[Index(dock)]);
            if (handle && layout.Count(dock) && !IsIconic(handle))
                layout.windows[Index(dock)] = ReadPlacement(handle);
        }
    }

    void Workspace::SyncWindows()
    {
        if (rebuildWindows)
        {
            windows = {};
            rebuildWindows = false;
        }
        for (auto dock : FloatingDocks)
        {
            auto& panel = windows[Index(dock)];
            if (!layout.Count(dock))
            {
                panel = {};
                continue;
            }
            if (graphOpen || assetView.id)
            {
                if (panel.window && IsWindowVisible(Native(panel)))
                    ShowWindow(Native(panel), SW_HIDE);
                continue;
            }
            try
            {
                if (!panel.window)
                {
                    panel.window = std::make_unique<App::Window>(L"Ace Editor", 320, 480, false);
                    const auto handle = Native(panel);
                    if (mainWindow)
                        SetWindowLongPtrW(handle, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(mainWindow));
                    SetWindowLongPtrW(handle, GWL_EXSTYLE, GetWindowLongPtrW(handle, GWL_EXSTYLE) | WS_EX_TOOLWINDOW);
                    SetWindowLongPtrW(handle, GWL_STYLE,
                        GetWindowLongPtrW(handle, GWL_STYLE) & ~(WS_MINIMIZEBOX | WS_MAXIMIZEBOX));
                    PositionWindow(handle, layout.windows[Index(dock)]);
                }
                const auto handle = Native(panel);
                if (!MonitorFromWindow(handle, MONITOR_DEFAULTTONULL))
                    PositionWindow(handle, ReadPlacement(handle));
                if (mainWindow && !IsWindowVisible(handle))
                    ShowWindow(handle, SW_SHOWNOACTIVATE);
            }
            catch (const std::exception& error)
            {
                layout.Return(dock);
                panel = {};
                Log(std::string("Re-docked panel. ") + error.what());
            }
        }
        RememberWindows();
    }

    void Workspace::DrawWindows()
    {
        const auto previous = cursor;
        for (auto dock : FloatingDocks)
        {
            auto& panel = windows[Index(dock)];
            if (!panel.window)
                continue;
            auto& window = *panel.window;
            const auto w = window.Width(), h = window.Height();
            if (w <= 0 || h <= 0)
                continue;
            const float scale = std::min({window.DpiScale(), float(w) / 204, float(h) / 205});
            if (!panel.canvas || panel.w != w || panel.h != h || panel.scale != scale)
            {
                panel.canvas = std::make_unique<Canvas>(w, h, scale);
                panel.w = w;
                panel.h = h;
                panel.scale = scale;
            }
            host = dock;
            cursor = dock == pointerHost ? previous : Point{-1, -1};
            DrawGroup(*panel.canvas, dock, {0, 0, int(float(w) / scale), int(float(h) / scale)});
            Present(Native(panel), *panel.canvas, w, h);
        }
        host = Dock::Main;
        cursor = previous;
    }

    void Workspace::PollWindows(Render::InputFrame& input)
    {
        pointerHost = Dock::Main;
        for (auto dock : FloatingDocks)
        {
            auto& panel = windows[Index(dock)];
            if (!panel.window)
                continue;
            if (!panel.window->Poll())
            {
                layout.Return(dock);
                panel = {};
                pressed.reset();
                typing.reset();
            }
            else if (!graphOpen && !assetView.id && panel.window->Focused())
            {
                input = Render::Sample(*panel.window, input.seconds);
                pointerHost = dock;
            }
        }
    }

    std::optional<Point> Workspace::PlacementCursor() const
    {
        if (!pressed || !pressed->PlacesActor() || Playing())
            return {};
        if (pointerHost == Dock::Main)
            return hasPointer ? std::optional{cursor} : std::nullopt;
        POINT screen{};
        if (!mainWindow || !GetCursorPos(&screen) || WindowFromPoint(screen) != mainWindow
            || !ScreenToClient(static_cast<HWND>(mainWindow), &screen))
            return {};
        return Point{int(float(screen.x) / dpi), int(float(screen.y) / dpi)};
    }

    Pane Workspace::PanelAt(Point point) const
    {
        if (Floating(pointerHost))
            return layout.Active(pointerHost);
        if (left.Has(point))
            return layout.Active(Dock::Left);
        if (right.Has(point))
            return layout.Active(Dock::Right);
        if (shelf.Has(point) && !layout.collapsed)
            return layout.Active(Dock::Shelf);
        return Pane::None;
    }

    // The mouse-up event belongs to the window which started capture, even
    // when the destination is on another display at another scale.
    Dock Workspace::Destination(Point& point) const
    {
        if (mainWindow)
        {
            const bool outer = Floating(pointerHost);
            const auto source = outer ? Native(windows[Index(pointerHost)]) : static_cast<HWND>(mainWindow);
            const float scale = outer ? windows[Index(pointerHost)].scale : dpi;
            POINT screen{std::lround(float(point.x) * scale), std::lround(float(point.y) * scale)};
            ClientToScreen(source, &screen);
            const auto under = WindowFromPoint(screen);
            for (auto dock : FloatingDocks)
                if (under && Native(windows[Index(dock)]) == under)
                    return dock;
            if (under != mainWindow)
            {
                point = {-1, -1};
                return Dock::Main;
            }
            ScreenToClient(static_cast<HWND>(mainWindow), &screen);
            point = {int(std::floor(float(screen.x) / dpi)), int(std::floor(float(screen.y) / dpi))};
        }
        else if (Floating(pointerHost))
            return pointerHost;
        if (left.Has(point) || (!left.w && point.x >= 0 && point.x < 32 && center.Has(point)))
            return Dock::Left;
        if (right.Has(point) || (!right.w && point.x >= width - 32 && center.Has(point)))
            return Dock::Right;
        if (shelf.Has(point))
            return Dock::Shelf;
        return Dock::Main;
    }

    void Workspace::Float(Pane pane, std::optional<Point> screen)
    {
        for (auto dock : FloatingDocks)
        {
            if (layout.Count(dock) && !(layout.Where(pane) == dock && layout.Count(dock) == 1))
                continue;
            const auto index = Index(dock);
            const int stagger = int(index) * 32;
            POINT p{120 + stagger, 140 + stagger};
            if (mainWindow)
                ClientToScreen(static_cast<HWND>(mainWindow), &p);
            if (screen)
                p = {screen->x - 90, screen->y - 14};
            const bool wide = pane == Pane::Content || pane == Pane::Output;
            auto& bounds = layout.windows[index];
            bounds = {{int(p.x), int(p.y), wide ? 680 : 340, wide ? 350 : 600}, 96};
            if (windows[index].window)
                PositionWindow(Native(windows[index]), bounds);
            layout.Move(pane, dock);
            return;
        }
    }

    void Workspace::DockDrop(Pane pane, Point point)
    {
        const auto origin = layout.Where(pane);
        const auto destination = Destination(point);
        if (destination == Dock::Main)
        {
            POINT screen{};
            if (mainWindow && GetCursorPos(&screen))
                Float(pane, Point{int(screen.x), int(screen.y)});
            else
                Float(pane);
        }
        else if (((origin == Dock::Left && destination == Dock::Right)
            || (origin == Dock::Right && destination == Dock::Left)) && point.y >= left.y + 43
            && layout.Count(origin) == 1 && layout.Count(destination) == 1)
            layout.SwapSides();
        else
            layout.Move(pane, destination);
    }
}
