#include <GraphCanvas/Graph.h>
#include <TestSupport/Checks.h>

#include <array>
#include <cmath>

void RunGraphCanvasTests()
{
    using namespace Ace::GraphCanvas;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;
    const Schema events, states(Rule::Transition), materials(Rule::ScalarOrColor);
    const Pin a{1, 0, "Scalar", true}, b{2, 1, "Scalar", false}, c{3, 0, "Color", true};
    Check(events.Connect(b, a) == Link{a, b}, "Reverse dragging changed the wire");
    ExpectThrow([&] { events.Connect(c, b); }, "Mixed pin types");
    ExpectThrow([&] { events.Connect(a, c); }, "Wired two outputs");
    ExpectThrow([&] { states.Connect(a, b); }, "State graph accepted scalar nodes");
    const auto mix = materials.Connect(c, {2, 0, "Value", false});
    const std::array links{mix, materials.Connect({2, 0, "Color", true}, {4, 1, "Value", false})};
    const auto loop = materials.Connect({4, 0, "Color", true}, {3, 1, "Value", false});
    ExpectThrow([&] { materials.CheckCycles(links, loop); }, "Indirect expression cycle");
    const auto walk = states.Connect({1, 0, "State", true}, {2, 1, "State", false});
    const auto rest = states.Connect({2, 0, "State", true}, {1, 1, "State", false});
    states.CheckCycles({&walk, 1}, rest);
    View view;
    const std::array nodes{Bounds{-80, -200, 190, 130}, Bounds{220, 320, 160, 80}};
    view.Fit(840, 620, nodes);
    const Point pivot{200, 230};
    const auto anchor = view.Local(pivot);
    view.Zoom(pivot, 3);
    const auto after = view.Screen(anchor);
    Check(std::abs(after.x - pivot.x) <= 1 && std::abs(after.y - pivot.y) <= 1, "Zoom moved cursor anchor");
}
