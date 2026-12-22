#include <GraphRuntime/Session.h>
#include <GraphRuntime/ActorEvents.h>

#include <array>
#include <chrono>

namespace Ace::Graph
{
    Session::Session(Scene::World& play, const Scene::Map& cooked, Limits budget)
        : world(play), limits(budget)
    {
        if (world.Purpose() != Scene::Mode::Play)
            throw std::invalid_argument("Bind scripts to a play world");
        for (const auto& [asset, bytes] : cooked.scripts)
        {
            if (bytes.starts_with("AceGraph"))
                throw Error(asset, 0, "Launch a compiled snapshot from Ace Editor");
            auto program = Program::Decode(bytes);
            if (asset != program.asset)
                throw Error(asset, 0, "Program belongs to another prefab");
            program.Validate(cooked);
            for (const auto& step : program.code)
                if (step.action.Native() && step.action.target.actor)
                {
                    const auto id = step.action.target.actor;
                    auto handle = world.Find(id);
                    if (!world.Alive(handle))
                        throw Error(asset, step.node, "Actor unavailable", id);
                    targets.emplace(id, handle);
                }
            programs.emplace(asset, std::move(program));
        }
        ValidateInterfaces(cooked, programs);
        for (const auto& placement : cooked.level.placements)
        {
            const auto code = programs.find(placement.prefab);
            if (code == programs.end())
                continue;
            const auto owner = world.Find(placement.id);
            if (!world.Alive(owner))
                throw Error(placement.prefab, 0, "Instance unavailable", placement.id);
            Instance instance{owner, placement.prefab, {}};
            for (const auto& [key, variable] : code->second.variables)
                instance.variables.emplace(key, variable.initial);
            instances.emplace(placement.id, std::move(instance));
            for (const auto& step : code->second.code)
            {
                const auto& action = step.action;
                if (action.op == Op::Event && action.target.type == ActorEvents::Type)
                    listeners.push_back({owner, action.target.component, action.target.member});
            }
        }
        for (const auto& [pair, text] : cooked.arguments)
        {
            const auto [actor, key] = pair;
            const auto found = instances.find(actor);
            if (found == instances.end())
                throw Error(0, 0, "Variable on a missing instance", actor);
            auto& instance = found->second;
            instance.variables[key] = programs.at(instance.asset).Argument(key, text, actor);
        }
    }

    const Value& Session::Get(Id actor, Key variable) const
    {
        const auto& instance = instances.at(actor);
        if (!world.Alive(instance.owner))
            throw Error(instance.asset, 0, "Expired instance", actor);
        return instance.variables.at(variable);
    }

    bool Session::Signal(Scene::Handle actor, Id component, Reflect::Id event, std::optional<Value> data)
    {
        if (!instances.contains(actor.actor))
            return false;
        const auto& instance = instances.at(actor.actor);
        if (instance.owner != actor || !world.Alive(actor))
            throw Error(instance.asset, 0, "Expired instance", actor.actor);
        const auto& program = programs.at(instance.asset);
        for (Key address = 1; address <= program.code.size(); ++address)
        {
            const auto& step = program.At(address);
            const auto& a = step.action;
            if (a.op != Op::Event || a.target.component != component || a.target.member != event)
                continue;
            try
            {
                CheckMember(world.Object(actor, component).Describe(), a);
                if (data)
                    CheckValue(*data);
                if ((data ? TypeOf(*data) : Pin::None) != a.pin)
                    throw std::invalid_argument("Wrong event payload");
                if (pending.size() >= 1024)
                    throw std::length_error("Event queue full");
                if (!Busy())
                    emitted = 0;
                pending.push_back({actor.actor, address, std::move(data)});
                return true;
            }
            catch (const std::exception& e)
            {
                throw Error(instance.asset, step.node, e.what(), actor.actor);
            }
        }
        return false;
    }

    const Trace* Session::Debug(Id actor) const
    {
        if (actor && trace.actor == actor)
            return &trace;
        const auto it = recent.find(actor);
        return it == recent.end() ? nullptr : &it->second;
    }

    void Session::Begin()
    {
        auto message = std::move(pending.front());
        pending.pop_front();
        // The editor can revisit a recent instance without showing another
        // actor's watches. Standalone and fixed-tick sessions skip this cache.
        if (keepTraces && trace.actor && trace.actor != message.actor)
        {
            std::erase(traceOrder, trace.actor);
            traceOrder.push_back(trace.actor);
            if (traceOrder.size() > 64)
            {
                recent.erase(traceOrder.front());
                traceOrder.pop_front();
            }
            recent.insert_or_assign(trace.actor, std::move(trace));
        }
        trace = {};
        trace.actor = message.actor;
        trace.asset = instances.at(trace.actor).asset;
        payload = std::move(message.data);
        ++timing[trace.asset].events;
        active = true;
        Advance(message.entry);
    }

    void Session::Advance(Key address)
    {
        // The end of a path returns to the current function or repeat frame.
        while (!address && !frames.empty())
        {
            auto& frame = frames.back();
            if (frame.remaining)
            {
                --frame.remaining;
                address = frame.body;
            }
            else
            {
                address = frame.resume;
                if (!frame.body)
                    payload = std::move(frame.callerArgument);
                frames.pop_back();
                trace.stack.pop_back();
            }
        }
        pc = address;
        prepared = false;
        operand.reset();
        if (pc)
            Prepare();
        else
        {
            active = false;
            trace.current = 0;
            payload.reset();
        }
    }

