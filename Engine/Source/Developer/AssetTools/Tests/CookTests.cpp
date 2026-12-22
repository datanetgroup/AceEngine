#include <AssetTools/Content.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <set>

namespace
{
    using namespace Ace;
    using namespace Ace::AssetTools;
    using Test::Check;
    using Test::ExpectThrow;

    std::set<Assets::Id> Built(const Result& result)
    {
        std::set<Assets::Id> ids;
        for (const auto& action : result.actions)
            if (action.rebuilt)
                ids.insert(action.id);
        return ids;
    }

    void CheckContent(const fs::path& source, const fs::path& root)
    {
        const auto library = root / "Project with spaces/Content/Assets";
        const auto cache = root / "Library cache";
        auto content = Content::Open(library);
        Check(content.Entries().empty() && !fs::exists(library), "Opening project content created files");
        content.AddFolder("Props/Signs");
        content.AddFolder("Colors");
        std::ifstream original(source / "Signal.gltf");
        std::string gltf(std::istreambuf_iterator<char>{original}, {});
        gltf.replace(gltf.find("Signal.png"), 10, "../Signal.png");
        fs::create_directories(root / "Untrusted");
        std::ofstream(root / "Untrusted/Outside.gltf") << gltf;
        ExpectThrow([&] { content.Import(root / "Untrusted/Outside.gltf"); }, "Accepted external texture traversal");
        Check(content.Entries().empty(), "Failed import created entries");
        const auto mesh = content.Import(source / "Signal.gltf", "Props/Signs");
        const auto image = *content.Uses(mesh).begin();
        const auto solid = content.Solid("Colors/Amber.png", 0xfedc42);
        content.Collect(image, "Signage");
        content.SaveSearch("All meshes", "type:mesh");
        const auto first = content.Build(cache);
        Check(first.package.FindTexture(solid).pixels.front() == 0xfffedc42 &&
            first.package.FindModel(mesh).materials.front().texture == image &&
            content.UsedBy(image) == std::set<Assets::Id>{mesh}, "Browser references or solid texture incorrect");
        content.Save();
        auto stale = Content::Open(library);
        content.Move(image, "Colors/Sign face.png");
        content.Save();
        ExpectThrow([&] { stale.Save(); }, "Overwrote another editor's changes");
        content = Content::Open(library);
        Check(content.Find("", content.Searches().at("All meshes")) == std::vector<Assets::Id>{mesh}
            && content.Find("Colors", "type:texture FACE", "Signage") == std::vector<Assets::Id>{image}
            && content.Find("Props", "") == std::vector<Assets::Id>{mesh}
            && !content.Build(cache).changed, "Move, collection or saved search lost on reload");
        ExpectThrow([&] { content.Remove(image); }, "Removed a referenced texture");
        ExpectThrow([&] { content.Move(image, "Colors/AMBER.png"); }, "Case-insensitive name collision");
        ExpectThrow([&] { content.AddFolder("Props/../Other"); }, "Folder traversal");
        ExpectThrow([&] { content.Replace(image, source / "Signal.gltf"); }, "Replaced a texture with a model");
        const auto invalid = root / "Bad.png";
        std::ofstream(invalid) << "broken";
        ExpectThrow([&] { content.Replace(image, invalid); }, "Invalid reimport accepted");
        Check(!content.Build(cache).changed, "Failure damaged active assets");
        content.Replace(image, source / "SignalAlternate.png");
        content.Replace(mesh, source / "Signal.gltf");
        const auto second = content.Build(cache);
        Check(Built(second) == std::set<Assets::Id>{image, mesh} &&
            second.package.FindModel(mesh).materials.front().texture == image &&
            second.package.FindTexture(image).pixels != first.package.FindTexture(image).pixels
            && content.At(image).path == "Colors/Sign face.png", "Reimport lost the texture link");
        content.Save();
        const auto runtime = Content::Open(library).Build(cache, std::set<Assets::Id>{mesh});
        Check(runtime.package.textures.size() == 1 && runtime.package.models.size() == 1 &&
            runtime.package.textures.front().id == image, "Unused asset leaked into level package");
        content.Remove(mesh);
        content.Remove(image);
        content.Save();
        Check(Content::Open(library).Entries().size() == 1, "Deleted asset returned");
        const auto blob = library / content.At(solid).recipe.source;
        fs::copy_file(source / "Signal.png", blob, fs::copy_options::overwrite_existing);
        ExpectThrow([&] { content.Build(cache); }, "Modified immutable source was silently accepted");
    }

    void CheckMesh(const Assets::Model& model, Scene::Vec3 low, Scene::Vec3 high)
    {
        Check(model.geometry.size() == 1, "Shared accessors duplicated geometry");
        const auto transforms = model.Transforms();
        Scene::Vec3 bottom{100, 100, 100}, top{-100, -100, -100};
        for (const auto& part : model.parts)
        {
            const auto& geo = model.geometry.at(part.geometry);
            for (const auto& vertex : geo.vertices)
            {
                const auto p = transforms.at(part.node).Point(vertex.position);
                bottom = {std::min(bottom.x, p.x), std::min(bottom.y, p.y), std::min(bottom.z, p.z)};
                top = {std::max(top.x, p.x), std::max(top.y, p.y), std::max(top.z, p.z)};
            }
            for (std::size_t i = 0; i < geo.indices.size(); i += 3)
            {
                const auto& a = geo.vertices.at(geo.indices[i]);
                const auto& b = geo.vertices.at(geo.indices[i + 1]);
                const auto& c = geo.vertices.at(geo.indices[i + 2]);
                Check(Dot(Cross(b.position - a.position, c.position - a.position), a.normal) > 0,
                    "Triangle winding disagrees with vertex normals");
            }
        }
        Check(Dot(bottom - low, bottom - low) < .000001f && Dot(top - high, top - high) < .000001f,
            "Fixture dimensions or pivot changed");
    }
}

