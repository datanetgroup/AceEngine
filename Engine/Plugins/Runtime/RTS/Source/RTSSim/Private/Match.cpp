#include <RTSSim/Match.h>

#include <algorithm>
#include <cstdlib>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace Ace::RTS
{
    namespace
    {
        constexpr std::array<std::string_view, 4> Names{"spawn", "move", "stop", "remove"};
        constexpr std::size_t MaxPending = 4 * MaxUnits;
    }

    void Command::Write(std::ostream& out) const
    {
        out << tick << ' ' << player << ' ' << sequence << ' ' << Names.at(static_cast<std::size_t>(action))
            << ' ' << unit.slot << ' ' << unit.generation << ' ' << target.x << ' ' << target.z << '\n';
    }

    Command Command::Read(std::istream& in)
    {
        Command command{};
        std::string name;
        if (!(in >> command.tick >> command.player >> command.sequence >> name
                 >> command.unit.slot >> command.unit.generation >> command.target.x >> command.target.z))
            throw std::runtime_error("Malformed command");
        const auto it = std::find(Names.begin(), Names.end(), name);
        if (it == Names.end())
            throw std::runtime_error("Unknown command action: " + name);
        command.action = static_cast<Action>(it - Names.begin());
        return command;
    }

    Match::Match(std::uint64_t seed, std::int32_t spawnSpread)
        : spread(spawnSpread), deployment{Sim::RandomStream(seed), Sim::RandomStream(seed ^ 0xd1b54a32d192ed03ULL)}
    {
        if (spread < 0 || spread > MapLimit)
            throw std::invalid_argument("Invalid spawn spread");
    }

    void Match::RequireBoundary() const
    {
        if (incompleteTick)
            throw std::logic_error("Incomplete match tick, restore a previous snapshot");
    }

    Sim::Tick Match::Current() const
    {
        RequireBoundary();
        return clock.Current();
    }

    const Units& Match::Army() const &
    {
        RequireBoundary();
        return units;
    }

    void Match::Submit(Command c)
    {
        if (c.tick <= Current())
            throw std::invalid_argument("Late command");
        if (c.player < 1 || c.player > deployment.size() || c.sequence == 0)
            throw std::invalid_argument("Invalid player or command sequence");
        if (static_cast<std::size_t>(c.action) >= Names.size() || !InBounds(c.target))
            throw std::invalid_argument("Invalid command action or target");
        if (c.action == Action::Spawn)
        {
            if (c.unit != Sim::Entity{} || std::abs(c.target.x) > MapLimit - spread
                || std::abs(c.target.z) > MapLimit - spread)
                throw std::invalid_argument("Invalid spawn handle or spawn region");
        }
        else if (!c.unit.generation || c.unit.slot >= MaxUnits ||
                 (c.action != Action::Move && c.target != Point{}))
            throw std::invalid_argument("Invalid unit handle or unexpected target");
        if (pending.size() >= MaxPending)
            throw std::length_error("Too many pending commands");
        if (!pending.insert(c).second)
            throw std::invalid_argument("Duplicate tick, player and sequence");
    }

    std::string_view Match::Apply(const Command& c)
    {
        if (c.action == Action::Spawn)
        {
            if (units.Dense().size() == MaxUnits)
                return "Unit limit reached";
            auto& stream = deployment[c.player - 1];
            const auto offset = [&] {
                return static_cast<std::int32_t>(stream.Next() % (2 * spread + 1)) - spread;
            };
            units.Spawn(c.player, {c.target.x + offset(), c.target.z + offset()});
            return {};
        }

        if (!units.Alive(c.unit))
            return "Stale or unknown entity";
        if (units.Owner(c.unit) != c.player)
            return "Wrong owner";
        switch (c.action)
        {
        case Action::Move:   units.Move(c.unit, c.target); break;
        case Action::Stop:   units.Stop(c.unit); break;
        case Action::Remove:
            if (!c.unit.CanRecycle())
                return "Entity generation exhausted";
            units.Remove(c.unit);
            break;
        default: throw std::logic_error("Invalid queued command");
        }
        return {};
    }

    std::vector<Rejection> Match::Step()
    {
        RequireBoundary();
        std::vector<Rejection> rejected;
        const auto tick = clock.Step();
        // A failed allocation can interrupt a partially applied batch. Never publish or retry it.
        incompleteTick = true;
        while (!pending.empty() && pending.begin()->tick == tick)
        {
            const auto& command = *pending.begin();
            if (const auto reason = Apply(command); !reason.empty())
                rejected.push_back({command, reason});
            pending.erase(pending.begin());
        }
        units.Step();
        incompleteTick = false;
        return rejected;
    }

    std::string Match::Snapshot() const
    {
        std::ostringstream out;
        out.exceptions(std::ios::failbit | std::ios::badbit);
        out.imbue(std::locale::classic());
        out << "AceMatch 1\n" << Current() << ' ' << spread << ' '
            << deployment[0].State() << ' ' << deployment[1].State() << '\n';
        units.Write(out);
        out << pending.size() << '\n';
        for (const auto& command : pending)
            command.Write(out);
        return std::move(out).str();
    }

    Match Match::Restore(std::string_view snapshot)
    {
        std::istringstream in{std::string(snapshot)};
        in.imbue(std::locale::classic());
        std::string header;
        if (!std::getline(in, header) || header != "AceMatch 1")
            throw std::runtime_error("Unsupported AceMatch snapshot schema");

        Sim::Tick tick;
        std::int32_t spread;
        std::uint64_t first, second;
        if (!(in >> tick >> spread >> first >> second))
            throw std::runtime_error("Invalid snapshot clock or random streams");
        Match match(first, spread);
        match.clock = Sim::FixedStepClock(tick);
        match.deployment[1] = Sim::RandomStream(second);
        match.units = Units::Read(in);
        std::size_t count;
        if (!(in >> count) || count > MaxPending)
            throw std::runtime_error("Invalid pending command count");
        for (std::size_t i = 0; i < count; ++i)
            match.Submit(Command::Read(in));
        if (match.Snapshot() != snapshot)
            throw std::runtime_error("Noncanonical or trailing snapshot data");
        return match;
    }
}
