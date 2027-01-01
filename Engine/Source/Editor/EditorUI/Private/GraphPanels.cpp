#include "GraphStyle.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace Ace::Edit
{
    namespace
    {
        std::string Lowercase(std::string text)
        {
            std::ranges::transform(text, text.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
            return text;
        }

        std::string Duration(double micros)
        {
            std::ostringstream s;
            s << std::fixed << std::setprecision(1) << micros << " us";
            return s.str();
        }

        std::string PartName(const Scene::Component& component)
        {
            if (const auto* object = std::get_if<Reflect::Object>(&component.data))
            {
                const auto& type = object->Describe();
                return type.display.empty() ? type.name : type.display;
            }
            if (const auto* box = std::get_if<Scene::Volume>(&component.data))
                return box->trigger ? "Box trigger" : "Box volume";
            if (std::holds_alternative<Scene::Camera>(component.data)) return "Camera";
            if (std::holds_alternative<Scene::Light>(component.data)) return "Light";
            return "Mesh";
        }
    }

    void Workspace::DrawPalette(Canvas& c)
    {
        using namespace Ink;
        const int x = left.x, y = left.y, w = left.w;
        c.Fill(left, Panel);
        c.Mark(Icon::Boxes, {x + 9, y + 7, 26, 29}, Mint);
        c.Text({x + 42, y, w - 47, 43}, "Node palette", Text, 15, true);
        InputBox(c, {x + 10, y + 49, w - 20, 29}, Action::GraphFilter,
            paletteFilter.empty() ? "Find a node" : paletteFilter, 0, true);

        const std::string paletteQuery = Lowercase(paletteFilter);
        std::vector<std::size_t> filtered;
        if (graph.asset != graph.ruleAsset)
            for (std::size_t i = 0; i < macros.size(); ++i)
                if (Lowercase(macros[i] + " project macro").find(paletteQuery) != std::string::npos)
                    filtered.push_back(graph.palette.size() + i);
        for (std::size_t i = 0; i < graph.palette.size(); ++i)
        {
            const auto& entry = graph.palette[i];
            if (!graph.Allows(entry.action))
                continue;
            if (paletteQuery.empty() || Lowercase(entry.title + " " + entry.group + " " + Category(entry.action.op)).find(paletteQuery)
                != std::string::npos)
                filtered.push_back(i);
        }
        const int top = y + 94, rows = (left.h - 111) / 49;
        paletteScroll = std::clamp(paletteScroll, 0, std::max(0, int(filtered.size()) - rows));
        for (int i = paletteScroll; i < std::min(int(filtered.size()), paletteScroll + rows); ++i)
        {
            const auto index = filtered[std::size_t(i)];
            const int pos = top + (i - paletteScroll) * 49;
            Rect card{x + 8, pos, w - 19, 46};
            const bool hover = card.Has(cursor) && CanEditGraph();
            if (hover) c.Fill(card, Tile, 5);
            if (index >= graph.palette.size())
            {
                const auto macro = index - graph.palette.size();
                c.Fill({x + 14, pos + 7, 3, 30}, Mint, 1);
                c.Text({x + 26, pos + 2, w - 37, 21}, macros[macro], CanEditGraph() ? Text : Subtle, 13, true);
                c.Text({x + 26, pos + 21, w - 38, 21}, "Project macro", Mint, 11);
                if (CanEditGraph())
                    Zone(card, Action::GraphInsertMacro, "Insert an editable copy of " + macros[macro], macro);
                continue;
            }
            const auto& choice = graph.palette[index];
            const auto& a = choice.action;
            c.Fill({x + 14, pos + 7, 3, 30}, Accent(a.op), 1);
            c.Text({x + 26, pos + 2, w - 49, 21}, choice.title, CanEditGraph() ? Text : Subtle, 13, true);
            c.Text({x + 26, pos + 21, w - 38, 21}, choice.group, Dim, 11);
            if (hover)
                c.Mark(Icon::Plus, {x + w - 33, pos + 1, 21, 21}, Mint);
            if (CanEditGraph())
                Zone(card, Action::GraphAdd, "Add " + choice.title + "    Click or drag onto the graph", index);
        }
        if (filtered.empty())
            c.Text({x + 12, y + 99, w - 24, 28}, "No matching nodes", Subtle);
        if (int(filtered.size()) > rows)
        {
            const int h = rows * 49, total = int(filtered.size());
            c.Fill({x + w - 6, top + h * paletteScroll / total, 3, std::max(10, h * rows / total)}, Edge, 1);
        }
    }

    void Workspace::DrawInspector(Canvas& c)
    {
        using namespace Ink;
        const auto& map = document->Map();
        const int x = right.x + 14, w = right.w - 28, y = right.y;
        c.Fill(right, Panel);
        c.Mark(Icon::Settings, {right.x + 10, y + 7, 25, 29}, Mint);
        c.Text({x + 28, y, w - 28, 43}, "Graph details", Text, 15, true);
        const Rect body{right.x, y + 44, right.w, right.h - 44};
        const auto firstButton = buttons.size();
        c.Clip(body);
        int row = body.y + 8 - inspectorScroll;
        const auto header = [&](const std::string& label) {
            c.Fill({x - 14, row, w + 28, 1}, Edge);
            c.Text({x, row + 8, w, 26}, label, Text, 13, true);
            row += 40;
        };
        const auto button = [&](Rect rect, Action action, Id value, const std::string& label, const std::string& hint,
                                bool selected = false) {
            Pill(c, rect, label, selected ? Active : rect.Has(cursor) ? Edge : Tile, Playing() ? Dim : selected ? Mint : Text);
            if (!Playing())
                Zone(rect, action, hint, value);
        };

        if (!Playing() && map.classes.contains(graph.asset))
        {
            button({x, row, w, 28}, Action::OpenClass, map.classes.at(graph.asset), "Edit class graph",
                "Open the shared definition. Set instance overrides here.");
            row += 39;
        }
        if (graph.selection.size() == 1)
        {
            const auto id = *graph.selection.begin();
            const auto& n = graph.source.nodes.at(id);
            const auto& a = n.action;
            std::string title;
            try { title = graph.Label(map, id); }
            catch (const std::exception&) { title = "Unresolved member"; }
            c.Text({x, row, w - 26, 25}, title, Accent(a.op), 14, true);
            const Rect brk{x + w - 24, row, 24, 24};
            const bool stop = graph.stops.contains({graph.asset, id});
            c.Dot(brk.Center(), 6, stop ? Red : Dim);
            if (!stop) c.Dot(brk.Center(), 4, Panel);
            Zone(brk, Action::GraphBreak, "Toggle breakpoint    F9", id);
            row += 26;
            c.Text({x, row, w, 22}, "Node " + std::to_string(id) + "     " + Category(a.op), Subtle, 11);
            row += 28;
            if (a.Native())
            {
                const auto& t = a.target;
                auto label = t.actor ? "Actor " + std::to_string(t.actor) : "Self";
                label += "    Part " + std::to_string(t.component) + "    ID " + std::to_string(t.member);
                c.Text({x, row, w, 23}, label, Subtle, 12);
                row += 28;
            }
            if (a.op == Graph::Op::Literal || a.Interface())
            {
                c.Text({x, row, 57, 28}, a.Interface() ? "Name" : "Value", Subtle, 12);
                InputBox(c, {x + 58, row, w - 58, 28}, Action::GraphLiteral, Reflect::Format(a.literal), id);
                row += 35;
                if (a.Interface())
                {
                    c.Text({x, row, w, 24}, a.op == Graph::Op::Send ? "Set Target ID on each placement."
                        : "Match the sender's name and pin type.", Subtle, 11);
                    row += 30;
                }
            }
            c.Text({x, row, 58, 28}, a.NamedEntry() ? "Name" : "Note", Subtle, 12);
            InputBox(c, {x + 58, row, w - 58, 28}, Action::GraphNote, n.note, id);
            row += 41;
        }
        else
        {
            c.Text({x, row, w, 25}, map.prefabNames.at(graph.asset), Amber, 14, true);
            row += 27;
            c.Text({x, row, w, 23}, graph.selection.empty() ? "Select a node for its properties."
                : std::to_string(graph.selection.size()) + " selected nodes", Subtle, 12);
            row += 37;
        }

        if (!Playing() && !graph.selection.empty() && graph.asset != graph.ruleAsset)
        {
            if (Editing(Action::GraphSaveMacro))
                InputBox(c, {x, row, w, 28}, Action::GraphSaveMacro, {});
            else
                button({x, row, w, 28}, Action::GraphSaveMacro, 0, "Save selection as macro",
                    "Save selected nodes to the project. Give the macro a name and press Enter.");
            row += 39;
        }
        if (Playing())
        {
            const auto* trace = document->Scripts().Debug(graph.actor);
            const auto inspect = [&](Key node, const std::string& value) {
                const Rect entry{x, row, w, 25};
                const auto name = graph.Label(map, node);
                if (entry.Has(cursor))
                    c.Fill(entry, Tile, 4);
                const int split = value.empty() ? w : w * 2 / 3;
                c.Text({x + 4, row, split - 8, 25}, name, Text, 12);
                if (!value.empty())
                    c.Text({x + split, row, w - split - 5, 25}, value, Mint, 12, true, Align::Right);
                Zone(entry, Action::GraphLocate, "Locate " + name + "    #" + std::to_string(node) + "    " + value, node);
                row += 27;
            };
            if (trace && !trace->stack.empty())
            {
                header("Call stack");
                for (auto node : trace->stack)
                    inspect(node, "#" + std::to_string(node));
                if (trace->current)
                    inspect(trace->current, "Current");
                row += 8;
            }
            if (trace && !trace->watches.empty())
            {
                header("Watches");
                for (const auto& [node, value] : trace->watches)
                    inspect(node, Reflect::Format(value));
                row += 8;
            }
        }
        header("Variables");
        const int types = graph.asset == graph.ruleAsset ? 2 : 4;
        const int cell = (w - (types - 1) * 3) / types;
        for (int i = 0; i < types; ++i)
        {
            const auto pin = Graph::Pin(i + 1);
            const Rect rect{x + (cell + 3) * i, row, cell, 25};
            Pill(c, rect, "+ " + std::string(Graph::Name(pin)), Tile, CanEditGraph() ? Tint(pin) : Dim);
            if (CanEditGraph())
                Zone(rect, Action::GraphDeclare, "Add a variable with this type", Id(pin));
        }
        row += 37;
        for (const auto& [key, decl] : graph.source.variables)
        {
            const auto& initial = decl.data.initial;
            c.Dot({x + 5, row + 13}, 4, Tint(Graph::TypeOf(initial)));
            InputBox(c, {x + 17, row, w - 73, 27}, Action::GraphName, decl.name, key);
            Tool(c, {x + w - 52, row, 24, 27}, Action::GraphExpose, Icon::Eye,
                "Expose an instance override. Hiding clears overrides.", key, decl.data.exposed, CanEditGraph());
            Tool(c, {x + w - 24, row, 24, 27}, Action::GraphDeleteVariable, Icon::Close,
                "Remove variable. Undo restores its overrides.", key, false, CanEditGraph());
            row += 33;
            const auto label = std::min(80, w / 2);
            c.Text({x + 17, row, label, 27}, "Default", Subtle, 12);
            InputBox(c, {x + label, row, w - label - 25, 27}, Action::GraphValue, Reflect::Format(initial), key);
            row += 33;
            if (decl.data.exposed && !classes.active)
            {
                const auto found = map.arguments.find({graph.actor, key});
                const bool changed = found != map.arguments.end();
                const auto current = changed ? found->second : Reflect::Format(initial);
                c.Text({x + 17, row, label, 27}, Playing() ? "Live" : "Instance", changed ? Amber : Subtle, 12);
                const auto shown = Playing() ? Reflect::Format(document->Scripts().Get(graph.actor, key)) : current;
                InputBox(c, {x + label, row, w - label - 25, 27}, Action::GraphArg, shown, key);
                Tool(c, {x + w - 23, row, 23, 27}, Action::GraphReset, Icon::Reset, "Reset to variable default",
                    key, changed, changed && !Playing());
                row += 33;
            }
            row += 10;
        }

        header("Components");
        const bool editable = !Playing() && !map.classes.contains(graph.asset) && (!classes.active || defaults);
        const auto& components = map.library.at(graph.asset).components;
        if (std::ranges::find(components, part, &Scene::Component::id) == components.end())
            part = 0;
        std::map<Id, int> depth;
        for (const auto& entry : components)
        {
            depth[entry.id] = entry.parent ? depth.at(entry.parent) + 1 : 0;
            const int inset = std::min(depth[entry.id] * 14, w / 4);
            Rect r{x, row, w - 27, 26};
            if (part == entry.id || r.Has(cursor)) c.Fill(r, part == entry.id ? Active : Tile, 4);
            c.Mark(Icon::Cube, {x + inset, row, 22, 26}, part == entry.id ? Mint : Dim);
            c.Text({x + inset + 26, row, w - 55 - inset, 26}, PartName(entry) + "  #" + std::to_string(entry.id),
                part == entry.id ? Mint : Text, 12);
            Zone(r, Action::GraphPart, "Select a parent for a new component", entry.id);
            if (part && part != entry.id && editable)
                Tool(c, {x + w - 25, row, 24, 26}, Action::GraphAttach, Icon::Link,
                    "Attach selected component below this one", entry.id);
            row += 28;
        }
        if (part && editable)
        {
            button({x, row + 4, w / 2 - 2, 26}, Action::GraphRoot, 0, "Detach", "Move this part to the root");
            button({x + w / 2 + 2, row + 4, w / 2 - 2, 26}, Action::GraphRemovePart, 0, "Remove",
                "Remove a childless reflected component");
            row += 34;
        }
        row += 7;
        if (editable)
        {
            for (auto type : registry.Types())
            {
                const auto& info = registry.Describe(type);
                if (info.kind != Reflect::Kind::Component
                    || (!std::ranges::any_of(info.functions, [](const auto& f) { return f.info.script; })
                    && !std::ranges::any_of(info.properties, [](const auto& p) { return p.info.script; })))
                    continue;
                const auto name = info.display.empty() ? info.name : info.display;
                button({x, row, w, 28}, Action::GraphComponent, type, "+   " + name, "Add component to this prefab");
                row += 33;
            }
        }
        c.Unclip();
        ClipZones(firstButton, body);
        const auto total = row + inspectorScroll - body.y + 12;
        inspectorScroll = std::clamp(inspectorScroll, 0, std::max(0, total - body.h));
        if (total > body.h)
            c.Fill({right.x + right.w - 6, body.y + inspectorScroll * body.h / total, 3,
                std::max(10, body.h * body.h / total)}, Edge, 1);
    }

    void Workspace::DrawTrace(Canvas& c)
    {
        using namespace Ink;
        const int x = shelf.x + 14, y = shelf.y, w = shelf.w - 28;
        c.Fill(shelf, Panel);
        c.Fill({shelf.x, y, shelf.w, 1}, Edge);
        const auto* vm = Playing() ? &document->Scripts() : nullptr;
        const auto* trace = vm ? vm->Debug(graph.actor) : nullptr;
        const bool paused = vm && vm->Paused() && vm->Debug().actor == graph.actor;
        c.Mark(Icon::Terminal, {x - 2, y + 7, 25, 27}, Mint);
        c.Text({x + 30, y, 122, 41}, "Execution", Text, 14, true);
        const bool manual = !vm && !graph.lastCompile.empty();
        const auto state = manual ? (graph.compiled ? "Passed" : "Failed")
            : !graph.compiled ? "Needs repair" : !trace ? (vm ? "Waiting" : "Auto-compiled")
            : !trace->fault.empty() ? "Stopped" : paused ? "Breakpoint" : "Completed";
        const bool bad = !graph.compiled || (trace && !trace->fault.empty());
        const auto shade = bad ? Red : paused ? Yellow : Mint;
        Pill(c, {x + 112, y + 8, 118, 25}, state, Tile, shade);
        const auto summary = trace ? std::to_string(trace->steps) + " steps    /    " + Duration(trace->microseconds)
            + "    /    actor " + std::to_string(trace->actor) : graph.compiled ? graph.message : "";
        c.Text({x + 245, y, w - 245, 41}, summary, Subtle, 12, false, Align::Right);
        if (bad)
        {
            const bool locate = !vm && graph.problem && graph.source.nodes.contains(graph.problem);
            const auto details = trace && !trace->fault.empty() ? trace->fault : graph.message;
            c.Text({x, y + 43, w, 28}, manual ? graph.lastCompile : vm ? "Execution stopped" : "Check the graph", Red, 13, true);
            c.Text({x, y + 76, w - (locate ? 130 : 0), 28}, details, Text, 13);
            if (locate)
            {
                const Rect jump{x + w - 123, y + 76, 123, 27};
                Pill(c, jump, "Find node  #" + std::to_string(graph.problem), Tile, Red);
                Zone(jump, Action::GraphLocate, details, graph.problem);
            }
            return;
        }
        if (manual)
        {
            c.Fill({x, y + 46, w, 33}, Active, 5);
            c.Mark(Icon::Check, {x + 5, y + 48, 28, 28}, Mint);
            c.Text({x + 37, y + 46, w - 45, 33}, graph.lastCompile, Mint, 13, true);
            c.Text({x, y + 84, w, 27}, document->Dirty() ? "Unsaved edits    /    Ctrl+S to save"
                : "No unsaved edits", Subtle);
            return;
        }
        if (!trace)
        {
            const auto hint = classes.active
                ? "Save and place the class. Select an instance in the level to debug it."
                : graph.asset == graph.ruleAsset
                ? "Fixed tick   /   20 Hz. Export the rule and run the beacon on Pass."
                : "Use the circle on a node to set a breakpoint. Press F5, then Space to run.";
            c.Text({x, y + 47, w, 28}, hint, Subtle);
            c.Text({x, y + 80, w, 26}, "Square pins carry execution. Round pins carry values of the same type.", Dim, 12);
            return;
        }
        const auto profile = vm->Profiles().at(graph.asset);
        std::string stack = trace->stack.size() > 2 ? "Stack    ..." : "Stack    Event";
        const auto append = [&](Key node) {
            stack += "   /   " + graph.Label(document->Map(), node) + "   #" + std::to_string(node);
        };
        for (auto it = trace->stack.end() - std::min<std::ptrdiff_t>(2, std::ssize(trace->stack)); it != trace->stack.end(); ++it)
            append(*it);
        if (trace->current)
            append(trace->current);
        c.Text({x, y + 40, w - 220, 27}, stack, Subtle, 12);
        c.Text({x + w - 229, y + 40, 229, 27}, "Class    " + std::to_string(profile.events) + " events    " + Duration(profile.microseconds),
            Dim, 12, false, Align::Right);
        int pos = x;
        const int span = std::min(168, (w - 20) / 4);
        for (const auto& [node, value] : trace->watches)
        {
            if (pos + span > x + w)
                break;
            Rect card{pos, y + 75, span, 50};
            c.Fill(card, card.Has(cursor) ? Active : Tile, 5);
            Zone(card, Action::GraphLocate, "Locate watched node #" + std::to_string(node), node);
            c.Text({pos + 9, y + 75, span - 16, 23}, graph.Label(document->Map(), node), Subtle, 11);
            c.Text({pos + 9, y + 96, span - 16, 24}, Reflect::Format(value), Tint(Graph::TypeOf(value)), 14, true);
            pos += span + 6;
        }
    }
}
