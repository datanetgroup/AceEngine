#pragma once

#include "Runner.h"
#include <RTSPresentation/View.h>

#include <optional>

namespace Ace::Sandbox
{
    class Scene
    {
    public:
        Scene(const Project& project, bool march);
        void Draw(RHI::Device& device, const Display& display, int width, int height, double frameMs);
        void Resize(int width, int height);
        void Input(RTS::Pixel pixel, bool additive);
        [[nodiscard]] Command Order(Action action, RTS::Pixel pixel) const;

        RTS::View view;
        RTS::Pixel cursor{};
        std::optional<RTS::Pixel> drag;
        bool inside{};
        std::vector<RTS::UnitSnapshot> units;

    private:
        void Terrain(const Level& level);
        void Hud(const Display& display, int width, int height, double frameMs, double gpuMs, float alpha);
        void Rect(float x, float y, float width, float height, std::uint32_t color);
        void Text(int x, int y, const std::string& text, std::uint32_t color, int scale = 2);
        bool march;
        std::vector<RHI::Instance> terrain, boxes, overlay;
        RTS::NavGrid map;
    };
}
