#include <Gameplay/Timeline.h>

#include <algorithm>
#include <limits>

namespace Ace::Graph
{
    namespace
    {
        void Require(bool ok, const char* text)
        {
            if (!ok)
                throw std::invalid_argument(text);
        }

        void Check(const Channel& channel, const std::optional<Value>& data)
        {
            Require(channel.pin == (data ? TypeOf(*data) : Pin::None), "Wrong fixed-tick payload type");
            if (channel.pin == Pin::Int)
            {
                const auto n = std::get<int>(*data);
                Require(channel.minimum <= n && n <= channel.maximum, "Value outside gameplay channel range");
            }
        }

        bool Fixed(Pin pin) { return pin == Pin::None || pin == Pin::Int || pin == Pin::Bool; }

        Op Mode(Role role)
        {
            switch (role)
            {
            case Role::Event:
            case Role::Timer: return Op::Event;
            case Role::Query:
            case Role::Random: return Op::Read;
            case Role::Command:
            case Role::Arm:
            case Role::Cancel: return Op::Call;
            }
            throw std::invalid_argument("Unknown gameplay channel");
        }
    }

    Timeline::Timeline(const Scene::Map& cooked, Policy rules, std::uint64_t seed) : policy(std::move(rules))
    {
        world.Mount(cooked.Bake());
        vm = std::make_unique<Session>(world, cooked, policy.limits);
        ValidatePolicy();
        signature = Identify(cooked, seed);
        for (const auto& [id, instance] : vm->instances)
            streams.emplace(id, Sim::RandomStream(seed ^ (id * 0x9e3779b97f4a7c15ULL)));
        vm->query = [this](Id actor, Key channel) { return Read(actor, channel); };
        vm->command = [this](Id actor, Key channel, const std::optional<Value>& data) { Call(actor, channel, data); };
    }

    void Timeline::ValidatePolicy() const
    {
        Require(policy.revision && policy.type && policy.component && !policy.channels.empty()
            && policy.capacity > 0 && policy.capacity <= 65536 && policy.maxEvents > 0 && policy.maxEvents <= 1024
            && policy.limits.instructions > 0 && policy.limits.instructions <= 65536
            && policy.limits.depth <= 64 && policy.limits.iterations <= 65536, "Invalid gameplay policy");
        Require(!vm->instances.empty(), "No gameplay instances");
        for (const auto& [id, slot] : policy.channels)
        {
            Require(id && Fixed(slot.pin) && slot.minimum <= slot.maximum, "Invalid gameplay pin");
            if (slot.role == Role::Timer || slot.role == Role::Cancel)
                Require(slot.pin == Pin::None, "Timer and cancel take no argument");
            if (slot.role == Role::Arm || slot.role == Role::Cancel)
                Require(policy.channels.contains(slot.timer) && policy.channels.at(slot.timer).role == Role::Timer,
                    "Unknown timer channel");
            if (slot.role == Role::Arm)
                Require(slot.pin == Pin::Int && slot.minimum > 0, "Timers require positive tick delays");
            if (slot.role == Role::Random)
                Require(slot.pin == Pin::Int && slot.minimum >= 0, "Random channels require nonnegative integers");
            if (slot.role == Role::Query)
                Require(slot.pin != Pin::None, "Queries require a value");
        }
        for (const auto& [asset, program] : vm->programs)
        {
            for (const auto& [key, var] : program.variables)
                if (!Fixed(TypeOf(var.initial)))
                    throw Error(asset, 0, "Gameplay variables must be integers or booleans");
            for (const auto& i : program.code)
            {
                const auto& a = i.action;
                if (!Fixed(a.pin) || a.op == Op::Write || a.RequiresV2())
                    throw Error(asset, i.node, "Forbidden operation in fixed-tick graph");
                if (!a.Native())
                    continue;
                const auto entry = policy.channels.find(a.target.member);
                if (a.target.actor || a.target.type != policy.type || a.target.component != policy.component
                    || entry == policy.channels.end() || Mode(entry->second.role) != a.op || entry->second.pin != a.pin)
                    throw Error(asset, i.node, "Native member is outside the gameplay policy");
                if (entry->second.role == Role::Arm && !std::ranges::any_of(program.code, [&](const auto& node) {
                    return node.action.op == Op::Event && node.action.target.member == entry->second.timer;
                }))
                    throw Error(asset, i.node, "Timer has no handler");
            }
        }
    }

    void Timeline::Boundary() const
    {
        if (incomplete || vm->Busy())
            throw std::logic_error("Incomplete gameplay tick. Restore a completed snapshot");
    }

