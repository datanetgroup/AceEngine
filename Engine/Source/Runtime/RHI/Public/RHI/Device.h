#pragma once

#include <RHI/Geometry.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Ace::RHI
{
    struct Instance
    {
        float x, y, z;             // Center, Y up.
        float width, height, depth; // Full extents.
        std::uint32_t color;        // 0xRRGGBB.
        float yaw{};                // Radians about +Y, applied around the center.
    };

    struct Camera
    {
        float x, z;      // Focus on the ground plane.
        float yaw, tilt; // Radians, looking toward -Z at yaw zero. Positive tilt looks down.
        float span;      // Vertical extent of the orthographic view in world units.
    };

    // Use on the window thread. The window must outlive the device.
    // A null window selects an offscreen software renderer for tests.
    class Device
    {
    public:
        Device(void* hwnd, int width, int height);
        // An additional view shares GPU resources with its source. Its target,
        // depth buffer, swap chain and timing queries have independent lifetimes.
        Device(Device& source, void* hwnd, int width, int height);
        ~Device();
        bool SharesResources(const Device& other) const;
        GeometryRef CreateGeometry(std::span<const MeshVertex> vertices, std::span<const std::uint32_t> indices);
        // Pixels are 0xAARRGGBB. Opaque materials ignore the high byte.
        TextureRef CreateTexture(int width, int height, std::span<const std::uint32_t> rgb);
        // Check a surface variant even if its geometry is currently hidden.
        void PrepareSurface(SurfacePass pass);
        Submission Render(const Frame& frame);

        // A zero dimension suspends drawing and presentation until restored.
        void Resize(int width, int height);
        void Draw(const Camera& camera, std::span<const Instance> boxes);
        // Screen-aligned boxes in pixel coordinates, X right and Z down.
        void Overlay(std::span<const Instance> boxes);
        // Upload a CPU-drawn interface and copy a shared view into its client
        // rectangle on the GPU. Pixels are 0xAARRGGBB. Both targets must be idle.
        void Compose(std::span<const std::uint32_t> pixels, const Device* view, int x, int y);
        // Validate every rectangle before changing the target. Regions are copied in order.
        struct Region { const Device* view; int x, y; };
        void Compose(std::span<const std::uint32_t> pixels, std::span<const Region> regions);
        // Restore a rectangular portion of the interface above all viewports.
        struct InterfaceRect { int x, y, width, height; };
        void Compose(std::span<const std::uint32_t> pixels, std::span<const Region> regions, InterfaceRect overlay);
        void Present();

        // Synchronous test readback, top-left origin, 0xRRGGBB. Call before Present.
        [[nodiscard]] std::uint32_t ReadPixel(int x, int y) const;
        [[nodiscard]] std::vector<std::uint32_t> ReadPixels(int x, int y, int width, int height) const;
        void CaptureBmp(const std::filesystem::path& output) const;
        [[nodiscard]] std::string Adapter() const;
        // Latest completed timestamp interval. Zero until available.
        [[nodiscard]] double GpuMilliseconds() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
