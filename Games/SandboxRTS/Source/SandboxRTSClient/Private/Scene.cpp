#include "Scene.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace Ace::Sandbox
{
    namespace
    {
        constexpr unsigned Panel = 0x0e1c29, Muted = 0x99b3bd, White = 0xe7f4ee;
        constexpr unsigned Mint = 0x71edc6, Gold = 0xffc767, Coral = 0xff735e;
        constexpr unsigned Blue = 0x54cdff;
        constexpr RTS::Footprint MarchBounds{-2000, -2000, 4000, 4000};
        constexpr std::string_view Characters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.-/+:";

        // Five columns per glyph, top pixel in the low bit.
        constexpr unsigned char Glyphs[][5]{
            {62,81,73,69,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},{24,20,18,127,16},
            {39,69,69,69,57},{62,73,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,73,62},
            {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},
            {127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},
            {127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
            {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
            {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},{3,4,120,4,3},
            {97,81,73,69,67},{0,96,96,0,0},{8,8,8,8,8},{64,48,8,6,1},{8,8,62,8,8},{0,54,54,0,0}
        };
        static_assert(std::size(Glyphs) == Characters.size());

        std::string Decimal(double value)
        {
            std::ostringstream stream;
            stream << std::fixed << std::setprecision(1) << value;
            return stream.str();
        }

        constexpr std::array Reasons{"IDLE", "PENDING", "UNREACHABLE", "MOVING", "YIELDING", "STUCK", "ARRIVED"};
    }

    Scene::Scene(const Project& project, bool scale)
        : view(scale ? MarchBounds : project.level.camera, scale ? 220.f : float(project.viewSpan)), march(scale),
          map(project.level.width, project.level.height)
    {
        Terrain(project.level);
        boxes.reserve(terrain.size() + (march ? 50000 : 1000));
    }

    void Scene::Terrain(const Level& level)
    {
        const auto bounds = march ? MarchBounds : RTS::Footprint{0, 0, level.width, level.height};
        const auto width = float(bounds.width), depth = float(bounds.height);
        const float x = float(bounds.x) + width / 2, z = float(bounds.z) + depth / 2;
        terrain.push_back({x, -.55f, z, width, 1, depth, 0x273e43});
        const int interval = march ? 50 : 5;
        const float line = march ? .25f : .07f;
        for (int i = 0; i <= bounds.width; i += interval)
            terrain.push_back({float(bounds.x + i), -.03f, z, line, .02f, depth, 0x385459});
        for (int i = 0; i <= bounds.height; i += interval)
            terrain.push_back({x, -.03f, float(bounds.z + i), width, .02f, line, 0x385459});
        if (march)
            return;

        for (const auto& spawn : level.spawns)
        {
            const auto a = spawn.area;
            const auto color = spawn.team == 1 ? 0x27627du : 0x734244u;
            const float cx = float(a.x) + float(a.width) / 2, cz = float(a.z) + float(a.height) / 2;
            terrain.push_back({cx, 0, cz, float(a.width + 2), .02f, float(a.height + 2), color});
            terrain.push_back({cx, .018f, cz, float(a.width) + 1.65f, .01f, float(a.height) + 1.65f, 0x26373e});
        }
        for (const auto a : level.blockers)
        {
            map.SetBlocked(a, true);
            const auto w = float(a.width), h = float(a.height);
            const float cx = float(a.x) + w / 2, cz = float(a.z) + h / 2;
            terrain.push_back({cx + .5f, .01f, cz + .6f, w, .03f, h, 0x182b32});
            terrain.push_back({cx, 1.05f, cz, w, 2.1f, h, 0x718189});
            for (int i = 0; i < std::max(a.width, a.height); i += 4)
            {
                const auto length = float(std::min(4, std::max(a.width, a.height) - i));
                const float offset = float(i) + length / 2;
                const bool vertical = h >= w;
                terrain.push_back({vertical ? cx : float(a.x) + offset, 2.16f, vertical ? float(a.z) + offset : cz,
                    (vertical ? w : length) - .16f, .16f, (vertical ? length : h) - .16f, 0xb5b8af});
            }
            for (float end : {-1.f, 1.f})
                terrain.push_back({cx + (w > h ? end * (w / 2 - .45f) : 0), 2.27f,
                    cz + (h >= w ? end * (h / 2 - .45f) : 0), w > h ? .35f : w - .6f,
                    .08f, h >= w ? .35f : h - .6f, Gold});
        }
    }

    void Scene::Resize(int width, int height)
    {
        view.Resize(width, height);
    }

    void Scene::Input(RTS::Pixel pixel, bool additive)
    {
        if (drag)
            view.Select(units, *drag, pixel, additive);
        drag.reset();
    }

    Command Scene::Order(Action action, RTS::Pixel pixel) const
    {
        const auto ids = view.Selection();
        return {action, {ids.begin(), ids.end()}, action == Action::Stop ? RTS::Point{} : view.Ground(pixel)};
    }

    void Scene::Draw(RHI::Device& device, const Display& display, int width, int height, double frameMs)
    {
        const auto& current = *display.current;
        const auto seconds = std::chrono::duration<float>(Clock::now() - display.published).count();
        const float alpha = display.paused ? 1.f : std::clamp(seconds * Sim::FixedStepClock::Hz, 0.f, 1.f);
        RTS::Interpolate(display.previous->units, current.units, alpha, units);
        boxes.assign(terrain.begin(), terrain.end());
        if (current.objective)
        {
            const auto& beacon = *current.objective;
            const auto color = beacon.wonAt ? Mint : beacon.deadline ? Blue : Gold;
            constexpr float cx = float(PassBeacon.center.x) / 100, cz = float(PassBeacon.center.z) / 100;
            constexpr float radius = float(PassBeacon.halfWidth) / 100;
            for (float side : {-1.f, 1.f})
            {
                boxes.push_back({cx + side * radius, .055f, cz, .15f, .09f, radius * 2, color});
                boxes.push_back({cx, .055f, cz + side * radius, radius * 2, .09f, .15f, color});
                for (float edge : {-1.f, 1.f})
                {
                    const auto x = cx + side * radius, z = cz + edge * radius;
                    boxes.push_back({x, .55f, z, .48f, 1.1f, .48f, Panel});
                    boxes.push_back({x, 1.3f, z, .64f, .45f, .64f, color});
                }
            }
        }
        for (std::size_t i = 0; i < units.size(); ++i)
        {
            const auto& unit = units[i];
            const float x = float(unit.position.x) * .01f, z = float(unit.position.z) * .01f;
            const bool selected = view.Selected(unit.id);
            const auto color = unit.owner == 1 ? Blue : Coral;
            if (march)
            {
                const auto p = view.Project(unit.position);
                if (p.x < -50 || p.y < -50 || p.x > float(width + 50) || p.y > float(height + 50))
                    continue;
                boxes.push_back({x, .45f, z, 1, 1, 1, selected ? Mint : color});
                continue;
            }
            boxes.push_back({x, .06f, z, .92f, .06f, .92f, selected ? Mint : 0x172a36});
            boxes.push_back({x, .46f, z, .68f, .74f, .68f, color});
            boxes.push_back({x, .93f, z, .41f, .2f, .41f, selected ? White : color});
            if (selected && current.traces[i].route)
            {
                const auto& trace = current.traces[i];
                const auto marker = trace.reason == RTS::WaitReason::Unreachable ? Coral : Gold;
                boxes.push_back({float(trace.slot.x) / 100, .1f, float(trace.slot.z) / 100, .36f, .04f, .36f, marker});
            }
        }
        if (!march && inside && !drag && !view.Selection().empty())
        {
            const auto point = view.Ground(cursor);
            const int count = static_cast<int>(view.Selection().size());
            if (RTS::InBounds(point))
            {
                const auto layout = Arrange(count, point);
                for (int i = 0; i < count; ++i)
                {
                    const auto slot = layout.Slot(i);
                    const bool open = map.Walkable(map.ToCell(slot));
                    boxes.push_back({float(slot.x) / 100, open ? .12f : 2.4f, float(slot.z) / 100,
                        .5f, .04f, .5f, open ? Mint : Coral});
                }
            }
        }
        device.Draw(view.Camera(), boxes);
        overlay.clear();
        Hud(display, width, height, frameMs, device.GpuMilliseconds(), alpha);
        device.Overlay(overlay);
    }

    void Scene::Rect(float x, float y, float width, float height, std::uint32_t color)
    {
        overlay.push_back({x + width / 2, 0, y + height / 2, width, 0, height, color});
    }

    void Scene::Text(int x, int y, const std::string& text, std::uint32_t color, int scale)
    {
        for (char c : text)
        {
            const auto index = Characters.find(c);
            if (index != std::string_view::npos)
                for (int col = 0; col < 5; ++col)
                    for (int row = 0; row < 7; ++row)
                        if (Glyphs[index][col] & (1 << row))
                            Rect(float(x + col * scale), float(y + row * scale), float(scale), float(scale), color);
            x += 6 * scale;
        }
    }

    void Scene::Hud(const Display& display, int width, int height, double frameMs, double gpuMs, float alpha)
    {
        const auto& frame = *display.current;
        if (drag)
        {
            const float x = std::min(cursor.x, drag->x), y = std::min(cursor.y, drag->y);
            const float w = std::abs(cursor.x - drag->x), h = std::abs(cursor.y - drag->y);
            Rect(x, y, w, 1, Mint);
            Rect(x, y + h, w, 1, Mint);
            Rect(x, y, 1, h, Mint);
            Rect(x + w, y, 1, h, Mint);
        }
        const int scale = width >= 1150 ? 2 : 1;
        const int bar = scale * 24;
        Rect(0, 0, float(width), float(bar), Panel);
        Rect(0, 0, 5, float(bar), display.paused ? Gold : Mint);
        Text(10 * scale, 8 * scale, march ? "ACE / MARCH" : "ACE / SANDBOX", White, scale);
        Text(104 * scale, 8 * scale, display.paused ? "PAUSED" : "LIVE", display.paused ? Gold : Mint, scale);
        Text(158 * scale, 8 * scale, "TICK " + std::to_string(frame.tick), Muted, scale);
        Text(258 * scale, 8 * scale, "UNITS " + std::to_string(units.size()), White, scale);
        Text(353 * scale, 8 * scale, "SELECTED " + std::to_string(view.Selection().size()), Blue, scale);
        Text(466 * scale, 8 * scale, "PENDING " + std::to_string(frame.pending), Gold, scale);

        const int bottom = height - 33 * scale;
        Rect(0, float(bottom), float(width), float(33 * scale), Panel);
        Text(10 * scale, bottom + 6 * scale, "FRAME " + Decimal(frameMs) + " MS   GPU " + Decimal(gpuMs)
            + " MS   SIM " + Decimal(display.tickMs) + " MS   DEBT " + Decimal(display.debtMs)
            + " MS   BLEND " + Decimal(alpha), Muted, scale);
        Text(10 * scale, bottom + 20 * scale, march
            ? "WASD PAN   QE ROTATE   WHEEL ZOOM   SPACE PAUSE   N STEP   R RESET   ESC EXIT"
            : "WASD PAN   QE ROTATE   RMB MOVE   SHIFT QUEUE   X STOP   SPACE PAUSE   N STEP   R RESET   F5 SAVE",
            White, scale);

        if (!march && !view.Selection().empty())
        {
            const auto id = view.Selection().front();
            const auto& trace = frame.traces.at(id.slot);
            const auto pair = [](RTS::Point p) { return std::to_string(p.x) + "/" + std::to_string(p.z); };
            Rect(12, float(bar + 12), float(155 * scale), float(41 * scale), Panel);
            Text(20, bar + 12 + 5 * scale, "ROUTE " + std::to_string(trace.route) + "  "
                + Reasons.at(static_cast<std::size_t>(trace.reason)), Gold, scale);
            Text(20, bar + 12 + 17 * scale, "SLOT CM " + pair(trace.slot), White, scale);
            Text(20, bar + 12 + 29 * scale, "DESIRED " + pair(trace.desired), Mint, scale);
        }
        if (frame.objective)
        {
            const auto& beacon = *frame.objective;
            const int w = 172 * scale, x = width - w - 12, y = bar + 12;
            const auto color = beacon.wonAt ? Mint : beacon.deadline ? Blue : Gold;
            const auto remaining = beacon.deadline > frame.tick ? beacon.deadline - frame.tick : 0;
            const auto label = beacon.wonAt ? "CAPTURED  +" + std::to_string(beacon.points) + " PTS"
                : remaining ? "HOLD   " + Decimal(double(remaining) / Sim::FixedStepClock::Hz) + " S"
                : beacon.units.enemies ? std::string("CONTESTED") : std::string("CAPTURE THE BEACON");
            Rect(float(x), float(y), float(w), float(33 * scale), Panel);
            Rect(float(x), float(y), float(2 * scale), float(33 * scale), color);
            Text(x + 9 * scale, y + 6 * scale, label, color, scale);
            Text(x + 9 * scale, y + 20 * scale, "ALLIES " + std::to_string(beacon.units.allies) + "/"
                + std::to_string(PassBeacon.required) + "   ENEMIES " + std::to_string(beacon.units.enemies), White, scale);
        }
        if (display.rejected || !display.saved.empty())
        {
            Rect(12, float(bottom - 24 * scale), float(190 * scale), float(19 * scale), Panel);
            Text(20, bottom - 18 * scale, std::string(display.saved.empty() ? "" : "LOG SAVED   ")
                + "REJECTED " + std::to_string(display.rejected), display.rejected ? Coral : Mint, scale);
        }
    }
}
