#include "Preview.h"

#include <Assets/Package.h>
#include <Viewport/Viewport.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

namespace Ace::Workshop
{
    namespace
    {
        using namespace Render;

        void CheckGallery(Renderer& renderer, RHI::Device& device, std::vector<Item>& items)
        {
            if (items.size() != 9 || std::ranges::count(items, 1002, &Item::id) != 7)
                throw std::runtime_error("Expected nine parts in the standard gallery");
            Viewport port(640, 480);
            Camera camera;
            camera.pivot = {0, 0, 0};
            camera.distance = 6;
            camera.span = 6;
            camera.projection = Projection::Orthographic;
            port.view.Set(camera);
            port.view.Axis(AxisView::Front);
            port.options.selected = {1002};
            const auto before = items;
            const std::array down{App::Event{App::Input::Down, 360, 240}};
            port.Update(renderer, items, {true, false, false, 0, {}, Pixel{440, 240}, down});
            for (std::size_t i = 0; i < items.size(); ++i)
            {
                const auto offset = items[i].id == 1002 ? Vec3{1, 0, 0} : Vec3{};
                if (Length(items[i].transform.position - before[i].transform.position - offset) > .00001f)
                    throw std::runtime_error("Multipart asset did not move as a unit");
            }
            port.Cancel(items);
            for (std::size_t i = 0; i < items.size(); ++i)
                if (items[i].transform.position != before[i].transform.position)
                    throw std::runtime_error("Multipart cancel changed placement");

            const auto ink = std::ranges::find(items, 1003, &Item::id);
            if (ink == items.end())
                throw std::runtime_error("Missing Signal placement");
            auto cutout = *ink;
            cutout.transform = Transform::Local({0, -.6f, .5f});
            Item panel{777, Box, Transform::Local({0, 0, -.1f}, {}, {2, 2, .2f}), {0x274358}};
            const std::array pair{cutout, panel};
            port.options.selected.clear();
            port.options.unlit = true;
            port.Draw(renderer, device, pair);
            const auto sample = [&](int x, int y, Id expected, unsigned color) {
                const auto hit = renderer.Pick(port.view, pair, {float(x) + .5f, float(y) + .5f});
                if (!hit || hit->id != expected || device.ReadPixel(x, y) != color)
                    throw std::runtime_error("Alpha, texture origin or picking mismatch at " + std::to_string(x)
                        + "," + std::to_string(y));
            };
            sample(320, 240, 777, 0x274358);
            sample(320, 200, 1003, 0xffac39);
            sample(320, 279, 1003, 0x1bc8a7);
            port.options.unlit = false;
            port.options.sun = {0, 0, 1};
            port.Draw(renderer, device, pair);
            const auto clear = device.ReadPixel(320, 240);
            port.options.shadows = false;
            port.Draw(renderer, device, pair);
            if (clear != device.ReadPixel(320, 240))
                throw std::runtime_error("Transparent pixels cast a shadow");
            // Move the eye off-axis to see the opaque tip's shadow on the backing.
            port.view.Orbit(.55f, 0);
            const auto mark = port.view.Project({0, .5f, 0}).value();
            port.Draw(renderer, device, pair);
            const auto lit = device.ReadPixel(int(mark.x), int(mark.y));
            port.options.shadows = true;
            port.Draw(renderer, device, pair);
            if (lit == device.ReadPixel(int(mark.x), int(mark.y)))
                throw std::runtime_error("Opaque part of cutout did not cast a shadow");
            std::cout << "Gallery passed 3 models, 9 parts, shared pivot, UV, MASK, picking and shadows\n";
        }

        void Frame(Viewport& port, const Renderer& renderer, std::vector<Item>& items)
        {
            if (items.empty())
                throw std::invalid_argument("No gallery placements");
            auto box = renderer.Extent(items.front());
            for (const auto& item : items)
            {
                const auto bounds = renderer.Extent(item);
                box.Include(bounds.low);
                box.Include(bounds.high);
            }
            Camera camera;
            camera.yaw = -.23f;
            camera.tilt = .28f;
            port.view.Set(camera);
            port.view.Focus(box);
            camera = port.view.State();
            camera.pivot.y -= .29f * (box.high.y - box.low.y);
            port.view.Set(camera);
            port.view.Zoom(1.7f);
            // Presentation plinths are generated here, outside the asset package.
            const float length = (box.high.x - box.low.x) + 1.2f;
            const float width = (box.high.z - box.low.z) + 1.4f;
            const auto base = box.Center();
            const auto slab = [&](float offset, float outset, unsigned color) {
                const auto id = Id{1} << 40 | items.size();
                items.push_back({id, Box, Transform::Local({base.x, box.low.y - offset, base.z}, {},
                    {length + outset, .1f, width + outset}), {color}});
            };
            slab(.05f, 0, 0x425973);
            slab(.1f, -.014f, 0x47d7bb);
            slab(.19f, -.02f, 0x213447);
        }
    }

    int Gallery(std::span<const std::string> args)
    {
        const bool verify = args[0] == "--check-gallery";
        const bool capture = !verify && args.size() == 4 && args[2] == "--capture";
        if (!capture && args.size() != 2)
            throw std::invalid_argument("Expected --gallery FILE.acepack [--capture FILE.bmp]");
        constexpr int width = 1280, height = 720;
        const auto package = Assets::Load(args[1]);
        std::optional<App::Window> window;
        if (!verify && !capture)
            window.emplace(L"Ace Gallery   |   F frame    RMB look    Alt + RMB orbit    Tap W E R for tools    Esc close",
                width, height);
        RHI::Device device(window ? window->Handle() : nullptr, width, height);
        Render::Renderer renderer(device);
        auto items = renderer.Load(device, package);
        if (verify)
        {
            CheckGallery(renderer, device, items);
            return 0;
        }
        Render::Viewport port(width, height);
        Frame(port, renderer, items);
        if (capture)
        {
            port.Draw(renderer, device, items);
            device.CaptureBmp(args[3]);
            return 0;
        }

        using Clock = std::chrono::steady_clock;
        auto last = Clock::now();
        while (window->Poll())
        {
            const auto now = Clock::now();
            const auto seconds = std::chrono::duration<float>(now - last).count();
            last = now;
            port.view.Resize(window->Width(), window->Height(), window->DpiScale());
            if (!port.Update(renderer, items, Render::Sample(*window, seconds)))
                break;
            port.Draw(renderer, device, items);
            if (port.view.Ready())
                device.Present();
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        return 0;
    }
}
