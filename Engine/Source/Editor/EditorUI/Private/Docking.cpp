#include "Docking.h"

#include <AssetTools/Cook.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace fs = std::filesystem;

    Rect Placement::Fit(Rect work, int targetDensity) const
    {
        const auto extent = [&](int pixels, int minimum, int available) {
            const auto logical = std::max(double(minimum), double(pixels) * 96 / density);
            return std::min(available, int(std::lround(logical * targetDensity / 96)));
        };
        const auto w = extent(frame.w, 260, work.w);
        const auto h = extent(frame.h, 250, work.h);
        return {std::clamp(frame.x, work.x, work.x + work.w - w),
            std::clamp(frame.y, work.y, work.y + work.h - h), w, h};
    }

    Pane Layout::Active(Dock dock) const
    {
        if (dock == Dock::Shelf && page != Shelf::Content && page != Shelf::Output && page != Shelf::Panel)
            return Pane::None;
        return tabs.at(std::size_t(dock));
    }

    int Layout::Count(Dock dock) const
    {
        return int(std::ranges::count(docks, dock));
    }

    void Layout::Show(Pane pane)
    {
        const auto dock = Where(pane);
        tabs.at(std::size_t(dock)) = pane;
        if (dock == Dock::Shelf)
        {
            collapsed = false;
            page = pane == Pane::Content ? Shelf::Content : pane == Pane::Output ? Shelf::Output : Shelf::Panel;
        }
    }

    void Layout::ResumeShelf()
    {
        const auto pane = tabs[std::size_t(Dock::Shelf)];
        if (pane != Pane::None)
            Show(pane);
        else
            page = Shelf::Projects;
    }

    void Layout::Move(Pane pane, Dock destination)
    {
        const auto origin = Where(pane);
        if (origin != destination)
        {
            const auto wasActive = Active(origin) == pane;
            docks.at(std::size_t(pane)) = destination;
            auto& current = tabs.at(std::size_t(origin));
            if (current == pane)
            {
                const auto next = std::ranges::find(docks, origin);
                current = Pane(next - docks.begin());
                if (origin == Dock::Shelf && wasActive)
                {
                    if (current != Pane::None)
                        Show(current);
                    else
                    {
                        page = Shelf::Projects;
                        collapsed = true;
                    }
                }
            }
        }
        Show(pane);
    }

    void Layout::SwapSides()
    {
        for (auto& dock : docks)
        {
            if (dock == Dock::Left) dock = Dock::Right;
            else if (dock == Dock::Right) dock = Dock::Left;
        }
        std::swap(tabs[std::size_t(Dock::Left)], tabs[std::size_t(Dock::Right)]);
    }

    void Layout::Return(Dock dock)
    {
        for (auto pane : Panes)
            if (Where(pane) == dock)
                Move(pane, Home(pane));
    }

    void Layout::Save(const fs::path& path, const std::array<Render::Viewport, 2>& views) const
    {
        std::ostringstream data;
        data << "AceWorkspace 2 " << left << ' ' << right << ' ' << shelf << ' ' << collapsed
            << ' ' << autosave << ' ' << tab << ' ' << int(page) << '\n' << std::setprecision(9);
        for (const auto& v : views)
        {
            const auto& s = v.view.State();
            data << s.pivot.x << ' ' << s.pivot.y << ' ' << s.pivot.z << ' ' << s.yaw << ' ' << s.tilt
                << ' ' << s.distance << ' ' << s.span << ' ' << int(s.projection)
                << ' ' << v.options.grid << ' ' << v.options.shadows << ' ' << v.gizmo.local << ' ' << v.gizmo.snapping << '\n';
        }
        for (auto dock : docks)
            data << int(dock) << ' ';
        for (auto pane : tabs)
            data << int(pane) << ' ';
        data << '\n';
        for (const auto& [r, density] : windows)
            data << r.x << ' ' << r.y << ' ' << r.w << ' ' << r.h << ' ' << density << '\n';
        data << splitViews << ' ' << surfaceSnap << '\n';
        for (const auto& v : views)
            data << v.flySpeed << ' ' << v.options.unlit << ' ' << v.options.worldNormals << ' '
                << v.options.wireframe << ' ' << v.options.bounds << '\n';
        const auto bytes = data.str();
        AssetTools::Publish(path, Assets::Bytes(bytes.begin(), bytes.end()));
    }

    void Layout::Restore(const fs::path& path, std::array<Render::Viewport, 2>& views)
    {
        if (!fs::exists(path))
            return;
        std::ifstream input(path);
        std::string magic;
        int version{}, panel{};
        Layout draft;
        auto cameras = views;
        bool swapped{};
        if (!(input >> magic >> version >> draft.left >> draft.right >> draft.shelf) || magic != "AceWorkspace"
            || (version != 1 && version != 2) || (version == 1 && !(input >> swapped))
            || !(input >> draft.collapsed >> draft.autosave >> draft.tab >> panel)
            || draft.tab > 1 || panel < 0 || panel > int(version == 1 ? Shelf::Tools : Shelf::Levels) || draft.left < 164 || draft.right < 164
            || draft.left > 1600 || draft.right > 1600 || draft.shelf < 125 || draft.shelf > 1200)
            throw std::invalid_argument("Invalid workspace settings");
        draft.page = Shelf(panel);
        for (auto& v : cameras)
        {
            auto s = v.view.State();
            int projection{};
            if (!(input >> s.pivot.x >> s.pivot.y >> s.pivot.z >> s.yaw >> s.tilt >> s.distance >> s.span >> projection
                >> v.options.grid >> v.options.shadows >> v.gizmo.local >> v.gizmo.snapping)
                || projection < 0 || projection > 1)
                throw std::invalid_argument("Invalid saved view");
            s.projection = Render::Projection(projection);
            v.view.Set(s);
        }
        if (version == 1)
        {
            if (swapped)
                draft.SwapSides();
            if (draft.page == Shelf::Output)
                draft.tabs[std::size_t(Dock::Shelf)] = Pane::Output;
        }
        else
        {
            int value{};
            for (auto& dock : draft.docks)
            {
                if (!(input >> value) || value < 0 || value >= int(Dock::Main))
                    throw std::invalid_argument("Invalid dock location");
                dock = Dock(value);
            }
            for (std::size_t i = 0; i < draft.tabs.size(); ++i)
            {
                if (!(input >> value) || value < 0 || value > int(Pane::None)
                    || (Pane(value) == Pane::None ? draft.Count(Dock(i)) != 0 : draft.Where(Pane(value)) != Dock(i)))
                    throw std::invalid_argument("Invalid dock group");
                draft.tabs[i] = Pane(value);
            }
            const auto selected = draft.Active(Dock::Shelf);
            if ((draft.page == Shelf::Content && selected != Pane::Content)
                || (draft.page == Shelf::Output && selected != Pane::Output)
                || (draft.page == Shelf::Panel && selected != Pane::Scene && selected != Pane::Details))
                throw std::invalid_argument("Invalid shelf tab");
            for (auto& [r, density] : draft.windows)
                if (!(input >> r.x >> r.y >> r.w >> r.h >> density) || density < 48 || density > 960
                    || r.x < -1000000 || r.x > 1000000 || r.y < -1000000 || r.y > 1000000
                    || r.w < 0 || r.w > 65536 || r.h < 0 || r.h > 65536)
                    throw std::invalid_argument("Invalid floating window placement");
            if (!(input >> draft.splitViews >> draft.surfaceSnap))
                throw std::invalid_argument("Missing viewport layout");
            for (auto& v : cameras)
                if (!(input >> v.flySpeed >> v.options.unlit >> v.options.worldNormals
                    >> v.options.wireframe >> v.options.bounds) || !(v.flySpeed >= .1f && v.flySpeed <= 100.f))
                    throw std::invalid_argument("Invalid viewport preferences");
        }
        if (!(input >> std::ws).eof())
            throw std::invalid_argument("Unexpected workspace settings");
        views = std::move(cameras);
        *this = draft;
    }
}
