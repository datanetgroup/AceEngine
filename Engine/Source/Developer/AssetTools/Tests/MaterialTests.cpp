#include <AssetTools/Materials.h>
#include <AssetTools/Content.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <limits>
#include <sstream>

namespace
{
    using namespace Ace;
    using namespace Ace::AssetTools::Materials;
    using Test::Check;
    using Test::ExpectThrow;

    void RoundTrip()
    {
        namespace fs = std::filesystem;
        const auto source = fs::path(ACE_FIXTURE_ROOT) / "Engine/Content/Tests";
        const auto root = fs::current_path() / "Saved" / ("Materials-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        const auto cache = root / "Derived", index = root / "Library";
        auto assets = AssetTools::Content::Open(index);
        const auto id = assets.Import(source / "Medallion.obj");
        const auto texture = assets.Import(source / "Arrow.tga");
        assets.BindTexture(id, "Inset", texture, 128);
        const auto original = assets.At(id);
        const auto inset = original.recipe.slots.at("Inset"), rim = original.recipe.slots.at("Rim");
        Check(assets.Build(cache).package.Version() == Assets::Schema, "Unedited mesh used the PBR package layout");
        Library library;
        library.graphs["Enamel"] = Graph::Default();
        library.slots["Inset"] = {"Enamel", {{1, 0x187577u}, {2, .38f}}};
        library.slots["Rim"] = {"Enamel", {{1, 0xffc460u}, {3, 1.f}}};
        assets.SetMaterials(id, library);
        const auto edited = assets.Build(cache);
        const auto& mesh = edited.package.FindModel(id);
        Check(edited.package.Version() == Assets::SurfaceSchema && mesh.Surface(inset).texture == texture
            && mesh.Surface(inset).color == 0x187577u && !mesh.Surface(inset).cutoff
            && mesh.Surface(rim).color == 0xffc460u && mesh.Surface(rim).finish.metallic == 255
            && std::ranges::count(edited.actions, true, &AssetTools::Action::rebuilt) == 1,
            "Slot instances did not reach the model or rebuilt their shared image");
        assets.Save();
        assets = AssetTools::Content::Open(index);
        assets.Replace(id, source / "Medallion.obj");
        Check(assets.At(id).recipe.materials == library && !assets.Build(cache).changed,
            "Material graph or instances changed on reimport");
        library.graphs.at("Enamel").nodes.at(1).x += 40;
        assets.SetMaterials(id, library);
        const auto layout = assets.Build(cache);
        Check(!layout.changed && std::ranges::none_of(layout.actions, &AssetTools::Action::rebuilt),
            "Moving a node changed the cooked result");
        library.graphs.at("Enamel").outputs[1] = 1;
        ExpectThrow<Error>([&] { assets.SetMaterials(id, library); }, "Committed a bad shader");
        Check(!assets.Build(cache).changed, "Bad shader damaged the previous material");
        ExpectThrow([&] { assets.Replace(id, source / "Arrow.obj"); }, "Reimport discarded material instances");
        const auto runtime = assets.Build(cache, std::set<Assets::Id>{id});
        Check(Assets::Encode(runtime.package) == Assets::Encode(edited.package), "Runtime and editor shading differ");
        assets.RestoreRevision(original);
        const auto restored = assets.Build(cache);
        Check(restored.package.Version() == Assets::Schema && restored.package.FindModel(id).Surface(inset).cutoff == 128,
            "Removing a material failed to restore the original settings");
    }

    void RejectAt(const Graph& graph, Key node, const Parameters& parameters = {})
    {
        try { graph.Compile(parameters); }
        catch (const Error& error)
        {
            Check(error.node == node, std::string("Wrong node in diagnostic: ") + error.what());
            return;
        }
        throw std::runtime_error("Invalid material compiled");
    }
}

void RunMaterialTests()
{
    RoundTrip();
    auto graph = Graph::Default(127);
    const auto basic = graph.Compile();
    Check(basic.color == 0xffffff && basic.cutoff == 127 && basic.finish.metallic == 0 &&
          basic.finish.roughness == 128 && basic.finish.shading == Assets::Shading::Masked, "Masked defaults");
    graph.shading = Assets::Shading::Translucent;
    graph.nodes[6] = {Op::Color, 0u, "Accent", {}, 200, 30};
    graph.nodes[7] = {Op::Mix, {}, {}, {1, 6, 2}, 200, 100};
    graph.nodes[8] = {Op::Multiply, {}, {}, {1, 2}, 200, 200};
    graph.nodes[9] = {Op::Invert, {}, {}, {2}, 200, 300};
    graph.nodes[10] = {Op::Add, {}, {}, {2, 9}, 200, 400};
    graph.nodes[11] = {Op::Clamp, {}, {}, {10}, 200, 500};
    graph.nodes[12] = {Op::Power, {}, {}, {2, 11}, 200, 600};
    graph.outputs = {7, 12, 3, 8, 11};
    const auto cooked = graph.Compile();
    Check(cooked.color == 0xbcbcbc && cooked.finish.emission == cooked.color && cooked.cutoff == 0 &&
        cooked.finish.roughness == 128 && cooked.finish.opacity == 255, "Linear-light math or sRGB quantization");
    auto bad = graph;
    bad.nodes.at(7).inputs[0] = 7;
    RejectAt(bad, 7);
    bad = graph;
    bad.nodes.at(7).inputs[1] = 3;
    RejectAt(bad, 7);
    bad = graph;
    bad.outputs[0] = 2;
    RejectAt(bad, 2);
    bad = graph;
    bad.outputs[1] = 77;
    RejectAt(bad, 0);
    bad = graph;
    bad.nodes.at(7).inputs[1] = 0;
    RejectAt(bad, 7);
    bad = graph;
    bad.nodes.at(12).inputs = {3, 2};
    RejectAt(bad, 12, {{3, -1.f}});
    RejectAt(graph, 7, {{7, 5u}});
    RejectAt(graph, 1, {{1, .2f}});
    RejectAt(graph, 1, {{1, 0x1000000u}});
    RejectAt(graph, 2, {{2, std::numeric_limits<float>::infinity()}});
    bad = graph;
    bad.nodes.at(1).parameter = "Accent";
    RejectAt(bad, 6);

    Library materials;
    materials.graphs["Paint"] = graph;
    materials.slots["Trim"] = {"Paint", {{1, 0x1234adu}, {2, 0.f}}};
    materials.slots["Panels"] = {"Paint", {{2, 1.f}, {6, 0x4c0dbbu}}};
    const auto pair = materials.Compile();
    Check(pair.at("Trim").color == 0x1234ad && pair.at("Panels").color == 0x4c0dbb &&
        pair.at("Trim").finish.roughness == 0 && pair.at("Panels").finish.roughness == 255 &&
        materials.graphs.at("Paint").Compile() == cooked, "A material instance edited another instance or the master");
    std::stringstream stream;
    materials.Write(stream);
    Check(Library::Read(stream) == materials, "Master materials or instance overrides changed on reload");
    for (const auto* record : {"materials 99 0", "materials 0 1 instance A B 0", "materials 1 1 master",
                               "materials 1 0 master Paint 1 128 65", "materials 0 1 instance A B 300"})
    {
        std::istringstream input(record);
        ExpectThrow([&] { Library::Read(input); }, "Read malformed material data");
    }
}
