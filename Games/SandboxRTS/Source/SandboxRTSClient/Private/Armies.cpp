#include <RTSWorld/Army.h>
#include <World/Prefab.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace Ace::Sandbox
{
    void CheckArmies(const std::filesystem::path& directory)
    {
        std::ifstream source(directory / "Army.aceprefab"), placements(directory / "Armies.acelevel");
        if (!source || !placements)
            throw std::runtime_error("Missing army fixtures under " + directory.string());
        Scene::Engine engine;
        Reflect::RegisterRTSWorld(engine.Types());
        auto& world = engine.NewGame().Editor();
        auto prefab = Scene::Prefab::Load(source, engine.Types());
        const auto id = prefab.id;
        world.Mount(Scene::Level::Load(placements).Bake({{id, std::move(prefab)}}));
        const auto units = RTS::CreateArmies(world);
        std::size_t blue = 0;
        for (const auto unit : units.Dense())
            blue += units.Owner(unit) == 1;
        if (world.Size() != 2 || units.Dense().size() != 50000 || blue != 25000
            || units.Positions().front() != RTS::Point{-40000, -7500}
            || units.Positions()[25000] != RTS::Point{40000, 7500})
            throw std::runtime_error("Army marker expansion failed");
        std::cout << "Army markers=" << world.Size() << " simulation entities=" << units.Dense().size()
                  << " per team=" << blue << '\n';
    }
}
