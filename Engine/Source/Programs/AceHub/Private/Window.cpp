#include "Window.h"

#include <algorithm>
#include <cmath>
#include <dwmapi.h>
#include <shellapi.h>
#include <stdexcept>
#include <windowsx.h>

namespace Ace::Hub
{
    namespace
    {
        constexpr wchar_t WindowClass[] = L"AceHubWindow";
        constexpr int MinWidth = 940, MinHeight = 620;

        int Pixel(int value, float scale)
        {
            return static_cast<int>(std::lround(static_cast<float>(value) * scale));
        }

        int Logical(int value, float scale)
        {
            return static_cast<int>(static_cast<float>(value) / scale);
        }
    }

    Window::Window(const fs::path& home, const fs::path& executable, const fs::path& defaultFolder)
    {
        library.Load(home, executable, defaultFolder);
        Refresh();
        WNDCLASSW type{};
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = WindowClass;
        type.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.lpfnWndProc = Dispatch;
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Unable to register the Hub window.");
        scale = static_cast<float>(GetDpiForSystem()) / 96.f;
        RECT desktop{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &desktop, 0);
        const int w = (std::min)(Pixel(1160, scale), static_cast<int>(desktop.right - desktop.left));
        const int h = (std::min)(Pixel(772, scale), static_cast<int>(desktop.bottom - desktop.top));
        handle = CreateWindowExW(0, WindowClass, L"Ace Hub", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
            desktop.left + (desktop.right - desktop.left - w) / 2, desktop.top + (desktop.bottom - desktop.top - h) / 2,
            w, h, nullptr, nullptr, type.hInstance, this);
        if (!handle)
            throw std::runtime_error("Could not create Ace Hub.");
        scale = static_cast<float>(GetDpiForWindow(handle)) / 96.f;
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(handle, 20, &dark, sizeof(dark));
        DragAcceptFiles(handle, TRUE);
        fieldBrush = CreateSolidBrush(RGB(16, 20, 25));
        for (size_t i = 0; i < 3; ++i)
        {
            const DWORD flags = i == 2 ? ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL : ES_AUTOHSCROLL;
            inputs[i] = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_LEFT | flags,
                0, 0, 1, 1, handle, nullptr, type.hInstance, nullptr);
            if (!inputs[i])
                throw std::runtime_error("Cannot initialize the Hub text controls.");
            SendMessageW(inputs[i], EM_SETLIMITTEXT, i == 2 ? 512 * 1024 : i == 1 ? 32767 : 80, 0);
        }
        ScaleFonts();
    }

    Window::~Window()
    {
        transfer.cancelled = true;
        if (handle && IsWindow(handle))
            DestroyWindow(handle);
        DeleteObject(font);
        DeleteObject(mono);
        DeleteObject(fieldBrush);
    }

    void Window::ScaleFonts()
    {
        const auto make = [&](int size, const wchar_t* name) {
            return CreateFontW(-Pixel(size, scale), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, name);
        };
        auto oldFont = font, oldMono = mono;
        font = make(15, L"Segoe UI");
        mono = make(14, L"Consolas");
        for (size_t i = 0; i < 3; ++i)
            SendMessageW(inputs[i], WM_SETFONT, reinterpret_cast<WPARAM>(i == 2 ? mono : font), FALSE);
        if (oldFont)
            DeleteObject(oldFont);
        if (oldMono)
            DeleteObject(oldMono);
    }

    void Window::Redraw()
    {
        InvalidateRect(handle, nullptr, FALSE);
    }

    void Window::Notify(const std::wstring& message, bool failure)
    {
        notice = message;
        problem = failure;
        Redraw();
    }

    std::wstring Window::Input(size_t index) const
    {
        const int count = GetWindowTextLengthW(inputs[index]);
        std::wstring text(static_cast<size_t>(count + 1), L'\0');
        const auto copied = GetWindowTextW(inputs[index], text.data(), count + 1);
        text.resize(static_cast<size_t>(copied));
        return text;
    }

    void Window::UpdateInputs()
    {
        for (size_t i = 0; i < 3; ++i)
        {
            const auto field = fields[i];
            if (field.w > 0)
            {
                const int x = Pixel(field.x, scale), y = Pixel(field.y, scale);
                const int w = Pixel(field.w, scale), h = Pixel(field.h, scale);
                RECT current{};
                GetWindowRect(inputs[i], &current);
                MapWindowPoints(nullptr, handle, reinterpret_cast<POINT*>(&current), 2);
                if (current.left != x || current.top != y || current.right - x != w || current.bottom - y != h)
                    MoveWindow(inputs[i], x, y, w, h, TRUE);
            }
            const bool visible = (GetWindowLongPtrW(inputs[i], GWL_STYLE) & WS_VISIBLE) != 0;
            if (visible != (field.w > 0))
                ShowWindow(inputs[i], field.w > 0 ? SW_SHOWNA : SW_HIDE);
        }
    }

    void Window::Paint(HDC target, const fs::path& capture)
    {
        RECT client{};
        GetClientRect(handle, &client);
        if (client.right < 1 || client.bottom < 1 || !inputs[2])
            return;
        width = Logical(client.right, scale);
        height = Logical(client.bottom, scale);
        Canvas c(client.right, client.bottom, scale);
        Draw(c);
        UpdateInputs();
        if (!capture.empty())
        {
            for (size_t i = 0; i < 3; ++i)
                if (fields[i].w > 0)
                    c.PrintControl(inputs[i], handle);
            c.Save(capture);
        }
        else
            c.Present(target);
    }

    Control Window::Hit(int x, int y) const
    {
        for (const auto& z : zones)
            if (z.area.Contains(Logical(x, scale), Logical(y, scale)))
                return z.control;
        return {};
    }

    bool Window::Key(UINT key, bool input)
    {
        if (key == VK_TAB && !zones.empty())
        {
            const auto current = std::ranges::find(zones, focus, &Zone::control);
            const auto count = static_cast<int>(zones.size());
            const bool reverse = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            const int pos = current != zones.end() ? static_cast<int>(current - zones.begin()) : reverse ? 0 : -1;
            focus = zones[static_cast<size_t>((pos + (reverse ? -1 : 1) + count) % count)].control;
            SetFocus(focus.command == Command::Edit ? inputs[focus.index] : handle);
            Redraw();
            return true;
        }
        if (input && key == 'A' && (GetKeyState(VK_CONTROL) & 0x8000))
        {
            SendMessageW(GetFocus(), EM_SETSEL, 0, -1);
            return true;
        }
        if (runner.Busy())
            return false;
        if (key == VK_ESCAPE)
        {
            Go(Page::Projects);
            return true;
        }
        if ((key == 'N' || key == 'O') && (GetKeyState(VK_CONTROL) & 0x8000))
        {
            if (key == 'O' || !library.engines.empty())
                Invoke({key == 'O' ? Command::Browse : Command::New});
            return true;
        }
        if (key == VK_RETURN || (!input && key == VK_SPACE))
        {
            if (!input && focus.command != Command::None && focus.command != Command::Select)
                Invoke(focus);
            else if (page == Page::Create)
                Invoke({Command::Create});
            else if (page == Page::Plugins && input)
                Invoke({Command::AddPlugin});
            else if (page == Page::Projects && !tiles.empty())
                Invoke({Command::Open});
            return true;
        }
        if (page == Page::Projects && !tiles.empty() && (key == VK_UP || key == VK_DOWN))
        {
            if (key == VK_UP && selected)
                --selected;
            if (key == VK_DOWN && selected + 1 < tiles.size())
                ++selected;
            if (selected < first)
                first = selected;
            else if (selected >= first + shown && shown)
                first = selected - shown + 1;
            focus = {Command::Select, selected};
            Invoke(focus);
            return true;
        }
        return false;
    }

    int Window::Show(int show, const fs::path& project, bool available)
    {
        if (available)
            Go(Page::Available);
        else if (!project.empty())
        {
            try { Import(project); }
            catch (const std::exception& e) { Notify(Display(e.what()), true); }
        }
        ShowWindow(handle, show);
        UpdateWindow(handle);
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
        {
            try
            {
                if (message.message == WM_KEYDOWN && Key(static_cast<UINT>(message.wParam), message.hwnd != handle))
                    continue;
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            catch (const std::exception& e) { Notify(Display(e.what()), true); }
        }
        return static_cast<int>(message.wParam);
    }

    LRESULT CALLBACK Window::Dispatch(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (message == WM_NCCREATE)
        {
            self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            self->handle = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self)
            return DefWindowProcW(hwnd, message, wParam, lParam);
        try { return self->Handle(message, wParam, lParam); }
        catch (const std::exception& e)
        {
            self->Notify(Display(e.what()), true);
            return 0;
        }
    }

    LRESULT Window::Handle(UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_GETMINMAXINFO:
        {
            RECT rect{0, 0, Pixel(MinWidth, scale), Pixel(MinHeight, scale)};
            AdjustWindowRectExForDpi(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(handle));
            auto& data = *reinterpret_cast<MINMAXINFO*>(lParam);
            data.ptMinTrackSize = {rect.right - rect.left, rect.bottom - rect.top};
            return 0;
        }
        case WM_DPICHANGED:
        {
            scale = static_cast<float>(HIWORD(wParam)) / 96.f;
            const auto& rect = *reinterpret_cast<RECT*>(lParam);
            ScaleFonts();
            SetWindowPos(handle, nullptr, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                SWP_NOZORDER | SWP_NOACTIVATE);
            Redraw();
            return 0;
        }
        case WM_PAINT:
        {
            PAINTSTRUCT state{};
            const auto target = BeginPaint(handle, &state);
            try { Paint(target); }
            catch (...) { EndPaint(handle, &state); throw; }
            EndPaint(handle, &state);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_ACTIVATEAPP:
            if (wParam && inputs[2] && page == Page::Projects && !runner.Busy())
            {
                Refresh();
                Redraw();
            }
            break;
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(wParam), RGB(240, 244, 248));
            SetBkColor(reinterpret_cast<HDC>(wParam), RGB(16, 20, 25));
            return reinterpret_cast<LRESULT>(fieldBrush);
        case WM_COMMAND:
            if (HIWORD(wParam) == EN_SETFOCUS)
                for (size_t i = 0; i < 3; ++i)
                    if (reinterpret_cast<HWND>(lParam) == inputs[i])
                        focus = {Command::Edit, i};
            if (HIWORD(wParam) == EN_CHANGE || HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS)
                Redraw();
            return 0;
        case WM_MOUSEMOVE:
        {
            const auto hit = Hit(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (hit != hover)
            {
                hover = hit;
                TRACKMOUSEEVENT tracking{sizeof(tracking), TME_LEAVE, handle, 0};
                TrackMouseEvent(&tracking);
                Redraw();
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            hover = {};
            Redraw();
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && hover.command != Command::None)
            {
                SetCursor(LoadCursorW(nullptr, hover.command == Command::Edit ? IDC_IBEAM : IDC_HAND));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN:
            SetFocus(handle);
            SetCapture(handle);
            focus = {};
            pressed = Hit(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            Redraw();
            return 0;
        case WM_LBUTTONUP:
        {
            const auto hit = Hit(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            const auto start = pressed;
            pressed = {};
            if (GetCapture() == handle)
                ReleaseCapture();
            if (start == hit && hit.command != Command::None)
                Invoke(hit);
            return 0;
        }
        case WM_LBUTTONDBLCLK:
        {
            const auto hit = Hit(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (hit.command == Command::Select && hit.index == selected)
                Invoke({Command::Open});
            return 0;
        }
        case WM_CAPTURECHANGED:
            pressed = {};
            return 0;
        case WM_MOUSEWHEEL:
            Scroll(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1);
            return 0;
        case WM_DROPFILES:
        {
            const auto drop = reinterpret_cast<HDROP>(wParam);
            const auto count = DragQueryFileW(drop, 0, nullptr, 0);
            std::wstring name(static_cast<size_t>(count + 1), L'\0');
            DragQueryFileW(drop, 0, name.data(), count + 1);
            DragFinish(drop);
            name.resize(count);
            Import(name);
            return 0;
        }
        case WM_TIMER:
            if (wParam == 2)
                PollRelease();
            else
                Poll();
            return 0;
        case WM_CLOSE:
            if (runner.Busy())
                closeAfter = Confirm(L"AceBuild is running. Close Ace Hub after the operation finishes?");
            else
            {
                transfer.cancelled = true;
                DestroyWindow(handle);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default: break;
        }
        return DefWindowProcW(handle, message, wParam, lParam);
    }
}
