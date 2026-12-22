#pragma once

#include <GraphRuntime/Session.h>
#include <Renderer/Renderer.h>
#include <World/Map.h>

#include <filesystem>
#include <set>
#include <span>

namespace Ace::Workshop
{
    inline constexpr Scene::Id DoorMesh = 9001, SignalMesh = 9003;
    Scene::Map Room(const std::filesystem::path& game, const Reflect::Registry& types);
    std::vector<Render::Item> DrawRoom(const Scene::World& world);
    void Toggle(Scene::World& world, const std::set<Scene::Id>& actors, Graph::Session& scripts);
    int PlayScene(std::span<const std::string> args, const Reflect::Registry& types,
                  std::span<const std::filesystem::path> packs);
}
