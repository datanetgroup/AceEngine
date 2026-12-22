#include <World/Prefab.h>
#include <TestSupport/Checks.h>

#include <sstream>

namespace
{
    struct Dial { float angle = 80; bool temporary{}; };
}

void RunPrefabTests()
{
    using namespace Ace::Scene;
    using namespace Ace::Reflect;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;
    Registry registry;
    Schema<Dial> schema(309, 1, Kind::Component, "Dial", "");
    schema.Add(Field{1, "angle", "", "", "deg", true, true, true, Range{0, 100}, 0}, &Dial::angle);
    schema.Add(Field{2, "temporary", "", "", "", true, false, false, {}, 0}, &Dial::temporary);
    registry.Register(std::move(schema));
    std::istringstream input(
        "AcePrefab 1 32 1 2\n"
        "part 2 0 Simulation identity object 309 1\nvalue 1 float \"65\"\n"
        "part 3 2 Presentation pose 0 1 0 0 25 0 1 2 1 mesh 100 123\nend\n");
    const auto source = Prefab::Load(input, registry);
    std::stringstream written;
    source.Save(written);
    Library library{{32, Prefab::Load(written, registry)}};
    std::istringstream levelSource(
        "AceLevel 1 900 2\n"
        "place 8 0 0 32 1 identity 0\n"
        "place 9 0 8 32 1 pose 2 0 1 0 45 0 2 1 1 0\nend\n");
    auto level = Level::Load(levelSource);
    Check(written.str().find("value 2 ") == std::string::npos, "Transient property saved");
    ExpectThrow([&] { level.Set(library, 9, 2, 2, true); }, "Transient override accepted");
    auto spoof = level;
    spoof.placements.at(1).changes[{2, 2}] = {309, "bool", "true"};
    ExpectThrow([&] { spoof.Bake(library); }, "Serialized transient override accepted");
    level.Set(library, 9, 2, 1, 43.f);
    ExpectThrow([&] { level.Set(library, 9, 2, 1, 123.f); }, "Invalid override accepted");
    std::stringstream saved;
    level.Save(saved);
    auto reopened = Level::Load(saved);
    const auto original = reopened.Bake(library);
    auto& revised = library.at(32);
    ++revised.revision;
    std::get<Mesh>(revised.components.back().data).asset = 111;
    std::get<Object>(revised.components.front().data).Set(1, 72.f);
    const auto updated = reopened.Bake(library);
    const auto angle = [](const Actor& actor) { return std::get<Object>(actor.Part(2).data).Read<Dial>().angle; };
    Check(angle(original.actors[0]) == 65 && angle(original.actors[1]) == 43, "Cooked snapshot changed");
    Check(angle(updated.actors[0]) == 72 && angle(updated.actors[1]) == 43, "Inherited and overridden fields");
    for (const auto& actor : updated.actors)
        Check(std::get<Mesh>(actor.Part(3).data).asset == 111, "Shared mesh was not updated");
    reopened.Reset(9, 2, 1);
    Check(angle(reopened.Bake(library).actors[1]) == 72, "Reset did not inherit current defaults");
    auto broken = level;
    broken.placements.back().changes.at({2, 1}).tag = "int";
    ExpectThrow([&] { broken.Bake(library); }, "Type mismatch accepted");
    revised.components.front().data = Mesh{123, 123};
    ExpectThrow([&] { level.Bake(library); }, "Removed field accepted");
    Check(angle(original.actors[1]) == 43, "Conflict mutated existing snapshot");
    for (const char* text : {"AceLevel 2 1 0 end", "AceLevel 1 1 1 place 1 1 0 32 1 identity 0 end",
             "AceLevel 1 1 1 place 1 0 0 32 1 identity 2 set 2 1 309 float \"1\" set 2 1 309 float \"1\" end"})
    {
        std::istringstream bad(text);
        ExpectThrow([&] { Level::Load(bad); }, "Invalid level accepted");
    }
}
