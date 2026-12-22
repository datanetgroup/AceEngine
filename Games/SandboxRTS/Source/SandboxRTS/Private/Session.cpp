#include <SandboxRTS/Session.h>
#include <Core/BuildInfo.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <istream>
#include <ostream>
#include <stdexcept>

namespace Ace::Sandbox
{
    Layout Arrange(int count, RTS::Point center)
    {
        if (count < 1 || count > int(RTS::MaxUnits) || !RTS::InBounds(center))
            throw std::invalid_argument("Invalid formation preview");
        const int columns = static_cast<int>(std::ceil(std::sqrt(count)));
        return {columns, RTS::Facing::East, {center.x + (count - 1) / columns * 50, center.z}};
    }

    RTS::Point Layout::Slot(int index) const
    {
        return {front.x - index / columns * 100, front.z + (2 * (index % columns) - columns + 1) * 50};
    }

    Session::Session(const Project& project)
        : digest(project.level.digest), speed(project.speed), budget(project.nodeBudget),
          grid(project.level.width, project.level.height), groups(units, grid)
    {
        for (auto blocker : project.level.blockers)
            grid.SetBlocked(blocker, true);
        for (const auto& marker : project.level.spawns)
        {
            const auto area = marker.area;
            for (int x = area.x + area.width - 1; x >= area.x; --x)
                for (int z = area.z; z < area.z + area.height; ++z)
                    units.Spawn(marker.team, grid.Center({x, z}));
        }
        if (!project.objectiveCode.empty())
        {
            objective = std::make_unique<RTS::Objective>(project.objectiveCode, PassBeacon.required, 42);
            frame.objective = objective->Inspect();
        }
        frame.units.resize(units.Dense().size());
        frame.traces.resize(frame.units.size());
        units.WriteSnapshot(frame.units);
    }

    bool Session::Apply(const Command& command)
    {
        const auto& ids = command.selection;
        if (ids.empty() || ids.size() > units.Dense().size() || !std::ranges::is_sorted(ids)
            || std::adjacent_find(ids.begin(), ids.end()) != ids.end())
            return false;
        for (auto id : ids)
            if (!units.Alive(id) || units.Owner(id) != 1)
                return false;
        const auto existing = selections.find(ids);
        const auto stop = command.action == Action::Stop;
        if (!stop && command.action != Action::Append && command.action != Action::Move)
            return false;
        if (!RTS::InBounds(command.target))
            return false;
        const auto layout = Arrange(static_cast<int>(ids.size()), command.target);
        if (!stop)
        {
            if (!grid.Walkable(grid.ToCell(layout.front)))
                return false;
            for (int i = 0; i < static_cast<int>(ids.size()); ++i)
                if (!grid.Walkable(grid.ToCell(layout.Slot(i))))
                    return false;
        }

        RTS::GroupId group{};
        if (existing != selections.end())
            group = existing->second;
        else
        {
            // A new selection takes ownership of its members. Subsets still
            // marching under an old order retain their remaining waypoints.
            std::erase_if(selections, [&](const auto& pair) {
                return std::ranges::any_of(pair.first, [&](auto id) { return std::ranges::binary_search(ids, id); });
            });
            group = groups.Select(ids, layout.columns, layout.facing, 100, speed);
            selections.emplace(ids, group);
        }
        if (stop)
            groups.Stop(group);
        else
            groups.Order(group, layout.front, command.action == Action::Append);
        return true;
    }

    std::size_t Session::Step(std::span<const Command> commands)
    {
        std::size_t rejected = 0;
        for (const auto& command : commands)
        {
            if (Apply(command))
                log.push_back({frame.tick + 1, command});
            else
                ++rejected;
        }
        groups.Step(budget);
        ++frame.tick;
        Publish();
        hashes.push_back(frame.hash);
        return rejected;
    }

