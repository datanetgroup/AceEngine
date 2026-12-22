#include <RTSWorld/Army.h>
#include <RTSWorld/Objective.h>
#include <TestSupport/Checks.h>

#include <numbers>

void RunArmyTests()
{
    using namespace Ace;
    using Test::Check;
    using Test::ExpectThrow;
    Reflect::Registry registry;
    Reflect::RegisterRTSWorld(registry);
    auto marker = registry.Create(5101);
    marker.Set(2, 4);
    marker.Set(3, 2);
    Scene::World world(Scene::Mode::Edit);
    const auto pose = Scene::Transform::Local({1, 0, 3}, {0, std::numbers::pi_v<float> / 2, 0});
    world.Mount({10, {{1, 0, 0, pose, {{4, 0, Scene::Group::Simulation, {}, marker}}}}});
    const auto units = RTS::CreateArmies(world);
    Check(units.Dense().size() == 4 && units.Positions()[0] == RTS::Point{100, 300}
        && units.Positions()[1] == RTS::Point{100, 150} && units.Positions()[3] == RTS::Point{250, 150},
        "Rotated marker conversion");
    world.Move(world.Find(1), Scene::Transform::Local({10001, 0, 0}));
    ExpectThrow([&] { RTS::CreateArmies(world); }, "Out-of-bounds army accepted");
    Check(world.Size() == 1, "Authoring actor count changed");

    // A type-correct rule tries to collect the award immediately on entry.
    using Graph::Op;
    using Graph::Pin;
    Graph::Program early;
    early.asset = RTS::Objective::Prefab;
    early.code = {
        {10, {Op::Event, Pin::Bool, {0, 1, 5102, 1}}, 0, 2},
        {20, {Op::Call, Pin::Int, {0, 1, 5102, 5}}, 3},
        {30, {Op::Read, Pin::Int, {0, 1, 5102, 7}}},
        {40, {Op::Event, Pin::None, {0, 1, 5102, 2}}, 0, 2}
    };
    RTS::Objective objective(early.Encode(), 1, 42);
    const auto fresh = objective.Snapshot();
    ExpectThrow([&] { objective.Step({1, 0}); }, "Early award accepted");
    ExpectThrow([&] { objective.Hash(); }, "Partial objective tick hashed");
    ExpectThrow([&] { objective.Step({}); }, "Continued after invalid award");
    objective.Restore(fresh);
    objective.Step({});
    Check(!objective.Inspect().points && objective.Graphs().Current() == 1, "Objective restore after fault");
}
