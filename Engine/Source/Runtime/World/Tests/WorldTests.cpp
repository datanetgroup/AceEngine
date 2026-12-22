#include <World/World.h>
#include <TestSupport/Checks.h>

#include <array>
#include <cmath>
#include <numbers>

namespace
{
    using namespace Ace::Scene;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    struct Log
    {
        std::array<Event, 64> events{};
        std::array<Id, 64> parts{};
        std::size_t count{};
        bool released{};
    };

    class Trace final : public Service
    {
    public:
        explicit Trace(Log& output) : log(output) {}
        ~Trace() override { log.released = true; }
        void Notify(Event event, Handle, const Component& part, float) noexcept override
        {
            if (log.count < log.parts.size())
            {
                log.events[log.count] = event;
                log.parts[log.count++] = part.id;
            }
        }

    private:
        Log& log;
    };

    void Close(Vec3 a, Vec3 b)
    {
        Check(std::abs(a.x - b.x) < .0001f && std::abs(a.y - b.y) < .0001f && std::abs(a.z - b.z) < .0001f,
            "World transform changed");
    }
}

void RunWorldTests()
{
    Log log;
    Engine engine;
    auto& game = engine.NewGame();
    auto& edit = game.Editor();
    constexpr float rightAngle = std::numbers::pi_v<float> / 2;
    const auto parent = Transform::Local({5, 0, 0}, {0, rightAngle, 0}, {2, 1, 3});
    const auto local = Transform::Local({1, 0, 0});
    const auto other = Transform::Local({2, 0, 1}, {.35f, 0, 1.f}, {3, 1, .6f});
    const CookedLevel level{9, {
        {1, 0, 0, parent, {{11, 0, Group::Presentation, local, Mesh{5, 1}}, {12, 11, Group::Input, local, Camera{}}}},
        {2, 1, 1, local, {{21, 0, Group::Simulation, {}, Light{0xffffff, 2}}}},
        {3, 0, 0, other, {}}
    }};
    edit.Mount(level);
    const auto one = edit.Find(1), two = edit.Find(2), three = edit.Find(3);
    Close(edit.Global(one, 12).position, {5, 0, -4});
    Close(edit.Global(two).position, {5, 0, -2});
    const auto before = edit.Global(two);
    edit.Attach(two, three, true);
    for (auto v : {Vec3{1, 2, 3}, Vec3{-1, 0, 2}, Vec3{0, 0, 0}})
        Close(before.Point(v), edit.Global(two).Point(v));
    ExpectThrow([&] { edit.Attach(three, two, false); }, "Cycle accepted");
    ExpectThrow([&] { edit.Move(three, Transform::Local({}, {}, {1, 0, 1})); }, "Singular transform");
    ExpectThrow([&] { edit.Tick(.1f); }, "Editable world ticked");
    ExpectThrow([&] { edit.Mount(level); }, "Duplicate level accepted");
    auto malformed = level;
    malformed.id = 10;
    malformed.actors[0].components.front().parent = 12;
    ExpectThrow([&] { edit.Mount(malformed); }, "Component cycle accepted");
    Check(edit.Size() == 3 && edit.Alive(two), "Failed level load mutated world");

    auto& play = game.StartPlay(std::make_unique<Trace>(log));
    Check(log.count == 6 && log.events[0] == Event::Construct && log.events[3] == Event::Activate,
        "Expected all constructions before activation");
    Check(!play.Alive(one) && !edit.Alive(play.Find(1)), "Handle crossed world boundary");
    ExpectThrow([&] { play.Destroy(one); }, "Editor handle destroyed a play actor");
    ExpectThrow([&] { game.StartPlay(); }, "Nested play");
    const auto copy = play.Find(2);
    Check(play.Target(copy) == play.Find(1), "Reference was not remapped to copy");
    play.Tick(.016f);
    Check(log.count == 9 && log.parts[6] == 12 && log.parts[7] == 21 && log.parts[8] == 11, "Tick group order");
    const auto old = play.Find(1);
    play.Destroy(old);
    Check(!play.Alive(old) && !play.Target(copy), "Reference survived target destruction");
    Check(log.events[9] == Event::Deactivate && log.parts[9] == 12 && log.events[12] == Event::Destroy
        && log.parts[12] == 11, "Component teardown order");
    const auto original = play.Global(copy);
    play.Destroy(play.Find(3));
    Close(play.Global(copy).position, original.position);
    Check(play.Read(copy).parent == 0, "Deleted parent still linked");
    game.StopPlay();
    Check(!game.Playing() && log.released && log.events[log.count - 1] == Event::Destroy,
        "World services outlived play");
    Check(edit.Size() == 3 && edit.Target(two) == one && edit.Read(two).parent == 3, "Play mutated editable actors");
    auto& again = game.StartPlay();
    Check(!again.Alive(copy) && again.Size() == 3, "An old handle revived in a new play session");
    game.StopPlay();
    edit.Unmount(9);
    edit.Mount(level);
    Check(!edit.Alive(one) && edit.Find(1).generation != one.generation, "Reused actor ID revived stale generation");
    ExpectThrow([&] { edit.Read(one); }, "Stale actor readable");
    engine.Close(game);
}
