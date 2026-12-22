#include <SandboxRTS/Session.h>
#include <TestSupport/Checks.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace
{
    namespace fs = std::filesystem;
    using namespace Ace::Sandbox;
    using Ace::Test::Check;
    using Ace::Test::ExpectThrow;

    Project Fixture()
    {
        const fs::path root = ACE_FIXTURE_ROOT;
        const auto game = root / "Games/SandboxRTS";
        const auto base = root / "Engine/Config/BaseEngine.ini";
        const auto test = fs::current_path() / "Saved/SandboxTests"
            / std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        const auto descriptor = test / "SandboxRTS.aceproject";
        fs::create_directories(test / "Config");
        fs::create_directories(test / "Saved/Config");
        fs::create_directories(test / "Content/Maps");
        for (auto file : {"SandboxRTS.aceproject", "Config/DefaultEngine.ini", "Content/Maps/Pass.acemap"})
            fs::copy_file(game / file, test / file, fs::copy_options::overwrite_existing);
        std::ofstream(test / "Saved/Config/Engine.ini") << "Speed=12\nEdgeScroll=0\n";
        const auto linked = Ace::Projects::ReadProject(game / "SandboxRTS.aceproject");
        const auto load = [&](std::span<const std::string> overrides = {}) {
            return LoadProject(Ace::Projects::Load(descriptor, base, linked, Settings(), overrides));
        };
        const auto project = load(std::array<std::string, 1>{"Speed=15"});
        Check(project.speed == 15 && !project.edgeScroll && project.viewSpan == 76 && project.nodeBudget == 2048,
              "Config precedence");
        Check(load().speed == 12, "Local override ignored");
        if (const auto local = std::getenv("LOCALAPPDATA"))
        {
            auto packaged = Ace::Projects::Load(descriptor, base, linked, Settings(), {});
            packaged.staged = true;
            Check(LoadProject(packaged).root == fs::path(local) / "Ace/SandboxRTS" && project.root == test,
                  "Staged replay storage should be separate from the installed game");
        }
        for (auto value : {"Map=../Bad.acemap", "Map=Maps/Missing.acemap", "Speed=26", "NodeBudget=0", "Bad=2"})
            ExpectThrow([&] { load(std::array<std::string, 1>{value}); }, value);
        std::ifstream source(descriptor);
        std::ostringstream data;
        data << source.rdbuf();
        source.close();
        auto text = data.str();
        text.replace(text.find("SandboxRTSClient"), 16, "Unbuilt");
        std::ofstream(descriptor) << text;
        ExpectThrow([&] { load(); }, "Unbuilt module accepted");
        return project;
    }

    void InvalidPlacements()
    {
        for (auto value : {"blocker 9 2 2 1", "spawn 3 2 2 1 1", "spawn 1 0 0 1 1", "blocker 1 1 1 1",
                           "spawn 1 5 5 0 0", "camera 0 1 1 1", "end"})
        {
            std::istringstream input(std::string("AceMap 1\nground 10 10\ncamera 0 0 10 10\nspawn 1 0 0 2 2\n")
                + value + "\nend\n");
            ExpectThrow([&] { ReadMap(input); }, value);
        }
    }

    void Orders(const Project& project)
    {
        using namespace Ace::RTS;
        Session session(project);
        Command move{Action::Move, {}, {9000, 4200}};
        for (const auto& unit : session.Current().units)
            if (unit.owner == 1)
                move.selection.push_back(unit.id);
        Check(move.selection.size() == 100, "Player spawn count");
        auto invalid = move;
        invalid.selection.push_back(session.Current().units.back().id);
        auto blocked = move;
        blocked.target = {6000, 4200};
        Check(session.Step(std::array{invalid, blocked}) == 2, "Enemy or blocked order accepted");
        Check(session.Step(std::array{move}) == 0, "Move rejected");
        bool crossed = false;
        for (int i = 0; i < 1200; ++i)
        {
            session.Step();
            for (const auto& unit : session.Current().units)
            {
                if (unit.owner != 1)
                    continue;
                const auto p = unit.position;
                if (p.x >= 5800 && p.x < 6200)
                {
                    crossed = true;
                    Check(p.z < 2000 || p.z >= 6400, "Walked through the wall");
                }
            }
        }
        const auto arrived = std::ranges::count_if(session.Current().traces,
            [](auto trace) { return trace.reason == WaitReason::Arrived; });
        Check(crossed && arrived == 100, "Wall exercise arrivals " + std::to_string(arrived));
        auto append = move;
        append.action = Action::Append;
        append.target = {9000, 6200};
        Check(!session.Step(std::array{append}), "Append rejected");
        session.Step();
        auto stop = move;
        stop.action = Action::Stop;
        Check(!session.Step(std::array{stop}), "Stop rejected");
        Check(session.Current().traces.front().reason == WaitReason::Idle, "Stop ignored");
        std::stringstream recording;
        session.Record(recording);
        auto changed = project;
        changed.speed = 2;
        Check(Session::Replay(changed, recording) == session.Current().hash, "Replay missed recorded speed");
        auto data = recording.str();
        data.replace(data.find("9000"), 4, "9100");
        std::istringstream altered(data);
        ExpectThrow([&] { Session::Replay(project, altered); }, "Altered target replayed");
        ++changed.level.digest;
        std::istringstream incompatible(recording.str());
        ExpectThrow([&] { Session::Replay(changed, incompatible); }, "Incompatible map replayed");
    }
}

void RunSandboxTests()
{
    InvalidPlacements();
    Orders(Fixture());
}
