#include <World/World.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace Ace::Scene
{
    namespace
    {
        Id NextWorld()
        {
            static std::atomic<Id> next{1};
            const auto token = next.fetch_add(1, std::memory_order_relaxed);
            if (!token)
                throw std::overflow_error("World token space exhausted");
            return token;
        }

        void CheckComponents(const Actor& actor)
        {
            std::set<Id> seen;
            for (const auto& part : actor.components)
            {
                if (!part.id || (part.parent && !seen.contains(part.parent)) || !seen.insert(part.id).second)
                    throw std::invalid_argument("Duplicate component or missing earlier parent on actor "
                        + std::to_string(actor.id));
                part.local.Validate();
                if (const auto* volume = std::get_if<Volume>(&part.data))
                    for (auto extent : {volume->size.x, volume->size.y, volume->size.z})
                        if (!(extent > 0) || !std::isfinite(extent))
                            throw std::invalid_argument("Expected positive box dimensions");
                if (const auto* camera = std::get_if<Camera>(&part.data))
                {
                    if (!(camera->verticalDegrees > 0 && camera->verticalDegrees < 180 && camera->nearMeters > 0
                        && camera->farMeters > camera->nearMeters && std::isfinite(camera->farMeters)))
                        throw std::invalid_argument("Invalid camera lens");
                }
                if (const auto* light = std::get_if<Light>(&part.data))
                {
                    if (light->color > 0xffffff || !std::isfinite(light->intensity) || light->intensity < 0)
                        throw std::invalid_argument("Invalid light");
                }
                if (const auto* mesh = std::get_if<Mesh>(&part.data))
                {
                    if (!mesh->asset || mesh->color > 0xffffff)
                        throw std::invalid_argument("Invalid mesh");
                }
            }
        }
    }

    const Component& Actor::Part(Id component) const
    {
        const auto found = std::ranges::find(components, component, &Component::id);
        if (found == components.end())
            throw std::out_of_range("Unknown component " + std::to_string(component));
        return *found;
    }

    void CookedLevel::Validate() const
    {
        if (!id)
            throw std::invalid_argument("Missing level ID");
        std::map<Id, Id> parents;
        for (const auto& actor : actors)
        {
            if (!actor.id || !parents.emplace(actor.id, actor.parent).second)
                throw std::invalid_argument("Missing or duplicate actor ID");
            actor.local.Validate();
            CheckComponents(actor);
        }
        std::set<Id> done;
        for (const auto& actor : actors)
        {
            if (actor.target && !parents.contains(actor.target))
                throw std::invalid_argument("Unresolved actor reference");
            std::set<Id> path;
            for (auto current = actor.id; current && !done.contains(current); current = parents.at(current))
            {
                if (!parents.contains(current) || !path.insert(current).second)
                    throw std::invalid_argument("Unknown attachment or actor cycle");
            }
            done.merge(path);
        }
    }

    World::World(Mode purpose) : mode(purpose), token(NextWorld()) {}

    World::~World()
    {
        while (!levels.empty())
            Unmount(levels.back());
    }

    void World::AddService(std::unique_ptr<Service> service)
    {
        if (!service || !levels.empty())
            throw std::logic_error("Install world services before loading levels");
        services.push_back(std::move(service));
    }

    void World::Notify(Event event, const Entry& entry, const Component& component, float seconds) noexcept
    {
        if (event == Event::Deactivate || event == Event::Destroy)
        {
            for (auto it = services.rbegin(); it != services.rend(); ++it)
                (*it)->Notify(event, entry.handle, component, seconds);
        }
        else
            for (const auto& service : services)
                service->Notify(event, entry.handle, component, seconds);
    }

    void World::Mount(const CookedLevel& level)
    {
        level.Validate();
        if (std::ranges::find(levels, level.id) != levels.end())
            throw std::invalid_argument("Level already loaded");
        std::map<Id, Entry> pending;
        for (const auto& actor : level.actors)
        {
            if (actors.contains(actor.id))
                throw std::invalid_argument("Actor ID already loaded " + std::to_string(actor.id));
            if (generation == std::numeric_limits<Id>::max())
                throw std::overflow_error("Actor generation exhausted");
            pending.emplace(actor.id, Entry{actor, level.id, {token, actor.id, ++generation}});
        }
        levels.push_back(level.id);
        actors.merge(pending);
        for (const auto& [id, entry] : actors)
            if (entry.level == level.id)
                for (const auto& part : entry.actor.components)
                    Notify(Event::Construct, entry, part);
        if (mode == Mode::Play)
            for (const auto& [id, entry] : actors)
                if (entry.level == level.id)
                    for (const auto& part : entry.actor.components)
                        Notify(Event::Activate, entry, part);
    }

    void World::Remove(Entry& entry) noexcept
    {
        const auto& parts = entry.actor.components;
        if (mode == Mode::Play)
            for (auto it = parts.rbegin(); it != parts.rend(); ++it)
                Notify(Event::Deactivate, entry, *it);
        for (auto it = parts.rbegin(); it != parts.rend(); ++it)
            Notify(Event::Destroy, entry, *it);
    }

    void World::Unmount(Id level)
    {
        const auto found = std::ranges::find(levels, level);
        if (found == levels.end())
            throw std::out_of_range("Level is not loaded");
        // Attachments and references stay within a level. No cross-level
        // repair is needed when all of its actors leave together.
        for (auto it = actors.rbegin(); it != actors.rend(); ++it)
            if (it->second.level == level)
                Remove(it->second);
        std::erase_if(actors, [&](const auto& pair) { return pair.second.level == level; });
        levels.erase(found);
    }

    void World::Tick(float seconds)
    {
        if (mode != Mode::Play || !std::isfinite(seconds) || seconds < 0)
            throw std::invalid_argument("Tick requires a play world and finite nonnegative time");
        for (auto group : {Group::Input, Group::Simulation, Group::Presentation})
            for (const auto& [id, entry] : actors)
                for (const auto& part : entry.actor.components)
                    if (part.group == group)
                        Notify(Event::Tick, entry, part, seconds);
    }

    Handle World::Find(Id actor) const
    {
        const auto it = actors.find(actor);
        return it == actors.end() ? Handle{} : it->second.handle;
    }

    bool World::Alive(Handle actor) const { return actor && Find(actor.actor) == actor; }

    const Actor& World::Read(Handle actor) const
    {
        if (!Alive(actor))
            throw std::invalid_argument("Stale actor handle or different world");
        return actors.at(actor.actor).actor;
    }

    World::Entry& World::Require(Handle handle)
    {
        Read(handle);
        return actors.at(handle.actor);
    }

    Transform World::Global(Handle actor, Id component) const
    {
        const auto& owner = Read(actor);
        Transform result;
        for (Id id = component; id;)
        {
            const auto& part = owner.Part(id);
            result = part.local * result;
            id = part.parent;
        }
        for (Id id = owner.id; id;)
        {
            const auto& node = actors.at(id).actor;
            result = node.local * result;
            id = node.parent;
        }
        return result;
    }

    bool World::Contains(Handle actor, Id component, Vec3 point) const
    {
        const auto* volume = std::get_if<Volume>(&Read(actor).Part(component).data);
        if (!volume)
            throw std::invalid_argument("Expected a box volume or trigger");
        const auto local = Global(actor, component).Inverse().Point(point);
        const auto half = volume->size * .5f;
        return volume->enabled && std::abs(local.x) <= half.x && std::abs(local.y) <= half.y
            && std::abs(local.z) <= half.z;
    }

    void World::Move(Handle actor, const Transform& local)
    {
        local.Validate();
        Require(actor).actor.local = local;
    }

    void World::Attach(Handle child, Handle parent, bool keepGlobal)
    {
        auto& entry = Require(child);
        if (parent != Handle{} && Require(parent).level != entry.level)
            throw std::invalid_argument("Cross-level parent");
        for (Id id = parent.actor; id; id = actors.at(id).actor.parent)
            if (id == child.actor)
                throw std::invalid_argument("Attachment cycle");
        if (keepGlobal)
        {
            const auto world = Global(child);
            Move(child, parent ? Global(parent).Inverse() * world : world);
        }
        entry.actor.parent = parent.actor;
    }

    void World::Link(Handle actor, Handle target)
    {
        auto& entry = Require(actor);
        if (target != Handle{} && Require(target).level != entry.level)
            throw std::invalid_argument("Cross-level target");
        entry.actor.target = target.actor;
    }

    Handle World::Target(Handle actor) const { return Find(Read(actor).target); }

    void World::Destroy(Handle actor)
    {
        auto& victim = Require(actor);
        for (auto& [id, entry] : actors)
        {
            if (entry.actor.target == actor.actor)
                entry.actor.target = 0;
            if (entry.actor.parent == actor.actor)
                Attach(entry.handle, {}, true);
        }
        Remove(victim);
        actors.erase(actor.actor);
    }

    Reflect::Object& World::Object(Handle actor, Id component)
    {
        auto& parts = Require(actor).actor.components;
        const auto it = std::ranges::find(parts, component, &Component::id);
        if (it == parts.end() || !std::holds_alternative<Reflect::Object>(it->data))
            throw std::invalid_argument("Expected reflected component");
        return std::get<Reflect::Object>(it->data);
    }

    std::vector<Handle> World::Actors() const
    {
        std::vector<Handle> result;
        result.reserve(actors.size());
        for (const auto& pair : actors)
            result.push_back(pair.second.handle);
        return result;
    }

    World& GameInstance::StartPlay(std::unique_ptr<Service> service)
    {
        if (play)
            throw std::logic_error("Play session already active");
        auto session = std::make_unique<World>(Mode::Play);
        if (service)
            session->AddService(std::move(service));
        for (Id level : editor.levels)
        {
            CookedLevel copy{level, {}};
            for (const auto& [id, entry] : editor.actors)
                if (entry.level == level)
                    copy.actors.push_back(entry.actor);
            session->Mount(copy);
        }
        play = std::move(session);
        return *play;
    }

    GameInstance& Engine::NewGame()
    {
        games.push_back(std::make_unique<GameInstance>());
        return *games.back();
    }

    void Engine::Close(GameInstance& game)
    {
        const auto it = std::ranges::find_if(games, [&](const auto& current) { return current.get() == &game; });
        if (it == games.end())
            throw std::invalid_argument("Unknown game instance");
        games.erase(it);
    }
}
