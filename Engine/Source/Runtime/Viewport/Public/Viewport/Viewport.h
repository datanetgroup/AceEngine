#pragma once

#include <Application/Window.h>
#include <Renderer/Gizmo.h>

namespace Ace::Render
{
    struct InputFrame
    {
        bool focused{}, look{}, pan{};
        float seconds{};
        Vec3 fly{};
        std::optional<Pixel> cursor;
        std::span<const App::Event> events;
        Pixel arrows{}; // Right and up, independent of the transform shortcuts.
        bool boost{}, movementEnabled = true, orbit{};
        bool Turning() const { return look || orbit; }
    };

    // Input is sampled once per frame. A viewport never owns the scene.
    InputFrame Sample(const App::Window& window, float seconds);

    class Viewport
    {
    public:
        Viewport(int width, int height) : view(width, height) {}
        View view;
        Options options;
        Gizmo gizmo;
        float flySpeed = 5.f; // Meters per second along a camera axis.
        float orbitSensitivity = 1.f;
        bool invertY{}, reverseZoom{};

        bool Update(const Renderer& renderer, std::span<Item> scene, const InputFrame& input);
        Stats Draw(const Renderer& renderer, RHI::Device& device, std::span<const Item> scene) const;
        void Cancel(std::span<Item> scene);
        bool Dragging() const { return start.has_value() || gizmo.Active(); }

    private:
        std::optional<Pixel> previous, start, pointer;
        std::optional<Tool> pendingTool;
        float heldSeconds{};
        struct Gesture
        {
            Item handle;
            Transform before;
            struct Member
            {
                std::size_t index;
                Id id;
                Transform original;
                std::optional<Transform> pivot;
            };
            std::vector<Member> members;
        };
        std::optional<Gesture> dragging;
        void Drag(std::span<Item> scene, Pixel cursor);
        bool additive{};
        void Release(const Renderer& renderer, std::span<Item> scene, Pixel cursor);
        void Key(const Renderer& renderer, std::span<const Item> scene, const App::Event& event);
        void Navigate(const InputFrame& input);
    };
}
