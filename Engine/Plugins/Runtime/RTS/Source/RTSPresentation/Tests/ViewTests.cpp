#include <RTSPresentation/View.h>
#include <TestSupport/Checks.h>

#include <cmath>

void RunViewTests()
{
    using namespace Ace::RTS;
    using Ace::Test::Check;
    View view({0, 0, 100, 100}, 50);
    view.Resize(1200, 800);
    for (int i = 0; i < 10; ++i)
    {
        view.Move(.01f, -.02f, .54f, -.03f);
        const Point p{5342, 4101};
        Check(view.Ground(view.Project(p)) == p, "Ground projection drift");
    }
    Units army;
    auto a = army.Spawn(1, {5000, 5000});
    auto b = army.Spawn(1, {6000, 5000});
    army.Spawn(2, {5400, 5000});
    std::array<UnitSnapshot, 3> state{};
    army.WriteSnapshot(state);
    const auto first = view.Project(state[0].position, .45f);
    const auto second = view.Project(state[1].position, .45f);
    view.Select(state, first, first, false);
    Check(view.Selected(a) && !view.Selected(b), "Point selection failed");
    view.Select(state, second, second, true);
    view.Select(state, first, first, true);
    Check(view.Selection().size() == 2, "Additive selection duplicated unit");
    view.Store(4);
    view.Clear();
    view.Select(state, {1200, 800}, {0, 0}, false);
    Check(view.Selection().size() == 2, "Reverse drag or team filtering failed");
    army.Remove(b);
    army.Spawn(1, {5300, 5100});
    army.Move(a, {5200, 5000});
    army.Step();
    auto next = state;
    army.WriteSnapshot(next);
    view.Recall(4, next);
    Check(view.Selection().size() == 1 && view.Selected(a), "Stale control group");
    std::vector<UnitSnapshot> displayed;
    Interpolate(state, next, .5f, displayed);
    Check(displayed[0].position.x == 5013 && displayed[1] == next[1], "Interpolated across slot reuse");
    view.Move(200, 300, 0, 20);
    const auto camera = view.Camera();
    Check(camera.span == 4096 && camera.x >= 0 && camera.x <= 100 && camera.z >= 0 && camera.z <= 100,
          "Camera escaped map bounds");
    view.Resize(16384, 1);
    Check(!InBounds(view.Ground({16383, 0})), "Extreme aspect ratio projected back onto the map");
}
