#include <GraphRuntime/Program.h>
#include <GraphRuntime/ActorEvents.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>

namespace Ace::Graph
{
    namespace
    {
        void Require(bool ok, const std::string& reason)
        {
            if (!ok)
                throw std::invalid_argument(reason);
        }
    }

    Error::Error(Id asset, Key location, const std::string& reason, Id actor)
        : std::runtime_error("AceGraph " + std::to_string(asset)
            + (actor ? ", actor " + std::to_string(actor) : std::string{})
            + ", node " + std::to_string(location) + " - " + reason), node(location) {}

    Pin TypeOf(const Value& value)
    {
        if (std::holds_alternative<bool>(value)) return Pin::Bool;
        if (std::holds_alternative<int>(value)) return Pin::Int;
        if (std::holds_alternative<float>(value)) return Pin::Float;
        if (std::holds_alternative<std::string>(value)) return Pin::Text;
        throw std::invalid_argument("Object and asset values require a native binding");
    }

    Value Default(Pin pin)
    {
        switch (pin)
        {
        case Pin::Bool: return false;
        case Pin::Int: return 0;
        case Pin::Float: return 0.f;
        case Pin::Text: return std::string{};
        default: throw std::invalid_argument("Invalid data pin");
        }
    }

    std::string_view Name(Pin pin)
    {
        switch (pin)
        {
        case Pin::None: return "exec";
        case Pin::Bool: return "bool";
        case Pin::Int: return "int";
        case Pin::Float: return "float";
        case Pin::Text: return "text";
        default: throw std::invalid_argument("Unknown pin type");
        }
    }

    void CheckValue(const Value& value)
    {
        TypeOf(value);
        if (auto* text = std::get_if<std::string>(&value))
            Require(text->size() <= MaxString, "Graph text too long");
        if (auto* number = std::get_if<float>(&value))
            Require(std::isfinite(*number), "Expected a finite float");
    }

    Pin Operation::Input() const
    {
        switch (op)
        {
        case Op::Branch: return Pin::Bool;
        case Op::Repeat: return Pin::Int;
        case Op::Write:
        case Op::Call:
        case Op::Invoke:
        case Op::Emit:
        case Op::Send:
        case Op::Store: return pin;
        default: return Pin::None;
        }
    }

    Pin Operation::Output() const
    {
        return Pure() || Entry() ? pin : Pin::None;
    }

    bool Operation::Pure() const { return op == Op::Read || op == Op::Load || op == Op::Literal; }

    const Reflect::Type& Describe(const Scene::Map& scene, Id asset, const Target& target)
    {
        const auto prefab = target.actor ? scene.At(target.actor).prefab : asset;
        const auto& parts = scene.library.at(prefab).components;
        const auto found = std::ranges::find(parts, target.component, &Scene::Component::id);
        Require(found != parts.end(), "Missing component " + std::to_string(target.component));
        const auto* object = std::get_if<Reflect::Object>(&found->data);
        Require(object && object->Describe().kind == Reflect::Kind::Component
            && object->Describe().id == target.type, "Component type changed");
        return object->Describe();
    }

    void CheckMember(const Reflect::Type& type, const Operation& action)
    {
        const auto& target = action.target;
        Require(type.id == target.type && type.kind == Reflect::Kind::Component, "Wrong native component");
        if (action.op == Op::Write || action.op == Op::Read)
        {
            for (const auto& member : type.properties)
                if (member.info.id == target.member)
                {
                    Require(member.info.script, "Property is private to native code");
                    Require(TypeOf(member.initial) == action.pin, "Property pin type changed");
                    return;
                }
            throw std::invalid_argument("Missing field " + std::to_string(target.member));
        }
        Require(action.op == Op::Event || action.op == Op::Call, "Invalid native operation");
        Require(action.op != Op::Event || !target.actor, "Event must belong to this prefab");
        for (const auto& method : type.functions)
            if (method.info.id == target.member)
            {
                Require(method.info.script && method.info.event == (action.op == Op::Event),
                    "Native action is private or has the wrong direction");
                const auto typePin = method.parameter ? TypeOf(*method.parameter) : Pin::None;
                Require(typePin == action.pin, "Function signature changed");
                return;
            }
        throw std::invalid_argument("Missing method " + std::to_string(target.member));
    }

