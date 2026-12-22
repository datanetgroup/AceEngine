#include <LevelEditor/Document.h>
#include <LevelEditor/Outliner.h>
#include <Renderer/View.h>
#include <World/Fields.h>
#include <TestSupport/Checks.h>

#include <array>
#include <chrono>
#include <fstream>
#include <sstream>

namespace
{
    struct Drive { float speed = 5; };
}

void RunDocumentTests()
{
    using namespace Ace;
    using namespace Ace::Edit;
    using Test::Check;
    using Test::ExpectThrow;
    Reflect::Registry registry;
    Reflect::Schema<Drive> schema(501, 1, Reflect::Kind::Component, "Drive", "Drive");
    schema.Add(Reflect::Field{41, "speed", "Speed", "Motion", "m/s", true, true, true,
        Reflect::Range{0, 12}, 0}, &Drive::speed);
    registry.Register(std::move(schema));
    std::istringstream input(
        "AcePrefab 1 77 1 2\npart 1 0 Simulation identity object 501 0\n"
        "part 2 1 Presentation identity mesh 91 42\nend\n");
    Scene::Map map;
    map.library.emplace(77, Scene::Prefab::Load(input, registry));
    map.prefabNames.emplace(77, "Robot");
    map.level = {1, {{11, 0, 12, 77, 1, {}, {}}, {12, 11, 0, 77, 1, Scene::Transform::Local({1, 0, 0}), {}}}};
    {
        Scene::Map previous;
        previous.level.id = 1;
        Document older(previous);
        auto source = map;
        source.scripts.emplace(77, Graph::Source{}.Encode());
        const auto first = older.Place(77, {}, &source);
        Check(older.Map().prefabNames.at(77) == "Robot" && older.Map().scripts == source.scripts
            && older.Map().At(first).prefab == 77, "Plugin placement lost its prefab or graph");
        Check(older.Undo() && !older.Dirty() && older.Map().Encode() == previous.Encode()
            && older.Redo(), "Plugin placement left data in an older scene after undo");
        older.Set(1, 41, 8.f, true);
        older.Place(77, {}, &source);
        Check(std::get<float>(older.Details().at(0).value) == 8.f, "Repeated import replaced authored defaults");
    }
    {
        Document batch(map);
        const auto start = batch.Map().Encode();
        std::array<Scene::Transform, 3> poses{{{}, Scene::Transform::Local({3, 0, 1}, {0, .4f, 0}, {2, 1, 2}),
            Scene::Transform::Local({6, 0, 2})}};
        const std::vector<Scene::Component> parts{{1, 0, Scene::Group::Simulation, {},
            Scene::Volume{{2, 3, 4}, true}}};
        const auto actors = batch.PlaceParts("Checkpoint", parts, poses);
        Check(actors.size() == 3 && batch.Selected() == actors && batch.Map().library.size() == map.library.size() + 1,
            "Multi-placement selection or prototype");
        const auto actor = *std::next(actors.begin());
        const auto handle = batch.Editor().Find(actor);
        Check(batch.Editor().Contains(handle, 1, poses[1].Point({.9f, 1, 1})) &&
            !batch.Editor().Contains(handle, 1, poses[1].Point({1.2f, 0, 0})), "World-space trigger query");
        const auto placed = batch.Map().Encode();
        Check(placed.starts_with("AceScene 3 ") && Scene::Map::Decode(placed, registry).Encode() == placed,
            "Volume serialization");
        Check(batch.Undo() && batch.Map().Encode() == start && batch.Redo(), "Batch undo failed");
        batch.Set(1, Scene::VolumeEnabled, false);
        Check(!batch.Editor().Contains(batch.Editor().Find(actor), 1, poses[1].position), "Disabled trigger fired");
        ExpectThrow([&] { batch.Set(1, Scene::VolumeDepth, -1.f); }, "Invalid volume dimensions accepted");
        batch.PlaceParts("Checkpoint", parts, poses);
        Check(batch.Map().library.size() == map.library.size() + 1, "Duplicate prototype");
        const auto revision = batch.Revision();
        poses.back().x = {};
        ExpectThrow([&] { batch.PlaceBatch(77, poses); }, "Invalid placement accepted");
        Check(batch.Revision() == revision, "Partial batch placement");
    }
    Document doc(map);
    doc.Select({11});
    doc.Set(1, 41, 8.f);
    Check(doc.Dirty() && doc.Details().at(0).overridden, "Edit did not create an override");
    doc.Select({11, 12});
    Check(doc.Details().at(0).mixed, "Missing mixed indicator");
    doc.Set(1, 41, 10.f, true);
    Check(doc.Details().at(0).mixed && !doc.Details(true).at(0).mixed && doc.Map().library.at(77).revision == 2,
        "Editing shared defaults erased an override or edited a shared asset twice");
    doc.Reset(1, 41);
    Check(!doc.Details().at(0).mixed && std::get<float>(doc.Details().at(0).value) == 10, "Default reset");
    doc.Set(1, 41, 6.f);
    const auto revision = doc.Revision();
    ExpectThrow([&] { doc.Set(1, 41, 13.f); }, "Invalid edit accepted");
    Check(doc.Revision() == revision && !doc.Details().at(0).mixed, "Failed edit changed history");
    doc.Translate({2, 0, 0});
    Check(doc.Editor().Global(doc.Editor().Find(12)).position.x == 3, "Child moved twice");
    doc.Duplicate();
    const auto parent = *doc.Selected().begin(), child = *doc.Selected().rbegin();
    Check(doc.Map().At(parent).target == child && doc.Map().At(child).parent == parent, "Duplicate lost internal links");
    doc.Select({parent});
    doc.Remove();
    Check(!doc.Map().At(child).parent && doc.Map().At(child).local.position.x == 3.5f, "Delete moved an orphan");
    Check(doc.Undo() && doc.Selected().contains(parent) && doc.Redo(), "Undo/redo selection");
    doc.Select({child});
    doc.Rename("Scout");
    const auto prefab = doc.MakePrefab("Scout unit");
    const auto duplicate = doc.Place(prefab, Scene::Transform::Local({4, 0, -2}));
    Check(!doc.Details().at(0).overridden && std::get<float>(doc.Details().at(0).value) == 6, "Prefab baked wrong defaults");
    Check(doc.Validate({91}).empty() && doc.Validate({}).size() == 4, "Missing resource report");
    const auto root = fs::current_path() / "Saved" / ("Editor-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto scene = root / "Scene.acescene", recovery = root / "Recovery.acescene";
    {
        auto source = map;
        auto& parts = source.library.at(77).components;
        parts.push_back({3, 0, Scene::Group::Presentation, {}, Scene::Light{0xff0000, 2}});
        parts.push_back({4, 0, Scene::Group::Presentation, {}, Scene::Camera{}});
        Document inspector(source);
        inspector.Select({11});
        inspector.Set(2, Scene::MeshTint, 0x55ccaa);
        inspector.Set(3, Scene::LightColor, 0x99aabb);
        inspector.Set(4, Scene::CameraFov, 72.f);
        inspector.Set(2, Scene::MeshAsset, Reflect::AssetRef{92, 0});
        inspector.Select({11, 12});
        const auto mixed = inspector.Details(false, true);
        Check(mixed.size() == 8 && mixed.at(1).mixed && mixed.at(2).mixed && mixed.at(2).overridden
            && mixed.at(3).mixed && mixed.at(5).mixed && mixed.at(2).native, "Missing mixed built-in component values");
        inspector.Set(2, Scene::MeshTint, 0x123456, true);
        inspector.Reset(2, Scene::MeshTint);
        inspector.Set(3, Scene::LightIntensity, 2.5f);
        const auto fields = inspector.Details(false, true);
        Check(!fields.at(2).mixed && !fields.at(2).overridden && std::get<int>(fields.at(2).value) == 0x123456
            && inspector.Map().library.at(77).revision == 2 && std::get<float>(fields.at(4).value) == 2.5f,
            "Shared mesh default, multi-selection override or reset");
        const auto before = inspector.Revision();
        ExpectThrow([&] { inspector.Set(3, Scene::LightColor, -1); }, "Invalid tint accepted");
        ExpectThrow([&] { inspector.Set(3, Scene::LightIntensity, -1.f); }, "Negative light accepted");
        ExpectThrow([&] { inspector.Set(2, Scene::MeshAsset, Reflect::AssetRef{}); }, "Unset mesh accepted");
        ExpectThrow([&] { inspector.Set(4, Scene::CameraNear, 2000.f); }, "Inverted clip planes accepted");
        ExpectThrow([&] { inspector.Set(4, Scene::MeshTint, 0x123456); }, "Applied mesh tint to a camera");
        Check(inspector.Revision() == before, "Failed edit changed native fields");
        const auto path = root / "Appearance.acescene";
        inspector.Save(path);
        const auto encoded = inspector.Map().Encode();
        inspector.Reload(path, registry);
        Check(encoded.starts_with("AceScene 3 ") && inspector.Map().Encode() == encoded
            && inspector.Validate({91}).size() == 1 && inspector.Validate({91, 92}).empty(), "Native asset binding lost");
        const auto standalone = Graph::Cook(inspector.Map());
        Check(std::get<Scene::Mesh>(standalone.Bake().actors.at(0).Part(2).data).asset == 92,
            "Cooked geometry override changed");
    }
    {
        Document tree(map);
        const auto pose = [&](Scene::Id id) { return tree.Editor().Global(tree.Editor().Find(id)); };
        const auto equal = [](Scene::Transform a, Scene::Transform b) {
            return Render::Length(a.position - b.position) < .001f && Render::Length(a.x - b.x) < .001f
                && Render::Length(a.y - b.y) < .001f && Render::Length(a.z - b.z) < .001f;
        };
        const auto base = tree.Place(77, Scene::Transform::Local({3, 5, 6}, {.5f, .8f, -.3f}, {1.5f, 3, 2}));
        const auto other = tree.Place(77, Scene::Transform::Local({-3, 1, 2}, {.1f, 1, .2f}, {2, 1, 3}));
        tree.Select({12});
        tree.Rename("Scout");
        tree.Select({11, 12, other});
        tree.Group("Squad");
        tree.MoveToFolder("Units/Heavy");
        Check(tree.WithGroups({other}) == Selection{11, 12, other} && tree.Map().Info(12).folder.empty(),
            "Grouping or inherited folder");
        const auto grouped = tree.Map().Encode();
        const auto a = pose(11), b = pose(12), c = pose(other);
        tree.ReparentSelection(base);
        Check(tree.Map().At(11).parent == base && tree.Map().At(12).parent == 11 && tree.Map().At(other).parent == base
            && equal(a, pose(11)) && equal(b, pose(12)) && equal(c, pose(other)), "Reparent lost world transform or branch");
        const auto attached = tree.Revision();
        ExpectThrow([&] { tree.ReparentSelection(12); }, "Attached a group to itself");
        tree.Select({base});
        ExpectThrow([&] { tree.ReparentSelection(12); }, "Attached parent to descendant");
        Check(tree.Revision() == attached && tree.Undo() && tree.Map().Encode() == grouped
            && tree.Selected() == Selection{11, 12, other}, "Cycle created a transaction or reparent undo failed");
        ExpectThrow([&] { tree.MoveToFolder("Units//Empty"); }, "Accepted empty folder segment");
        ExpectThrow([&] { tree.MoveToFolder("../Other"); }, "Accepted relative folder traversal");
        tree.Hide({11}, true);
        tree.Lock({12}, true);
        tree.Select({11, 12, other});
        Check(tree.Selected() == Selection{other} && tree.WithGroups({other}) == Selection{other},
            "Hidden or locked actors selected through a group");
        Outliner outline;
        outline.closed.insert("Units");
        outline.folded.insert(11);
        const auto matches = outline.Rows(tree, "type:drive name:sCoUt state:locked folder:HEAVY group:squad");
        Check(matches.size() == 4 && !matches[0].actor && matches[1].folder == "Units/Heavy"
            && matches[2].actor == 11 && !matches[2].match && matches[3].actor == 12 && matches[3].match
            && matches[3].depth == 3 && outline.Rows(tree, {}).size() == 2, "Hierarchy filtering lost ancestors or folds");
        Check(outline.Rows(tree, "state:hidden").size() == 3 && outline.Rows(tree, "state:hidden type:camera").empty(),
            "Visibility or type filter ignored");
        const auto path = root / "Organized.acescene";
        const auto source = tree.Map().Encode();
        tree.Save(path);
        tree.Save(path);
        Check(source.starts_with("AceScene 3 ") && Scene::Map::Load(path, registry).Encode() == source,
            "Outliner state lost on save and reload");
        Check(Graph::Cook(tree.Map()).outliner.empty() && Graph::Cook(tree.Map()).Encode().starts_with("AceScene 1 "),
            "Editor state leaked into standalone data");
        auto corrupt = tree.Map();
        corrupt.outliner[999].locked = true;
        ExpectThrow([&] { corrupt.Encode(); }, "Orphan Outliner record accepted");
        tree.Start(Mode::Play);
        Check(tree.PlayActors() == 4, "Hidden actor removed from play");
        ExpectThrow([&] { tree.Lock({other}, true); }, "Changed organization in play mode");
        tree.Stop();
        tree.Remove();
        Check(!tree.Map().outliner.contains(other) && tree.Undo() && tree.Map().Encode() == source,
            "Delete or undo left stale organization data");
    }
    doc.Save(scene);
    const auto saved = doc.Map().Encode();
    Check(!doc.Dirty() && Scene::Map::Load(scene, registry).Encode() == saved, "Scene changed on save");
    doc.Set(1, 41, 9.f);
    Check(doc.Dirty() && doc.Undo() && !doc.Dirty() && doc.Redo() && doc.Dirty(), "Saved revision tracking");
    doc.Autosave(recovery);
    doc.Reload(scene, registry);
    Check(!doc.Dirty() && !doc.CanUndo(), "Reload kept obsolete edits");
    doc.Recover(recovery, registry);
    Check(doc.Dirty() && doc.Undo() && doc.Map().Encode() == saved && doc.Redo(), "Recovery must be undoable");
    const auto changed = doc.Map().Encode();
    for (unsigned session = 0; session < 10; ++session)
    {
        doc.Start(session % 2 ? Mode::Simulate : Mode::Play);
        auto& world = doc.World();
        Check(doc.PlayActors() == 4 && world.Object(world.Find(duplicate), 1).Read<Drive>().speed == 9,
            "Unsaved change missing in play");
        world.Object(world.Find(duplicate), 1).Set(41, 3.f);
        doc.Pause();
        doc.Tick(.05f);
        Check(doc.Steps() == 0, "Pause advanced");
        doc.Step();
        Check(doc.Steps() == 1, "Single step");
        world.Destroy(world.Find(child));
        ExpectThrow([&] { doc.Save(scene); }, "Saved a play world");
        Check(!doc.Undo(), "Undo mutated running scene");
        doc.Stop();
        Check(!doc.PlayActors() && doc.Map().Encode() == changed && doc.Editor().Size() == 4,
            "Play changes leaked into edits");
    }
    const auto bad = root / "Bad.acescene";
    std::ofstream(bad) << "AceScene 9 2 4\n";
    ExpectThrow([&] { doc.Reload(bad, registry); }, "Incompatible level loaded");
    ExpectThrow([&] { doc.Save(bad); }, "Incompatible level overwritten");
    Check(doc.Dirty() && doc.Map().Encode() == changed, "Failed open replaced existing edits");
    ExpectThrow([&] { Scene::Map::Decode(saved.substr(0, saved.size() - 6), registry); }, "Truncated level");
}
