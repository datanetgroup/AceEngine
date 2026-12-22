#pragma once

#include <GraphRuntime/Program.h>

#include <deque>
#include <functional>
#include <set>

namespace Ace::Graph
{
    using Breakpoints = std::set<std::pair<Id, Key>>;

    struct Limits
    {
        unsigned instructions = 4096;
        unsigned depth = 32;
        unsigned iterations = 1024;
        unsigned emissions = 1024;
    };

    struct Trace
    {
        Id asset{}, actor{};
        Key current{}, last{};
        unsigned steps{};
        double microseconds{};
        std::vector<Key> stack;
        std::set<Key> visited;
        std::map<Key, Value> watches;
        std::string fault;
    };

    struct Profile
    {
        std::uint64_t events{}, instructions{};
        double microseconds{};
    };

    // Session belongs to one play world. The caller owns the world and
    // destroys the session first. All stored object bindings are handles.
    class Session
    {
    public:
        Session(Scene::World& world, const Scene::Map& cooked, Limits limits = {});
        // Hosts enqueue events, then call Run with the active debugger's breakpoints.
        // A preview owns a fresh copy. Only its construction handlers run.
        static std::unique_ptr<Scene::World> BuildPreview(const Scene::Map& cooked);
        void BeginPlay();
        void Activate(const std::set<Id>& selection);
        void Timers(double seconds);
        bool Signal(Scene::Handle actor, Id component, Reflect::Id event, std::optional<Value> data = {});
        void Run(const Breakpoints& stops = {}, Id inspected = 0);
        void Step();
        bool Paused() const { return paused; }
        bool Busy() const { return active || !pending.empty(); }
        const Trace& Debug() const { return trace; }
        void KeepTraces() { keepTraces = true; }
        const Trace* Debug(Id actor) const;
        const std::map<Id, Profile>& Profiles() const { return timing; }
        const Value& Get(Id actor, Key variable) const;
        std::size_t Size() const { return instances.size(); }

    private:
        struct Instance
        {
            Scene::Handle owner;
            Id asset{};
            std::map<Key, Value> variables;
        };
        struct Frame
        {
            Key node, resume, body;
            unsigned remaining;
            std::optional<Value> callerArgument{};
        };
        struct Listener
        {
            Scene::Handle owner;
            Id component{};
            Reflect::Id event{};
            double elapsed{};
        };
        struct Message
        {
            Id actor{};
            Key entry{};
            std::optional<Value> data;
        };

        // Only the fixed-tick host may replace native calls. Its allowlist
        // is verified before dispatch, and it owns this session exclusively.
        friend class Timeline;
        std::function<Value(Id, Key)> query;
        std::function<void(Id, Key, const std::optional<Value>&)> command;
        Scene::World& world;
        Limits limits;
        std::map<Id, Program> programs;
        std::map<Id, Instance> instances;
        std::map<Id, Scene::Handle> targets;
        std::map<Id, Profile> timing;
        std::vector<Listener> listeners;
        bool started{};
        void Broadcast(Reflect::Id event);
        std::vector<Frame> frames;
        std::deque<Message> pending;
        unsigned emitted{};
        Trace trace;
        bool keepTraces{};
        std::map<Id, Trace> recent;
        std::deque<Id> traceOrder;
        bool active{}, paused{}, prepared{};
        Key pc{};
        std::optional<Value> payload, operand;

        void Begin();
        void Advance(Key address);
        void Prepare();
        void Execute();
        void Tick();
        void Abort(const std::string& reason);
        Reflect::Object& Object(const Operation& action);
    };
}
