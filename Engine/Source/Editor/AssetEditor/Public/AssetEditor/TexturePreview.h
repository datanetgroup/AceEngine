#pragma once

#include <Assets/Package.h>

#include <optional>

namespace Ace::Edit::AssetsUI
{
    // Preview comparisons do not change the original or the cooked texture.
    struct TextureView
    {
        int width{}, height{}, channel{};
        float zoom = 1, panX{}, panY{};
        bool nearest{}, linear{};

        struct Sample { int x{}, y{}; std::uint32_t color{}; };
        std::optional<Sample> Probe(const Assets::Texture& level, int x, int y) const;
        std::vector<std::uint32_t> Render(const Assets::Texture& level) const;
    };

    int LastMip(const Assets::Texture& texture);
    Assets::Texture PreviewLevel(const Assets::Texture& texture, int mip, bool compress);
    std::size_t PreviewBytes(const Assets::Texture& level, bool compress);
}
