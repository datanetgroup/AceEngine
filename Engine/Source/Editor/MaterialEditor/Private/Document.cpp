#include <MaterialEditor/Document.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace Ace::Edit::Materials
{
    namespace
    {
        void Require(bool good, const std::string& reason)
        {
            if (!good)
                throw std::invalid_argument(reason);
        }

        void CheckLiteral(Op op, const Value& value)
        {
            const auto* number = std::get_if<float>(&value);
            Require(number ? op == Op::Scalar && std::isfinite(*number) :
                op == Op::Color && std::get<std::uint32_t>(value) <= 0xffffff,
                "Enter a finite scalar or a six-digit RGB color of the expected type");
        }

        bool ValidLabel(const std::string& name)
        {
            return !name.empty() && name.size() <= 64 && name.front() != ' ' && name.back() != ' ' &&
                std::ranges::all_of(name, [](unsigned char ch) { return ch >= 32 && ch < 127; });
        }
    }

    std::string Format(const Value& value)
    {
        if (const auto* number = std::get_if<float>(&value))
        {
            char buffer[64];
            const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), *number);
            Require(error == std::errc{}, "Invalid scalar");
            return {buffer, end};
        }
        std::ostringstream text;
        text << '#' << std::uppercase << std::hex << std::setw(6) << std::setfill('0') << std::get<std::uint32_t>(value);
        return text.str();
    }

    Value Parse(const std::string& text, bool color)
    {
        const auto* start = text.data();
        const auto* end = start + text.size();
        if (color)
        {
            if (text.starts_with('#'))
                ++start;
            std::uint32_t value{};
            const auto [pos, error] = std::from_chars(start, end, value, 16);
            Require(end - start == 6 && pos == end && error == std::errc{}, "Use a color such as #209C96");
            return value;
        }
        float value{};
        const auto [pos, error] = std::from_chars(start, end, value);
        Require(pos == end && error == std::errc{} && std::isfinite(value), "Enter a finite number");
        return value;
    }

    const char* ShadingName(Assets::Shading mode)
    {
        switch (mode)
        {
        case Assets::Shading::Source: return "Source";
        case Assets::Shading::Opaque: return "Opaque";
        case Assets::Shading::Masked: return "Masked";
        case Assets::Shading::Translucent: return "Translucent";
        }
        throw std::invalid_argument("Unknown shading mode");
    }

    Document::Document(Library source, Surfaces imported, std::string slot)
        : current{std::move(source), std::move(slot)}, saved(current.source), original(std::move(imported))
    {
        Require(original.contains(current.slot), "Select a material slot");
        for (const auto& pair : current.source.slots)
            Require(original.contains(pair.first), "Missing mesh slot " + pair.first);
        Evaluate();
        ForSave();
    }

    void Document::Evaluate()
    {
        error.clear();
        problem = 0;
        errorGraph.clear();
        try
        {
            auto next = original;
            for (const auto& [slot, compiled] : current.source.Compile())
                next.at(slot) = compiled;
            preview.swap(next);
        }
        catch (const Source::Error& e)
        {
            error = e.what();
            problem = e.node ? e.node : Surface;
            // Keep the diagnostic attached to the owning graph even when other slots are selected.
            for (const auto& [name, graph] : current.source.graphs)
            {
                try { graph.Compile(); }
                catch (const Source::Error&) { errorGraph = name; return; }
            }
            for (const auto& [slot, binding] : current.source.slots)
            {
                try { current.source.graphs.at(binding.graph).Compile(binding.overrides); }
                catch (const Source::Error&) { errorGraph = binding.graph; return; }
            }
        }
    }

    const Source::Instance* Document::Binding() const
    {
        const auto it = current.source.slots.find(current.slot);
        return it == current.source.slots.end() ? nullptr : &it->second;
    }

    const Graph* Document::Master() const
    {
        const auto* binding = Binding();
        return binding ? &current.source.graphs.at(binding->graph) : nullptr;
    }

    std::string Document::Name() const
    {
        Require(Binding(), "Create or assign a graph to this slot");
        return Binding()->graph;
    }

    void Document::Edit(const std::function<void(Library&)>& edit)
    {
        auto updated = current.source;
        edit(updated);
        if (updated == current.source)
            return;
        undo.push_back(std::move(current));
        if (undo.size() > 64)
            undo.pop_front();
        current = {std::move(updated), undo.back().slot};
        redo.clear();
        Evaluate();
    }

    void Document::Change(const std::function<void(Graph&)>& edit)
    {
        const auto name = Name();
        Edit([&](Library& draft) { edit(draft.graphs.at(name)); });
    }

    void Document::Undo()
    {
        if (undo.empty())
            return;
        redo.push_back(std::move(current));
        current = std::move(undo.back());
        undo.pop_back();
        Evaluate();
    }

    void Document::Redo()
    {
        if (redo.empty())
            return;
        undo.push_back(std::move(current));
        current = std::move(redo.back());
        redo.pop_back();
        Evaluate();
    }

    void Document::Select(std::string slot)
    {
        Require(original.contains(slot), "Missing mesh slot " + slot);
        current.slot = std::move(slot);
    }

    void Document::CheckName(const std::string& name) const
    {
        Require(ValidLabel(name), "Enter a material name of 1 to 64 characters");
        Require(!current.source.graphs.contains(name), "Choose a unique material name");
    }

    void Document::Create(const std::string& name)
    {
        CheckName(name);
        Require(current.source.graphs.size() < Source::MaxGraphs, "This mesh already has 32 master graphs");
        const auto& base = original.at(current.slot);
        Edit([&](Library& draft) {
            auto graph = Graph::Default(base.cutoff);
            graph.nodes.at(1).value = base.color;
            draft.graphs.emplace(name, std::move(graph));
            draft.slots[current.slot] = {name, {}};
        });
    }

    void Document::Rename(const std::string& name)
    {
        const auto before = Name();
        if (before == name)
            return;
        CheckName(name);
        Edit([&](Library& draft) {
            auto entry = draft.graphs.extract(before);
            entry.key() = name;
            draft.graphs.insert(std::move(entry));
            for (auto& pair : draft.slots)
                if (pair.second.graph == before)
                    pair.second.graph = name;
        });
    }

    void Document::Bind(const std::string& name)
    {
        Require(current.source.graphs.contains(name), "Unknown material graph");
        if (!Binding() || Binding()->graph != name)
            Edit([&](Library& draft) { draft.slots[current.slot] = {name, {}}; });
    }

    void Document::Unbind()
    {
        Edit([&](Library& draft) { draft.slots.erase(current.slot); });
    }

    void Document::RemoveMaster(const std::string& name)
    {
        for (const auto& [slot, binding] : current.source.slots)
            Require(binding.graph != name, "Material in use by " + slot);
        Edit([&](Library& draft) { draft.graphs.erase(name); });
    }

    void Document::SetShading(Assets::Shading shading)
    {
        Require(shading >= Assets::Shading::Opaque && shading <= Assets::Shading::Translucent, "Invalid shading mode");
        Change([&](Graph& graph) { graph.shading = shading; });
    }

    void Document::SetCutoff(std::uint32_t threshold)
    {
        Require(threshold && threshold <= 255, "Use a cutoff from 1 to 255");
        Change([&](Graph& graph) { graph.cutoff = threshold; });
    }

    Key Document::Add(Op op, int x, int y)
    {
        Key id = 1;
        Change([&](Graph& graph) {
            Require(graph.nodes.size() < Source::MaxNodes, "Use at most 64 material nodes");
            Source::Inputs(op);
            while (graph.nodes.contains(id))
                ++id;
            graph.nodes[id] = {op, op == Op::Color ? Value{0xffffffu} : Value{0.f}, {}, {},
                std::clamp(x, -4096, 4096), std::clamp(y, -4096, 4096)};
        });
        return id;
    }

    void Document::Remove(Key key)
    {
        const auto name = Name();
        Edit([&](Library& draft) {
            auto& graph = draft.graphs.at(name);
            Require(graph.nodes.erase(key) != 0, "Select a node");
            for (auto& pair : graph.nodes)
                std::ranges::replace(pair.second.inputs, key, Key{});
            std::ranges::replace(graph.outputs, key, Key{});
            for (auto& pair : draft.slots)
                if (pair.second.graph == name)
                    pair.second.overrides.erase(key);
        });
    }

    void Document::Move(Key key, int x, int y)
    {
        Change([&](Graph& graph) {
            auto& node = graph.nodes.at(key);
            node.x = std::clamp(x, -4096, 4096);
            node.y = std::clamp(y, -4096, 4096);
        });
    }

    void Document::SetValue(Key key, Value value)
    {
        Change([&](Graph& graph) {
            auto& node = graph.nodes.at(key);
            CheckLiteral(node.op, value);
            node.value = value;
        });
    }

    void Document::Expose(Key key, std::string parameter)
    {
        const auto name = Name();
        Require(parameter.empty() || ValidLabel(parameter), "Enter a parameter name, or clear the field to hide it");
        if (parameter.empty())
            for (const auto& [slot, binding] : current.source.slots)
                Require(binding.graph != name || !binding.overrides.contains(key), "Reset the override in " + slot + " first");
        Change([&](Graph& graph) {
            auto& node = graph.nodes.at(key);
            Require(!Source::Inputs(node.op), "Only scalar and color constants can be exposed");
            node.parameter = std::move(parameter);
        });
    }

    void Document::Override(Key key, std::optional<Value> value)
    {
        const auto& node = current.source.graphs.at(Name()).nodes.at(key);
        Require(!node.parameter.empty(), "Expose a named parameter first");
        Edit([&](Library& draft) {
            auto& overrides = draft.slots.at(current.slot).overrides;
            if (value)
            {
                CheckLiteral(node.op, *value);
                overrides[key] = *value;
            }
            else
                overrides.erase(key);
        });
    }

    const Library& Document::ForSave() const
    {
        Require(Valid(), error);
        return current.source;
    }

    void Document::MarkSaved()
    {
        saved = ForSave();
    }
}
