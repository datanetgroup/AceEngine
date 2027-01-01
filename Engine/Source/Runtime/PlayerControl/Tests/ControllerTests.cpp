#include <PlayerControl/Controller.h>
#include <TestSupport/Checks.h>
#include <World/Map.h>

#include <cmath>

void RunControllerTests()
{
    using namespace Ace;
    using Test::Check;
    Reflect::Registry registry;
    Graph::RegisterActorEvents(registry);
    Scene::Map map;
    map.library.emplace(71, Scene::Prefab{71, 1, {
        {1, 0, Scene::Group::Input, {}, registry.Create(Graph::PawnMovement::Type)},
        {2, 0, Scene::Group::Presentation, Scene::Transform::Local({0, 1.5f, 0}), Scene::Camera{}}}});
    map.prefabNames.emplace(71, "Pilot");
    map.level = {1, {{8, 0, 0, 71, 1, Scene::Transform::Local({}, {}, {2, 1, 3}), {}},
        {9, 8, 0, 71, 1, {}, {}}}};
    map.level.Set(map.library, 8, 1, Graph::PawnMovement::Grounded, true);
    map.level.Set(map.library, 9, 1, Graph::PawnMovement::Speed, 10.f);
    Scene::World world(Scene::Mode::Play);
    world.Mount(map.Bake());
    Render::View view(800, 600);
    const auto original = view.State();
    Player::Controller player;
    const auto tick = [&](int key, Scene::Vec3 motion, bool focused = true) {
        const std::array keys{App::Event{App::Input::Key, 0, 0, key}};
        player.Update(world, view, {focused, false, false, .05f, motion, {}, keys});
    };
    constexpr int f4 = 0x73, tab = 9;
    tick(f4, {0, 1, 0});
    const auto actor = world.Find(8), child = world.Find(9);
    Check(player.Controlled() == actor && world.Global(actor).position == Scene::Vec3{} &&
        view.State().pivot == world.Global(actor, 2).position, "Character left the ground or missed its camera");
    tick(0, {1, 0, 1});
    Check(std::abs(Render::Length(world.Global(actor).position) - .25f) < .001f, "Diagonal speed");
    const auto before = world.Global(child).position;
    tick(tab, {1, 0, 1});
    const auto after = world.Global(child).position;
    Check(player.Targets() == std::set<Scene::Id>{9} && std::abs(Render::Length(after - before) - .5f) < .001f,
        "Pawn cycling or parent scale affected speed");
    tick(tab, {0, 1, 0}, false);
    Check(world.Global(child).position == after && player.Controlled() == child, "Unfocused input");
    tick(0, {0, 1, 0});
    Check(world.Global(child).position.y == .5f, "Flying pawn was grounded");
    tick(f4, {});
    Check(!player.Controlled() && player.Targets().empty() && view.State().pivot == original.pivot, "Eject");
    tick(tab, {});
    tick(tab, {});
    world.Destroy(child);
    tick(0, {1, 0, 0});
    Check(!player.Controlled() && view.State().pivot == original.pivot, "Expired pawn");
}
