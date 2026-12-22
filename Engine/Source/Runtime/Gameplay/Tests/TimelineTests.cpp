#include <Gameplay/Timeline.h>
#include <TestSupport/Checks.h>

namespace
{
    using namespace Ace;
    using namespace Ace::Graph;

    struct TestPort
    {
        int delay{}, random{};
        void Flag(bool) {}
        void Timer() {}
        void Issue(int) { throw std::logic_error("Native call bypassed the host"); }
        void Clear() { throw std::logic_error("Native call bypassed the host"); }
    };

    Scene::Map Fixture()
    {
        Reflect::Registry registry;
        Reflect::Schema<TestPort> schema(65, 1, Reflect::Kind::Component, "Port", "");
        schema.Add({1, "flag", "", true, true}, &TestPort::Flag);
        schema.Add({2, "timer", "", true, true}, &TestPort::Timer);
        schema.Add({3, "arm", "", true, false}, &TestPort::Issue);
        schema.Add({4, "cancel", "", true, false}, &TestPort::Clear);
        schema.Add({5, "reward", "", true, false}, &TestPort::Issue);
        schema.Add(Reflect::Field{6, "delay", "", "", "", true, true, true, {}, 0}, &TestPort::delay);
        schema.Add(Reflect::Field{7, "random", "", "", "", true, true, true, {}, 0}, &TestPort::random);
        schema.Add({8, "clock", "", true, false}, &TestPort::Issue);
        registry.Register(std::move(schema));
        Scene::Map scene;
        scene.library.emplace(71, Scene::Prefab{71, 1, {{10, 0, Scene::Group::Simulation, {}, registry.Create(65)}}});
        scene.prefabNames.emplace(71, "Test");
        scene.level = {1, {{9, 0, 0, 71, 1, {}, {}}, {8, 0, 0, 71, 1, {}, {}}}};
        Program p;
        p.asset = 71;
        p.variables.emplace(1, Variable{false, false});
        p.code = {
            {10, {Op::Event, Pin::Bool, {0, 10, 65, 1}}, 0, 2},
            {20, {Op::Store, Pin::Bool, {}, 1}, 1, 3},
            {30, {Op::Branch}, 1, 4, 5},
            {40, {Op::Call, Pin::Int, {0, 10, 65, 3}}, 6},
            {50, {Op::Call, Pin::None, {0, 10, 65, 4}}},
            {60, {Op::Read, Pin::Int, {0, 10, 65, 6}}},
            {70, {Op::Event, Pin::None, {0, 10, 65, 2}}, 0, 8},
            {80, {Op::Call, Pin::Int, {0, 10, 65, 5}}, 9},
            {90, {Op::Read, Pin::Int, {0, 10, 65, 7}}}
        };
        scene.scripts.emplace(71, p.Encode());
        return scene;
    }

    Policy Rules()
    {
        return {1, 65, 10, {
            {1, {Role::Event, Pin::Bool}}, {2, {Role::Timer}}, {3, {Role::Arm, Pin::Int, 1, 10, 2}},
            {4, {Role::Cancel, Pin::None, 0, 0, 2}}, {5, {Role::Command, Pin::Int, 2, 20}},
            {6, {Role::Query, Pin::Int, 1, 100}}, {7, {Role::Random, Pin::Int, 2, 20}}
        }};
    }
}