    void Session::Prepare()
    {
        const auto& program = programs.at(trace.asset);
        const auto& step = program.At(pc);
        trace.current = step.node;
        if (step.input)
        {
            const auto& source = program.At(step.input);
            if (source.action.Pure())
            {
                trace.current = source.node;
                return;
            }
            operand = payload;
        }
        prepared = true;
    }

    Reflect::Object& Session::Object(const Operation& action)
    {
        const auto id = action.target.actor;
        auto& object = world.Object(id ? targets.at(id) : instances.at(trace.actor).owner, action.target.component);
        CheckMember(object.Describe(), action);
        return object;
    }

    void Session::Execute()
    {
        const auto& program = programs.at(trace.asset);
        const auto& step = program.At(pc);
        auto& instance = instances.at(trace.actor);
        if (!world.Alive(instance.owner))
            throw std::runtime_error("Expired script owner");
        if (!prepared)
        {
            // Pure outputs are evaluated at each use. A script can read a
            // property before and after a call without stale register values.
            const auto& a = program.At(step.input).action;
            if (a.op == Op::Read)
                operand = query ? query(trace.actor, a.target.member)
                                : Object(a).Get(a.target.member, Reflect::Access::Script);
            else if (a.op == Op::Load)
                operand = instance.variables.at(a.symbol);
            else
                operand = a.literal;
            CheckValue(*operand);
            trace.watches[trace.current] = *operand;
            prepared = true;
            trace.current = step.node;
            return;
        }

        const auto& a = step.action;
        if (operand)
            trace.watches[step.node] = *operand;
        Key next = step.next;
        const auto push = [&](Key resume, Key body, unsigned repeats) {
            if (frames.size() >= limits.depth)
                throw std::runtime_error("Call depth exceeded");
            frames.push_back({step.node, resume, body, repeats});
            trace.stack.push_back(step.node);
        };
        switch (a.op)
        {
        case Op::Event:
        case Op::CustomEvent:
        case Op::Receive:
        case Op::Function:
            if (payload)
                trace.watches[step.node] = *payload;
            break;
        case Op::Write:
            if (command)
                throw std::logic_error("Fixed-tick graphs can only submit commands");
            Object(a).Set(a.target.member, operand.value(), Reflect::Access::Script);
            break;
        case Op::Call:
            if (command)
                command(trace.actor, a.target.member, operand);
            else if (operand)
                Object(a).Call(a.target.member, std::array{*operand});
            else
                Object(a).Call(a.target.member);
            break;
        case Op::Store: instance.variables.at(a.symbol) = operand.value(); break;
        case Op::Branch: next = std::get<bool>(operand.value()) ? step.next : step.other; break;
        case Op::Repeat:
        {
            const auto count = std::get<int>(operand.value());
            if (count < 0 || static_cast<unsigned>(count) > limits.iterations)
                throw std::runtime_error("Repeat count outside budget");
            if (count)
                push(step.other, step.next, static_cast<unsigned>(count) - 1);
            else
                next = step.other;
            break;
        }
        case Op::Invoke:
            push(step.next, 0, 0);
            frames.back().callerArgument = std::move(payload);
            payload = std::move(operand);
            next = a.symbol;
            break;
        case Op::Emit:
        case Op::Send:
        {
            Id receiver = trace.actor;
            Key entry = a.symbol;
            if (a.op == Op::Send)
            {
                const auto target = world.Target(instance.owner);
                if (!target)
                    break;
                receiver = target.actor;
                const auto found = instances.find(receiver);
                if (found == instances.end() || found->second.owner != target
                    || !(entry = programs.at(found->second.asset).Receiver(a)))
                    throw std::invalid_argument("Target does not implement " + std::get<std::string>(a.literal));
            }
            // An event starts a new trace after the current handler returns.
            // Bound the entire chain, even when the queue drains between sends.
            if (emitted >= limits.emissions || pending.size() >= 1024)
                throw std::length_error("Custom event budget exceeded");
            ++emitted;
            pending.push_back({receiver, entry, std::move(operand)});
            break;
        }
        case Op::Return: break;
        default: throw std::runtime_error("Unexpected value operation on execution path");
        }
        Advance(next);
    }

    void Session::Abort(const std::string& reason)
    {
        trace.fault = Error(trace.asset, trace.current, reason, trace.actor).what();
        active = paused = false;
        frames.clear();
        pending.clear();
        payload.reset();
        operand.reset();
    }

    void Session::Tick()
    {
        using Clock = std::chrono::steady_clock;
        const auto start = command ? Clock::time_point{} : Clock::now();
        if (trace.steps >= limits.instructions)
        {
            Abort("Instruction budget exceeded");
            return;
        }
        ++trace.steps;
        trace.last = trace.current;
        trace.visited.insert(trace.last);
        try { Execute(); }
        catch (const std::exception& e) { Abort(e.what()); }
        const auto us = command ? 0. : std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        auto& profile = timing.at(trace.asset);
        ++profile.instructions;
        profile.microseconds += us;
        trace.microseconds += us;
    }

    void Session::Run(const Breakpoints& stops, Id inspected)
    {
        // Resume past the breakpoint that caused this pause exactly once.
        bool skip = paused;
        paused = false;
        while (Busy())
        {
            if (!active)
                Begin();
            if (!skip && (!inspected || trace.actor == inspected) && stops.contains({trace.asset, trace.current}))
            {
                paused = true;
                return;
            }
            skip = false;
            Tick();
        }
    }

    void Session::Step()
    {
        if (!Busy())
            return;
        if (!active)
            Begin();
        Tick();
        if (!active && !pending.empty())
            Begin();
        paused = active;
    }
}