    void Session::Publish()
    {
        units.WriteSnapshot(frame.units);
        frame.stats = groups.Stats();
        frame.pending = grid.Pending();
        auto hash = groups.Hash();
        const auto mix = [&](std::uint64_t value) { hash = (hash ^ value) * 1099511628211ULL; };
        mix(frame.tick);
        if (objective)
        {
            objective->Step(RTS::Survey(PassBeacon, frame.units));
            frame.objective = objective->Inspect();
            mix(objective->Hash());
        }
        for (const auto& [ids, group] : selections)
        {
            mix(group);
            mix(ids.size());
            for (auto id : ids)
            {
                mix(id.slot);
                mix(id.generation);
            }
        }
        for (std::size_t i = 0; i < frame.units.size(); ++i)
        {
            const auto& row = frame.units[i];
            frame.traces[i] = groups.Trace(row.id);
            mix(row.id.slot);
            mix(row.id.generation);
            mix(row.position.x);
            mix(row.position.z);
            mix(row.owner);
            mix(row.health);
            mix(row.dx);
            mix(row.dz);
        }
        frame.hash = hash;
    }

    void Session::Record(std::ostream& out) const
    {
        out << "AceOrders " << (objective ? 2 : 1) << ' ' << std::quoted(GetBuildIdentifier()) << ' ' << digest
            << ' ' << speed << ' ' << budget << ' ' << frame.tick;
        if (objective)
            out << ' ' << objective->Graphs().Signature();
        out << '\n';
        auto entry = log.begin();
        for (Sim::Tick tick = 1; tick <= frame.tick; ++tick)
        {
            while (entry != log.end() && entry->tick == tick)
            {
                const auto& cmd = entry->command;
                out << "order " << tick << ' ' << static_cast<int>(cmd.action) << ' ' << cmd.target.x << ' '
                    << cmd.target.z << ' ' << cmd.selection.size();
                for (auto id : cmd.selection)
                    out << ' ' << id.slot << ' ' << id.generation;
                out << '\n';
                ++entry;
            }
            out << "tick " << tick << ' ' << hashes[tick - 1] << '\n';
        }
        if (!out)
            throw std::runtime_error("Unable to write command log");
    }

    std::uint64_t Session::Replay(const Project& project, std::istream& in)
    {
        std::string kind, build;
        int schema{}, speed{}, budget{};
        std::uint64_t digest{}, ticks{};
        if (!(in >> kind >> schema >> std::quoted(build) >> digest >> speed >> budget >> ticks)
            || kind != "AceOrders" || (schema != 1 && schema != 2) || build != GetBuildIdentifier() || project.level.digest != digest
            || speed < 1 || speed > RTS::StepLimit || budget < 1 || budget > 1000000)
            throw std::runtime_error("Invalid replay header or incompatible build/map");
        if ((schema == 2) != !project.objectiveCode.empty())
            throw std::runtime_error("Replay objective mismatch. Scripted logs require the same --hold FILE.acecode");
        auto settings = project;
        settings.speed = speed;
        settings.nodeBudget = budget;
        Session session(settings);
        if (schema == 2)
        {
            std::uint64_t signature{};
            if (!(in >> signature) || session.objective->Graphs().Signature() != signature)
                throw std::runtime_error("Incompatible gameplay graph or policy");
        }
        for (Sim::Tick tick = 1; tick <= ticks; ++tick)
        {
            std::vector<Command> commands;
            for (;;)
            {
                Sim::Tick number{};
                if (!(in >> kind >> number) || number != tick)
                    throw std::runtime_error("Incorrect replay tick " + std::to_string(tick));
                if (kind == "tick")
                    break;
                Command command;
                int action{};
                std::size_t count{};
                if (kind != "order" || !(in >> action >> command.target.x >> command.target.z >> count)
                    || action < 0 || action > 2 || !count || count > session.frame.units.size())
                    throw std::runtime_error("Invalid order at tick " + std::to_string(tick));
                command.action = static_cast<Action>(action);
                command.selection.resize(count);
                for (auto& id : command.selection)
                    if (!(in >> id.slot >> id.generation))
                        throw std::runtime_error("Incomplete replay selection");
                commands.push_back(std::move(command));
            }
            std::uint64_t expected{};
            if (!(in >> expected) || session.Step(commands) || session.frame.hash != expected)
                throw std::runtime_error("Replay diverged at tick " + std::to_string(tick));
        }
        in >> std::ws;
        if (!in.eof())
            throw std::runtime_error("Trailing replay data");
        return session.frame.hash;
    }
}
