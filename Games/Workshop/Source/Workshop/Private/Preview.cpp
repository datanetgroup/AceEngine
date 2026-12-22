#include "Preview.h"

#include <Viewport/Viewport.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace Ace::Workshop
{
    void Finish(std::span<Render::Item> parts)
    {
        for (auto& part : parts)
        {
            auto& m = part.material;
            switch (m.tint)
            {
            case 0xc78652: case 0xe2a467: case 0xd89558: case 0xd29261: case 0xe7a968:
                m.texture = Render::Timber;
                break;
            case 0x298485:
                m.texture = Render::Checker;
                m.tileU = 9;
                m.tileV = 6;
                break;
            case 0xfff1a8: case 0x70ffe5: case 0x89e2eb:
                m.unlit = true;
                break;
            default: break;
            }
        }
    }

    std::vector<Render::Item> ExtractStudio(const Studio& room, Travel travel)
    {
        auto parts = Render::Extract(room.Draw(travel));
        Finish(parts);
        parts.push_back({parts.size() + 1, Render::Spindle,
            Render::Transform::Local({-2.89f, 1.41f, -1.96f}, {}, {.54f, .51f, .54f}),
            {0xff8251, Render::Checker, 6, 1}});
        parts.push_back({parts.size() + 1, Render::Spindle,
            Render::Transform::Local({-2.49f, 1.305f, -1.69f}, {}, {.31f, .3f, .31f}), {0x70ffe5}});
        return parts;
    }

    Render::Camera Lens(const Studio& room, Render::Projection projection, int width, int height)
    {
        Render::Camera lens;
        lens.pivot = {0, projection == Render::Projection::Perspective ? .78f : 1.22f, 0};
        lens.yaw = room.yaw;
        lens.tilt = room.tilt;
        lens.span = room.span * std::max(1.f, float(height) / float(width));
        lens.distance = projection == Render::Projection::Perspective ? 1.45f * lens.span : 15.f;
        lens.projection = projection;
        return lens;
    }

    namespace
    {
        using Clock = std::chrono::steady_clock;
        constexpr int Width = 1280, Height = 720;

        struct Pane
        {
            App::Window window;
            RHI::Device device;
            Render::Viewport port;
            Clock::time_point nextTitle{};

            Pane(int width, int height, RHI::Device* source = nullptr)
                : window(L"Ace Workshop", width, height),
                  device(source ? RHI::Device(*source, window.Handle(), width, height)
                                : RHI::Device(window.Handle(), width, height)),
                  port(width, height) {}

            bool Update(const Render::Renderer& renderer, std::span<Render::Item> items, float seconds)
            {
                if (!window.Poll())
                {
                    port.Cancel(items);
                    return false;
                }
                port.view.Resize(window.Width(), window.Height(), window.DpiScale());
                return port.Update(renderer, items, Render::Sample(window, seconds));
            }

            bool Pressed(int key) const
            {
                return window.Focused() && !port.Dragging() && std::ranges::any_of(window.Events(), [&](auto& e) {
                    return e.input == App::Input::Key && e.value == key;
                });
            }

            void Present(const Render::Renderer& renderer, std::span<const Render::Item> items,
                         const wchar_t* name, bool main = false)
            {
                const auto stats = port.Draw(renderer, device, items);
                if (!port.view.Ready())
                    return;
                const auto now = Clock::now();
                if (now >= nextTitle)
                {
                    std::wostringstream title;
                    const auto tool = port.gizmo.tool;
                    title << L"Ace " << name << L"   |   "
                          << (tool == Render::Tool::Move ? L"Move" : tool == Render::Tool::Rotate ? L"Rotate" : L"Scale")
                          << (port.gizmo.local ? L" local" : L" world") << (port.gizmo.snapping ? L" + snap" : L"")
                          << L"   |   " << stats.visible << L" visible    " << stats.draws << L" draws    "
                          << stats.uploadedBytes << L" B    " << std::fixed << std::setprecision(2)
                          << stats.cpuMs << L" ms CPU    " << stats.gpuMs << L" ms GPU";
                    if (main)
                        title << L"   |   Tab second view    P isolate    F focus    RMB look    Alt + RMB orbit";
                    window.Title(title.str());
                    nextTitle = now + std::chrono::milliseconds(400);
                }
                device.Present();
            }
        };
    }

    void Preview(const Studio& room)
    {
        auto items = ExtractStudio(room, room.Target());
        Pane main(Width, Height);
        Render::Renderer renderer(main.device);
        main.port.view.Set(Lens(room, Render::Projection::Perspective, Width, Height));
        std::unique_ptr<Pane> side, isolated;
        std::span<Render::Item> part;
        auto last = Clock::now();
        for (;;)
        {
            const auto now = Clock::now();
            const auto seconds = std::chrono::duration<float>(now - last).count();
            last = now;
            if (!main.Update(renderer, items, seconds))
                break;
            if (main.Pressed(9))
            {
                if (side)
                {
                    side->port.Cancel(items);
                    side.reset();
                }
                else
                {
                    side = std::make_unique<Pane>(800, 600, &main.device);
                    side->port.view.Set(Lens(room, Render::Projection::Orthographic, 800, 600));
                    side->port.view.Axis(Render::AxisView::Top);
                    side->port.options.grid = true;
                }
            }
            if (main.Pressed('P'))
            {
                if (isolated)
                {
                    isolated->port.Cancel(part);
                    isolated.reset();
                }
                else
                {
                    const auto& selection = main.port.options.selected;
                    auto chosen = std::ranges::find_if(items, [&](auto& item) { return selection.contains(item.id); });
                    if (chosen == items.end())
                        chosen = std::ranges::find(items, Render::Spindle, &Render::Item::mesh);
                    part = {chosen, 1};
                    isolated = std::make_unique<Pane>(560, 560, &main.device);
                    isolated->port.view.Focus(renderer.Extent(part.front()));
                }
            }
            if (side && !side->Update(renderer, items, seconds))
                side.reset();
            if (isolated && !isolated->Update(renderer, part, seconds))
                isolated.reset();
            main.Present(renderer, items, L"Workshop", true);
            if (side)
                side->Present(renderer, items, L"Plan");
            if (isolated)
                isolated->Present(renderer, part, L"Part");
            if (!main.port.view.Ready() && !(side && side->port.view.Ready()) && !(isolated && isolated->port.view.Ready()))
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }

    void CapturePreview(const Studio& room, const std::string& path)
    {
        RHI::Device device(nullptr, Width, Height);
        Render::Renderer renderer(device);
        Render::Viewport port(Width, Height);
        port.view.Set(Lens(room, Render::Projection::Perspective, Width, Height));
        const auto parts = ExtractStudio(room, room.Target());
        port.Draw(renderer, device, parts);
        device.CaptureBmp(path);
    }

    void CheckViews(const Studio& room, bool hardware)
    {
        constexpr int width = 864, height = 486;
        std::unique_ptr<App::Window> first;
        if (hardware)
            first = std::make_unique<App::Window>(L"Workshop perspective", width, height, false);
        RHI::Device device(first ? first->Handle() : nullptr, width, height);
        Render::Renderer renderer(device);
        Render::Viewport main(width, height);
        main.view.Set(Lens(room, Render::Projection::Perspective, width, height));
        auto items = ExtractStudio(room, room.Target());
        // Isolate the same spool shown on the bench, keeping the shared resource alive.
        const auto spindle = std::ranges::find(items, Render::Spindle, &Render::Item::mesh);
        if (spindle == items.end())
            throw std::runtime_error("Missing test mesh");
        RHI::Device asset(device, nullptr, 256, 256);
        Render::Viewport detail(256, 256);
        detail.view.Focus(renderer.Extent(*spindle));
        if (detail.Draw(renderer, asset, {spindle, 1}).visible != 1)
            throw std::runtime_error("Isolated mesh is invisible");
        const auto single = asset.ReadPixels(0, 0, 256, 256);
        {
            std::unique_ptr<App::Window> second;
            if (hardware)
                second = std::make_unique<App::Window>(L"Workshop plan", 480, 360, false);
            RHI::Device plan(device, second ? second->Handle() : nullptr, 480, 360);
            Render::Viewport side(480, 360);
            side.view.Set(Lens(room, Render::Projection::Orthographic, 480, 360));
            side.view.Axis(Render::AxisView::Top);
            side.options.grid = true;
            const auto stats = main.Draw(renderer, device, items);
            const auto other = side.Draw(renderer, plan, items);
            if (!stats.visible || !other.visible || !stats.uploadedBytes || stats.draws < 3)
                throw std::runtime_error("Missing view statistics");
            const auto mainPixels = device.ReadPixels(0, 0, width, height);
            const auto topPixels = plan.ReadPixels(0, 0, 480, 360);
            if (hardware)
            {
                device.Present();
                plan.Present();
            }
            spindle->transform.position = {.63f, .29f, .74f};
            main.Draw(renderer, device, items);
            side.Draw(renderer, plan, items);
            if (mainPixels == device.ReadPixels(0, 0, width, height) || topPixels == plan.ReadPixels(0, 0, 480, 360))
                throw std::runtime_error("Transform was not visible in both windows");
            if (hardware)
            {
                second->SetSize(736, 384);
                if (!first->Poll() || !second->Poll() || second->Width() != 736 || second->Height() != 384
                    || first->Width() != width || first->DpiScale() <= 0 || second->DpiScale() <= 0)
                    throw std::runtime_error("Independent resize failed");
            }
            side.view.Resize(736, 384, second ? second->DpiScale() : 1.5f);
            side.view.Orbit(-.12f, -.34f);
            side.Draw(renderer, plan, items);
            const auto rim = spindle->transform.Point({.39f, .5f, 0});
            const auto projected = side.view.Project(rim);
            const auto hit = projected ? renderer.Pick(side.view, items, *projected) : std::nullopt;
            if (!hit || hit->id != spindle->id)
                throw std::runtime_error("Reprojected pick missed the spool after resize");
            if (hardware)
                plan.Present();
            std::cout << "Workshop " << device.Adapter() << " views=" << width << "x" << height
                      << "+480x360->736x384+256x256 visible=" << stats.visible
                      << " draws=" << stats.draws << " uploaded=" << stats.uploadedBytes
                      << " picked=" << hit->id << '\n';
        }
        main.view.Orbit(.1f, 0);
        const auto restored = main.Draw(renderer, device, items);
        detail.view.Focus(renderer.Extent(*spindle));
        detail.Draw(renderer, asset, {spindle, 1});
        if (!restored.visible || !std::ranges::any_of(single, [&](auto p) { return p != single.front(); })
            || asset.ReadPixel(128, 128) == single.front())
            throw std::runtime_error("A sibling view invalidated the shared device");
        if (hardware)
            device.Present();
    }
}
