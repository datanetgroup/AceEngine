#include <GraphCompiler/Source.h>
#include <GraphRuntime/Session.h>
#include <TestSupport/Checks.h>

#include <algorithm>

namespace
{
    using namespace Ace;
    using namespace Ace::Graph;

    struct Signal
    {
        bool active{}, privateValue{};
        void Use(bool) {}
        void Hide() {}
    };
}

void RunGraphCompilerTests()
{
    using Test::Check;
    using Test::ExpectThrow;
    Reflect::Registry registry;
    Reflect::Schema<Signal> schema(501, 2, Reflect::Kind::Component, "Signal", "");
    schema.Add(Reflect::Field{11, "active", "Active", "", "", true, true, true, {}, 1}, &Signal::active);
    schema.Add(Reflect::Field{12, "privateValue", "", "", "", true, true, false, {}, 0}, &Signal::privateValue);
    schema.Add({31, "use", "Use", true, true}, &Signal::Use);
    schema.Add({32, "hide", "", false, false}, &Signal::Hide);
    registry.Register(std::move(schema));
    Scene::Map scene;
    scene.library.emplace(71, Scene::Prefab{71, 1, {{10, 0, Scene::Group::Simulation, {}, registry.Create(501)}}});
    scene.prefabNames.emplace(71, "Signal");
    scene.level = {1, {{8, 0, 0, 71, 1, {}, {}}, {9, 0, 0, 71, 1, {}, {}}}};
    Source s;
    const auto variable = s.Declare("Load power", 9);
    const auto event = s.Add({Op::Event, Pin::Bool, {0, 10, 501, 31}}, 0, 2);
    const auto removed = s.Add({Op::Branch}, 0, 0);
    s.Remove(removed);
    const auto write = s.Add({Op::Write, Pin::Bool, {9, 10, 501, 11}}, 190, 2);
    s.nodes.at(event).next = write;
    s.nodes.at(write).input = event;
    s.nodes.at(write).note = "Editor note";
    const auto source = s.Encode();
    Check(Source::Decode(source).Encode() == source, "Source round trip");
    ExpectThrow([&] { Source::Decode(source + "node"); }, "Extra source data");
    ExpectThrow([&] { Source::Decode(source.substr(0, source.size() / 2)); }, "Truncated source");
    const auto palette = Palette(s, scene, 71);
    Check(std::ranges::count_if(palette, [](const auto& choice) {
        return choice.action.op == Op::Event;
    }) == 1, "An event from another actor was exposed");
    for (const auto& choice : palette)
        Check(choice.action.target.member != 12 && choice.action.target.member != 32, "Unauthorized node in palette");
    scene.scripts[71] = source;
    scene.arguments[{8, variable}] = "15";
    const auto cooked = Cook(scene);
    Check(scene.scripts.at(71) == source && cooked.scripts.at(71).find("Editor note") == std::string::npos
        && cooked.scripts.at(71).find("Load power") == std::string::npos, "Cook modified the authoring graph or leaked layout");
    const auto code = Program::Decode(cooked.scripts.at(71));
    Check(code.At(1).next == 2 && code.At(2).node == write, "Stable IDs treated as offsets");
    const auto roundTrip = Scene::Map::Decode(cooked.Encode(), registry);
    Scene::World world(Scene::Mode::Play);
    world.Mount(roundTrip.Bake());
    Session session(world, roundTrip);
    session.Signal(world.Find(8), 10, 31, true);
    session.Run();
    Check(world.Object(world.Find(9), 10).Read<Signal>().active && !world.Object(world.Find(8), 10).Read<Signal>().active,
        "Explicit actor target lost");
    world.Destroy(world.Find(9));
    session.Signal(world.Find(8), 10, 31, false);
    session.Run();
    Check(session.Debug().fault.find("actor 8, node 3") != std::string::npos, "Expired target did not fault at the write");
    const auto fails = [&](Source bad, Key at) {
        try { Compile(bad, scene, 71); }
        catch (const Error& e)
        {
            Check(e.node == at, "Wrong compiler location");
            return;
        }
        Check(false, "Invalid source accepted");
    };
    auto bad = s;
    bad.nodes.at(write).input = 0;
    fails(bad, write);
    bad.nodes.at(write).input = 99;
    fails(bad, write);
    bad.nodes.at(write).input = bad.Add({Op::Literal, Pin::Int, {}, 0, 77}, 10, 5);
    fails(bad, write);
    bad = s;
    bad.nodes.at(write).next = write;
    fails(bad, write);
    bad = s;
    bad.nodes.at(write).action.target.member = 12;
    fails(bad, write);
    bad.nodes.at(write).action.target.member = 1;
    fails(bad, write);
    Check(Migrate(bad, scene, 71) == 1 && Compile(bad, scene, 71).Encode() == code.Encode(), "Compatible rename rejected");
    bad.nodes.at(write).action.target.member = 1;
    bad.nodes.at(write).action.pin = Pin::Int;
    Check(!Migrate(bad, scene, 71), "Renamed incompatible pin silently");
    bad = s;
    bad.nodes.at(write).action.target.actor = 404;
    fails(bad, write);
    bad = s;
    const auto function = bad.Add({Op::Function}, 0, 1);
    const auto call = bad.Add({Op::Invoke, Pin::None, {}, function}, 0, 1);
    bad.nodes.at(function).next = call;
    fails(bad, function);
    bad.nodes.at(function).next = write;
    fails(bad, write);
    {
        // The native bool enters a function, survives a nested text call and
        // is sent to a queued custom event. Each handler has its own payload.
        Source flow;
        const auto flag = flow.Declare("Flag", false);
        const auto label = flow.Declare("Label", std::string{});
        const auto start = flow.Add({Op::Event, Pin::Bool, {0, 10, 501, 31}}, 0, 0);
        const auto outer = flow.Add({Op::Function, Pin::Bool}, 0, 140);
        const auto inner = flow.Add({Op::Function, Pin::Text}, 0, 280);
        const auto custom = flow.Add({Op::CustomEvent, Pin::Bool}, 0, 420);
        const auto invoke = flow.Add({Op::Invoke, Pin::Bool, {}, outer}, 220, 0);
        const auto storeFlag = flow.Add({Op::Store, Pin::Bool, {}, flag}, 440, 0);
        const auto argument = flow.Add({Op::Literal, Pin::Text, {}, 0, std::string("nested")}, 0, 560);
        const auto nested = flow.Add({Op::Invoke, Pin::Text, {}, inner}, 220, 140);
        const auto emit = flow.Add({Op::Emit, Pin::Bool, {}, custom}, 440, 140);
        const auto storeText = flow.Add({Op::Store, Pin::Text, {}, label}, 220, 280);
        const auto apply = flow.Add({Op::Write, Pin::Bool, {0, 10, 501, 11}}, 220, 420);
        auto& nodes = flow.nodes;
        nodes.at(start).next = invoke;
        nodes.at(outer).note = "Update";
        nodes.at(outer).next = nested;
        nodes.at(inner).next = storeText;
        nodes.at(custom).note = "Apply highlight";
        nodes.at(custom).next = apply;
        nodes.at(invoke).input = start;
        nodes.at(invoke).next = storeFlag;
        nodes.at(storeFlag).input = start;
        nodes.at(nested).input = argument;
        nodes.at(nested).next = emit;
        nodes.at(emit).input = outer;
        nodes.at(storeText).input = inner;
        nodes.at(apply).input = custom;
        const auto entries = Palette(flow, scene, 71);
        Check(std::ranges::any_of(entries, [](const auto& entry) {
            return entry.title == "Run Update" && entry.action.Input() == Pin::Bool;
        }) && std::ranges::any_of(entries, [](const auto& entry) {
            return entry.title == "Emit Apply highlight" && entry.action.Input() == Pin::Bool;
        }), "Missing typed function or event in palette");
        auto level = scene;
        level.arguments.clear();
        level.scripts[71] = flow.Encode();
        Check(level.scripts[71].starts_with("AceGraph 2 ") && source.starts_with("AceGraph 1 "),
            "Wrong graph source version");
        auto built = Cook(level);
        auto bytes = built.scripts.at(71);
        Check(bytes.at(7) == 2 && Program::Decode(bytes).Encode() == bytes && code.Encode().at(7) == 1,
            "Wrong instruction stream version");
        bytes.at(7) = 1;
        ExpectThrow([&] { Program::Decode(bytes); }, "Extended graph accepted as AceCode 1");
        Scene::World runtime(Scene::Mode::Play);
        runtime.Mount(built.Bake());
        Session vm(runtime, built);
        const auto owner = runtime.Find(8);
        vm.Signal(owner, 10, 31, true);
        vm.Run({{71, storeText}});
        Check(vm.Paused() && vm.Debug().stack == std::vector<Key>{invoke, nested}
            && std::get<std::string>(vm.Debug().watches.at(inner)) == "nested", "Nested argument or stack lost");
        vm.Run({{71, custom}});
        Check(vm.Paused() && vm.Debug().stack.empty() && std::get<bool>(vm.Get(8, flag))
            && !runtime.Object(owner, 10).Read<Signal>().active, "Event ran before the caller returned");
        vm.Run();
        Check(!vm.Busy() && runtime.Object(owner, 10).Read<Signal>().active
            && std::get<std::string>(vm.Get(8, label)) == "nested" && !std::get<bool>(vm.Get(9, flag))
            && !runtime.Object(runtime.Find(9), 10).Read<Signal>().active, "Event changed another instance");
        Limits budget;
        budget.emissions = 0;
        Session bounded(runtime, built, budget);
        bounded.Signal(owner, 10, 31, false);
        bounded.Run();
        Check(!bounded.Busy() && bounded.Debug().current == emit
            && bounded.Debug().fault.find("budget") != std::string::npos, "Ignored event budget");
        auto broken = flow;
        broken.nodes.at(emit).action.pin = Pin::Float;
        fails(broken, emit);
        broken = flow;
        broken.Remove(outer);
        fails(broken, invoke);
        broken = flow;
        broken.nodes.at(emit).input = start;
        fails(broken, emit);
        broken = flow;
        broken.nodes.at(apply).next = emit;
        fails(broken, emit);
    }
    {
        auto level = scene;
        level.arguments.clear();
        level.library.emplace(72, Scene::Prefab{72, 1, {
            {1, 0, Scene::Group::Simulation, {}, registry.Create(501)}}});
        level.prefabNames.emplace(72, "Target");
        level.At(8).target = 9;
        level.At(9).prefab = 72;
        Source sender, receiver;
        const auto start = sender.Add({Op::Event, Pin::Bool, {0, 10, 501, 31}}, 0, 0);
        const auto send = sender.Add({Op::Send, Pin::Bool, {}, 0, std::string("Power")}, 180, 0);
        sender.nodes.at(start).next = send;
        sender.nodes.at(send).input = start;
        const auto receive = receiver.Add({Op::Receive, Pin::Bool, {}, 0, std::string("Power")}, 0, 0);
        const auto set = receiver.Add({Op::Write, Pin::Bool, {0, 1, 501, 11}}, 180, 0);
        receiver.nodes.at(receive).next = set;
        receiver.nodes.at(set).input = receive;
        level.scripts[71] = sender.Encode();
        level.scripts[72] = receiver.Encode();
        const auto built = Cook(level);
        Scene::World runtime(Scene::Mode::Play);
        runtime.Mount(built.Bake());
        Session vm(runtime, built);
        const auto owner = runtime.Find(8);
        vm.Signal(owner, 10, 31, true);
        vm.Run({{72, receive}});
        Check(vm.Paused() && vm.Debug().actor == 9 && vm.Debug().stack.empty(), "Interface receiver breakpoint");
        vm.Run();
        Check(runtime.Object(runtime.Find(9), 1).Read<Signal>().active
            && !runtime.Object(owner, 10).Read<Signal>().active, "Interface did not use the target instance");
        runtime.Link(owner, {});
        vm.Signal(owner, 10, 31, false);
        vm.Run();
        Check(vm.Debug().fault.empty() && runtime.Object(runtime.Find(9), 1).Read<Signal>().active,
            "Unlinked sender reached a stale receiver");
        runtime.Link(owner, owner);
        vm.Signal(owner, 10, 31, false);
        vm.Run();
        Check(!vm.Debug().fault.empty() && vm.Debug().current == send, "Unchecked runtime interface change");
        receiver.nodes.at(receive).action.literal = std::string("Other");
        level.scripts[72] = receiver.Encode();
        try
        {
            Cook(level);
            Check(false, "Cook accepted a target with the wrong interface");
        }
        catch (const Error& e) { Check(e.node == send, "Wrong interface diagnostic location"); }
        auto incompatible = built;
        incompatible.scripts.erase(72);
        ExpectThrow<Error>([&] { Session stale(runtime, incompatible); }, "Loaded missing cooked receiver");
        level.At(8).target = 0;
        Cook(level);
        receiver.nodes.at(receive).action.literal = std::string("Power");
        receiver.nodes.at(set).next = receiver.Add({Op::Send, Pin::Bool, {}, 0, std::string("Power")}, 380, 0);
        receiver.nodes.at(receiver.nodes.at(set).next).input = receive;
        level.scripts[72] = receiver.Encode();
        level.level.placements.push_back({10, 0, 9, 72, 1, {}, {}});
        level.At(9).target = 10;
        level.At(8).target = 9;
        const auto loop = Cook(level);
        Scene::World paired(Scene::Mode::Play);
        paired.Mount(loop.Bake());
        Limits budget;
        budget.emissions = 5;
        Session bounded(paired, loop, budget);
        bounded.Signal(paired.Find(8), 10, 31, true);
        bounded.Run();
        Check(!bounded.Busy() && bounded.Debug().fault.find("budget") != std::string::npos,
            "Cyclic interface messages escaped the chain budget");
    }
    scene.arguments[{8, variable}] = "bad";
    ExpectThrow<Error>([&] { Cook(scene); }, "Bad override cooked");
}
