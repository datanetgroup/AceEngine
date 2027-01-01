#include <AgentAI/Session.h>
#include <GraphRuntime/ActorEvents.h>
#include <TestSupport/Checks.h>

#include <cmath>

void RunAgentTests()
{
    using namespace Ace;
    using namespace Ace::AI;
    using Test::Check;
    using Test::ExpectThrow;
    using Scene::Transform;
    Reflect::Registry registry;
    Graph::RegisterActorEvents(registry);
    Program guard{{{1, {"Can follow", true}}, {2, {"Mood", std::string("ready")}},
        {3, {"Rank", 4}}, {4, {"Score", 1.25f}}}, StateTree::Guard(), {}};
    guard.tree.memorySeconds = .15f;
    const auto bytes = guard.Encode();
    Check(Program::Decode(bytes).Encode() == bytes, "Non-canonical State Tree program");
    ExpectThrow([&] { Program::Decode(bytes + "trailing"); }, "Accepted junk program");
    ExpectThrow([&] { Program::Decode(bytes.substr(0, bytes.size() / 2)); }, "Accepted truncated program");
    auto invalid = guard;
    invalid.tree.At(2).parent = 3;
    ExpectThrow([&] { invalid.Validate(); }, "State hierarchy cycle");
    invalid = guard;
    invalid.tree.At(7).transitions.front().target = 55;
    ExpectThrow([&] { invalid.Validate(); }, "Missing transition state");
    invalid = guard;
    invalid.fields.at(1).value = 1;
    ExpectThrow([&] { invalid.Validate(); }, "Non-Boolean key passed a Boolean condition");
    invalid = guard;
    invalid.query.minimum = 9;
    ExpectThrow([&] { invalid.Validate(); }, "Reversed distance bounds");

    Scene::Map level;
    auto movement = registry.Create(Graph::PawnMovement::Type);
    movement.Set(Graph::PawnMovement::Grounded, true);
    level.library.emplace(71, Scene::Prefab{71, 1, {{1, 0, Scene::Group::Input, {}, movement}}});
    level.prefabNames.emplace(71, "Pilot");
    level.level = {1, {
        {10, 0, 0, 71, 1, {}, {}},
        {20, 0, 0, 71, 1, Transform::Local({4, 0, 0}), {}},
        {30, 0, 0, 71, 1, Transform::Local({-4, 0, 0}), {}},
        {40, 0, 0, 71, 1, Transform::Local({0, 0, 18}), {}}
    }};
    level.agentTrees = {{10, 81}, {40, 81}};
    Scene::World world(Scene::Mode::Play);
    world.Mount(level.Bake());
    ExpectThrow([&] { Session missing(world, level); }, "Played an uncooked AI asset");
    Check(Scene::Map::Decode(level.Encode(), registry).agentTrees == level.agentTrees, "Source AI links");
    level.treePrograms.emplace(81, bytes);
    const auto cooked = Scene::Map::Decode(level.Encode(), registry);
    Check(cooked.Encode() == level.Encode() && cooked.treePrograms.at(81) == bytes, "Cooked AI round trip");
    auto stale = level;
    stale.agentTrees.emplace(99, 81);
    ExpectThrow([&] { stale.Encode(); }, "Stale actor assignment");
    stale = level;
    stale.treePrograms.emplace(93, bytes);
    ExpectThrow([&] { stale.Encode(); }, "Unexpected AI payload");

    const auto owner = world.Find(10), left = world.Find(30), right = world.Find(20);
    const auto candidates = Snapshot(world, level.agentTrees);
    auto hits = Evaluate(guard.query, owner, {}, candidates);
    Check(hits.size() == 2 && hits.front().actor == right, "Self, filter or stable ID tie break");
    auto query = guard.query;
    query.rank = Rank::Farthest;
    query.maximum = 20;
    query.candidates = Candidates::Pawns;
    Check(Evaluate(query, owner, {}, candidates, 1).front().actor == world.Find(40), "Farthest target");
    query.minimum = 5;
    Check(Evaluate(query, owner, {}, candidates).size() == 1, "Minimum range");

    Session session(world, cooked);
    session.Advance(.05f);
    const auto* agent = session.Find(10);
    Check(agent && agent->path == std::vector<Key>{1, 2, 4} && agent->memory.target == right &&
        world.Global(owner).position.x == .25f, "Did not enter Follow at the expected speed");
    Check(session.Find(40)->path.back() == 7 && !session.Find(40)->memory.lastSeen, "Shared instance memory");
    session.Advance(.1f, owner);
    Check(agent->suspended && world.Global(owner).position.x == .25f, "AI fought possession");
    world.Move(right, Transform::Local({1, 0, 0}));
    session.Advance(.05f);
    Check(!agent->suspended && agent->path.back() == 5 && world.Global(owner).position.x == .25f, "Hold");
    world.Destroy(left);
    world.Move(right, Transform::Local({32, 0, 0}));
    session.Advance(.05f);
    Check(agent->path.back() == 6 && !agent->memory.target && agent->memory.lastSeen == Scene::Vec3{1, 0, 0}
        && world.Global(owner).position.x == .5f, "Did not investigate last known position");
    session.Advance(.1f);
    Check(agent->path.back() == 7 && !agent->memory.lastSeen && world.Global(owner).position.x == .5f, "Memory expiry");
    world.Move(right, Transform::Local({6, 0, 0}));
    session.Advance(.05f);
    Check(agent->path.back() == 4 && agent->memory.target == right, "Failed to reacquire");
    world.Destroy(right);
    session.Advance(.05f);
    Check(!agent->memory.target && agent->path.back() == 6, "Destroyed target retained a live handle");
    world.Destroy(owner);
    session.Advance(.05f);
    Check(!session.Find(10) && session.Size() == 1, "Destroyed owner retained an agent");

    auto custom = guard;
    custom.tree.states = {
        {1, 0, "Root"},
        {2, 1, "Ready", {Condition::True, 0, 1}, Task::SetFalse, 1, {{1, {Condition::Elapsed, .1f}}}},
        {3, 1, "Rest", {Condition::AtLeast, 2.f, 3}}
    };
    level.treePrograms[81] = custom.Encode();
    Scene::World next(Scene::Mode::Play);
    next.Mount(level.Bake());
    Session checks(next, level);
    checks.Advance(.1f, next.Find(40));
    Check(!std::get<bool>(checks.Find(10)->memory.fields.at(1).value)
        && std::get<bool>(checks.Find(40)->memory.fields.at(1).value) && checks.Find(10)->path.back() == 2,
        "Task did not write an independent field");
    checks.Advance(.05f);
    Check(checks.Find(10)->path.back() == 3 && checks.Find(40)->path.back() == 2, "Timed transition or suspension");

    auto timer = guard;
    timer.tree.states = {
        {1, 0, "Root"},
        {2, 1, "Group", {Condition::HasText, 0, 2}},
        {3, 2, "Loop", {Condition::Below, 1.5f, 4}, Task::Wait, 0, {{2, {Condition::Elapsed, .1f}}}}
    };
    level.treePrograms[81] = timer.Encode();
    Session timers(next, level);
    timers.Advance(.2f);
    const auto* loop = timers.Find(10);
    Check(loop->changes == 2 && loop->elapsed.at(1) == 4 && loop->elapsed.at(2) == 2 && loop->elapsed.at(3) == 2,
        "Ancestor transition did not reset the re-entered leaf timer");
    timers.Advance(.05f);
    Check(loop->changes == 3, "Timer after re-entry");

    auto watch = guard;
    watch.fields.at(1).value = false;
    level.treePrograms[81] = watch.Encode();
    Session stationary(next, level);
    stationary.Advance(.1f);
    Check(stationary.Find(10)->path.back() == 3 && stationary.Find(10)->memory.target &&
        next.Global(next.Find(10)).position == Scene::Vec3{}, "Disabled follow should still observe the target");

    // The following stop distance must never prevent an unrelated task
    // reaching its destination, even when a target is standing at home.
    timer.tree.states = {{1, 0, "Home", {}, Task::ReturnHome}};
    level.treePrograms[81] = timer.Encode();
    Session home(next, level);
    next.Move(next.Find(10), Transform::Local({.2f, 0, 0}));
    next.Move(next.Find(20), Transform::Local({0, 0, 0}));
    home.Advance(.05f);
    Check(next.Global(next.Find(10)).position == Scene::Vec3{}, "Follow stop distance leaked into Return home");
}
