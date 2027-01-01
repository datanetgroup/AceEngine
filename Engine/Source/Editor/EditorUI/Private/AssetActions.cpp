#include "Workspace.h"

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    void Workspace::AssetAction(Action action, Id value)
    {
        auto& view = assetView;
        if (action == Action::OpenAsset || action == Action::SelectAssetTab)
        {
            OpenAsset(action == Action::OpenAsset ? browser.selected : value);
            return;
        }
        if (!view.id || view.id != browser.selected)
            return;
        switch (action)
        {
        case Action::CloseAssetTab: CloseAsset(value); return;
        case Action::AssetUndo: RestoreAsset(false); return;
        case Action::AssetRedo: RestoreAsset(true); return;
        case Action::AssetCheck: CheckAsset(false); return;
        case Action::AssetSave: CheckAsset(true); return;
        case Action::AssetInspector:
            view.inspectorPage = std::size_t(value);
            view.inspectorOffset = 0;
            return;
        case Action::AssetMode:
            if (value <= (view.Mesh() ? 4u : 5u))
                view.mode = int(value);
            break;
        case Action::AssetFrame:
            view.camera.Set({});
            view.Reset();
            break;
        case Action::AssetFront:
            view.camera.Axis(Render::AxisView::Front);
            view.camera.SetProjection(Render::Projection::Orthographic);
            view.Reset();
            break;
        case Action::AssetZoom: view.Zoom(value ? 1 : -1); break;
        case Action::AssetPivot: view.pivot = !view.pivot; break;
        case Action::AssetBounds: view.boxes = !view.boxes; break;
        case Action::AssetIsolate: view.isolate = !view.isolate; break;
        case Action::AssetSlot:
            if (value < view.slots.size())
                view.slot = std::size_t(value);
            break;
        case Action::AssetQuery:
            Begin({{}, action, 0, {}}, view.filter);
            return;
        case Action::AssetBind:
        case Action::AssetMask:
        {
            const auto name = view.slots.at(view.slot).first;
            const auto& recipe = browser.library.At(view.id).recipe;
            if (action == Action::AssetMask && recipe.materials.slots.contains(name))
                throw std::invalid_argument("Edit the cutoff in the material graph");
            const auto texture = action == Action::AssetMask ? view.Selected().texture : value;
            const auto original = recipe.cutoffs.contains(name) ? recipe.cutoffs.at(name) : 0u;
            const auto cutoff = action == Action::AssetMask ? (original ? 0u : 128u) : texture ? original : 0u;
            auto draft = browser.library;
            draft.BindTexture(view.id, name, texture, cutoff);
            CommitAsset(std::move(draft), view.id, true);
            Log("Saved " + name + (texture ? " with " + browser.library.At(texture).path : " without a texture"));
            return;
        }
        case Action::AssetMip:
            if (!view.Mesh() && value <= Id(view.maxMip))
            {
                view.mip = int(value);
                view.PrepareTexture();
            }
            break;
        case Action::AssetSampling: view.nearest = !view.nearest; break;
        case Action::AssetLinear: view.linear = !view.linear; break;
        case Action::AssetCompress:
            if (!view.Mesh())
            {
                view.compress = !view.compress;
                view.PrepareTexture();
            }
            break;
        default: return;
        }
        view.Invalidate();
    }
}
