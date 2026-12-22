#include <AssetTools/Content.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>

namespace
{
    using namespace Ace;
    using namespace Ace::AssetTools;
    using Test::Check;
    using Test::ExpectThrow;

    std::set<Assets::Id> Rebuilt(const Result& result)
    {
        std::set<Assets::Id> ids;
        for (const auto& action : result.actions)
            if (action.rebuilt)
                ids.insert(action.id);
        return ids;
    }

    void CheckArrow(const Assets::Model& model, const Assets::Texture& texture, Assets::Id slot, float scale)
    {
        Check(model.nodes.size() == 1 && model.parts.size() == 1 && model.Surface(slot).texture == texture.id
            && model.Surface(slot).cutoff == 128, "Masked surface or pivot");
        const auto& mesh = model.geometry.at(0);
        Check(mesh.vertices.size() == 7 && mesh.indices.size() == 15
            && mesh.vertices[0].position == Scene::Vec3{-scale, .25f * scale, 0}
            && mesh.vertices[0].v == .75f && mesh.vertices[2].v == 1, "OBJ scale, UV origin or corner count");
        float area = 0;
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
        {
            const auto a = mesh.vertices.at(mesh.indices[i]).position;
            const auto b = mesh.vertices.at(mesh.indices[i + 1]).position;
            const auto c = mesh.vertices.at(mesh.indices[i + 2]).position;
            const auto triangle = Cross(b - a, c - a).z * .5f;
            Check(triangle > 0, "Inverted or degenerate OBJ triangle");
            area += triangle;
        }
        Check(std::abs(area - scale * scale) < .0001f, "Concave face filled its cutouts");
        Check(texture.width == 128 && texture.height == 64 && texture.pixels[0] == 0xffbaeee9
            && texture.pixels[127] == 0xffffb851 && texture.pixels[63 * 128] == 0xff12526a
            && texture.pixels[31 * 128 + 20] == 0x00279fa1, "TGA orientation, alpha or channel order");
    }

