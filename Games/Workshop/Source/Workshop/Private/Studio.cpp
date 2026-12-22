#include "Studio.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numbers>
#include <stdexcept>

namespace Ace::Workshop
{
    Studio Read(const Projects::Project& project)
    {
        std::ifstream input(project.scene);
        std::string magic, view, paint, extra;
        int version{}, yaw{}, tilt{};
        Studio room{};
        if (!(input >> magic >> version >> view >> yaw >> tilt >> paint >> std::hex >> room.wall)
            || magic != "AceStudio" || version != 2 || view != "View" || paint != "Paint"
            || yaw < -90 || yaw > 0 || tilt < 15 || tilt > 75 || room.wall > 0xffffff
            || (input >> extra) || input.bad())
            throw std::runtime_error("Invalid Workshop scene " + project.scene.string());
        constexpr float radians = std::numbers::pi_v<float> / 180.f;
        room.yaw = float(yaw) * radians;
        room.tilt = float(tilt) * radians;
        room.span = float(project.values.at("ViewSpan"));
        room.lamp = project.values.at("LampOn") == 1;
        return room;
    }

    void Leaf(std::vector<RHI::Instance>& boxes, Scene::Vec3 hinge, float side, float angle, unsigned color)
    {
        constexpr unsigned dark = 0x253447, ivory = 0xffeed2;
        const float c = std::cos(angle), s = std::sin(angle);
        const auto part = [&](float offset, float y, float z, float w, float h, float depth, unsigned tint) {
            const float dx = -side * offset;
            boxes.push_back({hinge.x + dx * c + z * s, hinge.y + y,
                hinge.z - dx * s + z * c, w, h, depth, tint, angle});
        };
        part(.52f, 1.39f, 0, 1.016f, 2.58f, .16f, color);
        part(.52f, 1.94f, .1f, .7f, .58f, .07f, dark);
        part(.52f, 1.94f, .15f, .57f, .44f, .05f, 0xa7eced);
        part(.52f, .54f, .1f, .82f, .47f, .06f, 0x287a81);
        part(.86f, 1.25f, .15f, .08f, .4f, .14f, ivory);
    }

