#include <Viewport/Viewport.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace Ace::Render
{
    namespace
    {
        std::optional<Item> Handle(std::span<const Item> scene, const std::set<Id>& selection)
        {
            if (selection.empty())
                return {};
            std::optional<Item> result;
            std::set<Id> seen;
            Vec3 sum{};
            // Count each placement once even when it expands to many submeshes.
            for (const auto& part : scene)
            {
                if (part.hidden || !part.selectable || !selection.contains(part.id) || !seen.insert(part.id).second)
                    continue;
                const auto pivot = part.pivot.value_or(part.transform);
                if (!result)
                {
                    result = part;
                    result->transform = pivot;
                }
                sum = sum + pivot.position;
                if (seen.size() == selection.size())
                    break;
            }
            if (seen.size() > 1)
                result->transform.position = sum * (1.f / float(seen.size()));
            return result;
        }

        void Rectangle(RHI::Device& device, Pixel a, Pixel b, float dpi)
        {
            const float width = std::abs(b.x - a.x), height = std::abs(b.y - a.y);
            const float x = .5f * (a.x + b.x), y = .5f * (a.y + b.y);
            constexpr auto tint = 0xffc662;
            const auto weight = 1.5f * dpi;
            device.Overlay(std::array{RHI::Instance{x, 0, a.y, width, 0, weight, tint},
                RHI::Instance{x, 0, b.y, width, 0, weight, tint},
                RHI::Instance{a.x, 0, y, weight, 0, height, tint},
                RHI::Instance{b.x, 0, y, weight, 0, height, tint}});
        }
    }

    InputFrame Sample(const App::Window& window, float seconds)
    {
        constexpr char Shift = 16, Control = 17, Alt = 18;
        constexpr char Left = 37, Up = 38, Right = 39, Down = 40;
        const bool alt = window.Held(Alt);
        const bool rightButton = window.Held(2);
        InputFrame input;
        input.focused = window.Focused();
        input.look = rightButton && !alt;
        input.orbit = rightButton && alt;
        input.pan = window.Held(4);
        input.seconds = seconds;
        input.events = window.Events();
        const auto axis = [&](char positive, char negative) {
            return float(int(window.Held(positive)) - int(window.Held(negative)));
        };
        input.movementEnabled = !window.Held(Control) && !alt;
        if (input.movementEnabled)
        {
            input.fly = {axis('D', 'A'), axis('E', 'Q'), axis('W', 'S')};
            input.arrows = {axis(Right, Left), axis(Up, Down)};
            input.boost = window.Held(Shift);
        }
        int x{}, y{};
        if (window.Cursor(x, y))
            input.cursor = Pixel{float(x), float(y)};
        return input;
    }

    void Viewport::Cancel(std::span<Item> scene)
    {
        if (dragging)
        {
            gizmo.Cancel(dragging->handle);
            for (const auto& member : dragging->members)
            {
                if (member.index >= scene.size() || scene[member.index].id != member.id)
                    continue;
                auto& item = scene[member.index];
                item.transform = member.original;
                item.pivot = member.pivot;
            }
        }
        dragging.reset();
        pendingTool.reset();
        start.reset();
        previous.reset();
        pointer.reset();
    }

    void Viewport::Drag(std::span<Item> scene, Pixel cursor)
    {
        auto& move = *dragging;
        gizmo.Drag(move.handle, cursor);
        const auto delta = move.handle.transform * move.before.Inverse();
        for (const auto& member : move.members)
        {
            if (member.index >= scene.size() || scene[member.index].id != member.id)
            {
                Cancel(scene);
                return;
            }
            auto& item = scene[member.index];
            item.transform = move.members.size() == 1 && !item.pivot ? move.handle.transform : delta * member.original;
            if (member.pivot)
                item.pivot = delta * *member.pivot;
        }
    }

    void Viewport::Release(const Renderer& renderer, std::span<Item> scene, Pixel cursor)
    {
        if (dragging)
        {
            Drag(scene, cursor);
            gizmo.Commit();
            dragging.reset();
        }
        else if (start)
        {
            std::set<Id> hits;
            if (std::hypot(start->x - cursor.x, start->y - cursor.y) > 4 * view.Dpi())
                hits = renderer.Marquee(view, scene, *start, cursor);
            else if (auto hit = renderer.Pick(view, scene, cursor))
                hits.insert(hit->id);
            if (!additive)
                options.selected.clear();
            for (auto id : hits)
                if (!options.selected.erase(id))
                    options.selected.insert(id);
            start.reset();
        }
    }

    void Viewport::Key(const Renderer& renderer, std::span<const Item> scene, const App::Event& event)
    {
        pendingTool.reset();
        const auto key = event.value;
        if (key == '0' || (key >= '6' && key <= '9'))
        {
            const auto slot = static_cast<unsigned>(key - '0');
            if (event.control)
                view.Bookmark(slot);
            else
                view.Restore(slot);
            return;
        }
        switch (key)
        {
        case '1': view.SetProjection(Projection::Perspective); break;
        case '2': view.SetProjection(Projection::Orthographic); break;
        case '3': view.Axis(event.shift ? AxisView::Back : AxisView::Front); break;
        case '4': view.Axis(event.shift ? AxisView::Left : AxisView::Right); break;
        case '5': view.Axis(event.shift ? AxisView::Bottom : AxisView::Top); break;
        case 'G': options.grid = !options.grid; break;
        case 'B': options.bounds = !options.bounds; break;
        case 'U': options.worldNormals = false; options.unlit = !options.unlit; break;
        case 'V': options.wireframe = !options.wireframe; break;
        case 'H': options.shadows = !options.shadows; break;
        case 'W':
        case 'E':
            pendingTool = key == 'W' ? Tool::Move : Tool::Rotate;
            heldSeconds = 0;
            break;
        case 'R': gizmo.tool = Tool::Scale; break;
        case 'L': gizmo.local = !gizmo.local; break;
        case 'N': gizmo.snapping = !gizmo.snapping; break;
        case 'F':
        {
            std::optional<Bounds> unionBounds;
            for (const auto& item : scene)
            {
                if (item.hidden || (!options.selected.empty() && !options.selected.contains(item.id)))
                    continue;
                const auto bounds = renderer.Extent(item);
                if (!unionBounds)
                    unionBounds = bounds;
                unionBounds->Include(bounds.low);
                unionBounds->Include(bounds.high);
            }
            if (unionBounds)
                view.Focus(*unionBounds);
            break;
        }
        default: break;
        }
    }

    void Viewport::Navigate(const InputFrame& input)
    {
        if (Dragging() || input.pan || input.orbit || !input.movementEnabled)
        {
            pendingTool.reset();
            return;
        }

        const float seconds = std::clamp(input.seconds, 0.f, .08f);
        const bool arrows = input.arrows.x != 0 || input.arrows.y != 0;
        // A short W or E selects a tool on release. A held key or chord moves
        // the camera without switching away from the user's current tool.
        if (pendingTool && !input.look && !input.boost && !arrows)
        {
            const auto axis = *pendingTool == Tool::Move ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
            if (input.fly == Vec3{})
                gizmo.tool = *pendingTool;
            heldSeconds += seconds;
            if (input.fly == axis && heldSeconds < .15f)
                return;
        }
        pendingTool.reset();

        auto direction = arrows ? Vec3{input.arrows.x, 0, input.arrows.y} : input.fly;
        if (direction == Vec3{})
            return;
        const bool orthographic = view.State().projection == Projection::Orthographic;
        const bool flying = input.look && !arrows;
        if (orthographic)
            direction = {direction.x, direction.y + direction.z, 0};
        float step = seconds * flySpeed * (input.boost ? 4.f : 1.f);
        if (!flying)
        {
            // At the default 5 m/s, cross half a view height per second at any zoom.
            const float span = view.MetersPerPixel(view.State().pivot) * float(view.Height());
            step *= span / 10.f;
        }
        direction = direction * (step / std::max(1.f, Length(direction)));
        if (orthographic || flying)
        {
            view.Fly(direction);
            return;
        }
        // Ground travel follows yaw even when looking straight down.
        auto state = view.State();
        const auto side = view.Right();
        const Vec3 forward{side.z, 0, -side.x};
        state.pivot = state.pivot + side * direction.x + forward * direction.z + Vec3{0, direction.y, 0};
        view.Set(state);
    }

    bool Viewport::Update(const Renderer& renderer, std::span<Item> scene, const InputFrame& input)
    {
        if (!input.focused || !view.Ready())
        {
            Cancel(scene);
            return true;
        }
        pointer = input.cursor;
        for (const auto& event : input.events)
        {
            const Pixel point{float(event.x), float(event.y)};
            if (event.input == App::Input::Cancel)
            {
                Cancel(scene);
                continue;
            }
            if (event.input == App::Input::Key && event.value == 27)
            {
                if (!Dragging())
                    return false;
                Cancel(scene);
                continue;
            }
            if (event.input == App::Input::Down && !Dragging())
            {
                pendingTool.reset();
                if (!event.control && !event.shift)
                    if (const auto handle = Handle(scene, options.selected))
                    {
                        if (auto axis = gizmo.HitTest(view, *handle, point))
                        {
                            Gesture gesture{*handle, handle->transform, {}};
                            for (std::size_t i = 0; i < scene.size(); ++i)
                                if (options.selected.contains(scene[i].id))
                                    gesture.members.push_back({i, scene[i].id, scene[i].transform, scene[i].pivot});
                            gizmo.Begin(view, *handle, *axis, point);
                            dragging = std::move(gesture);
                            continue;
                        }
                    }
                start = point;
                additive = event.control;
            }
            if (event.input == App::Input::Up)
                Release(renderer, scene, point);
            if (Dragging())
                continue;
            // Ignore pointer motion before the button went down.
            if (event.input == App::Input::Right && input.Turning())
                previous = point;
            if (event.input == App::Input::Wheel)
                view.Zoom(float(event.value) / (reverseZoom ? -120.f : 120.f));
            if (event.input == App::Input::Key && !input.Turning())
                Key(renderer, scene, event);
        }
        if (pointer && dragging)
            Drag(scene, *pointer);
        if (!Dragging() && pointer && previous)
        {
            const Pixel delta{pointer->x - previous->x, pointer->y - previous->y};
            if (input.pan)
                view.Pan(delta);
            else if (input.Turning() && (delta.x != 0 || delta.y != 0))
            {
                const float speed = .005f * orbitSensitivity / view.Dpi();
                const float yaw = delta.x * speed;
                const float tilt = delta.y * (invertY ? -speed : speed);
                if (input.orbit)
                    view.Orbit(yaw, tilt);
                else
                    view.Look(yaw, tilt);
            }
        }
        Navigate(input);
        previous = pointer;
        return true;
    }

    Stats Viewport::Draw(const Renderer& renderer, RHI::Device& device, std::span<const Item> scene) const
    {
        Lines overlay;
        if (const auto handle = Handle(scene, options.selected))
            overlay = gizmo.Draw(view, *handle);
        auto result = renderer.Draw(device, view, scene, options, overlay);
        if (start && pointer && view.Ready())
        {
            Rectangle(device, *start, *pointer, view.Dpi());
            ++result.draws;
            result.uploadedBytes += 4 * sizeof(RHI::Instance) + 4 * sizeof(RHI::Float4);
        }
        return result;
    }
}
