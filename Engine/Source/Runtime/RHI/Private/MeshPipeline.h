#pragma once

#include <RHI/Geometry.h>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;

namespace Ace::RHI
{
    class MeshPipeline
    {
    public:
        explicit MeshPipeline(ID3D11Device* device);
        ~MeshPipeline();
        void PrepareSurface(SurfacePass pass);
        Submission Render(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                          int width, int height, const Frame& frame);
        void ReleaseView();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    GeometryRef UploadGeometry(ID3D11Device* device, std::span<const MeshVertex> vertices,
                               std::span<const std::uint32_t> indices);
    TextureRef UploadTexture(ID3D11Device* device, int width, int height, std::span<const std::uint32_t> rgb);
}
