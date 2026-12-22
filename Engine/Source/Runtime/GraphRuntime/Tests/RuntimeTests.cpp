#include <GraphRuntime/Session.h>
#include <TestSupport/Checks.h>

namespace
{
    using namespace Ace;
    using namespace Ace::Graph;

    struct Motor
    {
        int count{};
        float travel = 6;
        void Trigger(bool) {}
        void Rotate() { ++count; }
        void Reset() { count = 0; }
    };

    Scene::Map Fixture(Reflect::Registry& types)
    {
        Reflect::Schema<Motor> schema(66, 1, Reflect::Kind::Component, "Motor", "Motor");
        schema.Add(Reflect::Field{1, "count", "", "", "", true, true, true, {}, 0}, &Motor::count);
        schema.Add(Reflect::Field{2, "travel", "", "", "", true, true, true, {}, 0}, &Motor::travel);
        schema.Add({3, "trigger", "", true, true}, &Motor::Trigger);
        schema.Add({4, "rotate", "", true, false}, &Motor::Rotate);
        schema.Add({5, "reset", "", false, false}, &Motor::Reset);
        types.Register(std::move(schema));
        Scene::Map map;
        map.library.emplace(71, Scene::Prefab{71, 1, {{10, 0, Scene::Group::Simulation, {}, types.Create(66)}}});
        map.prefabNames.emplace(71, "Motor");
        map.level = {1, {{8, 0, 0, 71, 1, {}, {}}, {9, 0, 0, 71, 1, {}, {}}}};
        map.level.Set(map.library, 8, 10, 2, 14.f);
        return map;
    }

    Program Loop()
    {
        Program p;
        p.asset = 71;
        p.variables = {{11, {3, true}}, {12, {0.f, false}}, {13, {std::string("test"), false}}, {14, {true, false}}};
        p.code = {
            {10, {Op::Event, Pin::Bool, {0, 10, 66, 3}}, 0, 2},
            {20, {Op::Branch}, 1, 3, 10},
            {30, {Op::Repeat}, 4, 5, 8},
            {40, {Op::Load, Pin::Int, {}, 11}},
            {50, {Op::Invoke, Pin::None, {}, 6}},
            {60, {Op::Function}, 0, 7},
            {70, {Op::Call, Pin::None, {0, 10, 66, 4}}},
            {80, {Op::Store, Pin::Float, {}, 12}, 9},
            {90, {Op::Read, Pin::Float, {0, 10, 66, 2}}},
            {100, {Op::Return}}
        };
        return p;
    }
}

void RunGraphRuntimeTests()
{
    using Test::Check;
    using Test::ExpectThrow;
    Reflect::Registry registry;
    auto map = Fixture(registry);
    auto p = Loop();
    p.Validate(map);
    const auto code = p.Encode();
    Check(Program::Decode(code).Encode() == code, "Bytecode round trip");
    for (std::size_t end = 0; end < code.size(); ++end)
        ExpectThrow([&] { Program::Decode(code.substr(0, end)); }, "Truncated stream");
    ExpectThrow([&] { Program::Decode(code + "x"); }, "Extra opcode bytes");
    auto incompatible = code;
    incompatible[7] = 2;
    ExpectThrow([&] { Program::Decode(incompatible); }, "Bad code version");
    map.scripts[71] = code;
    map.arguments[{8, 11}] = "2";
    const auto bytes = map.Encode();
    map = Scene::Map::Decode(bytes, registry);
    Check(map.Encode() == bytes && map.scripts.at(71) == code, "Lost embedded bytes or arguments");
    Scene::GameInstance game;
    game.Editor().Mount(map.Bake());
    ExpectThrow([&] { Session edit(game.Editor(), map); }, "Bound to edit world");
    auto& world = game.StartPlay();
    Session vm(world, map);
    const auto a = world.Find(8), b = world.Find(9);
    Check(vm.Size() == 2 && !vm.Signal(a, 10, 4), "Wrong handler registration");
    ExpectThrow<Error>([&] { vm.Signal(a, 10, 3, 1); }, "Untyped native event");
    Check(vm.Signal(a, 10, 3, true), "Event not bound");
    vm.Run({{71, 70}});
    Check(vm.Paused() && vm.Debug().current == 70 && vm.Debug().stack == std::vector<Key>{30, 50},
        "Incorrect breakpoint or stack");
    vm.Step();
    Check(vm.Paused() && world.Object(a, 10).Read<Motor>().count == 1, "Step missed the call");
    vm.Run({{71, 90}});
    Check(vm.Paused() && vm.Debug().current == 90, "Pure breakpoint missed");
    vm.Step();
    Check(std::get<float>(vm.Debug().watches.at(90)) == 14 && vm.Debug().current == 80, "Read skipped override");
    vm.Run();
    Check(!vm.Busy() && !vm.Paused() && vm.Debug().fault.empty() && std::get<float>(vm.Get(8, 12)) == 14
        && std::get<float>(vm.Get(9, 12)) == 0, "Session state leaked");
    vm.Signal(b, 10, 3, true);
    vm.Signal(a, 10, 3, false);
    vm.Run();
    Check(world.Object(a, 10).Read<Motor>().count == 2 && world.Object(b, 10).Read<Motor>().count == 3
        && vm.Profiles().at(71).events == 3 && vm.Profiles().at(71).instructions > 16, "Queue or variable defaults");
    Check(game.Editor().Read(game.Editor().Find(8)).id == 8
        && game.Editor().Object(game.Editor().Find(8), 10).Read<Motor>().count == 0, "Edited source world");

    for (auto budget : {Limits{5, 32, 1024}, Limits{4096, 1, 1024}, Limits{4096, 32, 1}})
    {
        Session bounded(world, map, budget);
        bounded.Signal(a, 10, 3, true);
        bounded.Run();
        Check(!bounded.Busy() && bounded.Debug().fault.find("71, actor 8, node ") != std::string::npos,
            "Missing budget diagnostic");
        bounded.Signal(a, 10, 3, false);
        bounded.Run();
        Check(bounded.Debug().fault.empty(), "Session did not recover from a runaway");
    }

    auto forged = map;
    p.code.at(6).action.target.member = 5;
    forged.scripts[71] = p.Encode();
    ExpectThrow<Error>([&] { Session invalid(world, forged); }, "Called a native-only method");
    forged = map;
    forged.arguments[{8, 12}] = "7";
    ExpectThrow<Error>([&] { Session invalid(world, forged); }, "Exposed a private variable");
    vm.Signal(a, 10, 3, true);
    vm.Run({{71, 70}});
    world.Destroy(a);
    vm.Run();
    Check(vm.Debug().fault.find("Expired") != std::string::npos && !vm.Busy(), "Stale owner accepted");
    ExpectThrow<Error>([&] { vm.Get(8, 12); }, "Stale variable read");
}