    const Instruction& Program::At(Key address) const
    {
        Require(address && address <= code.size(), "Invalid instruction address " + std::to_string(address));
        return code[address - 1];
    }

    Value Program::Argument(Key variable, const std::string& text, Id actor) const
    {
        if (!variables.contains(variable) || !variables.at(variable).exposed)
            throw Error(asset, 0, "Missing or private variable " + std::to_string(variable), actor);
        try
        {
            auto value = Reflect::Parse(variables.at(variable).initial, text);
            CheckValue(value);
            return value;
        }
        catch (const std::exception& e) { throw Error(asset, 0, e.what(), actor); }
    }

    Key Program::Receiver(const Operation& message) const
    {
        const auto& name = std::get<std::string>(message.literal);
        for (Key address = 1; address <= code.size(); ++address)
        {
            const auto& entry = At(address).action;
            if (entry.op == Op::Receive && entry.pin == message.pin && std::get<std::string>(entry.literal) == name)
                return address;
        }
        return 0;
    }

    void ValidateInterfaces(const Scene::Map& scene, const std::map<Id, Program>& programs)
    {
        // A shared class can be authored with no target. A level can connect
        // any implementation of the named, typed receiver on each placement.
        for (const auto& owner : scene.level.placements)
        {
            if (!owner.target || !programs.contains(owner.prefab))
                continue;
            for (const auto& step : programs.at(owner.prefab).code)
            {
                if (step.action.op != Op::Send)
                    continue;
                const auto receiver = programs.find(scene.At(owner.target).prefab);
                if (receiver == programs.end() || !receiver->second.Receiver(step.action))
                    throw Error(owner.prefab, step.node, "Target #" + std::to_string(owner.target)
                        + " needs Receive " + std::get<std::string>(step.action.literal) + " ("
                        + std::string(Name(step.action.pin)) + ")", owner.id);
            }
        }
    }

