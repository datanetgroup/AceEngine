#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <Application/Window.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

#include <stdexcept>
#include <vector>

namespace Ace::App
{
    struct Window::Impl
    {
        HWND handle{};
        int width{}, height{};
        bool closing{};
        std::vector<Event> events, pending;
        std::vector<std::wstring> files;
        std::exception_ptr failure;

        static LRESULT CALLBACK Procedure(HWND hwnd, UINT message, WPARAM w, LPARAM l) noexcept
        {
            if (message == WM_NCCREATE)
            {
                auto* create = reinterpret_cast<CREATESTRUCTW*>(l);
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
            }
            auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (!self)
                return DefWindowProcW(hwnd, message, w, l);
            try
            {
                const auto send = [&](Input input, int value = 0) {
                    self->pending.push_back({input, GET_X_LPARAM(l), GET_Y_LPARAM(l), value,
                        GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_CONTROL) < 0});
                };
                switch (message)
                {
                case WM_DROPFILES:
                {
                    const auto drop = reinterpret_cast<HDROP>(w);
                    const std::unique_ptr<std::remove_pointer_t<HDROP>, decltype(&DragFinish)> release(drop, DragFinish);
                    const auto count = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
                    for (UINT i = 0; i < count; ++i)
                    {
                        const auto size = DragQueryFileW(drop, i, nullptr, 0);
                        std::wstring name(size + 1, L'\0');
                        if (size && DragQueryFileW(drop, i, name.data(), size + 1) == size)
                        {
                            name.resize(size);
                            self->files.push_back(std::move(name));
                        }
                    }
                    return 0;
                }
                case WM_CLOSE:
                    self->closing = true;
                    return 0;
                case WM_ERASEBKGND:
                    return 1;
                case WM_DPICHANGED:
                {
                    const auto* area = reinterpret_cast<const RECT*>(l);
                    SetWindowPos(hwnd, nullptr, area->left, area->top, area->right - area->left,
                        area->bottom - area->top, SWP_NOZORDER | SWP_NOACTIVATE);
                    return 0;
                }
                case WM_SIZE:
                    self->width = w == SIZE_MINIMIZED ? 0 : LOWORD(l);
                    self->height = w == SIZE_MINIMIZED ? 0 : HIWORD(l);
                    return 0;
                case WM_CHAR:
                    if (w >= 32 && w != 127)
                        send(Input::Text, static_cast<int>(w));
                    return 0;
                case WM_SYSKEYDOWN:
                    if (w != VK_F10 || (l & (1 << 29)))
                        break;
                    [[fallthrough]];
                case WM_KEYDOWN:
                    if (!(l & (1 << 30)))
                        send(Input::Key, static_cast<int>(w));
                    return 0;
                case WM_LBUTTONDOWN:
                case WM_LBUTTONDBLCLK:
                    SetCapture(hwnd);
                    send(Input::Down, message == WM_LBUTTONDBLCLK ? 2 : 1);
                    return 0;
                case WM_LBUTTONUP:
                    send(Input::Up);
                    ReleaseCapture();
                    return 0;
                case WM_RBUTTONDOWN:
                    send(Input::Right);
                    return 0;
                case WM_MOUSEWHEEL:
                {
                    POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                    ScreenToClient(hwnd, &point);
                    self->pending.push_back({Input::Wheel, int(point.x), int(point.y), GET_WHEEL_DELTA_WPARAM(w),
                        GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_CONTROL) < 0});
                    return 0;
                }
                case WM_KILLFOCUS:
                case WM_CAPTURECHANGED:
                    send(Input::Cancel);
                    return 0;
                }
            }
            catch (...)
            {
                self->failure = std::current_exception();
            }
            return DefWindowProcW(hwnd, message, w, l);
        }

        ~Impl()
        {
            if (handle)
                DestroyWindow(handle);
        }
    };

    Window::Window(const std::wstring& title, int width, int height, bool visible)
        : impl(std::make_unique<Impl>())
    {
        // Leave an existing host DPI policy in place if Windows already set one.
        [[maybe_unused]] static const auto aware = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        const auto instance = GetModuleHandleW(nullptr);
        WNDCLASSW type{};
        type.hInstance = instance;
        type.style = CS_DBLCLKS;
        type.lpszClassName = L"AceViewport";
        type.lpfnWndProc = Impl::Procedure;
        type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        if (!RegisterClassW(&type) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Window registration failed");
        impl->handle = CreateWindowExW(0, type.lpszClassName, title.c_str(), WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, width, height, nullptr, nullptr, instance, impl.get());
        if (!impl->handle)
            throw std::runtime_error("Window creation failed");
        SetSize(width, height);
        if (visible)
            ShowWindow(impl->handle, SW_SHOW);
    }

    Window::~Window() = default;
    void* Window::Handle() const { return impl->handle; }
    int Window::Width() const { return impl->width; }
    int Window::Height() const { return impl->height; }

    bool Window::Poll()
    {
        impl->events.clear();
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
                return false;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (impl->failure)
            std::rethrow_exception(impl->failure);
        // A sibling window may have pumped the thread's queue first.
        impl->events.swap(impl->pending);
        return !impl->closing;
    }

    bool Window::CloseRequested() const { return impl->closing; }
    void Window::CancelClose() { impl->closing = false; }
    void Window::EnableFileDrops() { DragAcceptFiles(impl->handle, TRUE); }

    std::vector<std::wstring> Window::TakeDroppedFiles()
    {
        std::vector<std::wstring> files;
        files.swap(impl->files);
        return files;
    }

    std::span<const Event> Window::Events() const { return impl->events; }

    bool Window::Focused() const { return GetForegroundWindow() == impl->handle; }

    float Window::DpiScale() const { return float(GetDpiForWindow(impl->handle)) / 96.f; }

    void Window::Title(const std::wstring& title)
    {
        if (!SetWindowTextW(impl->handle, title.c_str()))
            throw std::runtime_error("Window title update failed");
    }

    bool Window::Held(char key) const
    {
        return Focused() && GetKeyState(key) < 0;
    }

    bool Window::Cursor(int& x, int& y) const
    {
        POINT p{};
        if (!GetCursorPos(&p) || !ScreenToClient(impl->handle, &p))
            return false;
        x = p.x;
        y = p.y;
        return Focused() && x >= 0 && y >= 0 && x < Width() && y < Height();
    }

    void Window::SetSize(int width, int height)
    {
        RECT rect{0, 0, width, height};
        if (!AdjustWindowRectExForDpi(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(impl->handle))
            || !SetWindowPos(impl->handle, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE))
            throw std::runtime_error("Window resize failed");
    }
}
