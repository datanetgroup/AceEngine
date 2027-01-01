#include <RHI/Device.h>
#include "Shaders.h"
#include "MeshPipeline.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <cstring>
#include <stdexcept>

namespace Ace::RHI
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        void Require(HRESULT result, const char* operation)
        {
            if (FAILED(result))
                throw std::runtime_error(std::string(operation) + " failed, HRESULT " + std::to_string(result));
        }

        struct Vertex { float x, y, z, shade; };
        struct Transform { Vertex focus, right, up, forward; };

        std::array<Vertex, 36> Cube()
        {
            std::array<Vertex, 36> vertices{};
            int index = 0;
            for (int axis = 0; axis < 3; ++axis)
                for (float side : {-0.5f, 0.5f})
                    for (int corner : {0, 1, 2, 1, 2, 3})
                    {
                        float xyz[3];
                        xyz[axis] = side;
                        xyz[(axis + 1) % 3] = corner & 1 ? 0.5f : -0.5f;
                        xyz[(axis + 2) % 3] = corner & 2 ? 0.5f : -0.5f;
                        const float shade = axis == 1 ? (side > 0 ? 1.f : 0.45f) : (axis == 0 ? 0.64f : 0.82f);
                        vertices[index++] = {xyz[0], xyz[1], xyz[2], shade};
                    }
            return vertices;
        }

        // Prefer a discrete adapter even when the display is connected to the integrated GPU.
        ComPtr<IDXGIAdapter1> ChooseAdapter(IDXGIFactory1* factory)
        {
            ComPtr<IDXGIAdapter1> best;
            SIZE_T memory = 0;
            for (UINT i = 0; ; ++i)
            {
                ComPtr<IDXGIAdapter1> adapter;
                const auto result = factory->EnumAdapters1(i, &adapter);
                if (result == DXGI_ERROR_NOT_FOUND)
                    break;
                Require(result, "EnumAdapters1");
                DXGI_ADAPTER_DESC1 desc{};
                Require(adapter->GetDesc1(&desc), "Adapter description");
                if (!(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && (!best || desc.DedicatedVideoMemory > memory))
                {
                    memory = desc.DedicatedVideoMemory;
                    best = adapter;
                }
            }
            return best;
        }
    }

    struct Device::Impl
    {
        ComPtr<ID3D11Device> device;
        std::unique_ptr<MeshPipeline> pipeline;
        ComPtr<ID3D11DeviceContext> context;
        ComPtr<IDXGISwapChain> chain;
        ComPtr<ID3D11Texture2D> surface;
        ComPtr<ID3D11RenderTargetView> color;
        ComPtr<ID3D11DepthStencilView> depth;
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        ComPtr<ID3D11InputLayout> layout;
        ComPtr<ID3D11RasterizerState> raster;
        ComPtr<ID3D11Buffer> vertices, instances, constants;
        ComPtr<ID3D11Query> disjoint, start, end;
        std::string adapterName = "D3D11 WARP";
        std::vector<std::uint32_t> interfacePixels;
        bool pending = false;
        double gpuMs = 0;
        UINT capacity = 0;
        int width = 0, height = 0;

        ComPtr<ID3D11Buffer> Buffer(UINT bytes, UINT binding, const void* data = nullptr)
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = bytes;
            desc.BindFlags = binding;
            desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags = data ? 0u : static_cast<UINT>(D3D11_CPU_ACCESS_WRITE);
            const D3D11_SUBRESOURCE_DATA init{data, 0, 0};
            ComPtr<ID3D11Buffer> buffer;
            Require(device->CreateBuffer(&desc, data ? &init : nullptr, &buffer), "CreateBuffer");
            return buffer;
        }

        explicit Impl(HWND hwnd, const Impl* shared = nullptr)
        {
            ComPtr<IDXGIFactory1> factory;
            Require(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1");
            if (shared)
            {
                device = shared->device;
                context = shared->context;
                adapterName = shared->adapterName;
            }
            else
            {
                auto adapter = hwnd ? ChooseAdapter(factory.Get()) : ComPtr<IDXGIAdapter1>{};
                constexpr D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
                const auto driver = adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_WARP;
                Require(D3D11CreateDevice(adapter.Get(), driver, nullptr, 0, &level, 1, D3D11_SDK_VERSION,
                    &device, nullptr, &context), "D3D11CreateDevice");
                if (adapter)
                {
                    DXGI_ADAPTER_DESC1 desc{};
                    Require(adapter->GetDesc1(&desc), "Adapter description");
                    char name[512]{};
                    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof(name), nullptr, nullptr);
                    adapterName = name;
                }
            }
            if (hwnd)
            {
                DXGI_SWAP_CHAIN_DESC desc{};
                desc.BufferCount = 2;
                desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
                desc.OutputWindow = hwnd;
                desc.Windowed = TRUE;
                desc.SampleDesc.Count = 1;
                desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
                Require(factory->CreateSwapChain(device.Get(), &desc, &chain), "CreateSwapChain");
                Require(factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER), "MakeWindowAssociation");
            }

            const auto vertex = Shader("VS", "vs_5_0");
            const auto pixel = Shader("PS", "ps_5_0");
            Require(device->CreateVertexShader(vertex.data(), vertex.size(), nullptr, &vs),
                    "CreateVertexShader");
            Require(device->CreatePixelShader(pixel.data(), pixel.size(), nullptr, &ps),
                    "CreatePixelShader");
            constexpr auto perInstance = D3D11_INPUT_PER_INSTANCE_DATA;
            constexpr D3D11_INPUT_ELEMENT_DESC format[]{
                {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"CENTER", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, perInstance, 1},
                {"SIZE", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 12, perInstance, 1},
                {"COLOR", 0, DXGI_FORMAT_R32_UINT, 1, 24, perInstance, 1},
                {"YAW", 0, DXGI_FORMAT_R32_FLOAT, 1, 28, perInstance, 1}
            };
            static_assert(sizeof(Instance) == 32);
            Require(device->CreateInputLayout(format, 5, vertex.data(), vertex.size(), &layout),
                    "CreateInputLayout");
            D3D11_RASTERIZER_DESC state{};
            state.FillMode = D3D11_FILL_SOLID;
            state.CullMode = D3D11_CULL_NONE;
            state.DepthClipEnable = TRUE;
            Require(device->CreateRasterizerState(&state, &raster), "CreateRasterizerState");
            const auto cube = Cube();
            vertices = Buffer(sizeof(cube), D3D11_BIND_VERTEX_BUFFER, cube.data());
            constants = Buffer(sizeof(Transform), D3D11_BIND_CONSTANT_BUFFER);
            D3D11_QUERY_DESC query{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
            Require(device->CreateQuery(&query, &disjoint), "CreateQuery disjoint");
            query.Query = D3D11_QUERY_TIMESTAMP;
            Require(device->CreateQuery(&query, &start), "CreateQuery start");
            Require(device->CreateQuery(&query, &end), "CreateQuery end");
        }

        void Resize(int w, int h)
        {
            if (w < 0 || h < 0 || w > 16384 || h > 16384)
                throw std::invalid_argument("Invalid render target size");
            if (w == width && h == height)
                return;
            context->OMSetRenderTargets(0, nullptr, nullptr);
            if (pipeline)
                pipeline->ReleaseView();
            color.Reset();
            depth.Reset();
            surface.Reset();
            width = height = 0;
            if (!w || !h)
                return;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = w;
            desc.Height = h;
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            if (chain)
            {
                Require(chain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0), "ResizeBuffers");
                Require(chain->GetBuffer(0, IID_PPV_ARGS(&surface)), "GetBuffer");
            }
            else
                Require(device->CreateTexture2D(&desc, nullptr, &surface), "Create offscreen target");
            Require(device->CreateRenderTargetView(surface.Get(), nullptr, &color), "CreateRenderTargetView");
            desc.Format = DXGI_FORMAT_D32_FLOAT;
            desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            ComPtr<ID3D11Texture2D> depthTexture;
            Require(device->CreateTexture2D(&desc, nullptr, &depthTexture), "Create depth buffer");
            Require(device->CreateDepthStencilView(depthTexture.Get(), nullptr, &depth), "CreateDepthStencilView");
            width = w;
            height = h;
        }

        void Upload(ID3D11Buffer* buffer, const void* data, std::size_t bytes)
        {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            Require(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map dynamic buffer");
            std::memcpy(mapped.pData, data, bytes);
            context->Unmap(buffer, 0);
        }

        void Draw(const Transform& matrix, std::span<const Instance> boxes, bool overlay)
        {
            if (boxes.empty())
                return;
            if (boxes.size() > 1'000'000)
                throw std::length_error("Too many box instances");
            if (boxes.size() > capacity)
            {
                const auto count = static_cast<UINT>(boxes.size() + boxes.size() / 2);
                instances = Buffer(count * static_cast<UINT>(sizeof(Instance)), D3D11_BIND_VERTEX_BUFFER);
                capacity = count;
            }
            Upload(constants.Get(), &matrix, sizeof(matrix));
            Upload(instances.Get(), boxes.data(), boxes.size_bytes());
            ID3D11Buffer* streams[]{vertices.Get(), instances.Get()};
            constexpr UINT strides[]{sizeof(Vertex), sizeof(Instance)}, offsets[]{0, 0};
            context->IASetVertexBuffers(0, 2, streams, strides, offsets);
            context->IASetInputLayout(layout.Get());
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(vs.Get(), nullptr, 0);
            context->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->PSSetShader(ps.Get(), nullptr, 0);
            context->RSSetState(raster.Get());
            const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
            context->RSSetViewports(1, &viewport);
            context->OMSetRenderTargets(1, color.GetAddressOf(), overlay ? nullptr : depth.Get());
            context->DrawInstanced(overlay ? 6 : 36, static_cast<UINT>(boxes.size()), overlay ? 18 : 0, 0);
        }

        void BeginTimer()
        {
            PollTimer();
            if (!pending)
            {
                context->Begin(disjoint.Get());
                context->End(start.Get());
            }
        }

        void EndTimer()
        {
            if (!pending)
            {
                context->End(end.Get());
                context->End(disjoint.Get());
                pending = true;
            }
        }

        void PollTimer()
        {
            if (!pending)
                return;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT interval{};
            UINT64 a{}, b{};
            const auto ready = [&](ID3D11Query* query, void* data, UINT size) {
                const auto result = context->GetData(query, data, size, D3D11_ASYNC_GETDATA_DONOTFLUSH);
                Require(result, "Read GPU timestamps");
                return result == S_OK;
            };
            if (ready(disjoint.Get(), &interval, sizeof(interval)) && ready(start.Get(), &a, sizeof(a))
                && ready(end.Get(), &b, sizeof(b)))
            {
                if (!interval.Disjoint && interval.Frequency)
                    gpuMs = 1000.0 * double(b - a) / double(interval.Frequency);
                pending = false;
            }
        }
    };

    Device::Device(void* hwnd, int w, int h) : impl(std::make_unique<Impl>(static_cast<HWND>(hwnd)))
    {
        Resize(w, h);
    }

    Device::Device(Device& source, void* hwnd, int w, int h)
        : impl(std::make_unique<Impl>(static_cast<HWND>(hwnd), source.impl.get()))
    {
        Resize(w, h);
    }

    Device::~Device() = default;

    bool Device::SharesResources(const Device& other) const { return impl->device.Get() == other.impl->device.Get(); }

    GeometryRef Device::CreateGeometry(std::span<const MeshVertex> vertices, std::span<const std::uint32_t> indices)
    {
        return UploadGeometry(impl->device.Get(), vertices, indices);
    }

    TextureRef Device::CreateTexture(int width, int height, std::span<const std::uint32_t> rgb)
    {
        return UploadTexture(impl->device.Get(), width, height, rgb);
    }

    void Device::PrepareSurface(SurfacePass pass)
    {
        if (!impl->pipeline)
            impl->pipeline = std::make_unique<MeshPipeline>(impl->device.Get());
        impl->pipeline->PrepareSurface(pass);
    }

    Submission Device::Render(const Frame& frame)
    {
        if (!impl->surface)
            return {};
        if (!impl->pipeline)
            impl->pipeline = std::make_unique<MeshPipeline>(impl->device.Get());
        impl->BeginTimer();
        try
        {
            const auto stats = impl->pipeline->Render(impl->context.Get(), impl->color.Get(), impl->depth.Get(),
                impl->width, impl->height, frame);
            impl->EndTimer();
            return stats;
        }
        catch (...)
        {
            impl->EndTimer();
            throw;
        }
    }

    void Device::Resize(int w, int h)
    {
        impl->Resize(w, h);
    }

    void Device::Draw(const Camera& camera, std::span<const Instance> boxes)
    {
        if (!impl->surface)
            return;
        if (!(camera.span > 0) || !std::isfinite(camera.span) || !std::isfinite(camera.tilt)
            || !std::isfinite(camera.yaw) || !std::isfinite(camera.x) || !std::isfinite(camera.z))
            throw std::invalid_argument("Invalid camera");
        const float x = 2.f * float(impl->height) / (camera.span * float(impl->width));
        const float y = 2.f / camera.span;
        const float s = std::sin(camera.yaw), c = std::cos(camera.yaw);
        const float t = std::sin(camera.tilt), u = std::cos(camera.tilt);
        constexpr float depth = 1.f / 50000.f;
        const Transform transform{{camera.x, 0, camera.z, 0}, {x * c, 0, x * s, 0},
            {y * s * t, y * u, -y * c * t, 0}, {s * u * depth, -t * depth, -c * u * depth, 0}};
        impl->BeginTimer();
        constexpr float background[]{0.034f, 0.064f, 0.095f, 1.f};
        impl->context->ClearRenderTargetView(impl->color.Get(), background);
        impl->context->ClearDepthStencilView(impl->depth.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
        impl->Draw(transform, boxes, false);
        impl->EndTimer();
    }

    void Device::Overlay(std::span<const Instance> boxes)
    {
        if (!impl->surface)
            return;
        const float w = float(impl->width), h = float(impl->height);
        impl->Draw({{w / 2, 0, h / 2, 0}, {2 / w, 0, 0, 0}, {0, 0, -2 / h, 0}, {}}, boxes, true);
    }

    void Device::Compose(std::span<const std::uint32_t> pixels, const Device* view, int x, int y)
    {
        const Region region{view, x, y};
        Compose(pixels, std::span<const Region>(&region, view ? 1u : 0u));
    }

    void Device::Compose(std::span<const std::uint32_t> pixels, std::span<const Region> regions)
    {
        if (!impl->surface || pixels.size() != std::size_t(impl->width) * std::size_t(impl->height))
            throw std::invalid_argument("Interface dimensions do not match target");
        for (const auto& [view, x, y] : regions)
            if (!view || view == this || !SharesResources(*view) || !view->impl->surface
                || x < 0 || y < 0 || x > impl->width - view->impl->width || y > impl->height - view->impl->height)
                throw std::invalid_argument("Invalid shared view or client rectangle");
        impl->context->OMSetRenderTargets(0, nullptr, nullptr);
        auto& rgba = impl->interfacePixels;
        rgba.resize(pixels.size());
        std::ranges::transform(pixels, rgba.begin(), [](auto color) {
            return 0xff000000u | ((color & 255) << 16) | (color & 0x00ff00) | ((color >> 16) & 255);
        });
        impl->context->UpdateSubresource(impl->surface.Get(), 0, nullptr, rgba.data(), UINT(impl->width * 4), 0);
        for (const auto& [view, x, y] : regions)
            impl->context->CopySubresourceRegion(impl->surface.Get(), 0, UINT(x), UINT(y), 0,
                view->impl->surface.Get(), 0, nullptr);
    }

    void Device::Compose(std::span<const std::uint32_t> pixels, std::span<const Region> regions, InterfaceRect overlay)
    {
        const auto [x, y, width, height] = overlay;
        if (x < 0 || y < 0 || width < 1 || height < 1 || x > impl->width - width || y > impl->height - height)
            throw std::invalid_argument("Invalid interface overlay");
        Compose(pixels, regions);
        const D3D11_BOX area{UINT(x), UINT(y), 0, UINT(x + width), UINT(y + height), 1};
        const auto first = std::size_t(y) * std::size_t(impl->width) + std::size_t(x);
        impl->context->UpdateSubresource(impl->surface.Get(), 0, &area, impl->interfacePixels.data() + first,
            UINT(impl->width * 4), 0);
    }

    void Device::Present()
    {
        if (impl->surface && impl->chain)
            Require(impl->chain->Present(1, 0), "Present");
    }

    std::uint32_t Device::ReadPixel(int x, int y) const
    {
        return ReadPixels(x, y, 1, 1).front();
    }

    std::vector<std::uint32_t> Device::ReadPixels(int x, int y, int width, int height) const
    {
        if (x < 0 || y < 0 || width < 1 || height < 1 || width > impl->width - x || height > impl->height - y)
            throw std::out_of_range("Readback outside target");
        D3D11_TEXTURE2D_DESC desc{};
        impl->surface->GetDesc(&desc);
        desc.Width = width;
        desc.Height = height;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = desc.MiscFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> pixel;
        Require(impl->device->CreateTexture2D(&desc, nullptr, &pixel), "Create readback");
        const D3D11_BOX region{UINT(x), UINT(y), 0, UINT(x + width), UINT(y + height), 1};
        impl->context->CopySubresourceRegion(pixel.Get(), 0, 0, 0, 0, impl->surface.Get(), 0, &region);
        std::vector<std::uint32_t> result(width * height);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Require(impl->context->Map(pixel.Get(), 0, D3D11_MAP_READ, 0, &mapped), "ReadPixel");
        for (int row = 0; row < height; ++row)
        {
            const auto* rgb = static_cast<const std::uint8_t*>(mapped.pData) + row * mapped.RowPitch;
            for (int col = 0; col < width; ++col, rgb += 4)
                result[row * width + col] = (std::uint32_t(rgb[0]) << 16) | (std::uint32_t(rgb[1]) << 8) | rgb[2];
        }
        impl->context->Unmap(pixel.Get(), 0);
        return result;
    }

    void Device::CaptureBmp(const std::filesystem::path& output) const
    {
        if (output.extension() != ".bmp" || std::filesystem::exists(output))
            throw std::invalid_argument("Choose a new .bmp output file");
        const auto width = static_cast<std::uint32_t>(impl->width);
        const auto height = static_cast<std::uint32_t>(impl->height);
        const auto pixels = ReadPixels(0, 0, impl->width, impl->height);
        if (output.has_parent_path())
            std::filesystem::create_directories(output.parent_path());
        std::ofstream out(output, std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        // Top-down 32-bit Windows bitmap. Each little-endian RGB word stores B,G,R,X.
        const std::uint32_t header[]{54 + width * height * 4, 0, 54, 40, width, 0u - height,
            1 + (32 << 16), 0, width * height * 4, 0, 0, 0, 0};
        out.write("BM", 2);
        out.write(reinterpret_cast<const char*>(header), sizeof(header));
        out.write(reinterpret_cast<const char*>(pixels.data()), width * height * 4);
        out.close();
    }

    std::string Device::Adapter() const { return impl->adapterName; }
    double Device::GpuMilliseconds() const { return impl->gpuMs; }
}