    Sim::Tick Timeline::Current() const { Boundary(); return tick; }
    std::size_t Timeline::Pending() const { Boundary(); return queue.size(); }
    const Value& Timeline::Get(Id actor, Key variable) const { Boundary(); return vm->Get(actor, variable); }

    Sim::Tick Timeline::Deadline(Id actor, Key timer) const
    {
        Boundary();
        for (const auto& [order, msg] : queue)
            if (order.actor == actor && order.timer && msg.event == timer)
                return order.due;
        return 0;
    }

    void Timeline::Sample(Id actor, Key channel, Value value)
    {
        Boundary();
        const auto& slot = policy.channels.at(channel);
        Require(vm->instances.contains(actor) && slot.role == Role::Query, "Unknown gameplay query");
        Check(slot, value);
        queries[{actor, channel}] = std::move(value);
    }

    Value Timeline::Read(Id actor, Key member)
    {
        const auto& slot = policy.channels.at(member);
        if (slot.role == Role::Random)
        {
            const unsigned range = static_cast<unsigned>(slot.maximum - slot.minimum) + 1u;
            return slot.minimum + int(streams.at(actor).Next() % range);
        }
        const auto sample = queries.find({actor, member});
        Require(slot.role == Role::Query && sample != queries.end(), "Missing deterministic query sample");
        return sample->second;
    }

    void Timeline::ValidateEvent(Id actor, Key event, const std::optional<Value>& data, bool timer) const
    {
        const auto& slot = policy.channels.at(event);
        Require(slot.role == (timer ? Role::Timer : Role::Event), "Invalid gameplay event source");
        Check(slot, data);
        const auto& program = vm->programs.at(vm->instances.at(actor).asset);
        Require(std::ranges::any_of(program.code, [&](const auto& i) {
            return i.action.op == Op::Event && i.action.target.member == event;
        }), "Missing gameplay event handler");
    }

    void Timeline::Schedule(Id actor, Key event, std::optional<Value> data, Sim::Tick delay, bool timer)
    {
        Require(delay && delay <= std::numeric_limits<Sim::Tick>::max() - tick, "Invalid event delay");
        Require(queue.size() < policy.capacity && sequence != std::numeric_limits<std::uint64_t>::max(),
            "Gameplay event queue full");
        ValidateEvent(actor, event, data, timer);
        queue.emplace(Order{tick + delay, timer, actor, sequence + 1}, Message{event, std::move(data)});
        ++sequence;
    }

    void Timeline::Post(Id actor, Key event, std::optional<Value> data, Sim::Tick delay)
    {
        Boundary();
        Schedule(actor, event, std::move(data), delay, false);
    }

    void Timeline::Call(Id actor, Key member, const std::optional<Value>& data)
    {
        const auto& slot = policy.channels.at(member);
        Check(slot, data);
        if (slot.role == Role::Command)
        {
            batch.commands.push_back({actor, member, data});
            return;
        }
        Require(slot.role == Role::Arm || slot.role == Role::Cancel, "Expected timer command");
        std::erase_if(queue, [&](const auto& item) {
            return item.first.timer && item.first.actor == actor && item.second.event == slot.timer;
        });
        if (slot.role == Role::Arm)
            Schedule(actor, slot.timer, {}, static_cast<Sim::Tick>(std::get<int>(*data)), true);
    }

    Dispatch Timeline::Advance()
    {
        Boundary();
        Require(tick != std::numeric_limits<Sim::Tick>::max(), "Gameplay tick overflow");
        incomplete = true;
        ++tick;
        batch = {};
        // Normal events precede deadlines at the same tick, so a departure
        // can cancel a timer on its final tick. Older work stays first.
        while (!queue.empty() && queue.begin()->first.due <= tick && batch.events < policy.maxEvents)
        {
            const auto [order, msg] = *queue.begin();
            queue.erase(queue.begin());
            const auto handle = vm->instances.at(order.actor).owner;
            if (!vm->Signal(handle, policy.component, msg.event, msg.data))
                throw std::logic_error("Missing gameplay handler");
            vm->Run();
            if (!vm->Debug().fault.empty())
                throw std::runtime_error(vm->Debug().fault);
            batch.instructions += vm->Debug().steps;
            ++batch.events;
        }
        for (const auto& [order, msg] : queue)
        {
            if (order.due > tick)
                break;
            ++batch.deferred;
        }
        incomplete = false;
        return std::move(batch);
    }
}
