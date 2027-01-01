#include "Workspace.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        constexpr std::array speeds{.25f, .5f, 1.f, 2.f, 5.f, 10.f, 20.f, 50.f, 100.f};

        Scene::Transform Aligned(const Render::Hit& hit, float lowest)
        {
            // Keep the prefab's +Y normal to the triangle. Project an axis
            // onto the tangent plane, including when a wall faces along X.
            const auto up = hit.normal;
            const auto side = std::abs(up.x) < .98f
                ? Render::Unit(Scene::Vec3{1, 0, 0} - up * up.x)
                : Render::Unit(Cross(up, Scene::Vec3{0, 0, 1}));
            return {side, up, Cross(side, up), hit.point - up * lowest};
        }
    }

    void Workspace::ArrangeViews()
    {
        const auto px = [&](int n) { return int(std::lround(float(n) * dpi)); };
        const bool split = layout.splitViews && !graphOpen;
        const int half = (viewRect.w - 3) / 2;
        for (unsigned i = 0; i < views.size(); ++i)
        {
            auto& area = viewAreas[i];
            area = viewRect;
            if (split)
            {
                area.y += 27;
                area.h -= 27;
                area.x += i == 0 ? 0 : half + 3;
                area.w = i == 0 ? half : viewRect.w - half - 3;
            }
            auto& pixels = viewPixels[i];
            pixels = {px(area.x), px(area.y), px(area.x + area.w) - px(area.x), px(area.y + area.h) - px(area.y)};
            views[i].view.Resize(pixels.w, pixels.h, dpi);
        }
        physical = viewPixels[layout.tab];
    }

    std::optional<unsigned> Workspace::CameraAt(Point point) const
    {
        if (graphOpen)
            return {};
        if (viewAreas[layout.tab].Has(point))
            return layout.tab;
        if (layout.splitViews && viewAreas[1 - layout.tab].Has(point))
            return 1 - layout.tab;
        return {};
    }

    void Workspace::Activate(unsigned index)
    {
        if (layout.tab != index)
        {
            if (View().Dragging())
                return;
            View().Cancel(items);
            layout.tab = index;
            physical = viewPixels[index];
        }
        canvasFocus = true;
    }

    void Workspace::ChangeSpeed(bool decrease)
    {
        canvasFocus = true;
        auto& current = View().flySpeed;
        auto index = std::ranges::lower_bound(speeds, current) - speeds.begin();
        if (index >= std::ptrdiff_t(speeds.size()))
            index = 0;
        const auto count = std::ptrdiff_t(speeds.size());
        current = speeds[std::size_t((index + (decrease ? -1 : 1) + count) % count)];
    }

    void Workspace::CycleProjection(unsigned index)
    {
        Activate(index);
        auto& view = View().view;
        const auto forward = view.Forward();
        if (view.State().projection == Render::Projection::Perspective)
            view.Axis(Render::AxisView::Top);
        else if (forward.y < -.9999f)
            view.Axis(Render::AxisView::Front);
        else if (forward.z < -.9999f)
            view.Axis(Render::AxisView::Right);
        else if (forward.x < -.9999f)
            view.Axis(Render::AxisView::Bottom);
        else if (forward.y > .9999f)
            view.Axis(Render::AxisView::Back);
        else if (forward.z > .9999f)
            view.Axis(Render::AxisView::Left);
        else
        {
            view.SetProjection(Render::Projection::Perspective);
            auto state = view.State();
            state.yaw = project.camera.yaw;
            state.tilt = project.camera.tilt;
            view.Set(state);
        }
    }

    void Workspace::StartPlacement(Id asset, bool mesh)
    {
        placement = {};
        placement.mesh = mesh;
        const std::array single{Render::Item{1, asset, {}, {}}};
        placement.models = mesh ? gallery.Expand(single) : Preview(asset);
        placement.lowest = renderer.LowestPoint(placement.models);
    }

    std::optional<Scene::Transform> Workspace::DropPose(unsigned index, Point point) const
    {
        const auto& port = views[index];
        const auto& view = port.view;
        const auto& area = viewAreas[index];
        const Render::Pixel pixel{float(point.x - area.x) * dpi, float(point.y - area.y) * dpi};
        if (layout.surfaceSnap)
        {
            const auto hit = renderer.Pick(view, items, pixel, true);
            if (!hit)
                return {};
            return Aligned(*hit, placement.lowest);
        }
        const auto ray = view.ScreenRay(pixel);
        if (std::abs(ray.direction.y) < .001f)
            return {};
        const auto distance = -ray.origin.y / ray.direction.y;
        if (distance <= 0 || distance > view.State().farPlane)
            return {};
        auto p = ray.origin + ray.direction * distance;
        const float step = port.gizmo.steps.meters;
        if (port.gizmo.snapping && step > 0)
        {
            p.x = std::round(p.x / step) * step;
            p.z = std::round(p.z / step) * step;
        }
        p.y = placement.palette ? -placement.lowest : 0;
        return Scene::Transform::Local(p);
    }

    void Workspace::PlaceAsset(Id asset, unsigned index, Point point)
    {
        const auto pose = DropPose(index, point);
        if (!pose)
            throw std::invalid_argument(layout.surfaceSnap ? "No mesh under the cursor. Drop on a visible surface."
                : "No ground under the cursor. Aim down or enable surface snapping.");
        Activate(index);
        if (placement.palette)
        {
            PlaceActors(*pose);
            if (placement.visualClass)
                classes.selected = placement.visualClass;
        }
        else if (placement.mesh)
        {
            const auto actor = document->PlaceMesh(asset, MeshName(asset), *pose);
            selectedAsset = document->Map().At(actor).prefab;
            InspectAsset(asset);
        }
        else
        {
            document->Place(asset, *pose);
            selectedAsset = asset;
        }
        defaults = false;
        AfterEdit();
    }

    void Workspace::RenderViews()
    {
        std::vector<Render::Item> previewItems;
        if (classes.active && inspector.component && View().Dragging())
            PreviewChildren(previewItems);
        if (const auto point = PlacementCursor())
            if (const auto camera = CameraAt(*point))
                if (const auto pose = DropPose(*camera, *point))
                {
                    previewItems = items;
                    for (auto item : placement.models)
                    {
                        item.transform = *pose * item.transform;
                        item.id = std::numeric_limits<Id>::max();
                        item.material.tint = 0x58dec5;
                        item.material.unlit = true;
                        previewItems.push_back(item);
                    }
                }
        const auto& scene = previewItems.empty() ? items : previewItems;
        if (!layout.splitViews)
        {
            secondary.Resize(0, 0);
            stats = View().Draw(renderer, surface, scene);
            return;
        }
        const auto a = views[0].Draw(renderer, surface, scene);
        const auto b = views[1].Draw(renderer, secondary, scene);
        stats = layout.tab == 0 ? a : b;
    }

    void Workspace::ComposeViews()
    {
        const std::array regions{RHI::Device::Region{&surface, viewPixels[0].x, viewPixels[0].y},
            RHI::Device::Region{&secondary, viewPixels[1].x, viewPixels[1].y}};
        const auto visible = std::span(regions).first(layout.splitViews ? 2u : 1u);
        if (!menu.Open())
        {
            target.Compose(canvas->Pixels(), visible);
            return;
        }
        const auto px = [&](int n) { return int(std::lround(float(n) * dpi)); };
        const auto [x, y, w, h] = menu.area;
        const int rightEdge = px(x + w), bottomEdge = px(y + h);
        if (rightEdge <= px(x) || bottomEdge <= px(y))
            return target.Compose(canvas->Pixels(), visible);
        target.Compose(canvas->Pixels(), visible, {px(x), px(y), rightEdge - px(x), bottomEdge - px(y)});
    }
}
