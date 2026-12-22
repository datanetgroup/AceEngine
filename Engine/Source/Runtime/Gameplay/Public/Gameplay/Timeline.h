#pragma once

#include <GraphRuntime/Session.h>
#include <Simulation/Simulation.h>

#include <memory>
#include <string_view>

namespace Ace::Graph
{
    // A native policy explicitly assigns a meaning to each reflected member.
    // Direct native calls and arbitrary object reads are never executed here.
    enum class Role { Event, Query, Random, Arm, Cancel, Timer, Command };

    struct Channel
    {
        Role role;
        Pin pin = Pin::None;
        int minimum{}, maximum{};
        Key timer{}; // Timer event ID for Arm and Cancel
    };

    struct Policy
    {
        Key revision{}, type{};
        Id component{};
        std::map<Key, Channel> channels;
        Limits limits{512, 16, 128};
        unsigned maxEvents = 32;
        unsigned capacity = 1024;
    };

    struct Request
    {
        Id actor{};
        Key member{};
        std::optional<Value> value;
    };

    struct Dispatch
    {
        std::vector<Request> commands;
        unsigned events{}, instructions{}, deferred{};
    };

    // Gameplay can only be saved between ticks. An event completes entirely
    // or faults. A dispatch cap defers whole events in their original order.
    class Timeline
    {
    public:
        Timeline(const Scene::Map& cooked, Policy policy, std::uint64_t seed);
        Timeline(const Timeline&) = delete;
        Timeline& operator=(const Timeline&) = delete;

        void Sample(Id actor, Key channel, Value value);
        void Post(Id actor, Key event, std::optional<Value> data = {}, Sim::Tick delay = 1);
        [[nodiscard]] Dispatch Advance();
        Sim::Tick Current() const;
        Sim::Tick Deadline(Id actor, Key timer) const;
        std::size_t Pending() const;
        std::size_t Instances() const { return vm->Size(); }
        const Value& Get(Id actor, Key variable) const;
        std::uint64_t Signature() const { return signature; }
        std::uint64_t Hash() const;
        std::string Snapshot() const;
        static std::unique_ptr<Timeline> Resume(const Scene::Map& cooked, Policy policy, std::uint64_t seed,
                                                std::string_view data);

    private:
        struct Order
        {
            Sim::Tick due;
            bool timer;
            Id actor;
            std::uint64_t serial;
            auto operator<=>(const Order&) const = default;
        };
        struct Message
        {
            Key event;
            std::optional<Value> data;
        };

        Policy policy;
        Scene::World world{Scene::Mode::Play};
        std::unique_ptr<Session> vm;
        std::uint64_t signature{}, sequence{};
        Sim::Tick tick{};
        bool incomplete{};
        std::map<Id, Sim::RandomStream> streams;
        std::map<std::pair<Id, Key>, Value> queries;
        std::map<Order, Message> queue;
        Dispatch batch;

        void Boundary() const;
        void ValidatePolicy() const;
        void ValidateEvent(Id actor, Key event, const std::optional<Value>& data, bool timer) const;
        void Schedule(Id actor, Key event, std::optional<Value> data, Sim::Tick delay, bool timer);
        Value Read(Id actor, Key member);
        void Call(Id actor, Key member, const std::optional<Value>& data);
        void Restore(std::string_view data);
        std::uint64_t Identify(const Scene::Map& cooked, std::uint64_t seed) const;
    };
}
