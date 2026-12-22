#include <RTSSim/Formation.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::RTS
{
    namespace
    {
        Point Direction(Facing facing)
        {
            switch (facing)
            {
            case Facing::East: return {1, 0};
            case Facing::West: return {-1, 0};
            case Facing::North: return {0, -1};
            case Facing::South: return {0, 1};
            }
            throw std::invalid_argument("Invalid formation facing");
        }

        Point Limit(Point delta, int speed)
        {
            const double lengthSquared = double(delta.x) * delta.x + double(delta.z) * delta.z;
            if (lengthSquared <= speed * speed)
                return delta;
            const double scale = speed / std::sqrt(lengthSquared);
            return {static_cast<int>(std::round(delta.x * scale)), static_cast<int>(std::round(delta.z * scale))};
        }
    }

    Formations::Formations(Units& units, NavGrid& map)
        : army(units), grid(map), buckets(grid.Width() * grid.Height())
    {
    }

    Formations::~Formations()
    {
        for (const auto& group : groups)
            grid.Cancel(group.route);
    }

    GroupId Formations::Select(std::span<const Sim::Entity> ids, int columns, Facing facing,
                               int spacing, int speed, int size)
    {
        if (ids.empty() || ids.size() > MaxUnits || columns < 1 || columns > int(MaxUnits)
            || (size != 1 && size != 2) || spacing < size * 100 || spacing > MapLimit
            || speed <= 0 || speed > StepLimit || groups.size() >= UINT32_MAX)
            throw std::invalid_argument("Invalid formation dimensions");
        const auto forward = Direction(facing);
        std::vector<Sim::Entity> sorted(ids.begin(), ids.end());
        std::sort(sorted.begin(), sorted.end());
        if (std::adjacent_find(sorted.begin(), sorted.end()) != sorted.end())
            throw std::invalid_argument("Duplicate formation member");
        for (const auto id : ids)
            if (!army.Alive(id) || !grid.Walkable(grid.ToCell(army.Position(id)), size))
                throw std::invalid_argument("Invalid formation member");

        members.resize(std::max(members.size(), std::size_t(sorted.back().slot) + 1));
        groups.push_back({{ids.begin(), ids.end()}, {}, 0, forward, columns, spacing, speed, size});
        const auto result = static_cast<GroupId>(groups.size());
        for (const auto id : ids)
        {
            members[id.slot] = {id, result};
            army.Stop(id);
        }
        return result;
    }

    void Formations::Start(Group& group)
    {
        grid.Cancel(group.route);
        group.lanes = -1;
        const auto center = group.orders.front();
        group.route = grid.Request(grid.ToCell(center), group.size);
        std::int64_t index = 0;
        for (const auto id : group.members)
        {
            auto& member = members[id.slot];
            if (!army.Alive(id) || &groups[member.group - 1] != &group)
                continue;
            const auto back = index / group.columns * group.spacing;
            const auto side = (2 * (index % group.columns) - group.columns + 1) * group.spacing / 2;
            member.exitPath.clear();
            member.column = static_cast<int>(index % group.columns);
            member.checkpoint = army.Position(id);
            member.ticksWithoutProgress = 0;
            ++index;
            const auto x = center.x - group.forward.x * back - group.forward.z * side;
            const auto z = center.z - group.forward.z * back + group.forward.x * side;
            // Keep invalid slots outside the map even for extremely long ranks.
            const auto bound = [](std::int64_t value) {
                return static_cast<int>(std::clamp<std::int64_t>(value, -MapLimit - 1, MapLimit + 1));
            };
            member.trace = {{}, {bound(x), bound(z)}, group.route, WaitReason::Pending};
        }
    }

    void Formations::Order(GroupId id, Point center, bool append)
    {
        auto& group = groups.at(id - 1);
        if (!InBounds(center))
            throw std::invalid_argument("Waypoint outside map");
        if (!append)
            group.orders.clear();
        group.orders.push_back(center);
        if (group.orders.size() == 1)
            Start(group);
    }

    void Formations::Stop(GroupId id)
    {
        auto& group = groups.at(id - 1);
        grid.Cancel(group.route);
        group.route = 0;
        group.orders.clear();
        for (const auto unit : group.members)
            if (army.Alive(unit) && members[unit.slot].group == id)
            {
                army.Stop(unit);
                members[unit.slot].trace = {};
            }
    }

    void Formations::UpdateGroups()
    {
        for (auto& group : groups)
        {
            const auto removed = std::erase_if(group.members, [&](Sim::Entity id) {
                return !army.Alive(id) || &groups[members[id.slot].group - 1] != &group;
            });
            if (removed && group.members.empty())
                std::vector<Sim::Entity>().swap(group.members);
            if (group.orders.empty())
                continue;
            if (group.members.empty())
            {
                grid.Cancel(group.route);
                group.route = 0;
                group.orders.clear();
                continue;
            }
            if (removed || grid.Status(group.route, {}) == RouteState::Stale)
                Start(group);
            else if (group.orders.size() > 1 && std::ranges::all_of(group.members, [&](Sim::Entity id) {
                return members[id.slot].trace.reason == WaitReason::Arrived;
            }))
            {
                group.orders.pop_front();
                Start(group);
            }
        }
    }

    void Formations::IndexPositions()
    {
        for (int index : touched)
            buckets[index] = {};
        touched.clear();
        const auto ids = army.Dense();
        const auto positions = army.Positions();
        for (std::size_t i = 0; i < ids.size(); ++i)
        {
            const auto id = ids[i];
            if (members.size() <= id.slot)
                members.resize(id.slot + 1);
            auto& member = members[id.slot];
            if (member.id != id)
                member = {id};
            member.position = positions[i];
            const auto cell = grid.ToCell(member.position);
            if (!grid.Walkable(cell))
                continue;
            const int index = cell.z * grid.Width() + cell.x;
            auto& bucket = buckets[index];
            if (!bucket.count)
                touched.push_back(index);
            member.next = bucket.head;
            bucket.head = static_cast<int>(id.slot);
            stats.peakOccupancy = std::max(stats.peakOccupancy, ++bucket.count);
        }
    }

    void Formations::FindEntrance(Group& group)
    {
        // Look along the front rank's heading for a wall. Spread the columns
        // over the connected opening reached by the shortest shared route.
        const auto f = group.forward;
        auto at = grid.ToCell(members[group.members.front().slot].position);
        const auto goal = grid.ToCell(group.orders.front());
        if (f.x)
            at.z = goal.z;
        else
            at.x = goal.x;
        const auto state = grid.Status(group.route, at);
        if (state == RouteState::Pending)
            return;
        group.lanes = 0;
        if (state != RouteState::Ready)
            return;
        const int steps = (goal.x - at.x) * f.x + (goal.z - at.z) * f.z;
        for (int step = 0; step < steps; ++step)
        {
            const Cell ahead{at.x + f.x, at.z + f.z};
            if (grid.Walkable(ahead, group.size))
            {
                at = ahead;
                continue;
            }

            // Follow only known decreasing distances along the obstacle.
            auto edge = at;
            while (edge.x * f.x + edge.z * f.z == at.x * f.x + at.z * f.z)
            {
                const auto next = grid.Next(group.route, edge);
                if (next == edge)
                    return;
                edge = next;
            }
            if ((edge.x - at.x) * f.x + (edge.z - at.z) * f.z != 1)
                return;
            const auto open = [&](Cell c) {
                return grid.ClearRectangle({c.x - f.x, c.z - f.z}, {c.x + f.x, c.z + f.z}, group.size);
            };
            if (!open(edge))
                return;
            while (open({edge.x + f.z, edge.z - f.x}))
                edge = {edge.x + f.z, edge.z - f.x};
            group.entrance = edge;
            while (open(edge))
            {
                ++group.lanes;
                edge = {edge.x - f.z, edge.z + f.x};
            }
            return;
        }
    }

    Point Formations::Approach(const Group& group, Member& member) const
    {
        const auto cell = grid.ToCell(member.position);
        // A slot around a second corner may have no direct approach even
        // from the shared goal. Reverse its existing parent chain once.
        if (cell == grid.ToCell(group.orders.front()) && member.exitPath.empty())
        {
            auto cursor = grid.ToCell(member.trace.slot);
            if (grid.Distance(group.route, cursor) < 0)
                return member.position;
            while (cursor != cell)
            {
                member.exitPath.push_back(cursor);
                cursor = grid.Next(group.route, cursor);
            }
        }
        if (!member.exitPath.empty() && cell == member.exitPath.back())
            member.exitPath.pop_back();
        if (!member.exitPath.empty())
        {
            if (grid.ClearRectangle(cell, member.exitPath.back(), group.size))
                return grid.Center(member.exitPath.back());
            member.exitPath.clear();
        }

        const auto f = group.forward;
        if (group.lanes > 0)
        {
            const int lane = static_cast<int>((2LL * member.column + 1) * group.lanes / (2 * group.columns));
            const Cell entry{group.entrance.x - lane * f.z, group.entrance.z + lane * f.x};
            const Cell before{entry.x - f.x, entry.z - f.z};
            const Cell after{entry.x + f.x, entry.z + f.z};
            const int distance = (entry.x - cell.x) * f.x + (entry.z - cell.z) * f.z;
            // An apparently open lane can lead into a pocket. Only override
            // the field if it also descends through the far side of the lane.
            const int beyond = grid.Distance(group.route, after);
            if (beyond >= 0 && grid.Distance(group.route, before) == beyond + 2)
            {
                if (cell == before || cell == entry)
                    return grid.Center(after);
                if (distance > 0 && grid.ClearRectangle(cell, before, group.size))
                    return grid.Center(before);
            }
        }
        const auto next = grid.Next(group.route, cell);
        auto target = grid.Center(next);
        if (next.z == cell.z)
            target.z = member.position.z;
        if (next.x == cell.x)
            target.x = member.position.x;
        return target;
    }

    void Formations::Advance(Group& group, Member& member)
    {
        auto& trace = member.trace;
        const auto position = member.position;
        const auto cell = grid.ToCell(position);
        const auto goal = grid.ToCell(trace.slot);
        const auto state = grid.Status(group.route, cell);
        trace.desired = {};
        const bool direct = grid.ClearRectangle(cell, goal, group.size);
        const bool shortcut = state == RouteState::Pending && direct
            && grid.ClearRectangle(cell, grid.ToCell(group.orders.front()), group.size);
        if ((!shortcut && state != RouteState::Ready) || !grid.Walkable(goal, group.size))
        {
            trace.reason = state == RouteState::Pending ? WaitReason::Pending : WaitReason::Unreachable;
            ++trace.stationary;
            army.Stop(member.id);
            return;
        }

        Point target = trace.slot;
        if (!direct)
        {
            if (cell == grid.ToCell(group.orders.front()) && grid.Status(group.route, goal) == RouteState::Pending)
            {
                trace.reason = WaitReason::Pending;
                ++trace.stationary;
                army.Stop(member.id);
                return;
            }
            target = Approach(group, member);
            if (target == position)
            {
                trace.reason = WaitReason::Unreachable;
                ++trace.stationary;
                army.Stop(member.id);
                return;
            }

        }
        else
            member.exitPath.clear();
        const Point delta{target.x - position.x, target.z - position.z};
        if (goal == cell && std::abs(delta.x) <= 3 && std::abs(delta.z) <= 3)
        {
            trace.reason = WaitReason::Arrived;
            trace.stationary = 0;
            army.Stop(member.id);
            return;
        }

        trace.desired = Limit(delta, group.speed);
        Point push{};
        for (int z = std::max(0, cell.z - 1); z <= std::min(grid.Height() - 1, cell.z + 1); ++z)
        {
            for (int x = std::max(0, cell.x - 1); x <= std::min(grid.Width() - 1, cell.x + 1); ++x)
            {
                for (int i = buckets[z * grid.Width() + x].head; i >= 0; i = members[i].next)
                {
                    if (&members[i] == &member)
                        continue;
                    ++stats.candidates;
                    const auto other = members[i].position;
                    int dx = position.x - other.x, dz = position.z - other.z;
                    const int squared = dx * dx + dz * dz;
                    if (squared >= 90 * 90)
                        continue;
                    ++stats.neighbors;
                    if (!squared)
                        dz = member.id.slot < members[i].id.slot ? 20 : -20;
                    const int weight = 1 + (8100 - squared) / 900;
                    push.x += dx * weight;
                    push.z += dz * weight;
                }
            }
        }

        // Soft separation permits opposing traffic through narrow openings.
        // Taper it near the slot and never allow it to reverse route progress.
        const auto correction = Limit({push.x / 40, push.z / 40},
            std::min(group.speed / 2, std::max(std::abs(delta.x), std::abs(delta.z)) / 5));
        auto velocity = Limit({trace.desired.x + correction.x, trace.desired.z + correction.z}, group.speed);
        Point predicted{position.x + velocity.x, position.z + velocity.z};
        // A sideways separation impulse can bounce a unit out of the
        // clear approach at a corner. Keep a direct path clear to the slot.
        const auto candidate = grid.ToCell(predicted);
        if (candidate != cell && (!grid.ClearRectangle(cell, candidate, group.size)
            || (direct && !grid.ClearRectangle(candidate, goal, group.size))))
        {
            predicted = {position.x + trace.desired.x, position.z + trace.desired.z};
            if (!grid.ClearRectangle(cell, grid.ToCell(predicted), group.size))
                predicted = position;
        }
        army.Move(member.id, predicted);
        if (std::abs(predicted.x - member.checkpoint.x) >= group.speed * 3
            || std::abs(predicted.z - member.checkpoint.z) >= group.speed * 3)
        {
            member.checkpoint = predicted;
            member.ticksWithoutProgress = 0;
        }
        else
            ++member.ticksWithoutProgress;
        if (predicted == position)
        {
            ++trace.stationary;
            trace.reason = WaitReason::Yielding;
        }
        else
        {
            trace.stationary = 0;
            trace.reason = WaitReason::Moving;
        }
        if (member.ticksWithoutProgress >= 40)
        {
            trace.reason = WaitReason::Stuck;
            ++stats.stuck;
        }
    }

    void Formations::Step(std::size_t nodeBudget)
    {
        stats = {};
        UpdateGroups();
        stats.expanded = grid.Process(nodeBudget);
        IndexPositions();
        for (auto& group : groups)
            if (!group.orders.empty())
            {
                if (group.lanes < 0)
                    FindEntrance(group);
                for (auto id : group.members)
                    Advance(group, members[id.slot]);
            }
        army.Step();
    }

    const MotionTrace& Formations::Trace(Sim::Entity id) const
    {
        if (!army.Alive(id) || id.slot >= members.size() || members[id.slot].id != id)
            throw std::out_of_range("Unknown formation member");
        return members[id.slot].trace;
    }

    std::uint64_t Formations::Hash() const
    {
        auto hash = grid.Hash();
        const auto mix = [&](std::uint64_t value) { hash = (hash ^ value) * 1099511628211ULL; };
        const auto point = [&](Point p) { mix(p.x); mix(p.z); };
        mix(groups.size());
        for (const auto& group : groups)
        {
            mix(group.route);
            point(group.forward);
            mix(group.columns);
            mix(group.spacing);
            mix(group.speed);
            mix(group.size);
            mix(group.entrance.x);
            mix(group.entrance.z);
            mix(group.lanes);
            mix(group.orders.size());
            for (auto order : group.orders)
                point(order);
            mix(group.members.size());
            for (auto id : group.members)
            {
                mix(id.slot);
                mix(id.generation);
                const auto& member = members[id.slot];
                mix(member.group);
                mix(member.column);
                point(member.checkpoint);
                mix(member.ticksWithoutProgress);
                mix(member.exitPath.size());
                for (auto cell : member.exitPath)
                {
                    mix(cell.x);
                    mix(cell.z);
                }
                point(member.trace.slot);
                point(member.trace.desired);
                mix(static_cast<unsigned>(member.trace.reason));
                mix(member.trace.stationary);
            }
        }
        return hash;
    }
}
