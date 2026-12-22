#pragma once

#include <RHI/Device.h>
#include <RTSSim/Navigation.h>

#include <array>

namespace Ace::RTS
{
    struct Pixel
    {
        float x, y;
    };

    class View
    {
    public:
        View(Footprint bounds, float span);
        void Resize(int width, int height);
        void Move(float horizontal, float vertical, float yaw, float zoom);
        [[nodiscard]] Pixel Project(Point p, float elevation = 0) const;
        [[nodiscard]] Point Ground(Pixel p) const;
        [[nodiscard]] const RHI::Camera& Camera() const { return camera; }
        [[nodiscard]] std::span<const Sim::Entity> Selection() const { return selection; }
        void Select(std::span<const UnitSnapshot> units, Pixel from, Pixel to, bool additive);
        void All(std::span<const UnitSnapshot> units);
        void Store(unsigned key);
        void Recall(unsigned key, std::span<const UnitSnapshot> units);
        void Clear() { selection.clear(); }
        [[nodiscard]] bool Selected(Sim::Entity id) const;

    private:
        Footprint bounds;
        RHI::Camera camera;
        float width = 1, height = 1;
        std::vector<Sim::Entity> selection;
        std::array<std::vector<Sim::Entity>, 10> saved;
    };

    // Copy complete rows and blend positions only when the entity identity matches.
    void Interpolate(std::span<const UnitSnapshot> previous, std::span<const UnitSnapshot> current,
                     float alpha, std::vector<UnitSnapshot>& output);
}
