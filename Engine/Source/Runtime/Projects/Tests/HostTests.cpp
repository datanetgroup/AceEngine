#include <Projects/Host.h>
#include <TestSupport/Checks.h>

#include <array>
#include <chrono>
#include <fstream>
#include <stdexcept>

namespace
{
    namespace fs = std::filesystem;
    using namespace Ace::Projects;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    int trace;
    void StopFoundation() noexcept { trace = trace * 10 + 4; }
    void StopGame() noexcept { trace = trace * 10 + 3; }
    int Run(const Project&, std::span<const std::string>) { return 7; }

    void CheckLifetime()
    {
        const Module foundation{"Foundation", {}, [](Services&) { trace = trace * 10 + 1; }, StopFoundation};
        const Module game{"Demo", {"Foundation"}, [](Services& services) {
            trace = trace * 10 + 2;
            services.Register({"demo", {{"Size", 1, 10}}, Run});
        }, StopGame};
        const std::array modules{foundation, game};
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            trace = 0;
            {
                const Session session(modules);
                Check(trace == 12 && session.Selected().run({}, {}) == 7, "Registration order or service");
            }
            Check(trace == 1234, "Reverse shutdown");
        }

        trace = 0;
        const std::array broken{foundation, game, Module{"Failure", {"Demo"},
            [](Services&) { throw std::runtime_error("Abort"); }, StopGame}};
        ExpectThrow<std::runtime_error>([&] { Session session(broken); }, "Startup failure swallowed");
        Check(trace == 1234, "Unwind completed starts only");
        trace = 0;
        const std::array unordered{game, foundation};
        ExpectThrow<std::logic_error>([&] { Session session(unordered); }, "Missing dependency accepted");
        const std::array duplicates{foundation, foundation};
        ExpectThrow<std::logic_error>([&] { Session session(duplicates); }, "Duplicate module accepted");
        Check(trace == 0, "Invalid order caused side effects");

        Services services;
        ExpectThrow<std::logic_error>([&] { services.Selected(); }, "Missing entry accepted");
        ExpectThrow<std::logic_error>([&] { services.Register({"", {{"Bad", 2, 1}}, Run}); }, "Invalid range");
        services.Register({"", {}, Run});
        ExpectThrow<std::logic_error>([&] { services.Register({"", {}, Run}); }, "Second game registered");
    }

    void CheckProject()
    {
        const auto id = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto dir = fs::path("Saved") / ("Projects-" + id);
        fs::create_directories(dir / "Config");
        fs::create_directories(dir / "Saved/Config");
        fs::create_directories(dir / "Data");
        const auto descriptor = dir / "Fixture.aceproject";
        const auto base = dir / "Base.ini";
        std::ofstream(descriptor) << R"({"schema":1,"name":"Fixture","engine":"0.4","plugins":["Tools"],
            "modules":["Game","View"],"contentRoots":["First","Data"],"startupMap":"Room.acemap"})";
        std::ofstream(dir / "Data/Room.acemap") << "room";
        std::ofstream(base) << "Size=1\nColor=2\n";
        std::ofstream(dir / "Config/DefaultEngine.ini") << "Size=2\n";
        std::ofstream(dir / "Saved/Config/Engine.ini") << "Size=3\n";
        Definition built{"Fixture", "0.4", {"Tools"}, {"View", "Game"}, {}, {}};
        const std::array schema{Setting{"Size", 1, 4}, Setting{"Color", 0, 5}};
        const auto load = [&](Names args) { return Load(descriptor, base, built, schema, args); };
        const auto local = load({});
        Check(local.values.at("Size") == 3 && local.values.at("Color") == 2, "Layered defaults");
        Check(fs::equivalent(local.scene, dir / "Data/Room.acemap"), "Ordered content roots");
        Check(load({"Size=4"}).values.at("Size") == 4, "Override ignored");
        for (const auto& args : {Names{"Other=2"}, Names{"Size=1", "Size=2"}, Names{"Size=0"}, Names{"Size=1x"},
                                 Names{"Map=../Room.acemap"}, Names{"Map=Missing.acemap"}})
            ExpectThrow<std::runtime_error>([&] { load(args); }, "Bad override accepted");
        built.plugins.clear();
        ExpectThrow<std::runtime_error>([&] { load({}); }, "Disabled plugin accepted");
        built.plugins = {"Tools"};
        built.engine = "0.5";
        ExpectThrow<std::runtime_error>([&] { load({}); }, "Incompatible engine accepted");
        for (const auto* json : {R"({"schema":2})", R"({"schema":1,"schema":1})", R"({"schema":1,"x":["A","A"]})",
                                 R"({"schema":1,"x":"\n"})", R"({"schema":1}extra)"})
        {
            std::ofstream(descriptor) << json;
            ExpectThrow<std::runtime_error>([&] { Descriptor bad(descriptor); }, "Malformed descriptor accepted");
        }
    }
}

void RunHostTests()
{
    CheckLifetime();
    CheckProject();
}