    void CheckLibrary(const fs::path& source, const fs::path& root)
    {
        const auto path = root / "Library";
        const auto cache = root / "Derived";
        auto library = Content::Open(path);
        const auto arrow = library.Import(source / "Arrow.obj");
        const auto image = library.Import(source / "Arrow.tga");
        const auto other = library.Solid("Plain.png", 0x336699);
        const auto slot = library.At(arrow).recipe.slots.at("Default");
        Check(!library.Build(cache).package.FindModel(arrow).Surface(slot).texture, "Guessed an OBJ material");
        ExpectThrow([&] { library.BindTexture(arrow, "Missing", image); }, "Unknown slot accepted");
        ExpectThrow([&] { library.BindTexture(arrow, "Default", arrow); }, "Recursive material link");
        ExpectThrow([&] { library.BindTexture(arrow, "Default", image, 256); }, "Invalid mask");
        ExpectThrow([&] { library.Move(arrow, "Arrow.gltf"); }, "Changed mesh source format on rename");
        ExpectThrow([&] { library.Move(image, "Arrow.png"); }, "Changed texture source format on rename");
        library.BindTexture(arrow, "Default", image, 128);
        const auto bound = library.Build(cache);
        Check(Rebuilt(bound) == std::set<Assets::Id>{arrow}, "Binding rebuilt unrelated outputs");
        CheckArrow(bound.package.FindModel(arrow), bound.package.FindTexture(image), slot, 1);
        library.Move(image, "New name.tga");
        library.Collect(arrow, "Markers");
        library.Save();
        library = Content::Open(path);
        Check(!library.Build(cache).changed && library.UsedBy(image) == std::set<Assets::Id>{arrow},
            "Binding or texture name lost on restart");
        ExpectThrow([&] { library.Remove(image); }, "Removed a bound texture");
        ExpectThrow([&] { library.Replace(image, source / "Signal.png"); }, "Cross-format reimport accepted");
        const auto initialImage = library.At(image);
        const auto initialArrow = library.At(arrow);
        const auto edit = root / "Edit.OBJ";
        const auto altered = root / "Edit.TGA";
        fs::copy_file(source / "Arrow.obj", edit);
        fs::copy_file(source / "Arrow.tga", altered);
        std::ofstream(edit, std::ios::app) << "\n# Geometry revision\n";
        library.Replace(arrow, edit);
        Check(Rebuilt(library.Build(cache)) == std::set<Assets::Id>{arrow} && library.At(arrow).collections.contains("Markers"),
            "Reimport lost membership or rebuilt the texture");
        std::fstream(altered, std::ios::binary | std::ios::in | std::ios::out).seekp(18 + 4).put('A');
        library.Replace(image, altered);
        const auto changed = library.Build(cache);
        Check(Rebuilt(changed) == std::set<Assets::Id>{arrow, image} && library.At(image).path == "New name.tga",
            "Texture did not invalidate just its consumers");
        CheckArrow(changed.package.FindModel(arrow), changed.package.FindTexture(image), slot, 1);
        std::ofstream(edit) << "v 0 0 0\nv 1 0 0\nv 0 1 0\nusemtl Other\nf 1 2 3\n";
        ExpectThrow([&] { library.Replace(arrow, edit); }, "Reimport discarded a bound material slot");
        Check(!library.Build(cache).changed, "Failed reimport changed active assets");
        library.Save();
        const auto runtime = Content::Open(path).Build(cache, std::set<Assets::Id>{arrow});
        Check(runtime.package.textures.size() == 1 && runtime.package.models.size() == 1 &&
            runtime.package.textures.front().id != other, "Unused texture shipped");
        CheckArrow(runtime.package.models.front(), runtime.package.textures.front(), slot, 1);
        const auto changedImage = library.At(image);
        library.Move(image, "Paint.tga");
        library.Collect(image, "Finishes");
        library.RestoreRevision(initialImage);
        library.Save();
        library = Content::Open(path);
        Check(library.At(image).path == "Paint.tga" && library.At(image).collections.contains("Finishes") &&
            library.At(arrow).recipe.source != initialArrow.recipe.source &&
            library.Build(cache).package.FindTexture(image).pixels == bound.package.FindTexture(image).pixels,
            "Restoring one source changed another source, the current path or a collection");
        library.RestoreRevision(changedImage);
        Check(library.Build(cache).package.FindTexture(image).pixels == changed.package.FindTexture(image).pixels &&
            changed.package.FindTexture(image).pixels != bound.package.FindTexture(image).pixels,
            "Restoring the later texture revision");
        auto wrong = changedImage;
        wrong.recipe.source.replace_extension(".png");
        ExpectThrow([&] { library.RestoreRevision(wrong); }, "Restored an incompatible texture format");
        Check(library.At(image).recipe == changedImage.recipe, "Invalid revision mutated the texture");
        library.BindTexture(arrow, "Default", 0);
        library.Remove(image);
        ExpectThrow([&] { library.RestoreRevision(initialArrow); }, "Restored a deleted texture reference");
        Check(library.Uses(arrow).empty(), "Failed restore left dangling references");
        library.Replace(arrow, edit);
        library.BindTexture(arrow, "Other", other);
        ExpectThrow([&] { library.Build(cache); }, "Textured surface with missing UVs");
        CheckArrow(Assets::Load(cache / "Library.acepack").FindModel(arrow), changed.package.FindTexture(image), slot, 1);
    }

