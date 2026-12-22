#include <GraphEditor/Board.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void CheckBlock(const Graph::Source& block)
        {
            block.Check();
            if (block.nodes.empty())
                throw std::invalid_argument("Select nodes to save a macro");
            for (const auto& [id, node] : block.nodes)
            {
                const auto& a = node.action;
                const auto label = "Macro node " + std::to_string(id) + " - ";
                if (a.target.actor)
                    throw std::invalid_argument(label + "Use a Self component or a target interface");
                if (a.ReferencesEntry() && !block.nodes.contains(a.symbol))
                    throw std::invalid_argument(label + "Include the function or custom event in the selection");
                if ((a.op == Graph::Op::Load || a.op == Graph::Op::Store) && !block.variables.contains(a.symbol))
                    throw std::invalid_argument(label + "Missing variable");
                for (const auto link : {node.input, node.next, node.other})
                    if (link && !block.nodes.contains(link))
                        throw std::invalid_argument(label + "Dangling connection");
            }
        }

        Id ResolvePart(const Scene::Prefab& owner, const Graph::Operation& action)
        {
            Id single{};
            unsigned matches{};
            for (const auto& part : owner.components)
            {
                const auto* object = std::get_if<Reflect::Object>(&part.data);
                if (!object || object->Describe().id != action.target.type)
                    continue;
                Graph::CheckMember(object->Describe(), action);
                if (part.id == action.target.component)
                    return part.id;
                single = part.id;
                ++matches;
            }
            if (matches == 1)
                return single;
            throw std::invalid_argument("Macro needs one matching component of type "
                + std::to_string(action.target.type) + " or its original part #" + std::to_string(action.target.component));
        }
    }

    Graph::Source Board::Macro() const
    {
        Graph::Source block;
        block.nextNode = source.nextNode;
        block.nextVariable = source.nextVariable;
        for (auto key : selection)
        {
            auto node = source.nodes.at(key);
            const auto& a = node.action;
            if (a.op == Graph::Op::Load || a.op == Graph::Op::Store)
                block.variables.emplace(a.symbol, source.variables.at(a.symbol));
            // Crossing wires become unwired pins on the inserted block.
            for (auto* wire : {&node.input, &node.next, &node.other})
                if (!selection.contains(*wire))
                    *wire = 0;
            block.nodes.emplace(key, std::move(node));
        }
        CheckBlock(block);
        return block;
    }

    void Board::Expand(Document& doc, const Graph::Source& block, int x, int y)
    {
        CheckBlock(block);
        if (asset == ruleAsset)
            throw std::invalid_argument("Project macros are unavailable in fixed-tick graphs");
        const auto& owner = doc.Map().library.at(asset);
        std::set<Key> added;
        Change(doc, "Inserted graph macro", [&](auto& draft) {
            std::map<Key, Key> variables, nodes;
            std::map<Id, Id> parts;
            std::set<std::string> names;
            for (const auto& [key, variable] : draft.variables)
                names.insert(variable.name);
            for (const auto& [key, variable] : block.variables)
            {
                auto name = variable.name;
                for (unsigned suffix = 2; !names.insert(name).second; ++suffix)
                    name = variable.name.substr(0, 120) + " " + std::to_string(suffix);
                variables.emplace(key, draft.Declare(name, variable.data.initial, variable.data.exposed));
            }
            int left = 100000, top = 100000, right = -100000, bottom = -100000;
            for (const auto& [key, node] : block.nodes)
            {
                left = std::min(left, node.x);
                top = std::min(top, node.y);
                right = std::max(right, node.x);
                bottom = std::max(bottom, node.y);
            }
            const auto offsetX = x - (left + right) / 2;
            const auto offsetY = y - (top + bottom) / 2;
            for (const auto& [key, node] : block.nodes)
            {
                auto action = node.action;
                if (action.Native())
                {
                    const auto id = ResolvePart(owner, action);
                    const auto [it, fresh] = parts.emplace(id, action.target.component);
                    if (!fresh && it->second != action.target.component)
                        throw std::invalid_argument("Macro needs separate components for its bindings");
                    action.target.component = id;
                }
                if (action.op == Graph::Op::Load || action.op == Graph::Op::Store)
                    action.symbol = variables.at(action.symbol);
                const auto next = draft.Add(action, node.x + offsetX, node.y + offsetY);
                draft.nodes.at(next).note = node.note;
                added.insert(next);
                nodes.emplace(key, next);
            }
            const auto remap = [&](Key key) { return key ? nodes.at(key) : Key{}; };
            for (const auto& [key, node] : block.nodes)
            {
                auto& out = draft.nodes.at(nodes.at(key));
                out.input = remap(node.input);
                out.next = remap(node.next);
                out.other = remap(node.other);
                if (out.action.ReferencesEntry())
                    out.action.symbol = remap(node.action.symbol);
            }
        });
        selection = std::move(added);
    }
}
