#include "Workspace.h"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::runtime_error(std::string("Viewport check failed - ") + message);
        }
    }

    void Workspace::ExerciseViews()
    {
        using App::Event;
        using App::Input;
        const auto initial = layout;
        const auto cameras = views;
        const auto original = document->Map().Encode();
        const auto asset = selectedAsset;
        const auto frame = [&](Point p, std::initializer_list<Event> events) {
            this->Input({true, false, false, .016f, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            Draw(1440, 900, 1);
        };
        const auto find = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing viewport control " + std::to_string(int(action)));
        };
        const auto click = [&](Action action, Id value = 0) {
            const auto p = find(action, value);
            frame(p, {{Input::Down, p.x, p.y}, {Input::Up, p.x, p.y}, {Input::Cancel}});
        };

        Draw(1440, 900, 1);
        const auto middle = viewAreas[0].Center();
        const auto pivot = View().view.State().pivot;
        const auto side = View().view.Right();
        const Render::Pixel atCenter{float(middle.x), float(middle.y)};
        const std::array keys{Event{Input::Key, 0, 0, 'W'}};
        View().gizmo.tool = Render::Tool::Scale;
        frame(middle, {{Input::Right, middle.x, middle.y}});
        const auto image = [&] { return surface.ReadPixels(0, 0, physical.w, physical.h); };
        const auto before = image();
        this->Input({true, false, false, .05f, {0, 0, 1}, atCenter, keys});
        for (int i = 0; i < 5; ++i)
            this->Input({true, false, false, .05f, {0, 0, 1}, atCenter, {}});
        this->Input({true, false, false, .05f, {}, atCenter, {}});
        const auto travel = View().view.State().pivot - pivot;
        Require(travel.y == 0 && Render::Length(travel) > .1f && Dot(travel, View().view.Forward()) > 0
            && std::abs(Dot(travel, side)) < .001f && View().gizmo.tool == Render::Tool::Scale,
            "holding W did not move across the map or changed tools");
        Draw(1440, 900, 1);
        Require(image() != before && document->Map().Encode() == original,
            "map movement did not redraw the scene or edited its actors");
        const auto stopped = View().view.State().pivot;
        Begin({{}, Action::Search, 0, {}}, {});
        const std::array letters{Event{Input::Key, 0, 0, 'D'}, Event{Input::Text, 0, 0, 'd'}};
        this->Input({true, false, false, .05f, {1, 0, 0}, atCenter, letters});
        Require(text == "d" && View().view.State().pivot == stopped, "typing moved the map");
        frame(middle, {{Input::Key, 0, 0, 27}});
        query.clear();
        const auto selected = document->Selected();
        const auto panel = left.Center();
        this->Input({true, false, false, .05f, {1, 0, 0}, Render::Pixel{float(panel.x), float(panel.y)}, letters});
        Require(View().view.State().pivot == stopped, "movement stole keyboard focus from a panel");
        this->Input({true, false, false, .05f, {1, 0, 0}, atCenter, letters});
        Require(Dot(View().view.State().pivot - stopped, side) > 0 && document->Selected() == selected,
            "returning from a panel required a selection-changing click");
        const auto eye = View().view.Eye();
        const auto facing = View().view.Forward();
        const std::array rightDown{Event{Input::Right, middle.x + 12, middle.y + 20}};
        this->Input({true, true, false, .016f, {}, Render::Pixel{atCenter.x + 12, atCenter.y + 20}, rightDown});
        Require(View().view.Forward() == facing && View().view.Eye() == eye, "right press used motion before the drag");
        this->Input({true, true, false, .016f, {}, Render::Pixel{atCenter.x + 36, atCenter.y - 52}, {}});
        Require(View().view.Eye() == eye && View().view.Forward().y > facing.y &&
            document->Selected() == selected, "looking up moved the camera or changed the selection");
        this->Input({true, false, false, .016f, {}, atCenter, {}});
        views = cameras;
        click(Action::SplitViews);
        Require(layout.splitViews && !CameraAt({viewAreas[0].x + viewAreas[0].w, viewAreas[0].y}),
            "missing split or selectable gutter");
        const auto first = viewAreas[0].Center(), second = viewAreas[1].Center();
        const auto dragPan = [&](Point p) {
            this->Input({true, false, true, .016f, {}, Render::Pixel{float(p.x), float(p.y)}, {}});
        };
        dragPan(first);
        dragPan(second);
        Require(layout.tab == 0 && views[0].view.State().pivot != pivot &&
            views[1].view.State().pivot == cameras[1].view.State().pivot, "pan jumped across the split");
        this->Input({true, false, false, .016f, {}, {}, {}});
        views = cameras;
        click(Action::FlySpeed);
        click(Action::Lighting);
        click(Action::Lighting);
        click(Action::SurfaceSnap);
        Require(layout.surfaceSnap && views[0].flySpeed == 10 && views[1].flySpeed == 5
            && views[0].options.worldNormals && !views[1].options.worldNormals, "per-camera settings leaked");
        layout.Save(folder / "Dual.ini", views);
        auto restored = cameras;
        Layout saved;
        saved.Restore(folder / "Dual.ini", restored);
        Require(saved.splitViews && saved.surfaceSnap && restored[0].flySpeed == 10
            && restored[0].options.worldNormals && !restored[1].options.worldNormals, "split settings lost");
        click(Action::Lighting);

        // A sloping slab well above the ground, clear of the project's scene.
        const auto slab = Scene::Transform::Local({60, 6, 60}, {.13f, 0, .35f}, {6, .5f, 5});
        const auto id = document->Place(501, slab);
        AfterEdit();
        const auto baseline = document->Map().Encode();
        const auto normal = Render::Unit(slab.y);
        Render::Camera camera;
        camera.pivot = slab.position;
        camera.distance = 9;
        camera.span = 8;
        views[0].view.Set(camera);
        views[1].view.Set(camera);
        views[1].view.Axis(Render::AxisView::Top);
        Draw(1440, 900, 1);
        const auto block = find(Action::Inspect, 501);
        const auto drop = viewAreas[1].Center();
        const auto pixels = viewPixels[1];
        const Render::Pixel at{float(drop.x - pixels.x), float(drop.y - pixels.y)};
        const auto hit = renderer.Pick(views[1].view, items, at);
        Require(hit && hit->id == id && Render::Length(hit->normal - normal) < .001f, "missed inclined surface");
        const auto originalPixels = target.ReadPixels(drop.x - 24, drop.y - 24, 48, 48);
        frame(block, {{Input::Down, block.x, block.y}});
        frame(drop, {});
        Require(document->Map().Encode() == baseline
            && target.ReadPixels(drop.x - 24, drop.y - 24, 48, 48) != originalPixels, "preview drew no asset or committed it");
        frame(drop, {{Input::Key, 0, 0, 27}, {Input::Up, drop.x, drop.y}});
        Require(document->Map().Encode() == baseline && !pressed, "Escape committed a drop");
        frame(block, {{Input::Down, block.x, block.y}});
        frame(drop, {{Input::Up, drop.x, drop.y}, {Input::Cancel}});
        Require(layout.tab == 1 && document->Map().Encode() != baseline && document->Selected().size() == 1
            && views[0].options.selected == views[1].options.selected, "placement or shared selection");
        const auto placed = document->Map().At(*document->Selected().begin()).local;
        Require(Render::Length(placed.y - normal) < .001f
            && Render::Length(placed.position - normal * .5f - hit->point) < .002f,
            "asset floats, intersects the slab or faces the wrong direction");
        click(Action::Camera);
        frame({}, {{Input::Key, 0, 0, 'Z', false, true}});
        Require(layout.tab == 0 && document->Map().Encode() == baseline && document->Selected().contains(id),
            "undo from perspective did not restore both views");
        const auto span = views[1].view.State().span;
        const auto distance = views[0].view.State().distance;
        frame(drop, {{Input::Wheel, drop.x, drop.y, 120}});
        Require(layout.tab == 1 && views[1].view.State().span < span && views[0].view.State().distance == distance,
            "wheel routed to the wrong camera");
        click(Action::Projection, 1);
        Require(views[1].view.Forward().z < -.99f, "camera axis selector");
        Draw(1680, 1000, 1.5f);
        Require(viewPixels[1].x > viewPixels[0].x + viewPixels[0].w && views[1].view.Width() == viewPixels[1].w,
            "fractional DPI layout");
        Execute(Action::Undo);
        Require(document->Map().Encode() == original, "support slab did not undo");
        layout = initial;
        views = cameras;
        selectedAsset = asset;
        Refresh();
        Draw(1440, 900, 1);
        std::cout << "Map navigation, split views, DPI, live surface preview, placement and cross-view undo passed\n";
    }
}
