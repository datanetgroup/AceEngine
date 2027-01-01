#include "AssetView.h"
#include <AssetEditor/TexturePreview.h>

namespace Ace::Edit
{
    namespace
    {
        AssetsUI::TextureView Settings(const AssetView& view)
        {
            return {view.viewport.w, view.viewport.h, view.mode, view.zoom, view.panX, view.panY, view.nearest, view.linear};
        }
    }

    void AssetView::PrepareTexture()
    {
        derived = mip || compress ? AssetsUI::PreviewLevel(texture, mip, compress) : Assets::Texture{};
        storedBytes = AssetsUI::PreviewBytes(Level(), compress);
        Invalidate();
    }

    void AssetView::Probe(Point point)
    {
        texel = {-1, -1};
        if (auto hit = Settings(*this).Probe(Level(), point.x - viewport.x, point.y - viewport.y))
        {
            texel = {hit->x, hit->y};
            sample = hit->color;
        }
    }

    void AssetView::RenderTexture()
    {
        if (image.width != viewport.w || image.height != viewport.h)
            image = {viewport.w, viewport.h, Settings(*this).Render(Level())};
    }
}