    void CheckPreviews(const fs::path& source, const fs::path& root)
    {
        const auto path = root / "Comparisons";
        const auto cache = root / "Preview cache";
        auto lib = Content::Open(path);
        const auto model = lib.Import(source / "BlockCharacter.gltf");
        const auto cube = lib.Import(source / "MeterCube.gltf");
        const auto arrow = lib.Import(source / "Arrow.obj");
        const auto flat = lib.Import(source / "Signal.gltf");
        const auto pixels = *lib.Uses(flat).begin();
        lib.Build(cache);
        lib.SetPreviews(model, {cube, arrow, flat}, cube);
        const auto withLinks = lib.At(model);
        lib.SetPreviews(model, {}, 0);
        lib.SetPreviews(cube, {model}, 0);
        ExpectThrow([&] { lib.RestoreRevision(withLinks); }, "Restore introduced a preview cycle");
        Check(lib.Uses(model).empty() && lib.Uses(cube).contains(model), "Rejected restore changed a link");
        lib.SetPreviews(cube, {}, 0);
        lib.RestoreRevision(withLinks);
        lib.Move(cube, "Low.gltf");
        lib.Replace(model, source / "BlockCharacter.gltf");
        lib.Save();
        lib = Content::Open(path);
        const auto& entry = lib.At(model);
        Check(entry.lods == std::vector<Assets::Id>{cube, arrow, flat} && entry.proxy == cube &&
            lib.UsedBy(cube).contains(model) && lib.Uses(model).size() == 3 && !lib.Build(cache).changed,
            "Preview links lost or affected runtime data");
        ExpectThrow([&] { lib.Remove(cube); }, "Removed a linked proxy");
        ExpectThrow([&] { lib.SetPreviews(cube, {model}, 0); }, "Allowed a cyclic preview");
        ExpectThrow([&] { lib.SetPreviews(model, {arrow, arrow}, 0); }, "Duplicate LOD");
        ExpectThrow([&] { lib.SetPreviews(model, {}, pixels); }, "Texture as collision proxy");
        ExpectThrow([&] { lib.SetPreviews(model, {}, model); }, "Self reference");
        const auto build = lib.Build(cache, std::set<Assets::Id>{model});
        Check(build.package.models.size() == 1 && build.package.textures.empty() &&
            build.package.models.front().id == model, "Preview-only models or images entered runtime package");
        lib.SetPreviews(model, {}, 0);
        lib.Remove(cube);
        lib.Save();
        Check(Content::Open(path).Uses(model).empty(), "Detached preview survived reload");
    }

    void CheckPolygons(const fs::path& root)
    {
        const auto obj = root / "Parts.obj";
        auto library = Content::Open(root / "Parts");
        const std::string points = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\n";
        const std::string first = "usemtl Painted face\ns 5\nf -4 -3 -2\n";
        const std::string second = "usemtl Trim\ns 5\nf 1 4 2\n";
        std::ofstream(obj) << "mtllib ../../unavailable.mtl\no Part\n" << points << first << second;
        const auto id = library.Import(obj);
        const auto slots = library.At(id).recipe.slots;
        const auto result = library.Build(root / "Cache");
        const auto& model = result.package.FindModel(id);
        const auto& a = model.geometry.at(0).vertices.at(0);
        const auto& b = model.geometry.at(1).vertices.at(0);
        Check(slots.size() == 2 && slots.contains("Painted face") && a.normal == b.normal
            && std::abs(a.normal.y - .707107f) < .00001f && a.normal.z == a.normal.y, "Cross-slot smoothing group");
        std::ofstream(obj) << points << second << first << "usemtl New\nvn 0 0 -3\nf 3//1 2//1 1//1\n";
        library.Replace(id, obj);
        Check(library.At(id).recipe.slots.at("Trim") == slots.at("Trim") &&
            library.At(id).recipe.slots.at("Painted face") == slots.at("Painted face") &&
            library.Build(root / "Cache").package.FindModel(id).geometry.at(2).vertices.at(0).normal.z == -1,
            "Slot reorder changed stable IDs or failed to normalize normals");
        std::ofstream(obj) << "v 0 0 0\nv 0 0 2\nv 0 2 2\nv 0 2 0\ns off\nf 1 2 3 4\n";
        library.Replace(id, obj);
        const auto flat = library.Build(root / "Cache");
        const auto& quad = flat.package.FindModel(id).geometry.at(0);
        Check(quad.indices.size() == 6 && quad.vertices.at(0).normal.x == -1, "Clockwise quad projected on YZ");
        for (const auto* invalid : {"", "f 1 2 3/0\n", "f 0 2 3\n", "f 1 2 -5\n", "f 1 1 2\n", "f 1 2\n",
                 "vn 0 0 0\nf 1 2 3\n", "f 1 2 3//\n", "v nan 0 1\nf 1 2 3\n", "f 1 2 3\nl 1 2\n",
                 "v 1 1 0\nf 1 5 3 2\n", "f 1/1 2/1 3/1\n"})
        {
            std::ofstream(obj) << points << invalid;
            ExpectThrow([&] { library.Replace(id, obj); }, "Malformed OBJ accepted");
        }
        Check(!library.Build(root / "Cache").changed, "Malformed OBJ replaced the previous mesh");
    }

