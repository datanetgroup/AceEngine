#pragma once

#include <Reflection/Registry.h>
#include <World/Transform.h>

#include <cstdint>
#include <map>
#include <memory>
#include <variant>
#include <vector>

namespace Ace::Scene
{
    using Id = std::uint64_t;
    struct Handle
    {
        Id world{}, actor{}, generation{};
        bool operator==(const Handle&) const = default;
        explicit operator bool() const { return world && actor && generation; }
    };

    enum class Group { Input, Simulation, Presentation };
    enum class Event { Construct, Activate, Tick, Deactivate, Destroy };
    enum class Mode { Edit, Play };

    struct Mesh { Id asset{}; std::uint32_t color{}; };
    struct Light { std::uint32_t color{}; float intensity{}; };
    struct Camera { float verticalDegrees = 60, nearMeters = .1f, farMeters = 1000; };
    struct Volume
    {
        Vec3 size{2, 2, 2};
        bool trigger{}, enabled = true;
    };
    using Data = std::variant<Mesh, Light, Camera, Reflect::Object, Volume>;

    struct Component
    {
        Id id{}, parent{};
        Group group = Group::Presentation;
        Transform local;
        Data data;
    };

    struct Actor
    {
        Id id{}, parent{}, target{};
        Transform local;
        std::vector<Component> components;
        const Component& Part(Id component) const;
    };

    // Resolved values only. Prefab references and editable overrides live in Level.
    struct CookedLevel
    {
        Id id{};
        std::vector<Actor> actors;
        void Validate() const;
    };

    class Service
    {
    public:
        virtual ~Service() = default;
        // The component is borrowed for this callback. Do not retain it or
        // change world structure during lifecycle notifications.
        virtual void Notify(Event event, Handle owner, const Component& component, float seconds) noexcept = 0;
    };

    class World
    {
    public:
        explicit World(Mode mode);
        ~World();
        World(const World&) = delete;
        World& operator=(const World&) = delete;
        void AddService(std::unique_ptr<Service> service);
        void Mount(const CookedLevel& level);
        void Unmount(Id level);
        void Tick(float seconds);
        Handle Find(Id actor) const;
        bool Alive(Handle actor) const;
        const Actor& Read(Handle actor) const;
        Transform Global(Handle actor, Id component = 0) const;
        bool Contains(Handle actor, Id component, Vec3 point) const;
        void Move(Handle actor, const Transform& local);
        void Attach(Handle child, Handle parent, bool keepGlobal);
        void Link(Handle actor, Handle target);
        Handle Target(Handle actor) const;
        void Destroy(Handle actor);
        Reflect::Object& Object(Handle actor, Id component);
        std::vector<Handle> Actors() const;
        std::size_t Size() const { return actors.size(); }
        Mode Purpose() const { return mode; }

    private:
        friend class GameInstance;
        struct Entry { Actor actor; Id level; Handle handle; };
        Entry& Require(Handle handle);
        void Notify(Event event, const Entry& entry, const Component& component, float seconds = 0) noexcept;
        void Remove(Entry& entry) noexcept;
        const Mode mode;
        const Id token;
        Id generation{};
        std::map<Id, Entry> actors;
        std::vector<Id> levels;
        std::vector<std::unique_ptr<Service>> services;
    };

    class GameInstance
    {
    public:
        World& Editor() { return editor; }
        World& StartPlay(std::unique_ptr<Service> service = {});
        World* Playing() const { return play.get(); }
        void StopPlay() { play.reset(); }

    private:
        World editor{Mode::Edit};
        std::unique_ptr<World> play;
    };

    class Engine
    {
    public:
        Reflect::Registry& Types() { return types; }
        GameInstance& NewGame();
        void Close(GameInstance& game);

    private:
        Reflect::Registry types;
        std::vector<std::unique_ptr<GameInstance>> games;
    };
}
