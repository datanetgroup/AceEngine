#include <Mechanisms/Door.h>
#include <TestSupport/Checks.h>

#include <array>
#include <sstream>

void RunDoorTests()
{
    using namespace Ace::Reflect;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    Registry registry;
    RegisterMechanisms(registry);
    Check(registry.Describe(4100).values.size() == 2, "Missing generated enum");
    ExpectThrow([&] { registry.Create(4100); }, "Enum created as an object");
    auto door = registry.Create(4101);
    const auto& type = door.Describe();
    Check(type.kind == Kind::Component && type.properties.size() == 3 && type.functions.size() == 4,
        "Missing or extra generated members");
    Check(type.properties.front().info.units == "deg" && type.functions[2].info.event, "Units or event metadata");
#ifdef NDEBUG
    Check(type.display.empty() && type.properties.front().info.category.empty(), "Editor text in Release");
#else
    Check(type.display == "Workshop door" && type.properties.front().info.category == "Motion", "Missing display text");
#endif
    door.Set(11, 45.f);
    ExpectThrow([&] { door.Set(11, 106.f); }, "Door angle outside limits accepted");
    Check(door.Read<Ace::Mechanisms::Door>().angle == 45.f, "Typed accessor mismatch");
    door.Set(12, true);
    door.Call(21);
    Check(!std::get<bool>(door.Get(13)), "Opened a locked door");
    ExpectThrow([&] { door.Set(12, false, Access::Script); }, "Script bypassed the lock");
    ExpectThrow([&] { door.Call(24); }, "Internal function callable");
    ExpectThrow([&] { door.Call(25); }, "Unknown function callable");
    for (const auto& member : type.functions)
        Check(member.info.name != "ReleaseLatch", "Private method exposed");
    door.Set(12, false);
    door.Call(23, std::array{Value{true}});
    Check(std::get<bool>(door.Get(13)), "Switch event ignored");
    door.Call(22);
    Check(!std::get<bool>(door.Get(13)), "Close function ignored");
    std::ostringstream report;
    const std::array<std::string, 6> args{"4101", "--edit", "11", "64", "--call", "21"};
    Inspect(registry, args, report);
    Check(report.str().find("angle=64 deg") != std::string::npos && report.str().find("open=true") != std::string::npos
        && report.str().find("ReleaseLatch") == std::string::npos && report.str().find("Service") == std::string::npos,
        "Generic inspector exposed internal code or lost edited value");
}
