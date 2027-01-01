#pragma once

#include "Canvas.h"
#include <AssetTools/Content.h>
#include <Renderer/Renderer.h>

#include <deque>
#include <memory>
#include <stdexcept>

namespace Ace::Edit
{
    struct SurfacePreviewError : std::runtime_error
    {
        std::string slot;
        Assets::Shading shading;
        SurfacePreviewError(const std::string& name, Assets::Shading mode, const char* message)
            : std::runtime_error(message), slot(name), shading(mode) {}
    };

    // Keep only navigation settings and immutable source references for inactive tabs.
    struct AssetViewState
    {
        enum class Page { Materials, Lods, Collision };
        Page page{};
        std::size_t lodIndex{}, inspectorPage{};
        int inspectorOffset{};
        bool overlay = true;
        int mode{}, scroll{}, mip{};
        std::string filter;
        std::size_t slot{};
        bool pivot = true, boxes{}, isolate{};
        Render::View camera{1, 1};
        bool frame = true;
        float zoom = 1, panX{}, panY{};
        bool linear{}, nearest{}, compress{};

        Assets::Id Companion(const AssetTools::Entry& entry) const;
    };

    struct AssetTab
    {
        Assets::Id id{};
        AssetViewState state;
        std::deque<AssetTools::Entry> undo, redo;
    };

    // Private to the inspector. Nothing here changes the level camera, scene or play copy.
    struct AssetView : AssetViewState
    {
        using Id = Assets::Id;
        Id id{};
        Assets::Model model;
        Assets::Model comparison;
        std::size_t comparisonTriangles{};
        static constexpr std::size_t OverlayLimit = 100000;
        Assets::Texture texture;
        Render::Bounds bounds{};
        std::size_t vertices{}, triangles{};
        std::vector<std::pair<std::string, Id>> slots;
        Rect viewport, choices, inspectorArea;
        Point last;
        std::unique_ptr<RHI::Device> target;
        Thumbnail image;

        // Texture comparisons affect the inspector only. Runtime uses the original level.
        Assets::Texture derived;
        int maxMip{};
        std::size_t storedBytes{};
        std::uint32_t sample{};
        Point texel{-1, -1};

        void Load(const AssetTools::Entry& entry, Assets::Package& package);
        void SetComparison(Assets::Model mesh);
        bool Mesh() const { return model.id != 0; }
        bool UV() const { return Mesh() && mode == 4; }
        const Assets::Material& Selected() const { return model.Surface(slots.at(slot).second); }
        void Reset();
        void Zoom(int steps);
        void Drag(Point point);
        void Invalidate() { image = {}; }
        void RenderMesh(const Render::Renderer& renderer, const Render::Library& gallery, RHI::Device& device,
                        const std::map<std::string, AssetTools::Materials::Compiled>& surfaces = {});
        void RenderUV(const Thumbnail* background);
        void PrepareTexture();
        const Assets::Texture& Level() const { return (mip || compress) ? derived : texture; }
        void RenderTexture();
        void Probe(Point point);
    };
}
