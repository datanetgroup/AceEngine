#include <Assets/Package.h>
#include <TestSupport/Checks.h>

void RunPackageTests()
{
    using namespace Ace::Assets;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;
    const Geometry triangle{{{{}, {0, 0, 1}}, {{1, 0, 0}, {0, 0, 1}}, {{0, 1, 0}, {0, 0, 1}}}, {0, 1, 2}};
    Package scene;
    scene.textures.push_back({9, 1, 1, {0xff33bb99}});
    scene.models.push_back({8, {triangle}, {{3, 9, 0xabcdef, 128}}, {{}}, {{0, 0, 3}}});
    scene.placements.push_back({101, 8, Ace::Scene::Transform::Local({0, 1, -2}), 42, 84});
    const auto bytes = Encode(scene);
    const auto loaded = Decode(bytes);
    auto plugin = scene;
    plugin.models[0].id = plugin.placements[0].model = 42;
    plugin.placements[0].id = 102;
    ExpectThrow([&] { Merge(scene, plugin); }, "Duplicate plugin texture ID");
    plugin.textures[0].id = plugin.models[0].materials[0].texture = 43;
    const auto combined = Merge(scene, plugin);
    Check(combined.models.size() == 2 && combined.FindModel(42).Surface(3).texture == 43
        && combined.placements.back().id == 102 && Encode(scene) == bytes, "Plugin asset merge");
    Check(Encode(loaded) == bytes && loaded.FindModel(8).Surface(3).texture == 9
        && loaded.FindTexture(9).pixels.at(0) == 0xff33bb99 && loaded.placements.at(0).widthCm == 42,
        "Cooked scene changed on reload");
    ExpectThrow([&] { DecodeModel(bytes); }, "Mixed package and model record types");
    Check(bytes.at(4) == Schema && scene.Version() == Schema, "Old packages should retain their byte layout");
    auto shaded = scene;
    auto& surface = shaded.models.front().materials.front();
    surface.finish = {Shading::Masked, 77, 95, 250, 0x184621};
    const auto rich = Encode(shaded);
    Check(rich.at(4) == SurfaceSchema && Decode(rich).FindModel(8).Surface(3).finish == surface.finish &&
        DecodeModel(Encode(shaded.models.front())).Surface(3).finish == surface.finish &&
        Encode(Decode(rich)) == rich, "PBR settings were not preserved");
    surface.finish.shading = Shading::Opaque;
    ExpectThrow([&] { Encode(shaded); }, "Opaque material with a cutoff");
    surface.cutoff = 0;
    surface.finish.roughness = 256;
    ExpectThrow([&] { Encode(shaded); }, "Invalid roughness");
    surface.finish = {Shading(8)};
    ExpectThrow([&] { Encode(shaded); }, "Unknown shader variant");
    auto bad = bytes;
    bad[4] = 3;
    ExpectThrow([&] { Decode(bad); }, "Loaded another schema");
    bad = bytes;
    bad[25] ^= 1;
    ExpectThrow([&] { Decode(bad); }, "Did not detect a corrupt asset");
    bad.pop_back();
    ExpectThrow([&] { Decode(bad); }, "Accepted truncated data");
    scene.models[0].nodes[0].parent = 0;
    ExpectThrow([&] { Encode(scene); }, "Cyclic parent");
    scene.models[0].nodes[0].parent = NoParent;
    scene.models[0].geometry[0].indices[1] = 3;
    ExpectThrow([&] { Encode(scene); }, "Bad mesh index");
    scene.models[0].geometry[0].indices[1] = 1;
    scene.textures.clear();
    ExpectThrow([&] { Encode(scene); }, "Unresolved texture");
}
