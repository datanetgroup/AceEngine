#include <GraphCompiler/Source.h>

#include <algorithm>

namespace Ace::Graph
{
    namespace
    {
        std::string Label(const auto& info)
        {
            return info.display.empty() ? info.name : info.display;
        }

        bool Supported(const Value& value)
        {
            return !std::holds_alternative<Reflect::ObjectRef>(value) && !std::holds_alternative<Reflect::AssetRef>(value);
        }

        std::string EntryName(const Source& source, const Operation& caller)
        {
            const auto& node = source.nodes.at(caller.symbol);
            const auto expected = caller.op == Op::Invoke ? Op::Function : Op::CustomEvent;
            if (node.action.op != expected || node.action.pin != caller.pin)
                throw std::invalid_argument("Missing entry or changed argument type");
            const auto prefix = expected == Op::Function ? "Function " : "Event ";
            return node.note.empty() ? prefix + std::to_string(caller.symbol) : node.note;
        }
    }

    std::string Title(const Source& source, const Scene::Map& scene, Id asset, const Operation& action)
    {
        if (action.Native())
        {
            const auto& type = Describe(scene, asset, action.target);
            CheckMember(type, action);
            for (const auto& member : type.properties)
                if (member.info.id == action.target.member)
                    return (action.op == Op::Read ? "Get " : "Set ") + Label(member.info);
            for (const auto& method : type.functions)
                if (method.info.id == action.target.member)
                    return Label(method.info);
        }
        switch (action.op)
        {
        case Op::Literal: return "Literal " + std::string(Name(action.pin));
        case Op::Load: return "Get " + source.variables.at(action.symbol).name;
        case Op::Store: return "Set " + source.variables.at(action.symbol).name;
        case Op::Branch: return "Branch";
        case Op::Repeat: return "Repeat";
        case Op::Function:
        case Op::CustomEvent:
        {
            std::string title = action.op == Op::Function ? "Function" : "Custom event";
            if (action.pin != Pin::None)
                title += " (" + std::string(Name(action.pin)) + ")";
            return title;
        }
        case Op::Invoke: return "Run " + EntryName(source, action);
        case Op::Emit: return "Emit " + EntryName(source, action);
        case Op::Send:
        case Op::Receive:
        {
            std::string title = action.op == Op::Send ? "Send to target" : "Receive";
            if (action.pin != Pin::None)
                title += " (" + std::string(Name(action.pin)) + ")";
            return title;
        }
        case Op::Return: return "Return";
        default: throw std::invalid_argument("Unknown node");
        }
    }

    std::vector<Choice> Palette(const Source& source, const Scene::Map& scene, Id asset)
    {
        std::vector<Choice> choices;
        const auto add = [&](Operation a, const std::string& group) {
            choices.push_back({a, Title(source, scene, asset, a), group});
        };
        const auto inspect = [&](Id actor, Id prefab) {
            for (const auto& component : scene.library.at(prefab).components)
            {
                const auto* object = std::get_if<Reflect::Object>(&component.data);
                if (!object || object->Describe().kind != Reflect::Kind::Component)
                    continue;
                const auto& type = object->Describe();
                const auto group = (actor ? scene.Name(actor) : std::string("Self")) + " / " + Label(type)
                    + " #" + std::to_string(component.id);
                for (const auto& method : type.functions)
                {
                    if (!method.info.script || (actor && method.info.event)
                        || (method.parameter && !Supported(*method.parameter)))
                        continue;
                    const auto pin = method.parameter ? TypeOf(*method.parameter) : Pin::None;
                    const auto op = method.info.event ? Op::Event : Op::Call;
                    add({op, pin, {actor, component.id, type.id, method.info.id}}, group);
                }
                for (const auto& field : type.properties)
                {
                    if (!field.info.script || !Supported(field.initial))
                        continue;
                    for (auto op : {Op::Read, Op::Write})
                        add({op, TypeOf(field.initial), {actor, component.id, type.id, field.info.id}}, group);
                }
            }
        };
        inspect(0, asset);
        for (auto op : {Op::Branch, Op::Repeat, Op::Function, Op::Return})
            add({op}, "Flow");
        for (const auto& [id, node] : source.nodes)
            if (node.action.op == Op::Function)
                add({Op::Invoke, node.action.pin, {}, id}, "Functions");
            else if (node.action.op == Op::CustomEvent)
                add({Op::Emit, node.action.pin, {}, id}, "Events");
        add({Op::CustomEvent}, "Events");
        for (auto pin : {Pin::None, Pin::Bool, Pin::Int, Pin::Float, Pin::Text})
            for (auto op : {Op::Send, Op::Receive})
                add({op, pin, {}, 0, std::string("Message")}, "Interfaces");
        for (auto pin : {Pin::Bool, Pin::Int, Pin::Float, Pin::Text})
        {
            add({Op::Function, pin}, "Functions");
            add({Op::CustomEvent, pin}, "Events");
        }
        for (const auto& [id, decl] : source.variables)
            for (auto op : {Op::Load, Op::Store})
                add({op, TypeOf(decl.data.initial), {}, id}, "Variables");
        for (auto pin : {Pin::Bool, Pin::Int, Pin::Float, Pin::Text})
            add({Op::Literal, pin, {}, 0, Default(pin)}, "Values");
        for (const auto& item : scene.level.placements)
            inspect(item.id, item.prefab);
        return choices;
    }