    void Program::Validate(const Scene::Map& scene) const
    {
        Key location{};
        try
        {
            Require(asset && scene.library.contains(asset), "Missing visual class");
            Require(!code.empty() && code.size() <= MaxNodes && variables.size() <= MaxVariables,
                "Empty or oversized program");
            for (const auto& [key, variable] : variables)
            {
                Require(key, "Invalid variable ID");
                CheckValue(variable.initial);
            }
            std::set<Key> ids;
            std::set<std::pair<Id, Reflect::Id>> events;
            std::set<std::string> receivers;
            for (const auto& step : code)
            {
                location = step.node;
                Require(location && ids.insert(location).second, "Invalid or duplicate node");
                const auto& a = step.action;
                Require(a.op <= Op::Send && a.pin <= Pin::Text, "Invalid opcode or pin");
                if (a.Native())
                    CheckMember(Describe(scene, asset, a.target), a);
                if (a.Interface())
                {
                    const auto* name = std::get_if<std::string>(&a.literal);
                    Require(name && !name->empty() && name->size() <= 64 && name->front() != ' ' && name->back() != ' '
                        && std::ranges::none_of(*name, [](unsigned char ch) { return ch < 32; }),
                        "Give the interface a name of 1 to 64 characters");
                    if (a.op == Op::Receive)
                        Require(receivers.insert(*name).second, "Duplicate interface receiver " + *name);
                }
                if (a.op == Op::Event)
                    Require(events.emplace(a.target.component, a.target.member).second, "Duplicate event handler");
                if (a.op == Op::Literal)
                {
                    CheckValue(a.literal);
                    Require(TypeOf(a.literal) == a.pin, "Literal pin mismatch");
                }
                if (a.op == Op::Load || a.op == Op::Store)
                {
                    Require(variables.contains(a.symbol), "Missing variable " + std::to_string(a.symbol));
                    Require(TypeOf(variables.at(a.symbol).initial) == a.pin, "Variable type changed");
                }
                if (a.ReferencesEntry())
                {
                    const auto& target = At(a.symbol).action;
                    if (a.op == Op::Invoke)
                        Require(target.op == Op::Function, "Expected a function entry");
                    else
                        Require(target.op == Op::CustomEvent, "Expected a custom event entry");
                    Require(a.pin == target.pin, "Caller and entry have different argument types");
                }
                const auto expected = a.Input();
                if (expected == Pin::None)
                    Require(!step.input, "Unexpected input");
                else
                {
                    Require(step.input, "Missing " + std::string(Name(expected)) + " input");
                    const auto actual = At(step.input).action.Output();
                    Require(actual == expected, "Expected " + std::string(Name(expected))
                        + " input, received " + std::string(Name(actual)));
                }
                if (a.Pure() || a.op == Op::Return)
                    Require(!step.next && !step.other, "Node has no execution output");
                if (!a.Split())
                    Require(!step.other, "Unexpected alternate path");
                else
                    Require(step.next && step.other, "Connect both execution paths");
                if (a.Entry())
                    Require(step.next, "Empty event or function");
                for (auto dest : {step.next, step.other})
                    if (dest)
                        Require(!At(dest).action.Pure() && !At(dest).action.Entry(), "Invalid execution destination");
            }
            location = 0;
            Require(!events.empty() || !receivers.empty(), "Add a native event or an interface receiver");
            // A join may have more than one predecessor. Track the event
            // supplying the payload so a shared path cannot read another
            // entry's data. Functions receive a private argument per call.
            std::set<Key> visiting;
            std::set<std::tuple<Key, Key, bool>> checked;
            std::set<Key> reached;
            const auto visit = [&](auto&& recurse, Key at, Key entry, bool construction) -> void {
                if (!at)
                    return;
                const auto& step = At(at);
                location = step.node;
                Require(!visiting.contains(at), "Execution cycle. Use Repeat for a bounded loop");
                if (checked.contains({at, entry, construction}))
                    return;
                if (construction)
                {
                    // A preview runs on a private copy. Never dispatch arbitrary
                    // project callbacks (including through a shared function).
                    const auto& a = step.action;
                    Require(!a.target.actor, "Construction can only access Self");
                    Require(a.op != Op::Emit && a.op != Op::Send, "Construction cannot queue a play event");
                    Require(a.op != Op::Call || (a.target.type == ActorEvents::Type && a.target.member == ActorEvents::Toggle),
                        "Construction cannot call project code. Set a Self property instead");
                    if (step.input)
                    {
                        location = At(step.input).node;
                        Require(!At(step.input).action.target.actor, "Construction can only read Self");
                        location = step.node;
                    }
                }
                reached.insert(at);
                visiting.insert(at);
                if (step.input && At(step.input).action.Entry())
                    Require(entry == step.input, "Entry argument used outside its handler");
                if (step.action.ReferencesEntry())
                    recurse(recurse, step.action.symbol, step.action.symbol, construction);
                recurse(recurse, step.next, entry, construction);
                recurse(recurse, step.other, entry, construction);
                visiting.erase(at);
                checked.emplace(at, entry, construction);
            };
            for (Key i = 1; i <= code.size(); ++i)
            {
                const auto& a = At(i).action;
                if (a.Entry())
                    visit(visit, i, i, a.op == Op::Event && a.target.type == ActorEvents::Type
                        && a.target.member == ActorEvents::Construct);
            }
            for (Key i = 1; i <= code.size(); ++i)
            {
                location = At(i).node;
                Require(At(i).action.Pure() || reached.contains(i), "Unconnected execution node");
            }
        }
        catch (const std::exception& e)
        {
            throw Error(asset, location, e.what());
        }
    }
}