    std::vector<RHI::Instance> Studio::Draw(Travel travel, std::vector<Fixture>* groups) const
    {
        std::vector<RHI::Instance> boxes;
        boxes.reserve(240);
        const auto group = [&](const char* name, Scene::Vec3 origin) {
            if (groups)
                groups->push_back({name, boxes.size(), origin});
        };
        const auto box = [&](float x, float y, float z, float w, float h, float d, std::uint32_t color) {
            boxes.push_back({x, y, z, w, h, d, color});
        };
        constexpr unsigned dark = 0x253447, steel = 0x61778a, trim = 0xa2c2bf, copper = 0xff9556;
        constexpr unsigned oak = 0xe7a968, ivory = 0xffeed2, jade = 0x50c5ad;
        const auto light = lamp ? 0xfff1a8u : 0x526576u;
        const auto signal = panels[0].door.open || panels[1].door.open ? 0x70ffe5u : 0xff9556u;

        // Floating base, tongue-and-groove floor and two open walls.
        group("Floor deck", {0, 0, 0});
        box(0, -.38f, 0, 7.7f, .34f, 5.7f, dark);
        box(0, -.25f, 0, 8.07f, .1f, 6.07f, jade);
        box(0, -.14f, 0, 8.15f, .19f, 6.15f, steel);
        for (int i = 0; i < 16; ++i)
        {
            constexpr unsigned boards[]{0xc78652, 0xe2a467, 0xd89558, 0xd29261};
            box(-3.75f + .5f * float(i), -.025f, 0, .487f, .05f, 6, boards[i % 4]);
        }
        group("Back wall", {0, 0, -2.98f});
        box(0, 1.72f, -2.98f, 8.1f, 3.44f, .16f, wall);
        group("Side wall", {-3.98f, 0, 0});
        box(-3.98f, 1.72f, 0, .16f, 3.44f, 6, 0x52798b);
        group("Wall trim", {0, 0, 0});
        box(0, 3.48f, -2.98f, 8.16f, .12f, .24f, trim);
        box(-3.98f, 3.48f, .02f, .24f, .12f, 6.16f, trim);
        for (float x : {-3.87f, -.15f, 3.93f})
            box(x, 1.72f, -2.87f, .2f, 3.44f, .22f, dark);
        box(-3.94f, 1.72f, 2.93f, .22f, 3.44f, .18f, dark);
        box(-3.84f, .14f, 0, .13f, .28f, 6, dark);
        box(0, .14f, -2.84f, 7.9f, .28f, .13f, dark);

        // Clerestory with three inset panes and a deep sill.
        group("Window", {-3.86f, 2.13f, .44f});
        box(-3.86f, 2.13f, .44f, .13f, 1.84f, 4.12f, dark);
        for (float z : {-.86f, .44f, 1.74f})
        {
            box(-3.78f, 2.13f, z, .05f, 1.64f, 1.21f, 0x89e2eb);
            box(-3.74f, 1.7f, z, .05f, .78f, 1.21f, 0x5ca7c4);
            box(-3.71f, 2.73f, z, .025f, .07f, 1.18f, ivory);
        }
        box(-3.7f, 1.2f, .44f, .46f, .11f, 4.19f, oak);

        // Rotate each door and its fittings around the outer hinge in meters.
        constexpr float center = 1.82f;
        group("Portal", {1.82f, 0, -2.7f});
        box(center, 1.37f, -2.7f, 2.25f, 2.74f, .16f, 0x111f2e);
        box(center, 2.89f, -2.43f, 3.63f, .28f, .4f, dark);
        box(center, 2.88f, -2.21f, .98f, .09f, .08f, signal);
        box(center, .05f, -2.39f, 2.64f, .1f, .79f, steel);
        for (float side : {-1.f, 1.f})
        {
            const auto index = side < 0.f ? 0u : 1u;
            const auto& panel = panels[index];
            const float angle = side * travel[index] * panel.door.angle * std::numbers::pi_v<float> / 180.f;
            group(side < 0 ? "Left jamb" : "Right jamb", {center + 1.17f * side, 0, -2.4f});
            box(center + 1.17f * side, 1.37f, -2.4f, .2f, 2.74f, .27f, dark);
            group("", {}); // The room map uses the original moving door prefab here.
            Leaf(boxes, panel.hinge, side, angle, panel.mesh.color);
        }
        group("Wall switch", {.23f, 1.14f, -2.72f});
        box(.23f, 1.14f, -2.72f, .35f, .55f, .26f, dark);
        box(.23f, 1.17f, -2.56f, .19f, .2f, .11f, signal);

        // Bench, tool board, sketch and articulated task light.
        group("Tool rack", {-2.01f, 2.14f, -2.76f});
        box(-2.01f, 2.14f, -2.76f, 3.12f, 1.5f, .17f, dark);
        for (int row = 0; row < 4; ++row)
            box(-2.01f, 1.65f + .33f * float(row), -2.65f, 2.88f, .035f, .055f, steel);
        for (int i = 0; i < 6; ++i)
        {
            const float x = -3.13f + float(i) * .44f;
            box(x, 2.15f, -2.57f, .06f, .75f, .06f, trim);
            box(x, 1.85f, -2.52f, .14f, .38f, .14f, i % 2 ? copper : jade);
            box(x, 2.54f, -2.55f, i < 3 ? .28f : .11f, .13f, .12f, ivory);
        }
        group("Workbench", {-2, 0, -2});
        for (float x : {-3.32f, -.75f})
            for (float z : {-2.42f, -1.55f})
                box(x, .52f, z, .16f, 1.04f, .16f, dark);
        box(-2, 1.07f, -2, 3.13f, .17f, 1.28f, oak);
        box(-2.77f, .62f, -2, .86f, .74f, .87f, steel);
        for (float y : {.42f, .78f})
        {
            box(-2.77f, y, -1.54f, .8f, .31f, .09f, 0x316b7b);
            box(-2.77f, y, -1.47f, .35f, .045f, .06f, trim);
        }
        group("Drawing", {-1.75f, 1.17f, -1.91f});
        box(-1.75f, 1.17f, -1.91f, 1.1f, .025f, .76f, lamp ? 0x78b8cf : 0x4272a0);
        for (float x : {-2.21f, -1.28f})
            box(x, 1.19f, -1.91f, .018f, .02f, .65f, ivory);
        for (float z : {-2.24f, -1.58f, -1.74f})
            box(-1.75f, 1.19f, z, .95f, .02f, .018f, ivory);
        group("Task lamp", {-.85f, 1.16f, -2});
        box(-.85f, 1.21f, -2, .39f, .1f, .4f, dark);
        box(-.85f, 1.68f, -2, .085f, .89f, .08f, copper);
        box(-1.09f, 2.1f, -2, .57f, .09f, .09f, copper);
        box(-1.4f, 2.04f, -2, .49f, .2f, .43f, copper);
        box(-1.4f, 1.9f, -2, .44f, .09f, .38f, light);
        group("Overhead light", {-2, 3.08f, -2.58f});
        box(-2, 3.08f, -2.58f, 2.9f, .09f, .22f, light);

        // Woven mat, stool, planter and storage cases in the foreground.
        group("Woven mat", {-.55f, 0, .55f});
        box(-.55f, .013f, .55f, 3.8f, .02f, 2.55f, 0x1b5466);
        box(-.55f, .028f, .55f, 3.52f, .015f, 2.27f, 0x298485);
        for (float z : {-.46f, -.35f, 1.45f, 1.56f})
            box(-.55f, .04f, z, 3.5f, .012f, .045f, 0x7ed2ae);
        group("Stool", {-1.66f, 0, -.44f});
        for (float x : {-1.92f, -1.4f})
            for (float z : {-.7f, -.18f})
                box(x, .38f, z, .075f, .69f, .075f, dark);
        box(-1.66f, .74f, -.44f, .78f, .14f, .78f, copper);
        group("Planter", {-3.16f, 0, 2.11f});
        box(-3.16f, .36f, 2.11f, .74f, .72f, .76f, ivory);
        box(-3.16f, .71f, 2.11f, .83f, .11f, .86f, copper);
        for (int i = 0; i < 7; ++i)
        {
            const float angle = float(i) * .9f;
            box(-3.16f + .28f * std::sin(angle), 1.07f + .1f * float(i % 3), 2.11f + .27f * std::cos(angle),
                .28f, .68f + .2f * float(i % 3), .28f, i % 2 ? 0x3c9f79 : 0x81d386);
        }
        group("Tool cases", {2.8f, 0, 1.7f});
        for (int i = 0; i < 2; ++i)
        {
            const float x = 2.8f - float(i) * .23f;
            const float y = .32f + float(i) * .65f;
            box(x, y, 1.7f, 1.27f, .6f, .94f, i ? copper : dark);
            box(x, y + .25f, 1.7f, 1.31f, .13f, .98f, i ? 0xffc26e : steel);
            for (float offset : {-.41f, .41f})
                box(x + offset, y + .15f, 1.7f, .11f, .39f, 1.02f, dark);
            box(x, y, 2.21f, .41f, .1f, .08f, trim);
        }
        return boxes;
    }
}
