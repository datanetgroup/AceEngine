#include <GraphRuntime/ActorEvents.h>
#include <GraphRuntime/Session.h>
#include <TestSupport/Checks.h>

#include <limits>

namespace
{
    struct Counter
    {
        int value{};
        void Count() { ++value; }
    };
}

void RunActorEventTests()
{
    using namespace Ace;
    using namespace Ace::Graph;
    using Test::Check;
    using Test::ExpectThrow;
    using A = ActorEvents;
    Reflect::Registry registry;
    RegisterActorEvents(registry);
    Reflect::Schema<Counter> schema(65, 1, Reflect::Kind::Component, "Counter", "Counter");
    schema.Add(Reflect::Field{1, "value", "", "", "", true, true, true, {}, 0}, &Counter::value);
    schema.Add({2, "Count", "Count", true, false}, &Counter::Count);
    registry.Register(std::move(schema));
    Scene::Map map;
    map.library.emplace(71, Scene::Prefab{71, 1, {
        {1, 0, Scene::Group::Presentation, {}, Scene::Mesh{91, 0xeeeeee}},
        {2, 1, Scene::Group::Input, {}, registry.Create(A::Type)},
        {3, 1, Scene::Group::Simulation, {}, registry.Create(65)}}});
    map.prefabNames.emplace(71, "Receiver");
    map.level = {1, {{8, 0, 0, 71, 1, {}, {}}, {9, 0, 0, 71, 1, {}, {}}}};
    map.level.Set(map.library, 8, 2, A::Interval, 250);
    map.level.Set(map.library, 8, 2, A::Color, 0x4abbee);
    map.level.Set(map.library, 9, 2, A::InputEnabled, false);
    Program p;
    p.asset = 71;
    p.code = {
        {1, {Op::Event, Pin::None, {0, 2, A::Type, A::Construct}}, 0, 2},
        {2, {Op::Call, Pin::None, {0, 2, A::Type, A::Toggle}}},
        {3, {Op::Event, Pin::None, {0, 2, A::Type, A::Begin}}, 0, 4},
        {4, {Op::Call, Pin::None, {0, 3, 65, 2}}},
        {5, {Op::Event, Pin::Bool, {0, 2, A::Type, A::Activate}}, 0, 6},
        {6, {Op::Write, Pin::Bool, {0, 2, A::Type, A::Highlighted}}, 5},
        {7, {Op::Event, Pin::None, {0, 2, A::Type, A::Timer}}, 0, 8},
        {8, {Op::Call, Pin::None, {0, 3, 65, 2}}}
    };
    p.Validate(map);
    map.scripts[71] = p.Encode();
    const auto bytes = map.Encode();
    map = Scene::Map::Decode(bytes, registry);
    const auto count = [](const Scene::World& world, Id id) {
        return std::get<Reflect::Object>(world.Read(world.Find(id)).Part(3).data).Read<Counter>().value;
    };
    const auto tint = [](const Scene::World& world, Id id) { return Highlight(world.Read(world.Find(id))); };
    for (int pass = 0; pass < 2; ++pass)
    {
        auto preview = Session::BuildPreview(map);
        Check(preview->Size() == 2 && preview->Read(preview->Find(8)).components.size() == 3
            && count(*preview, 8) == 0 && tint(*preview, 8) == 0x4abbee && tint(*preview, 9) == 0xffbb60,
            "Construction duplicated components, leaked across previews or ran a play event");
    }
    Check(bytes == map.Encode(), "Construction mutated its source");
    auto unsafe = p;
    unsafe.code[1].action = {Op::Invoke, Pin::None, {}, 9};
    unsafe.code.push_back({9, {Op::Function}, 0, 4});
    try
    {
        unsafe.Validate(map);
        Check(false, "Construction dispatched a native callback through a function");
    }
    catch (const Error& e) { Check(e.node == 4, "Construction error lost the native call site"); }
    unsafe = p;
    unsafe.code[1].action.target.actor = 9;
    ExpectThrow<Error>([&] { unsafe.Validate(map); }, "Construction accessed a second actor");

    Scene::GameInstance game;
    game.Editor().Mount(map.Bake());
    auto& world = game.StartPlay();
    Session vm(world, map);
    vm.KeepTraces();
    vm.BeginPlay();
    vm.Run({{71, 3}}, 9);
    Check(vm.Paused() && tint(world, 8) && tint(world, 9) && count(world, 8) == 1 && count(world, 9) == 0
        && vm.Debug().actor == 9 && vm.Debug(8) && vm.Debug(8)->last == 4 && !vm.Debug(8)->current,
        "Startup order, instance trace or breakpoint");
    vm.Run();
    ExpectThrow([&] { vm.BeginPlay(); }, "Duplicate startup events");
    Check(count(world, 8) == 1 && count(world, 9) == 1, "Begin play missing or repeated");
    vm.Activate({9});
    Check(!vm.Busy(), "Disabled input or selection ignored");
    vm.Activate({8});
    vm.Run({{71, 6}});
    Check(vm.Paused() && vm.Debug().actor == 8 && !std::get<bool>(vm.Debug().watches.at(5)), "Activation payload");
    vm.Timers(4);
    vm.Run();
    Check(!tint(world, 8) && tint(world, 9) && count(world, 8) == 1, "Timer advanced at a breakpoint");
    vm.Timers(.125);
    Check(!vm.Busy(), "Timer fired early");
    vm.Timers(.125);
    vm.Run();
    Check(count(world, 8) == 2 && count(world, 9) == 1, "Per-actor timer or disabled timer");
    vm.Timers(2.125);
    vm.Run();
    vm.Timers(.125);
    vm.Run();
    Check(count(world, 8) == 4, "Missed periods flooded the graph or lost phase");
    ExpectThrow([&] { vm.Timers(-1); }, "Negative timer delta");
    ExpectThrow([&] { vm.Timers(std::numeric_limits<double>::quiet_NaN()); }, "Invalid timer delta");
    vm.Activate({});
    vm.Run();
    Check(tint(world, 8) && !tint(game.Editor(), 8) && count(game.Editor(), 8) == 0, "Play leaked into edit state");
    world.Destroy(world.Find(8));
    vm.Timers(1);
    vm.Activate({});
    Check(!vm.Busy(), "Expired actor still received input or timers");
}
