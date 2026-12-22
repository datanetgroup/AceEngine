#pragma once

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Ace::App
{
    enum class Input { Key, Down, Up, Right, Wheel, Cancel, Text };
    struct Event
    {
        Input input;
        // Native Down events carry a click count. Only the second press of a double-click has value 2.
        int x{}, y{}, value{};
        bool shift{}, control{};
    };

    class Window
    {
    public:
        Window(const std::wstring& title, int width, int height, bool visible = true);
        ~Window();
        [[nodiscard]] void* Handle() const;
        [[nodiscard]] int Width() const;
        [[nodiscard]] int Height() const;
        bool Poll();
        bool CloseRequested() const;
        void CancelClose();
        void EnableFileDrops();
        std::vector<std::wstring> TakeDroppedFiles();
        // Events are valid through this frame only.
        [[nodiscard]] std::span<const Event> Events() const;
        [[nodiscard]] bool Held(char key) const;
        [[nodiscard]] bool Cursor(int& x, int& y) const;
        void SetSize(int width, int height);
        void Title(const std::wstring& title);
        [[nodiscard]] float DpiScale() const;
        [[nodiscard]] bool Focused() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
