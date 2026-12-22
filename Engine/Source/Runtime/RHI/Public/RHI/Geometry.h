#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>

namespace Ace::RHI
{
    struct MeshVertex
    {
        float x, y, z, nx, ny, nz, u, v;
    };

    struct Geometry;
    struct Texture;
    using GeometryRef = std::shared_ptr<const Geometry>;
    using TextureRef = std::shared_ptr<const Texture>;

    struct Float4 { float x, y, z, w; };
    struct Model
    {
        Float4 x, y, z; // Affine transform rows.
        std::uint32_t color, flags;
        float tileU, tileV;
    };
    // Flags 8..15 encode an optional alpha cutoff in [0,255].
    constexpr std::uint32_t Selected = 1, Unlit = 2, WorldNormals = 4, CutoffShift = 8;

    enum class SurfacePass { Source, Opaque, Masked, Translucent };
    struct SurfaceUniforms
    {
        Float4 eye; // World position with w=1, or constant direction to an orthographic camera with w=0.
        float metallic, roughness, opacity;
        std::uint32_t emission;
    };

    struct Batch
    {
        GeometryRef mesh;
        TextureRef texture;
        std::span<const Model> models;
        SurfacePass pass = SurfacePass::Source;
        SurfaceUniforms surface{};
    };

    struct LineVertex
    {
        float x, y, z;
        std::uint32_t color;
    };

    struct ViewUniforms
    {
        std::array<Float4, 4> clip; // World to D3D clip coordinates.
        std::array<Float4, 3> light; // World to orthographic light coordinates.
        Float4 sun; // XYZ toward the light, W intensity.
    };

    struct Frame
    {
        ViewUniforms uniforms;
        std::span<const Batch> batches;
        std::span<const LineVertex> guides, overlay;
        bool wireframe = false, shadows = true;
    };

    struct Submission
    {
        std::size_t draws{}, uploadedBytes{};
    };
}
