#pragma once

#include <compare>
#include <cstdint>

namespace Ace::Assets
{
    // Cooked material data contains only a shader selection and quantized parameters.
    // Source keeps the original asset shading and the version 1 package layout.
    enum class Shading : std::uint32_t { Source, Opaque, Masked, Translucent };

    struct Finish
    {
        Shading shading = Shading::Source;
        std::uint32_t metallic{}, roughness = 128, opacity = 255, emission{};
        auto operator<=>(const Finish&) const = default;
    };
}
