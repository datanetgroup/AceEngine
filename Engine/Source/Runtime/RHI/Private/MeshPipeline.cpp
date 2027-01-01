#include "MeshPipeline.h"
#include "Shaders.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace Ace::RHI
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        void Check(HRESULT result, const std::string& operation)
        {
            if (FAILED(result))
                throw std::runtime_error(operation + " failed, HRESULT " + std::to_string(result));
        }

        ComPtr<ID3D11Buffer> Buffer(ID3D11Device* device, UINT binding, std::size_t bytes, const void* data = nullptr)
        {
            if (!bytes || bytes > 256u * 1024 * 1024)
                throw std::length_error("Invalid geometry buffer size");
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = static_cast<UINT>(bytes);
            desc.BindFlags = binding;
            desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags = data ? 0u : static_cast<UINT>(D3D11_CPU_ACCESS_WRITE);
            const D3D11_SUBRESOURCE_DATA init{data, 0, 0};
            ComPtr<ID3D11Buffer> result;
            Check(device->CreateBuffer(&desc, data ? &init : nullptr, &result), "Create geometry buffer");
            return result;
        }

        D3D11_TEXTURE2D_DESC Image(UINT width, UINT height, DXGI_FORMAT format, UINT bindings)
        {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = format;
            desc.BindFlags = bindings;
            return desc;
        }
    }

    struct Geometry
    {
        ID3D11Device* owner;
        ComPtr<ID3D11Buffer> vertices, indices;
        UINT count;
    };

    struct Texture
    {
        ID3D11Device* owner;
        ComPtr<ID3D11ShaderResourceView> view;
    };

    GeometryRef UploadGeometry(ID3D11Device* device, std::span<const MeshVertex> vertices,
                               std::span<const std::uint32_t> indices)
    {
        if (vertices.empty() || indices.empty() || indices.size() % 3
            || std::ranges::any_of(indices, [&](auto index) { return index >= vertices.size(); }))
            throw std::invalid_argument("Invalid indexed triangle mesh");
        auto result = std::make_shared<Geometry>();
        result->owner = device;
        result->vertices = Buffer(device, D3D11_BIND_VERTEX_BUFFER, vertices.size_bytes(), vertices.data());
        result->indices = Buffer(device, D3D11_BIND_INDEX_BUFFER, indices.size_bytes(), indices.data());
        result->count = static_cast<UINT>(indices.size());
        return result;
    }

    TextureRef UploadTexture(ID3D11Device* device, int width, int height, std::span<const std::uint32_t> rgb)
    {
        if (width < 1 || height < 1 || width > 8192 || height > 8192
            || static_cast<std::size_t>(width * height) != rgb.size())
            throw std::invalid_argument("Invalid texture dimensions");
        std::vector<std::uint32_t> rgba(rgb.size());
        std::ranges::transform(rgb, rgba.begin(), [](auto color) {
            return (color & 0xff000000u) | ((color & 255) << 16) | (color & 0x00ff00) | ((color >> 16) & 255);
        });
        auto desc = Image(static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_R8G8B8A8_UNORM,
            D3D11_BIND_SHADER_RESOURCE);
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        const D3D11_SUBRESOURCE_DATA data{rgba.data(), static_cast<UINT>(width * 4), 0};
        ComPtr<ID3D11Texture2D> texture;
        Check(device->CreateTexture2D(&desc, &data, &texture), "Create material texture");
        auto result = std::make_shared<Texture>();
        result->owner = device;
        Check(device->CreateShaderResourceView(texture.Get(), nullptr, &result->view), "Create texture view");
        return result;
    }

    struct MeshPipeline::Impl
    {
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11Buffer> constants, models, lines, surface;
        std::size_t modelCapacity{}, lineCapacity{};
        ComPtr<ID3D11InputLayout> layout, guideLayout;
        ComPtr<ID3D11VertexShader> vs, vsDepth, vsGuide, vsOutline;
        ComPtr<ID3D11PixelShader> ps, psDepth, psGuide, psOutline;
        ComPtr<ID3D11PixelShader> psOpaque, psMasked, psTranslucent;
        ComPtr<ID3D11DepthStencilState> readDepth;
        ComPtr<ID3D11BlendState> blend;
        ComPtr<ID3D11RasterizerState> solid, wire;
        ComPtr<ID3D11SamplerState> sampler;
        ComPtr<ID3D11DepthStencilView> shadowTarget;
        ComPtr<ID3D11RenderTargetView> selectionTarget;
        ComPtr<ID3D11ShaderResourceView> shadow, selection;

        void Pixel(const char* entry, ComPtr<ID3D11PixelShader>& shader)
        {
            const auto code = Shader(entry, "ps_5_0");
            Check(device->CreatePixelShader(code.data(), code.size(), nullptr, &shader), entry);
        }

        // A broken optional surface must not prevent the source mesh or other
        // variants from rendering. Prepare it before changing the draw state.
        void PrepareSurface(SurfacePass pass)
        {
            switch (pass)
            {
            case SurfacePass::Source: break;
            case SurfacePass::Opaque: if (!psOpaque) Pixel("PSOpaque", psOpaque); break;
            case SurfacePass::Masked: if (!psMasked) Pixel("PSMasked", psMasked); break;
            case SurfacePass::Translucent: if (!psTranslucent) Pixel("PSTranslucent", psTranslucent); break;
            default: throw std::invalid_argument("Invalid surface shader");
            }
        }

        explicit Impl(ID3D11Device* gpu) : device(gpu)
        {
            const auto vertex = [&](const char* entry, ComPtr<ID3D11VertexShader>& shader) {
                auto code = Shader(entry, "vs_5_0");
                Check(device->CreateVertexShader(code.data(), code.size(), nullptr, &shader), entry);
                return code;
            };
            const auto mesh = vertex("VSMesh", vs);
            const auto guide = vertex("VSGuide", vsGuide);
            vertex("VSDepth", vsDepth);
            vertex("VSOutline", vsOutline);
            Pixel("PSMesh", ps);
            Pixel("PSDepth", psDepth);
            Pixel("PSGuide", psGuide);
            Pixel("PSOutline", psOutline);
#ifdef ACE_SHIPPING
            // A packaged game must still reject any missing cooked shader.
            PrepareSurface(SurfacePass::Opaque);
            PrepareSurface(SurfacePass::Masked);
            PrepareSurface(SurfacePass::Translucent);
#endif

            constexpr auto perVertex = D3D11_INPUT_PER_VERTEX_DATA;
            constexpr auto perModel = D3D11_INPUT_PER_INSTANCE_DATA;
            constexpr D3D11_INPUT_ELEMENT_DESC format[]{
                {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, perVertex, 0},
                {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, perVertex, 0},
                {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, perVertex, 0},
                {"MODEL", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, perModel, 1},
                {"MODEL", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, perModel, 1},
                {"MODEL", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, perModel, 1},
                {"COLOR", 0, DXGI_FORMAT_R32_UINT, 1, 48, perModel, 1},
                {"FLAGS", 0, DXGI_FORMAT_R32_UINT, 1, 52, perModel, 1},
                {"SCALE", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 56, perModel, 1}
            };
            constexpr D3D11_INPUT_ELEMENT_DESC lineFormat[]{
                {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, perVertex, 0},
                {"COLOR", 0, DXGI_FORMAT_R32_UINT, 0, 12, perVertex, 0}
            };
            static_assert(sizeof(MeshVertex) == 32 && sizeof(Model) == 64 && sizeof(LineVertex) == 16);
            static_assert(sizeof(ViewUniforms) == 128);
            Check(device->CreateInputLayout(format, 9, mesh.data(), mesh.size(), &layout),
                "Create mesh layout");
            Check(device->CreateInputLayout(lineFormat, 2, guide.data(), guide.size(), &guideLayout),
                "Create line layout");
            constants = Buffer(device.Get(), D3D11_BIND_CONSTANT_BUFFER, sizeof(ViewUniforms));
            static_assert(sizeof(SurfaceUniforms) == 32);
            surface = Buffer(device.Get(), D3D11_BIND_CONSTANT_BUFFER, sizeof(SurfaceUniforms));
            D3D11_DEPTH_STENCIL_DESC depth{};
            depth.DepthEnable = TRUE;
            depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
            depth.DepthFunc = D3D11_COMPARISON_LESS;
            Check(device->CreateDepthStencilState(&depth, &readDepth), "Translucent depth state");
            D3D11_BLEND_DESC alpha{};
            alpha.IndependentBlendEnable = TRUE;
            alpha.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
            alpha.RenderTarget[1].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED;
            Check(device->CreateBlendState(&alpha, &blend), "Translucent blend state");
            D3D11_RASTERIZER_DESC raster{};
            raster.CullMode = D3D11_CULL_NONE;
            raster.DepthClipEnable = TRUE;
            raster.FillMode = D3D11_FILL_SOLID;
            Check(device->CreateRasterizerState(&raster, &solid), "Solid rasterizer");
            raster.FillMode = D3D11_FILL_WIREFRAME;
            Check(device->CreateRasterizerState(&raster, &wire), "Wireframe rasterizer");
            D3D11_SAMPLER_DESC sample{};
            sample.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sample.AddressU = sample.AddressV = sample.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
            sample.MaxLOD = D3D11_FLOAT32_MAX;
            Check(device->CreateSamplerState(&sample, &sampler), "Texture sampler");

            auto desc = Image(1024, 1024, DXGI_FORMAT_R32_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE);
            ComPtr<ID3D11Texture2D> map;
            Check(device->CreateTexture2D(&desc, nullptr, &map), "Shadow map");
            D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
            dsv.Format = DXGI_FORMAT_D32_FLOAT;
            dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            Check(device->CreateDepthStencilView(map.Get(), &dsv, &shadowTarget), "Shadow depth target");
            D3D11_SHADER_RESOURCE_VIEW_DESC resource{};
            resource.Format = DXGI_FORMAT_R32_FLOAT;
            resource.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            resource.Texture2D.MipLevels = 1;
            Check(device->CreateShaderResourceView(map.Get(), &resource, &shadow), "Shadow resource");
        }

        void EnsureSelection(int width, int height)
        {
            if (selection)
                return;
            auto desc = Image(static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_R8_UNORM,
                D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
            ComPtr<ID3D11Texture2D> mask;
            Check(device->CreateTexture2D(&desc, nullptr, &mask), "Selection mask");
            selectionTarget.Reset();
            Check(device->CreateRenderTargetView(mask.Get(), nullptr, &selectionTarget), "Selection target");
            Check(device->CreateShaderResourceView(mask.Get(), nullptr, &selection), "Selection resource");
        }

        Submission Draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                        int width, int height, const Frame& frame)
        {
            std::size_t count = 0;
            bool outline = false;
            for (const auto& batch : frame.batches)
            {
                if (!batch.mesh || !batch.texture || batch.mesh->owner != device.Get() || batch.texture->owner != device.Get())
                    throw std::invalid_argument("Mesh or texture belongs to another device");
                if (batch.models.size() > 1000000 - count)
                    throw std::length_error("Too many visible models");
                PrepareSurface(batch.pass);
                count += batch.models.size();
                outline |= std::ranges::any_of(batch.models, [](const Model& model) { return model.flags & Selected; });
            }
            if (frame.guides.size() % 2 || frame.overlay.size() % 2)
                throw std::invalid_argument("Line list requires vertex pairs");
            EnsureSelection(width, height);
            Submission stats;
            const auto upload = [&](ID3D11Buffer* buffer, const void* data, std::size_t bytes) {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                Check(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map geometry");
                std::memcpy(mapped.pData, data, bytes);
                context->Unmap(buffer, 0);
                stats.uploadedBytes += bytes;
            };
            if (count > modelCapacity)
            {
                models = Buffer(device.Get(), D3D11_BIND_VERTEX_BUFFER, count * sizeof(Model));
                modelCapacity = count;
            }
            if (count)
            {
                // Upload once. The depth and color passes reuse the same stream.
                D3D11_MAPPED_SUBRESOURCE mapped{};
                Check(context->Map(models.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map models");
                auto* destination = static_cast<Model*>(mapped.pData);
                for (const auto& batch : frame.batches)
                {
                    if (batch.models.empty())
                        continue;
                    std::memcpy(destination, batch.models.data(), batch.models.size_bytes());
                    destination += batch.models.size();
                    stats.uploadedBytes += batch.models.size_bytes();
                }
                context->Unmap(models.Get(), 0);
            }
            auto uniforms = frame.uniforms;
            if (!frame.shadows)
                uniforms.sun.w = -std::abs(uniforms.sun.w);
            upload(constants.Get(), &uniforms, sizeof(uniforms));
            context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->PSSetConstantBuffers(1, 1, surface.GetAddressOf());
            context->IASetInputLayout(layout.Get());
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->PSSetSamplers(0, 1, sampler.GetAddressOf());
            const auto drawMeshes = [&](bool depthOnly) {
                context->VSSetShader(depthOnly ? vsDepth.Get() : vs.Get(), nullptr, 0);
                bool blending = false;
                const auto transparency = [&](bool enable) {
                    context->OMSetBlendState(enable ? blend.Get() : nullptr, nullptr, 0xffffffffu);
                    context->OMSetDepthStencilState(enable ? readDepth.Get() : nullptr, 0);
                    blending = enable;
                };
                transparency(false);
                UINT first = 0;
                for (const auto& batch : frame.batches)
                {
                    if (batch.models.empty())
                        continue;
                    const bool translucent = batch.pass == SurfacePass::Translucent;
                    if (depthOnly && translucent)
                    {
                        first += static_cast<UINT>(batch.models.size());
                        continue;
                    }
                    if (blending != translucent)
                        transparency(translucent);
                    auto* shader = depthOnly ? psDepth.Get() : ps.Get();
                    if (!depthOnly && batch.pass != SurfacePass::Source)
                    {
                        upload(surface.Get(), &batch.surface, sizeof(batch.surface));
                        shader = translucent ? psTranslucent.Get() :
                            batch.pass == SurfacePass::Masked ? psMasked.Get() : psOpaque.Get();
                    }
                    context->PSSetShader(shader, nullptr, 0);
                    constexpr UINT strides[]{sizeof(MeshVertex), sizeof(Model)}, offsets[]{0, 0};
                    ID3D11Buffer* buffers[]{batch.mesh->vertices.Get(), models.Get()};
                    context->IASetVertexBuffers(0, 2, buffers, strides, offsets);
                    context->IASetIndexBuffer(batch.mesh->indices.Get(), DXGI_FORMAT_R32_UINT, 0);
                    context->PSSetShaderResources(0, 1, batch.texture->view.GetAddressOf());
                    const auto size = static_cast<UINT>(batch.models.size());
                    context->DrawIndexedInstanced(batch.mesh->count, size, 0, 0, first);
                    first += size;
                    ++stats.draws;
                }
                if (blending)
                    transparency(false);
            };
            ID3D11ShaderResourceView* empty[3]{};
            context->PSSetShaderResources(0, 3, empty);
            if (frame.shadows && count)
            {
                context->RSSetState(solid.Get());
                const D3D11_VIEWPORT viewport{0, 0, 1024, 1024, 0, 1};
                context->RSSetViewports(1, &viewport);
                context->OMSetRenderTargets(0, nullptr, shadowTarget.Get());
                context->ClearDepthStencilView(shadowTarget.Get(), D3D11_CLEAR_DEPTH, 1, 0);
                drawMeshes(true);
            }

            const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
            context->RSSetViewports(1, &viewport);
            context->RSSetState(frame.wireframe ? wire.Get() : solid.Get());
            ID3D11RenderTargetView* outputs[]{target, selectionTarget.Get()};
            context->OMSetRenderTargets(2, outputs, depth);
            constexpr float background[]{.035f, .061f, .094f, 1.f}, clear[4]{};
            context->ClearRenderTargetView(target, background);
            context->ClearRenderTargetView(selectionTarget.Get(), clear);
            context->ClearDepthStencilView(depth, D3D11_CLEAR_DEPTH, 1, 0);
            if (frame.shadows)
                context->PSSetShaderResources(1, 1, shadow.GetAddressOf());
            drawMeshes(false);

            context->RSSetState(solid.Get());
            context->OMSetRenderTargets(1, &target, nullptr);
            if (outline)
            {
                context->PSSetShaderResources(2, 1, selection.GetAddressOf());
                context->IASetInputLayout(nullptr);
                context->VSSetShader(vsOutline.Get(), nullptr, 0);
                context->PSSetShader(psOutline.Get(), nullptr, 0);
                context->Draw(3, 0);
                ++stats.draws;
            }
            context->PSSetShaderResources(0, 3, empty);
            const auto drawLines = [&](std::span<const LineVertex> list, bool overlay) {
                if (list.empty())
                    return;
                if (list.size() > lineCapacity)
                {
                    lines = Buffer(device.Get(), D3D11_BIND_VERTEX_BUFFER, list.size_bytes());
                    lineCapacity = list.size();
                }
                upload(lines.Get(), list.data(), list.size_bytes());
                context->IASetInputLayout(guideLayout.Get());
                context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
                constexpr UINT stride = sizeof(LineVertex), offset = 0;
                context->IASetVertexBuffers(0, 1, lines.GetAddressOf(), &stride, &offset);
                context->VSSetShader(vsGuide.Get(), nullptr, 0);
                context->PSSetShader(psGuide.Get(), nullptr, 0);
                context->OMSetRenderTargets(1, &target, overlay ? nullptr : depth);
                context->Draw(static_cast<UINT>(list.size()), 0);
                ++stats.draws;
            };
            drawLines(frame.guides, false);
            drawLines(frame.overlay, true);
            return stats;
        }
    };

    MeshPipeline::MeshPipeline(ID3D11Device* device) : impl(std::make_unique<Impl>(device)) {}
    MeshPipeline::~MeshPipeline() = default;

    void MeshPipeline::PrepareSurface(SurfacePass pass) { impl->PrepareSurface(pass); }

    Submission MeshPipeline::Render(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                    ID3D11DepthStencilView* depth, int width, int height, const Frame& frame)
    {
        return impl->Draw(context, target, depth, width, height, frame);
    }

    void MeshPipeline::ReleaseView()
    {
        impl->selectionTarget.Reset();
        impl->selection.Reset();
    }
}
