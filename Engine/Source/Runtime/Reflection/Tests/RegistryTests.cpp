#include <Reflection/Registry.h>
#include <TestSupport/Checks.h>

#include <array>
#include <limits>
#include <sstream>

namespace
{
    using namespace Ace::Reflect;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    struct Component
    {
        float speed = 3.125f;
        bool temporary = false;
        int count = 7;
        std::string name = "Test";
        ObjectRef owner;
        AssetRef asset;
        void Accelerate(float amount) { speed += amount; }
    };

    Schema<Component> Make()
    {
        Schema<Component> schema(121, 2, Kind::Struct, "Test::Component", "Component");
        schema.Add(Field{2, "speed", "Speed", "Motion", "m/s", true, true, true, Range{0, 10}, 1}, &Component::speed);
        schema.Add(Field{3, "temporary", "", "", "", true, false, false, {}, 0}, &Component::temporary);
        schema.Add(Field{4, "count", "", "", "", false, true, true, Range{0, 20}, 0}, &Component::count);
        schema.Add(Field{5, "name", "", "", "", true, true, true, {}, 0}, &Component::name);
        schema.Add(Field{6, "owner", "", "", "", true, true, false, {}, 0}, &Component::owner);
        schema.Add(Field{7, "asset", "", "", "", true, true, false, {}, 0}, &Component::asset);
        schema.Add(Method{8, "Accelerate", "", true, false}, &Component::Accelerate);
        return schema;
    }

    std::string Save(const Object& object)
    {
        std::ostringstream stream;
        object.Save(stream);
        return stream.str();
    }
}

void RunRegistryTests()
{
    Registry registry;
    registry.Register(Make());
    ExpectThrow([&] { registry.Register(Make()); }, "Duplicate type accepted");
    ExpectThrow([&] { registry.Create(5); }, "Unknown type accepted");
    auto object = registry.Create(121);
    Check(object.Describe().properties.size() == 6, "Property enumeration");
    ExpectThrow([&] { object.Set(2, 1); }, "Integer converted implicitly to float");
    ExpectThrow([&] { object.Set(2, std::numeric_limits<float>::quiet_NaN()); }, "NaN accepted");
    ExpectThrow([&] { object.Set(4, 3); }, "Edited a script-only property");
    ExpectThrow([&] { object.Get(3, Access::Script); }, "Read non-script property");
    ExpectThrow([&] { object.Set(5, std::string("two\nlines")); }, "Multiline value accepted");
    object.Set(4, 13, Access::Script);
    object.Set(3, true);
    object.Set(5, std::string("Cabinet \"A\" \\ shelf"));
    object.Call(8, std::array{Value{1.25f}});
    Check(std::get<float>(object.Get(2)) == 4.375f, "Call did not modify object");
    ExpectThrow([&] { object.Call(8, std::array{Value{10.f}}); }, "Invalid function result accepted");
    Check(std::get<float>(object.Get(2)) == 4.375f, "Failed call modified live state");
    ExpectThrow([&] { object.Call(8, std::array{Value{10}}); }, "Wrong argument type");
    ExpectThrow([&] { object.Call(8); }, "Missing argument");

    References first;
    first.Bind(ObjectRef{9001, 123456});
    first.Bind(AssetRef{9001, 987654});
    ExpectThrow([&] { first.Bind(AssetRef{9001, 1}); }, "Duplicate asset ID");
    object.Set(6, ObjectRef{9001}, Access::Edit, first);
    object.Set(7, AssetRef{9001}, Access::Edit, first);
    const auto original = Save(object);
    Check(original.find("123456") == original.npos && original.find("987654") == original.npos,
        "Runtime handles leaked into save");
    Check(original.find("3 bool") == original.npos, "Transient property saved");
    std::istringstream unresolved(original);
    ExpectThrow([&] { object.Load(unresolved); }, "Unresolved ID silently dropped");
    Check(Save(object) == original && object.Read<Component>().temporary, "Failed load modified the original");

    References second;
    second.Bind(ObjectRef{9001, 20});
    second.Bind(AssetRef{9001, 30});
    std::istringstream restored(original);
    object.Load(restored, second);
    const auto& state = object.Read<Component>();
    Check(state.owner.handle == 20 && state.asset.handle == 30, "Reference was not rebound by stable ID");
    Check(!state.temporary && state.count == 13 && state.name == "Cabinet \"A\" \\ shelf", "Saved permissions or quoted string");
    Check(Save(object) == original, "Save after load changed");

    std::istringstream previous("AceProperties 1 121 1\n1 float 9.5\nend\n");
    object.Load(previous);
    Check(object.Read<Component>().speed == 9.5f && object.Read<Component>().count == 7, "Alias or added default");
    const auto migrated = Save(object);
    for (const auto* bad : {"AceProperties 1 121 1\n1 int 4\nend\n", "AceProperties 1 121 1\n1 float 1\n2 float 1\nend\n",
            "AceProperties 1 999 2\nend\n", "AceProperties 2 121 2\nend\n", "AceProperties 1 121 3\nend\n",
            "AceProperties 1 121 2\n1 float 1\nend\n", "AceProperties 1 121 2\n3 bool true\nend\n",
            "AceProperties 1 121 2\n5 text \"broken\nend\n", "AceProperties 1 121 2\n2 float nan\nend\n",
            "AceProperties 1 121 2\nend\nextra\n", "AceProperties 1 121 2\n2 float 4\n"})
    {
        std::istringstream input(bad);
        ExpectThrow([&] { object.Load(input); }, "Invalid archive accepted");
        Check(Save(object) == migrated, "Failed load overwrote the object");
    }
}