    unsigned Migrate(Source& source, const Scene::Map& scene, Id asset)
    {
        unsigned count{};
        for (auto& [id, node] : source.nodes)
        {
            auto& op = node.action;
            if ((op.op != Op::Read && op.op != Op::Write) || !op.target.member)
                continue;
            try
            {
                const auto& type = Describe(scene, asset, op.target);
                for (const auto& field : type.properties)
                    if (field.info.previous == op.target.member && field.info.script
                        && Supported(field.initial) && TypeOf(field.initial) == op.pin)
                    {
                        op.target.member = field.info.id;
                        ++count;
                        break;
                    }
            }
            catch (const std::exception&)
            {
                // Keep broken references intact for repair in the editor.
            }
        }
        return count;
    }

    Program Compile(const Source& source, const Scene::Map& scene, Id asset)
    {
        source.Check();
        Program p;
        p.asset = asset;
        for (const auto& [key, variable] : source.variables)
            p.variables.emplace(key, variable.data);
        std::map<Key, Key> addresses;
        for (const auto& [id, node] : source.nodes)
            addresses.emplace(id, static_cast<Key>(addresses.size() + 1));
        for (const auto& [id, node] : source.nodes)
        {
            const auto address = [&](Key ref) -> Key {
                if (!ref)
                    return 0;
                if (!addresses.contains(ref))
                    throw Error(asset, id, "Missing node " + std::to_string(ref));
                return addresses.at(ref);
            };
            auto op = node.action;
            if (op.ReferencesEntry())
                op.symbol = address(op.symbol);
            p.code.push_back({id, std::move(op), address(node.input), address(node.next), address(node.other)});
        }
        p.Validate(scene);
        return p;
    }

    Scene::Map Cook(const Scene::Map& scene)
    {
        scene.Bake();
        auto result = scene;
        result.outliner.clear();
        result.classes.clear();
        std::map<Id, Program> programs;
        for (auto& [asset, script] : result.scripts)
        {
            try
            {
                const auto source = Source::Decode(script);
                auto program = Compile(source, scene, asset);
                script = program.Encode();
                programs.emplace(asset, std::move(program));
            }
            catch (const Error&) { throw; }
            catch (const std::exception& e) { throw Error(asset, 0, e.what()); }
        }
        ValidateInterfaces(scene, programs);
        // Validate exposed overrides and native bindings before handing the
        // snapshot to a game. The editor world remains untouched.
        for (const auto& [key, text] : scene.arguments)
            programs.at(scene.At(key.first).prefab).Argument(key.second, text, key.first);
        return result;
    }
}
