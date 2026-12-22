#pragma once

#include <LevelEditor/Document.h>

namespace Ace::Edit
{
    using Graph::Key;

    enum class Socket { In, Next, Other, Input, Output };
    struct Port
    {
        Key node;
        Socket socket;
    };

    // The document owns the history. Board only caches the active, decoded
    // asset and editor-local state. Selection and breakpoints use source IDs.
    class Board
    {
    public:
        Id actor{}, asset{};
        Graph::Source source;
        std::vector<Graph::Choice> palette;
        std::set<Key> selection;
        Graph::Breakpoints stops;
        Id ruleAsset{};
        std::function<void(const std::string&)> checkRule;
        std::string message;
        Key problem{};
        bool compiled{};

        void Open(const Document& doc, Id owner);
        void Sync(const Document& doc);
        bool Compile(const Document& doc);
        void Change(Document& doc, std::string label, const std::function<void(Graph::Source&)>& edit);
        void Migrate(Document& doc);
        void Connect(Document& doc, Port a, Port b);
        void Disconnect(Document& doc, Port socket);
        Key Add(Document& doc, const Graph::Operation& action, int x, int y);
        void Move(Document& doc, int dx, int dy);
        void Copy();
        void Paste(Document& doc);
        Graph::Source Macro() const;
        void Expand(Document& doc, const Graph::Source& block, int x, int y);
        void Remove(Document& doc);
        void Break(Key key);
        std::string Label(const Scene::Map& scene, Key key) const;
        bool HasClipboard() const { return !clipboard.empty(); }
        bool Wired(Port socket) const;

    private:
        Id revision{}, clipboardAsset{};
        std::map<Key, Graph::Node> clipboard;
    };
}
