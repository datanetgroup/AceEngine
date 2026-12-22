#include <LevelEditor/Document.h>
#include <LevelEditor/VisualClasses.h>
#include <TestSupport/Checks.h>
#include <World/Fields.h>

#include <array>
#include <chrono>
#include <fstream>

namespace
{
    struct Pivot
    {
        float angle = 20;
        void Rotate(float) {}
    };
}

void RunClassTests()
{
    using namespace Ace;
    using namespace Ace::Edit;
    using Test::Check;
    using Test::ExpectThrow;
    const auto root = fs::current_path() / "Saved" / ("Classes-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Reflect::Registry registry;
    Reflect::Schema<Pivot> schema(501, 1, Reflect::Kind::Component, "Pivot", "Pivot");
    schema.Add(Reflect::Field{41, "angle", "Angle", "Motion", "deg", true, true, true,
        Reflect::Range{0, 180}, 0}, &Pivot::angle);
    schema.Add({3, "Rotate", "", true, true}, &Pivot::Rotate);
    registry.Register(std::move(schema));
    Graph::Source graph;
    const auto event = graph.Add({Graph::Op::Event, Graph::Pin::Float, {0, 1, 501, 3}}, 0, 0);
    const auto write = graph.Add({Graph::Op::Write, Graph::Pin::Float, {0, 1, 501, 41}}, 200, 0);
    graph.nodes.at(event).next = write;
    graph.nodes.at(write).input = event;
    auto library = ClassLibrary::Open(root, registry);
    const auto parent = library.Create("Hinge", {
        {1, 0, Scene::Group::Simulation, {}, registry.Create(501)},
        {2, 1, Scene::Group::Presentation, {}, Scene::Mesh{91, 0xeeeeee}}}, graph.Encode());
    const auto child = library.Child("Brass hinge", parent);
    Document variant(library.Preview(child));
    variant.Select({1});
    variant.Set(2, Scene::MeshTint, 0xccaa66);
    library.Update(child, variant.Map());
    const auto leaf = library.Child("Inset", child);
    library.Save();
    auto stale = ClassLibrary::Open(root, registry);
    Check(stale.At(leaf).parent == child && stale.Script(leaf) == graph.Encode(), "Class ancestry or graph lost");
    ExpectThrow([&] { library.Child("brass Hinge", parent); }, "Duplicate class name");
    ExpectThrow([&] { library.Child("Broken", 0); }, "Missing parent");
    ExpectThrow([&] { library.Validate({99}); }, "Missing class mesh");
    {
        ClassLibrary chain;
        auto base = chain.Create("Depth 1", {{1, 0, Scene::Group::Presentation, {}, Scene::Mesh{91, 0xffffff}}});
        for (int depth = 2; depth <= 64; ++depth)
            base = chain.Child("Depth " + std::to_string(depth), base);
        ExpectThrow([&] { chain.Child("Too deep", base); }, "Inheritance limit depended on traversal order");
        Check(chain.Entries().size() == 64, "Failed inheritance edit changed library");
    }
    {
        auto draft = library;
        auto custom = graph;
        custom.nodes.at(write).note = "Child graph";
        Document preview(draft.Preview(child));
        preview.Script(1, custom, "Edit child graph");
        draft.Update(child, preview.Map());
        Check(draft.Script(leaf) == custom.Encode() && draft.Script(parent) == graph.Encode(), "Child graph leaked");
        preview.ResetClassGraph(draft, child);
        Check(preview.Undo() && preview.Map().scripts.at(1) == custom.Encode() && preview.Redo(), "Reset graph history lost");
        draft.Update(child, preview.Map());
        Check(draft.At(child).script.empty() && draft.Script(leaf) == graph.Encode(), "Child graph still overridden");
        auto inconsistent = draft.Preview(child);
        inconsistent.library.at(1).components.at(1).local.position.y += 1;
        ExpectThrow([&] { draft.Update(child, inconsistent); }, "Child silently discarded an inherited transform");
        const auto plain = draft.Create("Plain", {{1, 0, Scene::Group::Simulation, {}, registry.Create(501)}});
        const auto derived = draft.Child("Derived", plain);
        Document unscripted(draft.Preview(derived));
        unscripted.Script(1, custom, "Add child graph");
        unscripted.ResetClassGraph(draft, derived);
        Check(unscripted.Map().scripts.empty() && unscripted.Undo(), "Could not return to a parent without a graph");
    }
    Scene::Map blank;
    blank.level.id = 1;
    Document one(blank), two(blank);
    const std::array poses{Scene::Transform{}, Scene::Transform::Local({2, 0, 0})};
    const auto actors = one.PlaceClass(library, leaf, poses);
    const auto first = *actors.begin(), last = *actors.rbegin();
    one.Select({first});
    one.Set(1, 41, 63.f);
    one.Save(root / "One.acescene");
    one.Translate({0, 1, 0});
    two.PlaceClass(library, parent, poses);
    two.Save(root / "Two.acescene");
    const auto old = one.Map().Encode();
    Check(old.starts_with("AceScene 4 ") && Scene::Map::Decode(old, registry).Encode() == old, "Class links lost");
    ExpectThrow([&] { one.Set(1, 41, 12.f, true); }, "Changed a linked default from a level");
    ExpectThrow([&] { one.Reparent(one.Map().At(first).prefab, 2, 0); }, "Changed linked hierarchy from a level");
    ExpectThrow([&] { one.Script(one.Map().At(first).prefab, graph, "Change"); }, "Changed a linked graph from a level");
    Document edit(library.Preview(parent));
    edit.Select({1});
    edit.Set(2, Scene::MeshAsset, Reflect::AssetRef{92, 0}, true);
    edit.Set(1, 41, 30.f, true);
    library.Update(parent, edit.Map());
    library.Validate({92});
    auto proposed = one.Rebased(library);
    auto second = two.Rebased(library);
    Check(one.Map().Encode() == old && proposed && second && proposed->Dirty() && !second->Dirty(),
        "Preparing a class update changed open work or dirty state");
    const auto verify = [&](const Scene::Map& scene) {
        const auto cooked = Graph::Cook(scene);
        Check(cooked.classes.empty() && cooked.Encode().starts_with("AceScene 2 "), "Standalone references an editor class");
        const auto level = cooked.Bake();
        const auto& mesh = std::get<Scene::Mesh>(level.actors.at(0).Part(2).data);
        Check(mesh.asset == 92 && mesh.color == 0xccaa66 && level.actors.size() == 2, "Inherited mesh or color lost");
        const auto angle = [&](std::size_t n) {
            return std::get<Reflect::Object>(level.actors.at(n).Part(1).data).Read<Pivot>().angle;
        };
        Check(angle(0) == 63 && angle(1) == 30, "Parent update discarded a local angle override");
    };
    verify(proposed->Map());
    Check(proposed->Undo() && !proposed->Dirty(), "Save point lost on refresh");
    verify(proposed->Map());
    Check(proposed->Redo() && proposed->Selected() == Selection{first}, "Redo lost after class update");
    proposed->Start(Mode::Play);
    auto& world = proposed->World();
    Check(proposed->Scripts().Signal(world.Find(first), 1, 3, 80.f), "Inherited graph failed to receive the event");
    proposed->Scripts().Run();
    Check(world.Object(world.Find(first), 1).Read<Pivot>().angle == 80 &&
        world.Object(world.Find(last), 1).Read<Pivot>().angle == 30, "Inherited script did not target Self");
    proposed->Stop();
    verify(proposed->Map());
    library.Save();
    ExpectThrow([&] { stale.Save(); }, "An out-of-date class editor overwrote another save");
    auto fresh = ClassLibrary::Open(root, registry);
    auto saved = Scene::Map::Load(root / "One.acescene", registry);
    fresh.Resolve(saved);
    verify(saved);
    auto other = Scene::Map::Load(root / "Two.acescene", registry);
    fresh.Resolve(other);
    Check(std::get<Scene::Mesh>(other.Bake().actors.front().Part(2).data).asset == 92, "Closed level lost parent change");
    ExpectThrow([&] { ClassLibrary{}.Resolve(saved); }, "Missing project class used stale defaults");
    auto broken = edit.Map();
    broken.library.at(1).components.pop_back();
    ExpectThrow([&] { library.Update(parent, broken); }, "Accepted parent change that invalidated a child override");
    Check(library.UsesMesh(child, 92) && !library.UsesMesh(child, 91), "Failed save changed class state");
    graph.nodes.at(write).action.target.actor = first;
    broken = edit.Map();
    broken.scripts[1] = graph.Encode();
    ExpectThrow([&] { library.Update(parent, broken); }, "Saved a level-specific target in a shared class");
    const auto path = root / "Content/Classes/Library.aceclasses";
    std::ifstream input(path, std::ios::binary);
    const std::string original{std::istreambuf_iterator<char>(input), {}};
    input.close();
    const auto corrupt = [&](const std::string& field, char replacement) {
        auto data = original;
        const auto pos = data.find(field);
        Check(pos != std::string::npos, "Missing class fixture field");
        data.at(pos + field.size() - 1) = replacement;
        std::ofstream(path, std::ios::binary) << data;
        ExpectThrow([&] { ClassLibrary::Open(root, registry); }, "Silently discarded invalid class data");
    };
    corrupt("AcePrefab 1 1", '2');
    corrupt("place 1 0 0 1 1", '2');
    std::ofstream(path, std::ios::binary) << original << "extra";
    ExpectThrow([&] { ClassLibrary::Open(root, registry); }, "Accepted trailing library data");
}
