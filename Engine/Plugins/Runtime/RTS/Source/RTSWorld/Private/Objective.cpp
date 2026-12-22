#include <RTSWorld/Objective.h>

#include <RTSWorld/Army.h>
#include <RTSWorld/Beacon.h>

#include <algorithm>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace Ace::RTS
{
    namespace
    {
        [[noreturn]] void FixedOnly()
        {
            throw std::logic_error("Beacon requests require the fixed-tick host");
        }

        void Valid(Occupancy units)
        {
            if (units.allies > MaxUnits || units.enemies > MaxUnits - units.allies)
                throw std::invalid_argument("Invalid zone population");
        }

        std::string Encode(const ObjectiveView& state, unsigned threshold, const Graph::Timeline& logic)
        {
            std::ostringstream data;
            data.imbue(std::locale::classic());
            data << "AceBeacon 1 " << threshold << ' ' << state.units.allies << ' ' << state.units.enemies
                 << ' ' << state.wonAt << ' ' << state.points << '\n' << logic.Snapshot();
            return data.str();
        }
    }

    void Beacon::Control(bool) { FixedOnly(); }
    void Beacon::Deadline() { FixedOnly(); }
    void Beacon::Start(int) { FixedOnly(); }
    void Beacon::Cancel() { FixedOnly(); }
    void Beacon::Claim(int) { FixedOnly(); }

    Occupancy Survey(Zone zone, std::span<const UnitSnapshot> units)
    {
        if (!InBounds(zone.center) || zone.halfWidth <= 0 || zone.halfWidth > MapLimit || units.size() > MaxUnits)
            throw std::invalid_argument("Invalid capture zone");
        Occupancy report;
        for (const auto& unit : units)
        {
            if (!unit.health || unit.position.x < zone.center.x - zone.halfWidth
                || unit.position.x >= zone.center.x + zone.halfWidth
                || unit.position.z < zone.center.z - zone.halfWidth
                || unit.position.z >= zone.center.z + zone.halfWidth)
                continue;
            if (unit.owner == 1)
                ++report.allies;
            else
                ++report.enemies;
        }
        return report;
    }

    Scene::Map BeaconScene()
    {
        Scene::Map scene;
        Reflect::Registry registry;
        Reflect::RegisterRTSWorld(registry);
        scene.library.emplace(Objective::Prefab, Scene::Prefab{Objective::Prefab, 1,
            {{1, 0, Scene::Group::Simulation, {}, registry.Create(5102)}}});
        scene.prefabNames.emplace(Objective::Prefab, "Beacon");
        scene.level = {1, {{Objective::Actor, 0, 0, Objective::Prefab, 1, {}, {}}}};
        return scene;
    }

    Graph::Policy BeaconRules()
    {
        using Graph::Role;
        using Graph::Pin;
        return {1, 5102, 1, {
            {1, {Role::Event, Pin::Bool}},
            {2, {Role::Timer}},
            {3, {Role::Arm, Pin::Int, 1, 1200, 2}},
            {4, {Role::Cancel, Pin::None, 0, 0, 2}},
            {5, {Role::Command, Pin::Int, 1, 10}},
            {6, {Role::Query, Pin::Int, 0, int(MaxUnits)}},
            {7, {Role::Random, Pin::Int, 1, 10}}
        }};
    }

    std::string ReadObjective(const std::filesystem::path& path)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        const auto count = input.tellg();
        if (!input || count <= 0 || count > std::streamoff(2 * 1024 * 1024))
            throw std::runtime_error("Cannot read objective " + path.string());
        input.seekg(0);
        std::string bytes(static_cast<std::size_t>(count), '\0');
        if (!input.read(bytes.data(), count))
            throw std::runtime_error("Truncated objective " + path.string());
        return bytes;
    }

    Objective::Objective(const std::string& code, unsigned required, std::uint64_t seed)
        : map(BeaconScene()), threshold(required), initialSeed(seed)
    {
        if (!threshold || threshold > MaxUnits)
            throw std::invalid_argument("Invalid capture threshold");
        const auto program = Graph::Program::Decode(code);
        for (unsigned event : {1u, 2u})
            if (!std::ranges::any_of(program.code, [&](const auto& step) {
                return step.action.op == Graph::Op::Event && step.action.target.member == event;
            }))
                throw Graph::Error(Prefab, 0, "Beacon requires control and timer events");
        map.scripts.emplace(Prefab, code);
        logic = std::make_unique<Graph::Timeline>(map, BeaconRules(), initialSeed);
    }

    bool Objective::Held(Occupancy units) const { return units.allies >= threshold && !units.enemies; }

    Graph::Dispatch Objective::Step(Occupancy units)
    {
        RequireComplete();
        Valid(units);
        // A rejected request can follow an otherwise successful VM tick.
        // Never allow that partial state to enter a save or a later step.
        incomplete = true;
        logic->Sample(Actor, 6, int(units.allies));
        if (!state.wonAt && Held(state.units) != Held(units))
            logic->Post(Actor, 1, Held(units));
        auto batch = logic->Advance();
        // The script can request a reward. Only the match can grant it,
        // once, while controlled and after the previously armed deadline.
        if (!batch.commands.empty())
        {
            const auto& claim = batch.commands.front();
            if (batch.commands.size() != 1 || claim.member != 5 || claim.actor != Actor || state.wonAt
                || !state.deadline || state.deadline > logic->Current() || !Held(units))
                throw std::runtime_error("Invalid capture claim");
            state.wonAt = logic->Current();
            state.points = std::get<int>(claim.value.value());
        }
        state.units = units;
        state.deadline = logic->Deadline(Actor, 2);
        incomplete = false;
        return batch;
    }

    void Objective::RequireComplete() const
    {
        if (incomplete)
            throw std::logic_error("Incomplete objective tick, restore a snapshot before continuing");
    }

    const Graph::Timeline& Objective::Graphs() const
    {
        RequireComplete();
        return *logic;
    }

    ObjectiveView Objective::Inspect() const
    {
        RequireComplete();
        return state;
    }

    std::string Objective::Snapshot() const { return Encode(state, threshold, Graphs()); }

    void Objective::Restore(std::string_view data)
    {
        const auto end = data.find('\n');
        if (end == data.npos || end > 256)
            throw std::invalid_argument("Invalid objective snapshot");
        std::istringstream input{std::string(data.substr(0, end))};
        input.imbue(std::locale::classic());
        std::string tag;
        unsigned version{}, required{};
        ObjectiveView next;
        if (!(input >> tag >> version >> required >> next.units.allies >> next.units.enemies >> next.wonAt >> next.points)
            || tag != "AceBeacon" || version != 1 || required != threshold)
            throw std::invalid_argument("Incompatible objective settings");
        Valid(next.units);
        auto resume = Graph::Timeline::Resume(map, BeaconRules(), initialSeed, data.substr(end + 1));
        next.deadline = resume->Deadline(Actor, 2);
        if (next.wonAt > resume->Current() || next.points < 0 || next.points > 10 || bool(next.wonAt) != bool(next.points)
            || Encode(next, threshold, *resume) != data)
            throw std::invalid_argument("Invalid objective state");
        logic = std::move(resume);
        state = next;
        incomplete = false;
    }

    std::uint64_t Objective::Hash() const
    {
        std::uint64_t hash = 14695981039346656037ULL;
        for (unsigned char c : Snapshot())
            hash = (hash ^ c) * 1099511628211ULL;
        return hash;
    }
}
