#include <GraphEditor/Board.h>

#include <algorithm>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool ok, const char* message)
        {
            if (!ok)
                throw std::invalid_argument(message);
        }
    }

    void Board::Open(const Document& doc, Id owner)
    {
        const auto prefab = doc.Map().At(owner).prefab;
        if (prefab != asset)
            selection.clear();
        actor = owner;
        asset = prefab;
        revision = 0;
        Sync(doc);
    }

    void Board::Sync(const Document& doc)
    {
        if (revision == doc.Revision() || !actor)
            return;
        asset = doc.Map().At(actor).prefab;
        source = doc.Script(asset);
        palette = Graph::Palette(source, doc.Map(), asset);
        std::erase_if(selection, [&](Key key) { return !source.nodes.contains(key); });
        revision = doc.Revision();
        Compile(doc);
    }

    bool Board::Compile(const Document& doc)
    {
        problem = 0;
        compiled = false;
        if (source.nodes.empty())
        {
            message = "Add an event from the node palette";
            return false;
        }
        try
        {
            const auto code = Graph::Compile(source, doc.Map(), asset);
            const auto bytes = code.Encode();
            if (asset == ruleAsset && checkRule)
                checkRule(bytes);
            compiled = true;
            message = std::to_string(code.code.size()) + " instructions    /    "
                + std::to_string(bytes.size()) + " bytes";
        }
        catch (const Graph::Error& e)
        {
            problem = e.node;
            message = e.what();
        }
        catch (const std::exception& e) { message = e.what(); }
        return compiled;
    }

    void Board::Change(Document& doc, std::string label, const std::function<void(Graph::Source&)>& edit)
    {
        Sync(doc);
        auto copy = source;
        edit(copy);
        doc.Script(asset, copy, std::move(label));
        Sync(doc);
    }

    void Board::Migrate(Document& doc)
    {
        Change(doc, "Updated renamed fields", [&](Graph::Source& draft) {
            Require(Graph::Migrate(draft, doc.Map(), asset) != 0, "No compatible field aliases found");
        });
    }

    void Board::Connect(Document& doc, Port a, Port b)
    {
        if (a.socket == Socket::Input || a.socket == Socket::In)
            std::swap(a, b);
        const auto& from = source.nodes.at(a.node).action;
        const auto& to = source.nodes.at(b.node).action;
        Require(a.node != b.node, "Connect two different nodes");
        if (a.socket == Socket::Output && b.socket == Socket::Input)
        {
            if (from.Output() == Graph::Pin::None || from.Output() != to.Input())
                throw Graph::Error(asset, b.node, "Expected " + std::string(Graph::Name(to.Input()))
                    + ", received " + std::string(Graph::Name(from.Output())));
            Change(doc, "Connected a value", [&](auto& draft) { draft.nodes.at(b.node).input = a.node; });
            return;
        }
        Require((a.socket == Socket::Next || a.socket == Socket::Other) && b.socket == Socket::In,
            "Connect execution to execution or value to value");
        Require(!from.Pure() && from.op != Graph::Op::Return && (a.socket != Socket::Other || from.Split())
            && !to.Pure() && !to.Entry(), "Missing execution pin");
        Change(doc, "Connected execution", [&](auto& draft) {
            auto& out = draft.nodes.at(a.node);
            (a.socket == Socket::Next ? out.next : out.other) = b.node;
        });
    }

    bool Board::Wired(Port socket) const
    {
        const auto& n = source.nodes.at(socket.node);
        switch (socket.socket)
        {
        case Socket::Next: return n.next != 0;
        case Socket::Other: return n.other != 0;
        case Socket::Input: return n.input != 0;
        case Socket::Output: return std::ranges::any_of(source.nodes, [&](const auto& pair) {
            return pair.second.input == socket.node;
        });
        case Socket::In: return std::ranges::any_of(source.nodes, [&](const auto& pair) {
            return pair.second.next == socket.node || pair.second.other == socket.node;
        });
        }
        return false;
    }

    void Board::Disconnect(Document& doc, Port socket)
    {
        if (!Wired(socket))
            return;
        Change(doc, "Detached pin", [&](auto& draft) {
            auto& node = draft.nodes.at(socket.node);
            if (socket.socket == Socket::Input) node.input = 0;
            if (socket.socket == Socket::Next) node.next = 0;
            if (socket.socket == Socket::Other) node.other = 0;
            for (auto& [id, n] : draft.nodes)
            {
                if (socket.socket == Socket::In)
                {
                    if (n.next == socket.node) n.next = 0;
                    if (n.other == socket.node) n.other = 0;
                }
                if (socket.socket == Socket::Output && n.input == socket.node)
                    n.input = 0;
            }
        });
    }

    Key Board::Add(Document& doc, const Graph::Operation& action, int x, int y)
    {
        Key key{};
        Change(doc, "Added graph node", [&](auto& draft) { key = draft.Add(action, x, y); });
        selection = {key};
        return key;
    }

    void Board::Move(Document& doc, int dx, int dy)
    {
        if (selection.empty() || (!dx && !dy))
            return;
        Change(doc, "Moved nodes", [&](auto& draft) {
            for (auto id : selection)
            {
                auto& node = draft.nodes.at(id);
                node.x += dx;
                node.y += dy;
            }
        });
    }

    void Board::Copy()
    {
        clipboard.clear();
        clipboardAsset = asset;
        for (auto id : selection)
            clipboard.emplace(id, source.nodes.at(id));
    }

    void Board::Paste(Document& doc)
    {
        Require(!clipboard.empty() && asset == clipboardAsset, "Copy nodes from this graph first");
        std::set<Key> added;
        Change(doc, "Pasted graph nodes", [&](auto& draft) {
            std::map<Key, Key> remap;
            for (const auto& [key, node] : clipboard)
            {
                const auto next = draft.Add(node.action, node.x + 32, node.y + 48);
                draft.nodes.at(next).note = node.note;
                remap.emplace(key, next);
                added.insert(next);
            }
            const auto translate = [&](Key from) { return remap.contains(from) ? remap.at(from) : Key{}; };
            for (const auto& [key, node] : clipboard)
            {
                auto& copy = draft.nodes.at(remap.at(key));
                copy.input = translate(node.input);
                copy.next = translate(node.next);
                copy.other = translate(node.other);
                if (copy.action.ReferencesEntry() && remap.contains(copy.action.symbol))
                    copy.action.symbol = remap.at(copy.action.symbol);
            }
        });
        selection = std::move(added);
    }

    void Board::Remove(Document& doc)
    {
        if (!selection.empty())
            Change(doc, "Removed graph nodes", [&](auto& draft) {
                for (auto id : selection)
                    draft.Remove(id);
            });
    }

    void Board::Break(Key key)
    {
        Require(source.nodes.contains(key), "Select a node");
        if (!stops.erase({asset, key}))
            stops.emplace(asset, key);
    }

    std::string Board::Label(const Scene::Map& scene, Key key) const
    {
        const auto& node = source.nodes.at(key);
        if (node.action.Interface())
            return std::get<std::string>(node.action.literal);
        if (node.action.NamedEntry())
        {
            const auto label = node.action.op == Graph::Op::Function ? "Function " : "Event ";
            return node.note.empty() ? label + std::to_string(key) : node.note;
        }
        return Graph::Title(source, scene, asset, node.action);
    }
}
