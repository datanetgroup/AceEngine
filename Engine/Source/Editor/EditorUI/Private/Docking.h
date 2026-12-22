#pragma once

#include "Canvas.h"

#include <Viewport/Viewport.h>

#include <array>
#include <filesystem>

namespace Ace::Edit
{
    // Keep the original shelf values stable for version 1 layouts.
    enum class Shelf { Content, Output, Projects, Commands, Preferences, Package, Tools, Panel, Browser, Actors, Levels };
    enum class Pane { Scene, Details, Content, Output, None };
    enum class Dock { Left, Right, Shelf, First, Second, Third, Fourth, Main };
    inline constexpr std::array Panes{Pane::Scene, Pane::Details, Pane::Content, Pane::Output};
    inline constexpr std::array FloatingDocks{Dock::First, Dock::Second, Dock::Third, Dock::Fourth};

    constexpr bool Floating(Dock dock) { return dock >= Dock::First && dock < Dock::Main; }
    constexpr std::size_t Index(Dock dock) { return std::size_t(dock) - std::size_t(Dock::First); }
    constexpr Dock Home(Pane pane)
    {
        return pane == Pane::Scene ? Dock::Left : pane == Pane::Details ? Dock::Right : Dock::Shelf;
    }

    struct Placement
    {
        Rect frame{};
        int density = 96;
        Rect Fit(Rect work, int targetDensity) const;
    };

    struct Layout
    {
        int left = 230, right = 280, shelf = 202;
        bool collapsed{}, autosave = true, splitViews{}, surfaceSnap{};
        Shelf page = Shelf::Content;
        unsigned tab{};
        std::array<Placement, FloatingDocks.size()> windows{};

        Dock Where(Pane pane) const { return docks.at(std::size_t(pane)); }
        Pane Active(Dock dock) const;
        int Count(Dock dock) const;
        void Show(Pane pane);
        void ResumeShelf();
        void Move(Pane pane, Dock destination);
        void SwapSides();
        void Return(Dock dock);
        void Save(const std::filesystem::path& path, const std::array<Render::Viewport, 2>& views) const;
        void Restore(const std::filesystem::path& path, std::array<Render::Viewport, 2>& views);

    private:
        std::array<Dock, Panes.size()> docks{Dock::Left, Dock::Right, Dock::Shelf, Dock::Shelf};
        std::array<Pane, std::size_t(Dock::Main)> tabs{Pane::Scene, Pane::Details, Pane::Content,
            Pane::None, Pane::None, Pane::None, Pane::None};
    };
}