    void CheckPackets(const fs::path& root)
    {
        const auto tga = root / "Rle.tga";
        auto library = Content::Open(root / "Packets");
        Assets::Bytes bytes(18);
        bytes[0] = 2;
        bytes[2] = 10;
        bytes[12] = bytes[14] = 2;
        bytes[16] = 24;
        bytes[17] = 48; // Top right, horizontal flip.
        bytes.insert(bytes.end(), {0, 0, 129, 1, 2, 3, 1, 4, 5, 6, 7, 8, 9});
        Publish(tga, bytes);
        const auto id = library.Import(tga);
        Check(library.Build(root / "Cache").package.FindTexture(id).pixels ==
            std::vector<std::uint32_t>{0xff030201, 0xff030201, 0xff090807, 0xff060504}, "TGA raw or repeated packet");
        const auto reject = [&](Assets::Bytes bad) {
            Publish(tga, bad);
            ExpectThrow([&] { library.Replace(id, tga); }, "Invalid TGA accepted");
        };
        auto invalid = bytes;
        invalid[20] = 132;
        reject(invalid);
        invalid = bytes;
        invalid[1] = 1;
        reject(invalid);
        invalid = bytes;
        invalid[13] = 16;
        reject(invalid);
        invalid = bytes;
        invalid[17] = 8;
        reject(invalid);
        bytes.pop_back();
        reject(bytes);
        bytes.resize(17);
        reject(bytes);
    }
}

void RunSourceTests()
{
    const auto source = fs::path(ACE_FIXTURE_ROOT) / "Engine/Content/Tests";
    const auto root = fs::current_path() / "Saved" / ("Static-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    CheckLibrary(source, root);
    CheckPreviews(source, root);
    CheckPolygons(root);
    CheckPackets(root);
    const auto descriptor = root / "Arrow.acecatalog";
    fs::copy_file(source / "Arrow.obj", root / "Arrow.obj");
    fs::copy_file(source / "Arrow.tga", root / "Arrow.tga");
    std::ofstream(descriptor) << R"({
        "schema":1,"assets":[
            {"id":51,"kind":"model","source":"Arrow.obj","scale":2,"slots":{"Default":9},
             "textures":{"Default":52},"cutoffs":{"Default":128}},
            {"id":52,"kind":"texture","source":"Arrow.tga","encoding":"srgb"}
        ],"placements":[{"id":7,"model":51}]
    })";
    auto catalog = ReadCatalog(descriptor);
    const auto cook = [&] { return Cook(catalog, root / "Cache", root / "Cooked.acepack"); };
    auto result = cook();
    CheckArrow(result.package.FindModel(51), result.package.FindTexture(52), 9, 2);
    Check(Rebuilt(cook()).empty(), "Warm OBJ cook did work");
    catalog.assets.at(51).cutoffs.clear();
    result = cook();
    Check(Rebuilt(result) == std::set<Assets::Id>{51} && result.package.FindModel(51).Surface(9).cutoff == 0,
        "Mask change failed to invalidate exactly its model");
    catalog.assets.at(51).slots.clear();
    ExpectThrow([&] { cook(); }, "Silently changed OBJ recipe bindings");
}