void RunTimelineTests()
{
    using Test::Check;
    using Test::ExpectThrow;
    const auto scene = Fixture();
    auto rules = Rules();
    constexpr auto seed = 41;
    Timeline timeline(scene, rules, seed);
    {
        auto expanded = scene;
        auto program = Program::Decode(scene.scripts.at(71));
        program.code.push_back({100, {Op::CustomEvent, Pin::Bool}, 0, 11});
        program.code.push_back({110, {Op::Store, Pin::Bool, {}, 1}, 10});
        program.Validate(scene);
        expanded.scripts.at(71) = program.Encode();
        ExpectThrow([&] { Timeline unsupported(expanded, rules, seed); }, "Custom events reached the fixed-tick host");
    }
    ExpectThrow([&] { timeline.Post(8, 1, 2); }, "Bad event type");
    ExpectThrow([&] { timeline.Post(8, 2); }, "Forged timer");
    ExpectThrow([&] { timeline.Post(8, 1, true, 0); }, "Zero-delay event");
    ExpectThrow([&] { timeline.Sample(8, 7, 42); }, "Seeded channel overwritten");
    Check(timeline.Pending() == 0, "Invalid events left state");
    timeline.Sample(8, 6, 3);
    timeline.Sample(9, 6, 3);
    timeline.Post(9, 1, true);
    timeline.Post(8, 1, true);
    const auto start = timeline.Advance();
    Check(start.events == 2 && start.instructions == 10 && timeline.Deadline(8, 2) == 4, "Timer scheduling");
    timeline.Post(9, 1, false, 3);
    const auto pending = timeline.Snapshot();
    auto copy = Timeline::Resume(scene, rules, seed, pending);
    Check(copy->Hash() == timeline.Hash() && std::get<bool>(copy->Get(8, 1)), "Save changed pending state");
    for (unsigned i = 0; i < 10; ++i)
    {
        if (i == 4)
        {
            copy->Post(8, 1, true);
            timeline.Post(8, 1, true);
        }
        auto event = timeline.Advance();
        auto replay = copy->Advance();
        Check(event.commands.size() == replay.commands.size() && timeline.Hash() == copy->Hash(), "Resume diverged");
        if (i == 2 || i == 7)
        {
            Check(event.commands.size() == 1 && event.commands.front().actor == 8
                && std::get<int>(*replay.commands.front().value) == std::get<int>(*event.commands.front().value),
                "Cancellation on the deadline or seeded reward");
            copy = Timeline::Resume(scene, rules, seed, copy->Snapshot());
        }
        else
            Check(event.commands.empty(), "Unexpected dispatch");
    }
    ExpectThrow([&] { Timeline::Resume(scene, rules, 42, pending); }, "Seed mismatch");
    ExpectThrow([&] { Timeline::Resume(scene, rules, seed, pending + "x"); }, "Trailing archive bytes");
    ExpectThrow([&] { Timeline::Resume(scene, rules, seed, pending.substr(0, pending.size() - 6)); }, "Truncated archive");
    auto changed = scene;
    auto program = Program::Decode(changed.scripts.at(71));
    program.code.at(2).node = 31;
    changed.scripts.at(71) = program.Encode();
    ExpectThrow([&] { Timeline::Resume(changed, rules, seed, pending); }, "Incompatible graph");
    program.code.at(7).action.target.member = 8;
    changed.scripts.at(71) = program.Encode();
    ExpectThrow<Error>([&] { Timeline invalid(changed, rules, seed); }, "Unapproved clock function");
    program = Program::Decode(scene.scripts.at(71));
    program.variables[2] = {2.f, false};
    changed.scripts.at(71) = program.Encode();
    ExpectThrow<Error>([&] { Timeline invalid(changed, rules, seed); }, "Floating point gameplay state");

    rules.maxEvents = 1;
    Timeline ordered(scene, rules, seed);
    ordered.Sample(8, 6, 4);
    ordered.Sample(9, 6, 4);
    ordered.Post(9, 1, true);
    ordered.Post(8, 1, true);
    ordered.Post(8, 1, false);
    Check(ordered.Advance().deferred == 2 && ordered.Deadline(8, 2) == 5 && !ordered.Deadline(9, 2),
        "Dispatch cap failed or unstable actor order");
    copy = Timeline::Resume(scene, rules, seed, ordered.Snapshot());
    Check(copy->Advance().deferred == 1 && !copy->Deadline(8, 2) && !copy->Advance().deferred
        && copy->Deadline(9, 2) == 7, "Deferred order not preserved");
    rules.limits.instructions = 2;
    Timeline runaway(scene, rules, seed);
    runaway.Post(9, 1, true);
    ExpectThrow([&] { (void)runaway.Advance(); }, "Instruction cap");
    ExpectThrow([&] { runaway.Snapshot(); }, "Saved partial tick");
    ExpectThrow([&] { (void)runaway.Advance(); }, "Retried partial tick");
    Timeline invalid(scene, Rules(), seed);
    invalid.Sample(9, 6, 50);
    invalid.Post(9, 1, true);
    ExpectThrow([&] { (void)invalid.Advance(); }, "Arm outside command range");
}
