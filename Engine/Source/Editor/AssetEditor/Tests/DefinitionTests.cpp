#include <AssetEditor/Definitions.h>
#include <TestSupport/Checks.h>

#include <chrono>
#include <fstream>

void RunDefinitionTests()
{
    using namespace Ace::Edit::AssetsUI;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;
    namespace fs = std::filesystem;
    const auto root = fs::current_path() / "Saved" / ("Definitions-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto library = Definitions::Open(root);
    const auto id = library.Create(Kind::Data, "People", "Movement");
    const auto anim = library.Create(Kind::Animation, "People", "Travel");
    auto data = library.At(id);
    data.fields.at(1).value = 4.25f;
    data.fields.emplace(2, Field{"Can jump", true});
    data.fields.emplace(3, Field{"Count", 17});
    data.fields.emplace(4, Field{"Label", std::string{"Two words \"here\""}});
    library.Update(data);
    auto bad = data;
    bad.fields.at(2).name = "MOVE SPEED";
    ExpectThrow([&] { library.Update(bad); }, "Duplicate field");
    Check(library.At(id) == data, "Invalid edit damaged a data record");
    ExpectThrow([&] { library.Create(Kind::Animation, "people", "MOVEMENT"); }, "Duplicate path");
    ExpectThrow([&] { library.Create(Kind::Data, "bad/../path", "Record"); }, "Unsafe relative path");
    ExpectThrow([&] { library.Create(Kind::Data, "", "Record.ace"); }, "Extension in asset name");
    ExpectThrow([&] { library.Create(Kind::Character, "", "Actor"); }, "Actor in data library");
    Check(DisplayPath("People/Hero.V2.gltf") == "People/Hero.V2" &&
          RenamePath("Props/Orange", "Amber.png") == "Props/Orange.png" &&
          RenamePath("Props/Orange.png", "Amber.png") == "Props/Orange.png" &&
          RenamePath("Props/Orange.PNG", "Amber.png") == "Props/Orange.png" &&
          RenamePath("Props/Orange.v2", "Amber.png") == "Props/Orange.v2.png", "Filename handling");
    ExpectThrow([] { RenamePath("Orange.obj", "Amber.png"); }, "Changed image format during rename");
    auto motion = library.At(anim);
    auto& m = motion.motion;
    Check(m.Step(1, .1f) == 2 && m.Step(2, 0) == 1, "Initial transitions");
    m.states.emplace(3, State{"Run", 300, 240});
    m.Connect({2, 3, 5, false});
    m.Connect({3, 2, 5, true});
    ExpectThrow([&] { m.Connect({3, 2, 5, false}); }, "Duplicate transition");
    ExpectThrow([&] { m.Connect({3, 3, 2, true}); }, "Reflexive transition");
    ExpectThrow([&] { m.Connect({3, 42, 0, true}); }, "Missing state");
    ExpectThrow([&] { m.Remove(1); }, "Deleted entry");
    Check(m.Step(2, 7) == 3 && m.Step(3, 3) == 2, "Custom transitions");
    library.Update(motion);
    library.Save();
    auto other = Definitions::Open(root);
    Check(other.At(anim) == motion && other.At(id) == data, "Definition persistence");
    m.Remove(3);
    Check(m.links.size() == 2, "Orphan wires after removing a state");
    other.Update(motion);
    other.Save();
    library.Remove(id);
    ExpectThrow([&] { library.Save(); }, "Overwrote newer definitions");
    Check(Definitions::Open(root).At(id) == data, "Lost data in stale save");
    // A State Tree owns references to two independent, shareable project assets.
    const auto existing = other.Create(Kind::Data, "AI", "Guard Memory");
    const auto tree = other.Create(Kind::StateTree, "AI", "Guard");
    const auto links = other.At(tree);
    Check(links.blackboard != existing && other.At(links.blackboard).name == "Guard Memory 2" &&
          other.At(links.environment).kind == Kind::Query && other.Entries().size() == 6, "Companion naming");
    const auto before = other.Plan(tree).Encode();
    ExpectThrow([&] { other.Create(Kind::StateTree, "AI", "Guard"); }, "Duplicate AI record");
    Check(other.Entries().size() == 6, "Failed tree creation left orphan assets");
    auto board = other.At(links.blackboard);
    board.fields.clear();
    ExpectThrow([&] { other.Update(board); }, "Removed a required key");
    board.fields.emplace(1, Field{"Can follow", 2});
    ExpectThrow([&] { other.Update(board); }, "Changed a required key's type");
    auto broken = links;
    broken.environment = existing;
    ExpectThrow([&] { other.Update(broken); }, "Replaced a query with a data asset");
    ExpectThrow([&] { other.Remove(links.environment); }, "Deleted a referenced query");
    ExpectThrow([&] { other.Remove(links.blackboard); }, "Deleted a referenced Blackboard");
    Check(other.Plan(tree).Encode() == before, "Failed dependency update changed the program");
    board.fields.at(1) = Field{"Pursue", false};
    board.fields.emplace(2, Field{"Speed", 4.5f});
    other.Update(board);
    auto sensing = other.At(links.environment);
    sensing.name = "Perimeter";
    sensing.query = {Ace::AI::Candidates::Actors, Ace::AI::Rank::Farthest, 2.f, 14.f};
    other.Update(sensing);
    other.Save();
    const auto loaded = Definitions::Open(root);
    Check(loaded.At(tree) == links && loaded.At(links.environment) == sensing &&
          loaded.Plan(tree).fields == board.fields && loaded.Plan(tree).query == sensing.query &&
          loaded.Plan(tree).Encode() != before, "State Tree did not resolve renamed or edited companions");
    other.Remove(tree);
    other.Remove(links.blackboard);
    other.Remove(links.environment);
    Check(other.Entries().size() == 3, "Companions could not be removed after unlinking");
    std::ofstream(root / "Content/Assets/Definitions.aceassets", std::ios::app) << "extra";
    ExpectThrow([&] { Definitions::Open(root); }, "Accepted trailing data");
}