void RunCookTests()
{
    const auto source = fs::path(ACE_FIXTURE_ROOT) / "Engine/Content/Tests";
    const auto root = fs::current_path() / "Saved" / ("Gallery-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    CheckContent(source, root);
    for (const auto& name : {"Gallery.acecatalog", "MeterCube.gltf", "BlockCharacter.gltf", "Signal.gltf", "Signal.png"})
        fs::copy_file(source / name, root / name);
    auto catalog = ReadCatalog(root / "Gallery.acecatalog");
    const auto output = root / "Scene.acepack";
    const auto cook = [&] { return Cook(catalog, root / "Cache", output); };
    const auto cold = cook();
    Check(cold.changed && Built(cold) == std::set<Assets::Id>{501, 502, 503, 504} && cold.actions.size() == 4,
        "Cooked an unused recipe or skipped live assets");
    auto scene = Assets::Load(output);
    Check(scene.placements.size() == 3 && scene.textures.size() == 1, "Cooked dependency closure");
    const auto& cube = scene.FindModel(501);
    CheckMesh(cube, {-.5f, -.5f, -.5f}, {.5f, .5f, .5f});
    Check(cube.geometry[0].vertices.size() == 24 && cube.geometry[0].indices.size() == 36
        && cube.Surface(11).color == 0xbcbcbc, "Meter cube topology or linear color conversion");
    const auto& character = scene.FindModel(502);
    CheckMesh(character, {-.41f, 0, -.23f}, {.41f, 1.8f, .19f});
    Check(character.nodes.size() == 8 && character.parts.size() == 7 && character.materials.size() == 3
        && character.parts.back().slot == 14 && character.nodes.back().parent == 0
        && character.nodes.back().local.position.z < 0 && character.Surface(14).color == 0xffb827,
        "Character hierarchy, shared slots or visor orientation");
    const auto& quad = scene.FindModel(503);
    CheckMesh(quad, {-.6f, 0, 0}, {.6f, 1.2f, 0});
    const auto& texture = scene.FindTexture(504);
    Check(quad.Surface(15).cutoff == 128 && quad.Surface(15).texture == 504
        && quad.geometry[0].vertices.at(0).v == 1 && texture.width == 128 && texture.height == 128
        && texture.pixels[64] == 0xffffac39 && (texture.pixels[64 * 128 + 64] >> 24) == 0,
        "Alpha, UV origin or sRGB channel mismatch");

    const auto warm = cook();
    Check(!warm.changed && Built(warm).empty(), "Identical cook did work");
    fs::rename(root / "BlockCharacter.gltf", root / "Figure.gltf");
    catalog.assets.at(502).source = "Figure.gltf";
    const auto renamed = cook();
    Check(!renamed.changed && Built(renamed).empty(), "Source rename invalidated stable identity");
    fs::copy_file(source / "SignalAlternate.png", root / "Signal.png", fs::copy_options::overwrite_existing);
    const auto recolored = cook();
    Check(recolored.changed && Built(recolored) == std::set<Assets::Id>{503, 504}
        && recolored.package.FindTexture(504).pixels != texture.pixels, "Texture dependency rebuild");
    catalog.assets.at(501).scale = 2;
    const auto scaled = cook();
    Check(Built(scaled) == std::set<Assets::Id>{501} && scaled.package.placements[0].widthCm == 100
        && scaled.package.placements[1].id == 1002 && scaled.package.placements[1].model == 502
        && scaled.package.placements[1].transform.position == scene.placements[1].transform.position,
        "Visual change affected footprint or placement");
    CheckMesh(scaled.package.FindModel(501), {-1, -1, -1}, {1, 1, 1});
    const auto broken = root / "Cache" / (scaled.actions.front().key + ".acedata");
    std::ofstream(broken, std::ios::trunc) << "damaged";
    Check(Built(cook()) == std::set<Assets::Id>{501}, "Corrupt cache record was not repaired");
    auto& slots = catalog.assets.at(502).slots;
    slots.erase("Amber");
    ExpectThrow([&] { cook(); }, "Silently discarded an incompatible material");
    slots["Amber"] = 14;
    catalog.assets.at(504).source = "Missing.png";
    std::string message;
    try { cook(); }
    catch (const std::exception& error) { message = error.what(); }
    Check(message.find("Missing.png") != message.npos && message.find("Signal.gltf") != message.npos,
        "Missing texture diagnostic omits referring asset");
    Check(Assets::Encode(Assets::Load(output)) == Assets::Encode(scaled.package), "Failed cook damaged last package");
    catalog.assets.at(504).source = "../Other.png";
    ExpectThrow([&] { cook(); }, "Source traversal accepted");
    const auto invalid = root / "Bad.acecatalog";
    std::ofstream(invalid) << R"({"schema":1,"schema":1,"assets":[],"placements":[]})";
    ExpectThrow([&] { ReadCatalog(invalid); }, "Duplicate JSON key");
}
