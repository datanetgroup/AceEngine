#include "Workspace.h"
#include "PanelStyle.h"

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::CompareMesh(Action action, Id value)
    {
        auto& view = assetView;
        if (!view.Mesh() || view.id != browser.selected)
            return;
        if (action == Action::AssetOverlay)
        {
            view.overlay = !view.overlay;
            view.Invalidate();
            return;
        }

        const auto& library = browser.library;
        const auto& entry = library.At(view.id);
        auto lods = entry.lods;
        auto proxy = entry.proxy;
        auto level = view.lodIndex;
        auto page = view.page;
        const bool edit = action == Action::AssetAttach || action == Action::AssetDetach;
        if (action == Action::AssetCompare)
        {
            page = value == 1 ? AssetView::Page::Lods : value == 2 ? AssetView::Page::Collision : AssetView::Page::Materials;
            level = page == AssetView::Page::Lods && !lods.empty() ? 1u : 0u;
        }
        else if (action == Action::AssetLevel && value <= lods.size())
            level = std::size_t(value);
        else if (edit && page == AssetView::Page::Collision)
            proxy = action == Action::AssetAttach ? value : 0;
        else if (edit && page == AssetView::Page::Lods)
        {
            if (action == Action::AssetAttach)
            {
                lods.push_back(value);
                level = lods.size();
            }
            else if (level && level <= lods.size())
            {
                lods.erase(lods.begin() + static_cast<std::ptrdiff_t>(level - 1));
                level = std::min(level, lods.size());
            }
        }
        else
            return;

        const auto linked = page == AssetView::Page::Collision ? proxy : level ? lods.at(level - 1) : 0;
        Assets::Model comparison;
        if (linked)
        {
            auto result = library.Build(folder / "Cache/Assets", std::set<Id>{linked});
            if (result.package.models.size() != 1 || result.package.models.front().id != linked)
                throw std::invalid_argument("Select a project mesh");
            comparison = std::move(result.package.models.front());
        }
        if (edit)
        {
            auto draft = library;
            draft.SetPreviews(view.id, std::move(lods), proxy);
            CommitAsset(std::move(draft), view.id, false);
            Log("Mesh comparison saved in the project asset library");
        }
        if (page != view.page)
        {
            view.filter.clear();
            view.scroll = 0;
            if (view.UV())
                view.mode = 0;
        }
        view.page = page;
        view.lodIndex = level;
        view.SetComparison(std::move(comparison));
    }

    void Workspace::DrawComparison(Canvas& c, Rect panel)
    {
        auto& view = assetView;
        const auto& library = browser.library;
        const auto& entry = library.At(view.id);
        const auto lod = view.page == AssetView::Page::Lods;
        const auto linked = view.comparison.id;
        const auto x = panel.x, y = panel.y, w = panel.w;
        AssetButton(c, {x, y, 92, 28}, Action::AssetCompare, 0, "< Mesh", "Return to geometry and material slots");
        AssetButton(c, {x + 98, y, 92, 28}, Action::AssetCompare, 1, "LODs", "Compare lower detail meshes", lod);
        AssetButton(c, {x + 196, y, w - 196, 28}, Action::AssetCompare, 2, "Collision",
            "Compare a collision proxy", !lod);
        c.Text({x, y + 44, w, 24}, lod ? "LEVELS OF DETAIL" : "COLLISION PROXY", Mint, 12, true);
        c.Text({x, y + 73, w, 22}, "Base     " + AssetsUI::DisplayPath(entry.path), Subtle, 12);
        c.Text({x, y + 99, w, 24}, linked ? AssetsUI::DisplayPath(library.At(linked).path) : lod ? "LOD 0    /    Base geometry" : "No proxy assigned",
            linked ? Orange : Text, 14, true);
        const auto count = linked ? view.comparisonTriangles : view.triangles;
        c.Text({x, y + 128, w, 22}, std::to_string(count) + " triangles    /    " +
            Decimal(100. * double(count) / double(view.triangles), 1) + "% of base", Subtle, 12);
        if (lod)
        {
            AssetButton(c, {x, y + 167, 38, 28}, Action::AssetLevel, view.lodIndex ? view.lodIndex - 1 : 0, "<",
                "Show the preceding detail level", false, view.lodIndex > 0);
            c.Text({x + 44, y + 167, 94, 28}, "LOD " + std::to_string(view.lodIndex), Text, 13, true, Align::Center);
            AssetButton(c, {x + 144, y + 167, 38, 28}, Action::AssetLevel, view.lodIndex + 1, ">",
                "Show the next detail level", false, view.lodIndex < entry.lods.size());
        }
        else
        {
            const bool available = linked && count <= AssetView::OverlayLimit;
            AssetButton(c, {x, y + 167, 182, 28}, Action::AssetOverlay, 0,
                available && view.overlay ? "Overlay on base" : "Proxy alone",
                "Switch between the proxy alone and a wire overlay on the base mesh", view.overlay, available);
        }
        AssetButton(c, {x + 190, y + 167, w - 190, 28}, Action::AssetDetach, 0, "Remove link",
            "Remove the preview link and keep the mesh", false, linked != 0);
        c.Text({x, y + 211, w, 23}, "Preview links are saved in the editor.", Subtle, 12);
        const auto hint = lod ? "The game uses the full mesh." : linked && count > AssetView::OverlayLimit
            ? "Wire overlay supports up to 100,000 triangles." : "This overlay does not enable physics.";
        c.Text({x, y + 234, w, 23}, hint, Subtle, 12);
        Rule(c, x, y + 273, w);
        c.Text({x, y + 285, w, 24}, lod ? "Add the next LOD" : "Choose a proxy", Text, 13, true);
        InputBox(c, {x, y + 318, w, 28}, Action::AssetQuery, view.filter.empty() ? "Filter project meshes" : view.filter, 0, true);
        view.choices = {x, y + 359, w, panel.h - 359};
        auto matches = library.Find("", "type:mesh " + view.filter);
        std::erase_if(matches, [&](Id id) {
            return id == view.id || (lod ? std::ranges::find(entry.lods, id) != entry.lods.end() : entry.proxy == id);
        });
        const int shown = std::max(1, view.choices.h / 49);
        view.scroll = std::clamp(view.scroll, 0, std::max(0, int(matches.size()) - shown));
        if (matches.empty())
            c.Text({x, view.choices.y, w, 32}, "No other matching meshes", Dim, 12);
        for (int i = 0; i < shown && i + view.scroll < int(matches.size()); ++i)
        {
            const auto id = matches.at(std::size_t(i + view.scroll));
            const Rect row{x, view.choices.y + i * 49, w - 10, 44};
            c.Fill(row, row.Has(cursor) ? Edge : Tile, 5);
            c.Picture({x + 4, row.y + 4, 54, 36}, ModelImage(id, true));
            c.Text({x + 68, row.y, w - 90, 44}, AssetsUI::DisplayPath(library.At(id).path), Text, 12);
            Zone(row, Action::AssetAttach, "Link " + library.At(id).path + " for editor comparison", id);
        }
        Scrollbar(c, view.choices, view.scroll, shown, int(matches.size()));
    }
}
