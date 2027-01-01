#include <RHI/Device.h>
#include <TestSupport/Checks.h>

#include <array>
#include <vector>

void RunRHITests()
{
    using namespace Ace::RHI;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;
    Device device(nullptr, 96, 96);
    Check(!device.Adapter().empty(), "Missing adapter");
    ExpectThrow([&] { device.PrepareSurface(static_cast<SurfacePass>(99)); }, "Unknown surface pass accepted");
    for (const auto pass : {SurfacePass::Opaque, SurfacePass::Masked, SurfacePass::Translucent})
    {
        device.PrepareSurface(pass);
        device.PrepareSurface(pass);
    }
    constexpr Camera top{0, 0, 0, 1.57079633f, 12};
    constexpr std::array boxes{
        Instance{0, 1, 0, 2, 1, 2, 0xed4155},
        Instance{4, 1, -3, 1, 1, 1, 0x0088ee},
        Instance{0, -0.5f, 0, 10, 1, 10, 0x4c7036}
    };
    device.Draw(top, boxes);
    Check(device.ReadPixel(48, 48) == 0xed4155, "Ground obscured nearer instance");
    Check(device.ReadPixel(80, 24) == 0x0088ee, "Camera projection or RGB packing failed");
    Check(device.ReadPixel(24, 48) == 0x4c7036, "Ground absent");
    device.Overlay(std::array{Instance{48, 0, 48, 12, 0, 12, 0xffdd22}});
    Check(device.ReadPixel(48, 48) == 0xffdd22, "Screen overlay missing");
    device.Draw(top, std::array{Instance{0, 1, 0, 6, 1, 1, 0x55ccaa, 1.57079633f}});
    Check(device.ReadPixel(48, 64) == 0x55ccaa && device.ReadPixel(64, 48) != 0x55ccaa,
        "Rotated box did not turn about its center");
    device.Resize(0, 96);
    device.Draw(top, {});
    device.Present();
    ExpectThrow([&] { (void)device.ReadPixel(0, 0); }, "Readback during minimize");
    ExpectThrow([&] { device.Resize(-1, 2); }, "Negative target width");
    device.Resize(160, 80);
    ExpectThrow([&] { device.Draw({}, {}); }, "Invalid camera accepted");
    std::vector<Instance> batch(50000, Instance{100, 0, 0, 1, 1, 1, 0xabcdef});
    batch.back() = boxes[1];
    device.Draw({4, -3, 1, 1.5f, 12}, batch);
    Check(device.ReadPixel(80, 40) == 0x0088ee, "Last instance lost after buffer growth");
    device.Draw(top, {});
    Check(device.ReadPixel(80, 40) != 0x0088ee, "Old frame contents retained");

    const std::array triangle{
        MeshVertex{-.7f, -.7f, .4f, 0, 0, -1, 0, 0},
        MeshVertex{.7f, -.7f, .4f, 0, 0, -1, 1, 0},
        MeshVertex{0, .7f, .4f, 0, 0, -1, .5f, 1}
    };
    ExpectThrow([&] { device.CreateGeometry(triangle, std::array{0u, 1u, 3u}); }, "Bad mesh index");
    ExpectThrow([&] { device.CreateTexture(2, 1, std::array{0u}); }, "Bad texture size");
    const auto mesh = device.CreateGeometry(triangle, std::array{0u, 1u, 2u});
    const auto texture = device.CreateTexture(1, 1, std::array{0xffffffu});
    std::array models{Model{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, 0x55ccaa, Selected | Unlit, 1, 1}};
    const std::array batches{Batch{mesh, texture, models}};
    ViewUniforms view{};
    view.clip = {Float4{1, 0, 0, 0}, Float4{0, 1, 0, 0}, Float4{0, 0, 1, 0}, Float4{0, 0, 0, 1}};
    view.light = {view.clip[0], view.clip[1], view.clip[2]};
    view.sun = {0, 0, -1, .75f};
    const Frame frame{view, batches, {}, {}};
    const auto stats = device.Render(frame);
    Check(stats.draws == 3 && stats.uploadedBytes == sizeof(Model) + sizeof(ViewUniforms),
        "Expected shadow, color and outline with one model upload");
    Check(device.ReadPixel(80, 40) == 0x55ccaa, "Indexed triangle did not render");
    {
        Device second(device, nullptr, 112, 64);
        Check(second.SharesResources(device), "Separate GPU device for shared view");
        models[0].color = 0xffcc11;
        second.Render(frame);
        Check(second.ReadPixel(56, 32) == 0xffcc11 && device.ReadPixel(80, 40) == 0x55ccaa, "View contamination");
        const std::vector<std::uint32_t> framePixels(160 * 80, 0xff1a5d27);
        device.Compose(framePixels, &second, 16, 8);
        Check(device.ReadPixel(4, 4) == 0x1a5d27 && device.ReadPixel(72, 40) == 0xffcc11,
            "Canvas channels or GPU viewport offset");
        ExpectThrow([&] { device.Compose(framePixels, &second, 60, 0); }, "Out of bounds blit");
        ExpectThrow([&] { device.Compose(framePixels, &device, 0, 0); }, "Copied view onto itself");
        Device third(device, nullptr, 40, 64);
        models[0].color = 0x37bfe3;
        third.Render(frame);
        const std::array regions{Device::Region{&second, 0, 8}, Device::Region{&third, 120, 8}};
        device.Compose(framePixels, regions);
        Check(device.ReadPixel(56, 40) == 0xffcc11 && device.ReadPixel(115, 40) == 0x1a5d27
            && device.ReadPixel(140, 40) == 0x37bfe3, "Missing shared view or interface gutter");
        const std::array badRegions{Device::Region{&third, 40, 0}, Device::Region{&second, 50, 0}};
        ExpectThrow([&] { device.Compose(framePixels, badRegions); }, "Invalid second region");
        ExpectThrow([&] { device.Compose(framePixels, regions, {150, 6, 11, 48}); }, "Invalid overlay");
        Check(device.ReadPixel(56, 40) == 0xffcc11, "Partial viewport composition");
        auto menu = framePixels;
        menu.at(40 * 160 + 56) = 0xff8a6312;
        device.Compose(menu, regions, {30, 20, 64, 34});
        Check(device.ReadPixel(56, 40) == 0x8a6312 && device.ReadPixel(140, 40) == 0x37bfe3,
            "Overlay pixels or view underneath");
        models[0].color = 0xffcc11;
        second.Resize(0, 0);
        Check(second.Render(frame).draws == 0, "Suspended view drew");
        second.Resize(64, 96);
        second.Render(frame);
        Check(second.ReadPixel(32, 48) == 0xffcc11, "Lost mesh on resize");
    }
    device.Render(frame);
    Check(device.ReadPixel(80, 40) == 0xffcc11, "Lost shared mesh after closing view");
    Device foreign(nullptr, 96, 96);
    ExpectThrow([&] { foreign.Render(frame); }, "Foreign resource accepted");
}
