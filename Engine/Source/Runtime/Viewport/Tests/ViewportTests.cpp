#include <Viewport/Viewport.h>
#include <TestSupport/Checks.h>

#include <array>
#include <cmath>

void RunViewportTests()
{
    using namespace Ace;
    using namespace Render;
    using Test::Check;
    using App::Event;
    using App::Input;
    RHI::Device device(nullptr, 800, 400);
    Renderer renderer(device);
    std::array scene{Item{44, Box, Transform::Local({0, 0, 0}), {0x3da599}},
                     Item{45, Box, Transform::Local({3, 0, 0}), {0xd4a379}}};
    Viewport front(800, 400), other(480, 320);
    Camera camera;
    camera.pivot = {};
    camera.span = 8;
    camera.projection = Projection::Orthographic;
    front.view.Set(camera);
    front.view.Axis(AxisView::Front);
    front.view.Resize(800, 400, 2);
    const auto frame = [&](std::initializer_list<Event> events, Pixel cursor = {}, bool focused = true) {
        return front.Update(renderer, scene, {focused, false, false, .016f, {}, cursor, events});
    };

    frame({{Input::Down, 400, 200}, {Input::Up, 400, 200}, {Input::Cancel}});
    Check(front.options.selected == std::set<Id>{44}, "Click lost on mouse capture release");
    frame({{Input::Down, 480, 200}}, {530, 200});
    Check(front.Dragging() && scene[0].transform.position.x == 1, "High DPI axis drag");
    frame({{Input::Key, 0, 0, 'V'}}, {600, 200}, false);
    Check(!front.Dragging() && scene[0].transform.position == Vec3{} && !front.options.wireframe,
        "An unfocused viewport changed the scene");
    frame({{Input::Down, 480, 200}}, {600, 200});
    Check(frame({{Input::Key, 0, 0, 27}}) && !front.Dragging() && scene[0].transform.position == Vec3{},
        "Escape failed to cancel");
    frame({{Input::Down, 480, 200}, {Input::Up, 530, 200}, {Input::Cancel}});
    Check(!front.Dragging() && scene[0].transform.position.x == 1, "Release failed to commit");
    frame({{Input::Down, 300, 150}}, {665, 230});
    const auto feedback = front.Draw(renderer, device, scene);
    Check(feedback.draws > 3, "Missing marquee or gizmo");
    frame({{Input::Up, 665, 230}});
    Check(front.options.selected == std::set<Id>{44, 45}, "Marquee missed objects");
    scene[1].pivot = scene[1].transform;
    frame({{Input::Down, 580, 200}}, {630, 200});
    Check(front.Dragging() && scene[0].transform.position.x == 2 && scene[1].transform.position.x == 4
        && scene[1].pivot->position.x == 4, "Group handle did not move every member and pivot");
    frame({{Input::Key, 0, 0, 27}});
    Check(scene[0].transform.position.x == 1 && scene[1].transform.position.x == 3 && scene[1].pivot->position.x == 3,
        "Group cancel did not restore all transforms");
    frame({{Input::Down, 550, 200, 0, false, true}, {Input::Up, 550, 200}});
    Check(front.options.selected == std::set<Id>{44}, "Control-click failed to toggle");
    frame({{Input::Key, 0, 0, '8', false, true}, {Input::Key, 0, 0, '1'}, {Input::Key, 0, 0, 'F'},
           {Input::Key, 0, 0, 'V'}, {Input::Key, 0, 0, 'L'}, {Input::Key, 0, 0, 'N'}});
    Check(front.view.State().pivot == scene[0].transform.position && front.options.wireframe
        && front.gizmo.local && !front.gizmo.snapping, "Focus or display shortcuts");
    Check(other.options.selected.empty() && !other.options.wireframe && !other.view.Restore(8),
        "View state leaked to another camera");
    frame({{Input::Key, 0, 0, '8'}}, {200, 100});
    Check(front.view.State().projection == Projection::Orthographic && front.view.State().pivot == Vec3{},
        "Bookmark shortcut failed");
    const std::array flyKeys{Event{Input::Key, 0, 0, 'E'}};
    front.Update(renderer, scene, {true, true, false, .05f, {0, 0, 1}, Pixel{220, 100}, flyKeys});
    Check(front.gizmo.tool == Tool::Move && std::abs(front.view.State().yaw - .05f) < .001f
        && Length(front.view.State().pivot) > .24f, "Flying changed the active tool or ignored DPI");
    const auto origin = front.view.State().pivot;
    front.flySpeed = 20;
    front.Update(renderer, scene, {true, true, false, .05f, {0, 0, 1}, Pixel{220, 100}, {}});
    Check(std::abs(Length(front.view.State().pivot - origin) - 1.f) < .001f, "Fly speed was ignored");
    front.orbitSensitivity = 2.f;
    front.invertY = true;
    const auto previous = front.view.State();
    front.Update(renderer, scene, {true, true, false, .05f, {}, Pixel{240, 110}, {}});
    Check(std::abs(front.view.State().yaw - previous.yaw - .1f) < .001f &&
        std::abs(front.view.State().tilt - previous.tilt + .05f) < .001f, "Look sensitivity or inversion ignored");
    front.reverseZoom = true;
    front.view.SetProjection(Projection::Perspective);
    const auto distance = front.view.State().distance;
    frame({{Input::Wheel, 0, 0, 120}});
    Check(front.view.State().distance > distance, "Inverted zoom moved closer");
    front.reverseZoom = false;
    frame({{Input::Wheel, 0, 0, 120}});
    Check(std::abs(front.view.State().distance - distance) < .001f, "Opposite wheel increments did not cancel");
    front.Cancel(scene);
    const auto eye = front.view.Eye();
    front.Update(renderer, scene, {true, true, false, .05f, {0, 0, 1}, Pixel{200, 100}, {}});
    Check(Length(front.view.Eye() - eye - front.view.Forward()) < .001f,
        "Flight waited for a second mouse sample");

    const auto fixedEye = front.view.Eye();
    const auto facing = front.view.Forward();
    front.Update(renderer, scene, {true, true, false, .05f, {}, Pixel{284, 140}, {}});
    Check(Length(front.view.Eye() - fixedEye) < .0001f && front.view.Forward().y > facing.y &&
        front.view.Forward().x > facing.x, "Right-drag moved the eye instead of turning in place");
    front.Update(renderer, scene, {true, true, false, .05f, {0, 0, 1}, Pixel{310, 120}, {}});
    Check(Length(front.view.Eye() - fixedEye - front.view.Forward()) < .0001f,
        "Turning during flight added orbital motion or used the old direction");
    const auto pivot = front.view.State().pivot;
    const auto afterFlight = front.view.Eye();
    InputFrame orbit{true, false, false, .016f, {}, Pixel{360, 152}, {}};
    orbit.orbit = true;
    front.Update(renderer, scene, orbit);
    Check(front.view.State().pivot == pivot && front.view.Eye() != afterFlight, "Alt and right drag lost orbit");

    // At a large distance the selected fly speed alone would barely move a pixel.
    Camera overview;
    overview.distance = 940;
    other.view.Set(overview);
    const auto move = [&](InputFrame input) {
        const auto from = other.view.State().pivot;
        other.Update(renderer, scene, input);
        return other.view.State().pivot - from;
    };
    const auto strafe = move({true, false, false, .05f, {1, 0, 0}, {}, {}});
    const float span = other.view.MetersPerPixel(overview.pivot) * float(other.view.Height());
    Check(Length(strafe - other.view.Right() * (.025f * span)) < .001f, "Map speed did not follow zoom");
    const auto diagonal = move({true, false, false, .05f, {1, 0, 1}, {}, {}});
    Check(diagonal.y == 0 && std::abs(Length(diagonal) - Length(strafe)) < .001f,
        "Diagonal travel accelerated or changed altitude");
    const auto fast = move({true, false, false, .05f, {}, {}, {}, {1, 0}, true});
    Check(Length(fast - strafe * 4) < .001f, "Shift and arrow keys did not accelerate across the map");
    Check(move({false, false, false, .05f, {1, 0, 0}, {}, {}}) == Vec3{} &&
        move({true, false, false, .05f, {1, 0, 0}, {}, {}, {1, 0}, false, false}) == Vec3{},
        "Blocked input moved the camera");

    const std::array tapW{Event{Input::Key, 0, 0, 'W'}};
    const InputFrame released{true, false, false, .016f, {}, {}, {}};
    other.gizmo.tool = Tool::Scale;
    Check(move({true, false, false, .05f, {0, 0, 1}, {}, tapW}) == Vec3{} &&
        move(released) == Vec3{} && other.gizmo.tool == Tool::Move, "Tapping W moved the camera or lost the move tool");
    Check(move({true, false, false, .05f, {0, 1, 0}, {}, flyKeys}) == Vec3{} &&
        move(released) == Vec3{} && other.gizmo.tool == Tool::Rotate, "Tapping E lost the rotate tool");
    move({true, false, false, .05f, {0, 1, 0}, {}, flyKeys});
    move({true, false, false, .05f, {0, 1, 0}, {}, {}});
    const auto lift = move({true, false, false, .05f, {0, 1, 0}, {}, {}});
    Check(lift.y > 0 && lift.x == 0 && lift.z == 0, "Holding E did not raise the camera vertically");
    move({true, false, false, .05f, {0, 0, 1}, {}, tapW});
    move({false, false, false, .05f, {}, {}, {}});
    move(released);
    Check(other.gizmo.tool == Tool::Rotate, "Focus loss committed a pending tool shortcut");

    other.view.Axis(AxisView::Top);
    const auto up = move({true, false, false, .05f, {}, {}, {}, {0, 1}});
    Check(Length(up - other.view.Up() * (other.view.State().span * .025f)) < .001f,
        "Plan view scrolled into the screen");
    const auto forward = move({true, true, false, .05f, {0, 0, 1}, {}, {}});
    Check(Length(forward - other.view.Up() * .25f) < .001f,
        "Orthographic flight needs to move along the visible axes");

    front.view.Resize(0, 0);
    Check(frame({{Input::Key, 0, 0, 27}}) && !front.Draw(renderer, device, scene).draws,
        "Suspended viewport consumed input or drew");
    front.view.Resize(640, 480);
    Check(!frame({{Input::Key, 0, 0, 27}}), "Idle escape should close a viewport");
}
