#include <RTSSim/Navigation.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace Ace::RTS
{
    namespace
    {
        constexpr std::array<Cell, 4> Neighbors{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
        constexpr auto Cancelled = UINT32_MAX;

        void Mix(std::uint64_t& hash, std::uint64_t value)
        {
            hash = (hash ^ value) * 1099511628211ULL;
        }

        // One deterministic key per cell. Toggling it twice restores the terrain digest.
        std::uint64_t ObstacleKey(int index)
        {
            Sim::RandomStream stream(index);
            const auto upper = static_cast<std::uint64_t>(stream.Next()) << 32;
            return upper | stream.Next();
        }
    }

    NavGrid::NavGrid(int columns, int rows, Point corner)
        : width(columns), height(rows), origin(corner)
    {
        if (!InBounds(origin) || width <= 0 || height <= 0
            || width > (MapLimit - origin.x + 1) / CellSize
            || height > (MapLimit - origin.z + 1) / CellSize)
            throw std::invalid_argument("Navigation grid outside map bounds");
        blocked.resize(width * height);
    }

    Cell NavGrid::ToCell(Point point) const
    {
        const auto axis = [](std::int64_t value, int start) {
            const auto offset = value - start;
            return static_cast<int>(offset / CellSize - (offset % CellSize < 0));
        };
        return {axis(point.x, origin.x), axis(point.z, origin.z)};
    }

    Point NavGrid::Center(Cell cell) const
    {
        if (cell.x < 0 || cell.z < 0 || cell.x >= width || cell.z >= height)
            throw std::out_of_range("Cell outside navigation grid");
        return {origin.x + cell.x * CellSize + CellSize / 2,
                origin.z + cell.z * CellSize + CellSize / 2};
    }

    bool NavGrid::Walkable(Cell cell, int size) const
    {
        if ((size != 1 && size != 2) || cell.x < 0 || cell.z < 0
            || cell.x > width - size || cell.z > height - size)
            return false;
        const auto i = Index(cell);
        return !blocked[i] && (size == 1 || (!blocked[i + 1] && !blocked[i + width] && !blocked[i + width + 1]));
    }

    bool NavGrid::ClearRectangle(Cell a, Cell b, int size) const
    {
        if (!Walkable(a, size) || !Walkable(b, size))
            return false;
        const int stride = width + 1;
        if (obstacleCounts.empty())
        {
            // Summed-area table, rebuilt once after a batch of terrain edits.
            obstacleCounts.resize(stride * (height + 1));
            for (int z = 0; z < height; ++z)
            {
                int row = 0;
                for (int x = 0; x < width; ++x)
                {
                    row += blocked[Index({x, z})];
                    obstacleCounts[(z + 1) * stride + x + 1] = row + obstacleCounts[z * stride + x + 1];
                }
            }
        }
        const int left = std::min(a.x, b.x), right = std::max(a.x, b.x) + size;
        const int top = std::min(a.z, b.z) * stride, bottom = (std::max(a.z, b.z) + size) * stride;
        return obstacleCounts[bottom + right] - obstacleCounts[bottom + left]
            == obstacleCounts[top + right] - obstacleCounts[top + left];
    }

    void NavGrid::CheckArea(Footprint area) const
    {
        if (area.x < 0 || area.z < 0 || area.width <= 0 || area.height <= 0
            || area.x > width - area.width || area.z > height - area.height)
            throw std::invalid_argument("Invalid navigation footprint");
    }

    void NavGrid::SetBlocked(Footprint area, bool value)
    {
        CheckArea(area);
        bool changed = false;
        for (int z = area.z; z < area.z + area.height; ++z)
        {
            for (int x = area.x; x < area.x + area.width; ++x)
            {
                const int index = Index({x, z});
                if (blocked[index] == value)
                    continue;
                blocked[index] = value;
                terrainDigest ^= ObstacleKey(index);
                changed = true;
            }
        }
        if (!changed)
            return;

        // An opening can shorten any existing route. Retire this entire generation.
        ++version;
        obstacleCounts.clear();
        firstRoute += static_cast<RouteId>(handles.size());
        handles.clear();
        fields.clear();
        queue.clear();
        nextField = 0;
    }

    void NavGrid::SetStartZone(std::uint32_t team, Footprint area)
    {
        CheckArea(area);
        if (team < 1 || team > zones.size())
            throw std::invalid_argument("Invalid start team");
        const auto other = zones[2 - team];
        if (other.width && area.x < other.x + other.width && other.x < area.x + area.width
            && area.z < other.z + other.height && other.z < area.z + area.height)
            throw std::invalid_argument("Team start zones overlap");
        for (int z = area.z; z < area.z + area.height; ++z)
            for (int x = area.x; x < area.x + area.width; ++x)
                if (!Walkable({x, z}))
                    throw std::invalid_argument("Start zone contains blocked cells");
        zones[team - 1] = area;
    }

    bool NavGrid::InStartZone(std::uint32_t team, Cell cell, int size) const
    {
        if (team < 1 || team > zones.size() || !Walkable(cell, size))
            return false;
        const auto area = zones[team - 1];
        return cell.x >= area.x && cell.z >= area.z
            && cell.x + size <= area.x + area.width && cell.z + size <= area.z + area.height;
    }

    void NavGrid::Field::Visit(int index, int distance)
    {
        distances[index] = distance;
        frontier.push_back(index);
        // Each cell is visited once. This captures distances and exact discovery order.
        Mix(digest, index);
        Mix(digest, distance);
    }

    RouteId NavGrid::Request(Cell goal, int size)
    {
        if (size != 1 && size != 2)
            throw std::invalid_argument("Unsupported navigation clearance");
        if (handles.size() >= UINT32_MAX - firstRoute)
            throw std::overflow_error("Navigation route IDs exhausted");
        const auto id = firstRoute + static_cast<RouteId>(handles.size());
        auto slot = fields.size();
        for (std::size_t i = 0; i < fields.size(); ++i)
        {
            const auto& field = fields[i];
            if (!field.users)
                slot = i;
            else if (field.size == size && field.goal == goal)
            {
                handles.push_back(static_cast<std::uint32_t>(i));
                ++fields[i].users;
                return id;
            }
        }

        Field field;
        field.goal = goal;
        field.size = size;
        field.users = 1;
        if (Walkable(goal, size))
        {
            field.distances.assign(blocked.size(), -1);
            field.frontier.reserve(blocked.size());
            field.Visit(Index(goal), 0);
            queue.reserve(queue.size() + 1);
        }
        if (slot == fields.size())
            fields.emplace_back();
        handles.push_back(static_cast<std::uint32_t>(slot));
        if (!field.frontier.empty())
            queue.push_back(slot);
        fields[slot] = std::move(field);
        return id;
    }

    void NavGrid::Dequeue(std::size_t index)
    {
        queue.erase(queue.begin() + index);
        if (index < nextField)
            --nextField;
        if (nextField == queue.size())
            nextField = 0;
    }

    void NavGrid::Cancel(RouteId route)
    {
        if (!Lookup(route))
            return;
        const auto slot = std::exchange(handles[route - firstRoute], Cancelled);
        if (--fields[slot].users)
            return;
        const auto it = std::find(queue.begin(), queue.end(), slot);
        if (it != queue.end())
            Dequeue(it - queue.begin());
        fields[slot] = {};
    }

    std::size_t NavGrid::Process(std::size_t budget)
    {
        std::size_t expanded = 0;
        // Cycle after each expansion so smaller budgets cannot starve later groups.
        while (expanded < budget && !queue.empty())
        {
            auto& field = fields[queue[nextField]];
            const int index = field.frontier[field.head++];
            const Cell cell{index % width, index / width};
            for (const Cell delta : Neighbors)
            {
                const Cell next{cell.x + delta.x, cell.z + delta.z};
                if (Walkable(next, field.size) && field.distances[Index(next)] < 0)
                    field.Visit(Index(next), field.distances[index] + 1);
            }
            ++expanded;
            if (field.head == field.frontier.size())
                Dequeue(nextField);
            else if (++nextField == queue.size())
                nextField = 0;
        }
        return expanded;
    }

    const NavGrid::Field* NavGrid::Lookup(RouteId route) const
    {
        if (route < firstRoute || route - firstRoute >= handles.size())
            return nullptr;
        const auto slot = handles[route - firstRoute];
        return slot == Cancelled ? nullptr : &fields[slot];
    }

    RouteState NavGrid::Status(RouteId route, Cell from) const
    {
        const auto* field = Lookup(route);
        if (!field)
            return route && route < firstRoute ? RouteState::Stale : RouteState::Cancelled;
        if (field->distances.empty() || !Walkable(from, field->size))
            return RouteState::Unreachable;
        if (field->distances[Index(from)] >= 0)
            return RouteState::Ready;
        return field->head == field->frontier.size() ? RouteState::Unreachable : RouteState::Pending;
    }

    int NavGrid::Distance(RouteId route, Cell from) const
    {
        const auto* field = Lookup(route);
        if (!field || field->distances.empty() || !Walkable(from, field->size))
            return -1;
        return field->distances[Index(from)];
    }

    Cell NavGrid::Next(RouteId route, Cell from) const
    {
        const auto remaining = Distance(route, from);
        if (remaining > 0)
            for (const Cell delta : Neighbors)
            {
                const Cell next{from.x + delta.x, from.z + delta.z};
                if (Distance(route, next) == remaining - 1)
                    return next;
            }
        return from;
    }

    std::uint64_t NavGrid::Hash() const
    {
        std::uint64_t hash = 14695981039346656037ULL;
        Mix(hash, width);
        Mix(hash, height);
        Mix(hash, origin.x);
        Mix(hash, origin.z);
        Mix(hash, terrainDigest);
        Mix(hash, version);
        for (const auto& zone : zones)
        {
            Mix(hash, zone.x);
            Mix(hash, zone.z);
            Mix(hash, zone.width);
            Mix(hash, zone.height);
        }
        Mix(hash, firstRoute);
        Mix(hash, handles.size());
        for (const auto slot : handles)
            Mix(hash, slot);
        Mix(hash, fields.size());
        for (const auto& field : fields)
        {
            Mix(hash, field.goal.x);
            Mix(hash, field.goal.z);
            Mix(hash, field.size);
            Mix(hash, field.users);
            Mix(hash, field.digest);
            Mix(hash, field.head);
            Mix(hash, field.frontier.size());
        }
        Mix(hash, nextField);
        for (const auto slot : queue)
            Mix(hash, slot);
        return hash;
    }
}
