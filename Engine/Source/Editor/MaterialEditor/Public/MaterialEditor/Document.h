#pragma once

#include <AssetTools/Materials.h>
#include <GraphCanvas/Graph.h>

#include <deque>
#include <functional>
#include <optional>

namespace Ace::Edit::Materials
{
    namespace Source = AssetTools::Materials;
    using Source::Key, Source::Library, Source::Graph, Source::Op, Source::Value;
    using Surfaces = std::map<std::string, Source::Compiled>;

    // The destination has no source node ID. Reserve one outside the archive's key range.
    constexpr Key Surface = 65536;
    struct Port
    {
        Key node{}, socket{};
        bool output{};
        bool operator==(const Port&) const = default;
    };

    // One edit history per mesh, with a separate binding and overrides for each named slot.
    // Incomplete expressions remain editable, while Preview() retains the last valid result.
    class Document
    {
    public:
        Document(Library source, Surfaces imported, std::string slot);

        const Library& Draft() const { return current.source; }
        const Surfaces& Preview() const { return preview; }
        const std::string& Slot() const { return current.slot; }
        const Source::Instance* Binding() const;
        const Graph* Master() const;
        const std::string& Error() const { return error; }
        const std::string& ErrorGraph() const { return errorGraph; }
        Key Problem() const { return problem; }
        bool Dirty() const { return current.source != saved; }
        bool Valid() const { return error.empty(); }
        bool CanUndo() const { return !undo.empty(); }
        bool CanRedo() const { return !redo.empty(); }
        void Undo();
        void Redo();
        void Select(std::string slot);
        void Create(const std::string& name);
        void Rename(const std::string& name);
        void Bind(const std::string& name);
        void Unbind();
        void RemoveMaster(const std::string& name);
        void SetShading(Assets::Shading shading);
        void SetCutoff(std::uint32_t threshold);
        Key Add(Op op, int x, int y);
        void Remove(Key node);
        void Move(Key node, int x, int y);
        void SetValue(Key node, Value value);
        void Expose(Key node, std::string parameter);
        void Override(Key node, std::optional<Value> value);
        std::string Type(Port port) const;
        void Connect(Port first, Port second);
        void Disconnect(Port port);
        std::vector<std::pair<Port, Port>> Links() const;
        const Library& ForSave() const;
        void MarkSaved();

    private:
        struct Revision
        {
            Library source;
            std::string slot;
        } current;
        std::deque<Revision> undo, redo;
        Library saved;
        Surfaces original, preview;
        std::string error, errorGraph;
        Key problem{};
        void Evaluate();
        void Edit(const std::function<void(Library&)>& edit);
        void Change(const std::function<void(Graph&)>& edit);
        std::string Name() const;
        void CheckName(const std::string& name) const;
        GraphCanvas::Pin Pin(Port port) const;
    };

    std::string Format(const Value& value);
    Value Parse(const std::string& text, bool color);
    const char* ShadingName(Assets::Shading mode);
}
