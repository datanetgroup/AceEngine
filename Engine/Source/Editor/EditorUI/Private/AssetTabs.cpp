#include "Workspace.h"
#include "PanelStyle.h"

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::LeaveAsset()
    {
        if (assetView.id)
        {
            const auto tab = std::ranges::find(browser.tabs, assetView.id, &AssetTab::id);
            if (tab != browser.tabs.end())
                tab->state = assetView;
            assetView = {};
        }
    }

    void Workspace::OpenAsset(Id id)
    {
        if (!id || !browser.library.Entries().contains(id))
            throw std::invalid_argument("Select a project mesh or texture");
        if (assetView.id == id)
            return;

        // Only the active tab retains a decoded image, geometry and preview render target.
        AssetView next;
        const auto tab = std::ranges::find(browser.tabs, id, &AssetTab::id);
        if (tab != browser.tabs.end())
            static_cast<AssetViewState&>(next) = tab->state;
        const auto& entry = browser.library.At(id);
        std::set<Id> roots{id};
        if (const auto linked = next.Companion(entry))
            roots.insert(linked);
        auto result = browser.library.Build(folder / "Cache/Assets", roots);
        next.Load(entry, result.package);
        if (tab == browser.tabs.end())
            browser.tabs.emplace_back().id = id;
        LeaveAsset();
        InspectAsset(id);
        assetView = std::move(next);
        canvasFocus = false;
        noticeUntil = {};
    }

    void Workspace::CloseAsset(Id id)
    {
        auto& tabs = browser.tabs;
        const auto tab = std::ranges::find(tabs, id, &AssetTab::id);
        if (tab == tabs.end())
            return;
        if (assetView.id == id)
        {
            if (tabs.size() == 1)
                LeaveAsset();
            else
                OpenAsset((tab + 1 == tabs.end() ? tab - 1 : tab + 1)->id);
        }
        tabs.erase(tab);
    }

    void Workspace::CommitAsset(AssetTools::Content draft, Id id, bool rebuild)
    {
        auto before = browser.library.At(id);
        const auto& changed = draft.At(id);
        const bool different = before.recipe != changed.recipe || before.lods != changed.lods || before.proxy != changed.proxy;
        SaveLibrary(std::move(draft), id, rebuild);
        if (!different)
            return;
        const auto tab = std::ranges::find(browser.tabs, id, &AssetTab::id);
        if (tab != browser.tabs.end())
        {
            if (tab->undo.size() >= 32)
                tab->undo.pop_front();
            tab->undo.push_back(std::move(before));
            tab->redo.clear();
        }
    }

    void Workspace::RestoreAsset(bool redo)
    {
        const auto id = assetView.id;
        const auto tab = std::ranges::find(browser.tabs, id, &AssetTab::id);
        if (tab == browser.tabs.end())
            return;
        auto& from = redo ? tab->redo : tab->undo;
        auto& to = redo ? tab->undo : tab->redo;
        if (from.empty())
        {
            Log(redo ? "No asset edit to redo" : "No asset edit to undo");
            return;
        }

        // Reapply just this asset. Other tabs and changes to paths or collections stay intact.
        auto current = browser.library.At(id);
        auto draft = browser.library;
        draft.RestoreRevision(from.back());
        SaveLibrary(std::move(draft), id, true);
        to.push_back(std::move(current));
        from.pop_back();
        Log(std::string(redo ? "Redid" : "Undid") + " an edit to " + browser.library.At(id).path);
    }

    void Workspace::CheckAsset(bool save)
    {
        const auto id = assetView.id;
        auto roots = browser.library.Uses(id);
        roots.insert(id);
        browser.library.Build(folder / "Cache/Assets", roots);
        if (save)
            browser.library.Save();
        Log(std::string(save ? "Saved and validated " : "Validated ") + browser.library.At(id).path +
            " and its linked sources");
    }

    void Workspace::DrawAssetTabs(Canvas& c)
    {
        const auto& tabs = browser.tabs;
        const auto current = std::ranges::find(tabs, assetView.id, &AssetTab::id);
        if (current == tabs.end())
            return;
        const int position = int(current - tabs.begin()), count = int(tabs.size());
        const int end = width - 398;
        const int capacity = std::max(1, (end - 196) / 180);
        const int shown = std::min(capacity, count);
        const int first = std::clamp(position - shown / 2, 0, count - shown);
        const int x = count > shown ? 164 : 136;
        const int step = std::min(260, (end - x - (count > shown ? 32 : 4)) / shown);
        if (count > shown)
        {
            AssetButton(c, {128, 14, 30, 30}, Action::SelectAssetTab,
                tabs[std::size_t((position + count - 1) % count)].id, "<", "Previous asset");
            AssetButton(c, {end - 32, 14, 30, 30}, Action::SelectAssetTab,
                tabs[std::size_t((position + 1) % count)].id, ">", "Next asset");
        }
        for (int i = 0; i < shown; ++i)
        {
            const auto id = tabs[std::size_t(first + i)].id;
            const auto& entry = browser.library.At(id);
            const auto mesh = entry.recipe.kind == AssetTools::Kind::Model;
            const bool active = id == assetView.id;
            const Rect rect{x + step * i, 6, step - 5, 47};
            if (active || rect.Has(cursor))
                c.Fill(rect, active ? Paper : Tile, 5);
            if (active)
                c.Fill({rect.x + 7, rect.y + rect.h - 2, rect.w - 14, 2}, mesh ? Mint : Orange);
            c.Mark(mesh ? Icon::Cube : Icon::Grid, {rect.x + 4, rect.y + 9, 29, 29}, mesh ? Mint : Orange);
            const auto file = AssetsUI::DisplayPath(entry.path.substr(entry.path.rfind('/') + 1));
            c.Text({rect.x + 38, rect.y + 1, rect.w - 72, 24}, file, active ? Text : Subtle, 13, true);
            c.Text({rect.x + 38, rect.y + 23, rect.w - 72, 20},
                std::string(mesh ? "Mesh" : "Texture") + "   #" + std::to_string(id), Dim, 11);
            Zone(rect, Action::SelectAssetTab, entry.path, id);
            Tool(c, {rect.x + rect.w - 30, rect.y + 10, 26, 26}, Action::CloseAssetTab, Icon::Close,
                "Close tab and discard its undo history", id);
        }
        Tool(c, {end + 5, 13, 33, 33}, Action::AssetUndo, Icon::Undo,
            "Undo the last saved edit on this tab", 0, false, !current->undo.empty());
        Tool(c, {end + 41, 13, 33, 33}, Action::AssetRedo, Icon::Redo,
            "Redo a saved asset edit", 0, false, !current->redo.empty());
        AssetButton(c, {end + 83, 14, 87, 30}, Action::AssetCheck, 0, "Validate",
            "Check the selected asset, linked sources and comparison meshes");
        AssetButton(c, {end + 177, 14, 84, 30}, Action::AssetSave, 0, "Save",
            "Check and save the current library. Changes also save when applied.");
        AssetButton(c, {end + 268, 14, 112, 30}, Action::ReimportAsset, 0, "Reimport",
            "Replace the source and preserve its project ID and links");
    }
}
