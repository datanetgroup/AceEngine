#include <Renderer/Gizmo.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
    using namespace Ace::Render;
    using namespace Ace;
    using Test::Check;
    using Test::ExpectThrow;

    void CheckRay(const View& view, Vec3 point)
    {
        const auto p = view.Project(point);
        Check(p.has_value(), "Expected a projected point");
        const auto ray = view.ScreenRay(*p);
        Check(Length(Cross(point - ray.origin, ray.direction)) < .0002f, "Projected ray missed its point");
        const auto clip = view.Clip();
        const auto evaluate = [&](RHI::Float4 r) { return point.x * r.x + point.y * r.y + point.z * r.z + r.w; };
        const float w = evaluate(clip[3]);
        Check(std::abs((evaluate(clip[0]) / w + 1) * float(view.Width()) / 2 - p->x) < .002f
            && std::abs((1 - evaluate(clip[1]) / w) * float(view.Height()) / 2 - p->y) < .002f,
            "CPU projection differs from GPU matrix");
        Check(evaluate(clip[2]) >= 0 && evaluate(clip[2]) <= w, "Bad D3D depth range");
    }

    void CameraControls()
    {
        View view(1920, 1080);
        const Vec3 point{.7f, .4f, -.3f};
        CheckRay(view, point);
        const auto before = view.Project(point).value();
        view.Bookmark(7);
        view.Orbit(.78f, .12f);
        view.Zoom(2);
        view.Pan({180, -72});
        view.Fly({.1f, 0, -.2f});
        CheckRay(view, point);
        Check(!view.Restore(6) && view.Restore(7) && view.Project(point).value().x == before.x, "Camera bookmark");
        const auto eye = view.Eye();
        const auto distance = view.State().distance;
        view.Look(.5f, -.8f);
        const auto center = view.ScreenRay({960, 540});
        Check(center.origin == eye && Length(center.direction - view.Forward()) < .00001f &&
            view.Forward().y > 0 && view.State().distance == distance, "Free look shifted the center ray or zoom");
        CheckRay(view, eye + view.Forward() * 5.f);
        const auto pivot = view.State().pivot;
        view.Orbit(.3f, .1f);
        Check(view.State().pivot == pivot && view.Eye() != eye, "Orbit did not keep its pivot");
        Check(view.Restore(7) && view.Eye() == eye, "Restoring the bookmark left a stale camera position");

        View far(1280, 720);
        auto overview = far.State();
        overview.distance = 4000;
        far.Set(overview);
        const auto fixed = far.Eye();
        for (int i = 0; i < 5000; ++i)
        {
            far.Look(.005f, (i / 100) % 2 ? -.01f : .01f);
            Check(far.Eye() == fixed, "Turning at map scale accumulated camera drift");
        }
        far.Look(0, -4.f);
        Check(far.Eye() == fixed && far.Forward().y > .9999f, "Looking straight up moved or flipped the eye");
        far.Look(0, 4.f);
        Check(far.Eye() == fixed && far.Forward().y < -.9999f, "Looking straight down moved or flipped the eye");
        view.Resize(7680, 240, 2);
        CheckRay(view, point);
        for (auto axis : {AxisView::Front, AxisView::Back, AxisView::Left, AxisView::Right, AxisView::Top, AxisView::Bottom})
        {
            view.Axis(axis);
            CheckRay(view, point);
            Check(!view.Project(view.Eye() - view.Forward()), "Projected a point behind the eye");
        }
        view.Resize(120, 600);
        view.SetProjection(Projection::Perspective);
        const Bounds bounds{{-1, -2, -3}, {1, 2, 3}};
        view.Focus(bounds);
        for (auto p : bounds.Corners())
        {
            const auto pixel = view.Project(p).value();
            Check(pixel.x >= 0 && pixel.y >= 0 && pixel.x < 120 && pixel.y < 600, "Focus clipped selection");
        }
        const auto volume = view.Volume();
        Check(volume.Intersects(bounds) && !volume.Intersects({{8000, 8000, 8000}, {8100, 8100, 8100}}),
            "Cached frustum disagreed with the camera");
        const auto skew = Transform::Local({1, 2, 0}, {.1f, 0, -.3f}, {-1.5f, 1, 3})
                        * Transform::Local({}, {0, .23f, -.3f});
        const auto box = bounds.Apply(skew);
        auto exact = Bounds{skew.Point(bounds.low), skew.Point(bounds.low)};
        for (auto corner : bounds.Corners())
            exact.Include(skew.Point(corner));
        Check(Length(exact.low - box.low) + Length(exact.high - box.high) < .00001f, "Sheared bounds");
        view.Resize(0, 0);
        Check(!view.Visible(bounds), "Minimized view visible");
        ExpectThrow([&] { view.ScreenRay({}); }, "Suspended view returned a ray");
        ExpectThrow([&] { view.Resize(10, 10, 0); }, "Invalid DPI");
        Camera bad;
        bad.nearPlane = -1;
        ExpectThrow([&] { view.Set(bad); }, "Negative near plane");
    }

    void Manipulate(const View& view, Item& item)
    {
        Gizmo gizmo;
        const auto original = item.transform;
        const auto origin = view.Project(original.position).value();
        const auto start = Pixel{origin.x + 40, origin.y};
        Check(gizmo.HitTest(view, item, start) == Axis::X && !gizmo.Draw(view, item).empty(), "Axis picking");
        gizmo.Begin(view, item, Axis::X, start);
        gizmo.Drag(item, {start.x + 32, start.y});
        Check(std::abs(item.transform.position.x - 1.25f) < .0001f, "Move snap");
        gizmo.Cancel(item);
        Check(item.transform.position == original.position, "Cancel move");
        gizmo.tool = Tool::Rotate;
        gizmo.Begin(view, item, Axis::Z, start);
        gizmo.Drag(item, {start.x, start.y - 180});
        gizmo.Commit();
        Check(std::abs(item.transform.x.y - 1) < .0001f, "Rotation did not follow DPI-scaled tangent");
        gizmo.tool = Tool::Scale;
        gizmo.local = true;
        gizmo.Begin(view, item, Axis::X, start);
        gizmo.Drag(item, {start.x, start.y - 100});
        Check(std::abs(Length(item.transform.x) - 1.5f) < .0001f && Length(item.transform.y) == 1,
            "Local scale changed unrelated axis");
        gizmo.Cancel(item);
        gizmo.tool = Tool::Move;
        gizmo.Begin(view, item, Axis::X, start);
        gizmo.Drag(item, {start.x, start.y - 50});
        gizmo.Commit();
        Check(std::abs(item.transform.position.y - 2) < .0001f, "Move along rotated local axis");
    }

    void Surfaces(Renderer& renderer, RHI::Device& device, const View& view)
    {
        constexpr Id plane = 41, hole = 42;
        renderer.Register(device, plane, {{{-2, -2, 0, 0, 0, 1, 0, 0}, {2, -2, 0, 0, 0, 1, 1, 0},
            {0, 2, 0, 0, 0, 1, .5f, 1}}, {0, 1, 2}});
        renderer.Register(device, hole, 1, 1, std::array{0x00ffffffu});
        std::vector<Item> items{
            {1, plane, Transform::Local({0, 0, 1}), {0xff0000}},
            {2, plane, Transform::Local({0, 0, 0}), {0x00ff00}},
            {3, plane, Transform::Local({0, 0, -1}), {0x0000ff}}
        };
        auto& top = items.front().material;
        top.finish = {Assets::Shading::Translucent, 0, 128, 128};
        items[1].material.finish = top.finish;
        Options options;
        options.unlit = true;
        const auto center = [&] {
            renderer.Draw(device, view, items, options);
            return device.ReadPixel(200, 100);
        };
        const auto layered = center();
        Check((layered >> 16) == 128 && ((layered >> 8) & 255) == 64 && (layered & 255) == 63,
            "Incorrect back-to-front translucent blend, RGB=" + std::to_string(layered));
        std::ranges::reverse(items);
        Check(center() == layered, "Translucent ordering depended on submission order");
        std::ranges::reverse(items);
        top.finish.opacity = 0;
        Check(center() == 0x00807f && renderer.Pick(view, items, {200, 100})->id == 2,
            "Transparent surface wrote depth or captured picking");
        top.finish = {Assets::Shading::Masked};
        top.texture = hole;
        top.cutoff = 128;
        Check(center() == 0x00807f && renderer.Pick(view, items, {200, 100})->id == 2,
            "Masked shader and picking disagree");
        top.cutoff = 0;
        top.finish.shading = Assets::Shading::Opaque;
        Check(center() == 0xff0000 && renderer.Pick(view, items, {200, 100})->id == 1,
            "Opaque material retained a source mask");
        options.unlit = false;
        options.shadows = false;
        top.tint = 0x8c7555;
        const auto dielectric = center();
        top.finish.metallic = 255;
        const auto metal = center();
        top.finish.roughness = 255;
        Check(metal != dielectric && metal != center(), "Physically based parameters did not affect shading");
        top.finish.emission = 0x00ff00;
        Check((center() & 0x00ff00) == 0x00ff00, "Emission missing");
        options.shadows = true;
        Check(renderer.Draw(device, view, items, options).draws == 5, "Translucent surface cast a solid shadow");
    }

    void Views()
    {
        RHI::Device first(nullptr, 400, 200);
        RHI::Device second(first, nullptr, 256, 256);
        Renderer renderer(first);
        View front(400, 200, 2), preview(256, 256);
        Camera camera;
        camera.pivot = {};
        camera.distance = 8;
        camera.span = 8;
        camera.yaw = camera.tilt = 0;
        camera.projection = Projection::Orthographic;
        front.Set(camera);
        Surfaces(renderer, first, front);
        camera.projection = Projection::Perspective;
        camera.verticalDegrees = 60;
        preview.Set(camera);
        std::vector<Item> items{
            {1, Box, Transform::Local({0, 0, -2}, {}, {2, 2, 2}), {0x287aee}},
            {2, Box, Transform::Local({0, 0, 1}), {0xff963a}},
            {3, Box, Transform::Local({1000, 0, 0}), {0xffffff}}
        };
        Options unlit;
        unlit.unlit = true;
        unlit.selected = {2};
        const auto firstStats = renderer.Draw(first, front, items, unlit);
        renderer.Draw(second, preview, items, unlit);
        Check(firstStats.visible == 2 && firstStats.draws == 2 && firstStats.uploadedBytes == 256,
            "Frustum, batching or upload stats");
        Check(first.ReadPixel(200, 100) == 0xff963a && second.ReadPixel(128, 128) == 0xff963a, "Near object hidden");
        const auto selection = first.ReadPixels(180, 80, 40, 40);
        Check(std::ranges::count(selection, 0xffb830u) > 10, "No selected silhouette");
        const auto hit = renderer.Pick(front, items, front.Physical({100, 50}));
        Check(hit && hit->id == 2 && std::abs(hit->distance - 6.5f) < .001f, "Nearest triangle");
        Check(Length(hit->normal - Vec3{0, 0, 1}) < .001f, "Wrong face normal");
        Options normals;
        normals.worldNormals = true;
        renderer.Draw(first, front, items, normals);
        const auto color = first.ReadPixel(200, 100);
        Check((color == 0x8080ff || color == 0x7f7fff) && second.ReadPixel(128, 128) == 0xff963a,
            "World normals visualization crossed viewports");
        auto ramp = items[1];
        ramp.transform = {{-2, 0, .4f}, {.7f, 1, .6f}, {0, 0, 3}, {}};
        const std::array tilted{ramp};
        const auto face = renderer.Pick(front, tilted, {200, 100});
        Check(face && face->normal.z > 0 && std::abs(Length(face->normal) - 1) < .001f
            && std::abs(Dot(ramp.transform.x, face->normal)) < .001f
            && std::abs(Dot(ramp.transform.y, face->normal)) < .001f, "Mirrored, sheared triangle normal");
        Check(std::abs(renderer.LowestPoint(tilted) + .5f) < .001f, "Support height of transformed box");
        Check(renderer.Marquee(front, items, {240, 140}, {160, 60}) == std::set<Id>{1, 2}, "Marquee bounds");
        Check(!renderer.Pick(front, items, {-1, 2}), "Outside viewport picked");
        items[1].selectable = false;
        Check(renderer.Pick(front, items, {200, 100})->id == 1 && renderer.Pick(front, items, {200, 100}, true)->id == 2
            && renderer.Marquee(front, items, {240, 140}, {160, 60}) == std::set<Id>{1}, "Selection lock ignored");
        items[1].selectable = true;
        Manipulate(front, items[1]);
        renderer.Draw(first, front, items, unlit);
        renderer.Draw(second, preview, items, unlit);
        Check(first.ReadPixel(200, 100) == 0x287aee && second.ReadPixel(128, 128) == 0x287aee,
            "Moving the front instance did not update both views");
        preview.Resize(736, 160, 1.5f);
        preview.Orbit(.5f, .25f);
        preview.Pan({30, -5});
        renderer.Draw(second, preview, items, unlit);
        const auto pixel = preview.Project(items[1].transform.position).value();
        Check(renderer.Pick(preview, items, pixel).value().id == 2 && second.ReadPixel(int(pixel.x), int(pixel.y)) == 0xff963a,
            "Pick missed after resizing and orbiting");

        front.Axis(AxisView::Top);
        items = {{1, Box, Transform::Local({0, -1, 0}, {}, {8, .2f, 8}), {0x5aab42}},
                 {2, Spindle, Transform::Local({}, {}, {3, 1, 3}), {0x976bd4, Checker, 5, 1}}};
        Check(renderer.Pick(front, items, {200, 100}).value().id == 1, "Picked empty bore of indexed mesh");
        Check(renderer.Pick(front, items, {222, 100}).value().id == 2, "Missed spool rim");
        Options lighting;
        renderer.Draw(first, front, items, lighting);
        const auto shadowed = first.ReadPixels(0, 0, 400, 200);
        lighting.shadows = false;
        renderer.Draw(first, front, items, lighting);
        const auto clear = first.ReadPixels(0, 0, 400, 200);
        Check(shadowed != clear, "Shadow pass made no difference");
        // A flat receiver on its own should never shadow itself, even under
        // a light with a strong grazing angle across adjacent map texels.
        const std::span<const Item> floor(items.data(), 1);
        lighting.sun = {.85f, .29f, .19f};
        renderer.Draw(first, front, floor, lighting);
        const auto plain = first.ReadPixels(130, 30, 140, 140);
        lighting.shadows = true;
        renderer.Draw(first, front, floor, lighting);
        Check(first.ReadPixels(130, 30, 140, 140) == plain, "Self shadowing on a flat receiver");
        lighting.grid = lighting.bounds = lighting.wireframe = true;
        const auto lines = renderer.Draw(first, front, items, lighting);
        Check(lines.draws >= 3 && first.ReadPixels(0, 0, 400, 200) != clear, "Guides or wireframe missing");
        front.Resize(0, 0);
        Check(!renderer.Draw(first, front, items).visible, "Minimized view submitted work");
    }
}

void RunRendererTests()
{
    CameraControls();
    Views();
}
