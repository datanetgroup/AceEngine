#include "Workspace.h"
#include <GraphCanvas/Graph.h>

#include <algorithm>
#include <cmath>

namespace Ace::Edit
{
    namespace
    {
        int Round(float value) { return int(std::lround(value)); }
    }

    void Workspace::DebugGraph(bool step)
    {
        if (!Playing())
            return;
        auto& scripts = document->Scripts();
        if (scripts.Paused() && !document->Selected().contains(scripts.Debug().actor))
            GraphAction(Action::GraphInstance, scripts.Debug().actor);
        if (step)
            scripts.Step();
        else
            scripts.Run(graph.stops, document->Selected().size() == 1 ? *document->Selected().begin() : 0);
        const auto& trace = scripts.Debug();
        if (!trace.fault.empty())
            Log(trace.fault);
        if ((scripts.Paused() || !trace.fault.empty()) && trace.actor && document->Selected().contains(trace.actor))
        {
            if (!graphOpen || graph.actor != trace.actor)
            {
                graph.Open(*document, trace.actor);
                graphOpen = fitGraph = true;
            }
            if (trace.current)
                graph.selection = {trace.current};
        }
        Refresh();
    }

    void Workspace::GraphAction(Action action, Id value)
    {
        const auto key = Key(value);
        const auto begin = [&](const std::string& initial) {
            Begin({{}, action, value, {}}, initial);
        };
        switch (action)
        {
        case Action::GraphInstance:
            if (!Playing())
                break;
            document->Inspect(value);
            if (graphOpen)
                graph.Open(*document, value);
            detailScroll = inspectorScroll = 0;
            canvasFocus = true;
            Refresh();
            break;
        case Action::GraphTab:
            if (document->Selected().size() != 1)
                throw std::invalid_argument("Select one actor to edit its graph");
            graph.Open(*document, *document->Selected().begin());
            graphOpen = fitGraph = canvasFocus = true;
            ScanMacros();
            paletteFilter.clear();
            paletteScroll = inspectorScroll = 0;
            part = 0;
            break;
        case Action::GraphFilter: begin(paletteFilter); break;
        case Action::GraphSaveMacro: begin("New macro"); break;
        case Action::GraphAdd:
        case Action::GraphInsertMacro: AddPaletteItem(action, value, viewRect.Center()); break;
        case Action::GraphCompile:
            graph.Compile(*document);
            if (graph.problem && graph.source.nodes.contains(graph.problem))
                GraphAction(Action::GraphLocate, graph.problem);
            Log(graph.lastCompile + "    /    " + graph.message);
            break;
        case Action::GraphFrame: fitGraph = true; break;
        case Action::GraphLocate:
        {
            const auto& node = graph.source.nodes.at(key);
            graph.selection = {key};
            fitGraph = false;
            zoom = std::max(.85f, zoom);
            pan = {viewRect.w / 2 - Round(zoom * float(node.x + 85)),
                viewRect.h / 2 - Round(zoom * float(node.y + 54))};
            inspectorScroll = 0;
            break;
        }
        case Action::GraphMigrate: graph.Migrate(*document); break;
        case Action::GraphSelectAll:
            for (const auto& [id, node] : graph.source.nodes)
                graph.selection.insert(id);
            break;
        case Action::GraphDelete: graph.Remove(*document); break;
        case Action::GraphCopy: graph.Copy(); Log("Copied selected nodes."); break;
        case Action::GraphPaste: graph.Paste(*document); break;
        case Action::GraphBreak:
            if (value) graph.Break(key);
            else for (auto id : graph.selection) graph.Break(id);
            break;
        case Action::GraphStep: DebugGraph(true); break;
        case Action::GraphResume: DebugGraph(false); break;
        case Action::GraphNote: begin(graph.source.nodes.at(key).note); break;
        case Action::GraphLiteral: begin(Reflect::Format(graph.source.nodes.at(key).action.literal)); break;
        case Action::GraphDeleteVariable:
            graph.Change(*document, "Removed variable", [&](auto& draft) { draft.variables.erase(key); });
            break;
        case Action::GraphDeclare:
            graph.Change(*document, "Declared variable", [&](auto& draft) {
                draft.Declare("Value " + std::to_string(draft.nextVariable), Graph::Default(Graph::Pin(value)));
            });
            break;
        case Action::GraphExpose:
            graph.Change(*document, "Changed variable visibility", [&](auto& draft) {
                auto& exposed = draft.variables.at(key).data.exposed;
                exposed = !exposed;
            });
            break;
        case Action::GraphName: begin(graph.source.variables.at(key).name); break;
        case Action::GraphValue: begin(Reflect::Format(graph.source.variables.at(key).data.initial)); break;
        case Action::GraphArg:
        {
            const auto& args = document->Map().arguments;
            const auto owner = graphOpen ? graph.actor : *document->Selected().begin();
            const auto& variables = graphOpen ? graph.source.variables : inspector.variables;
            const auto it = args.find({owner, key});
            begin(it == args.end() ? Reflect::Format(variables.at(key).data.initial) : it->second);
            break;
        }
        case Action::GraphReset:
            document->Argument(graphOpen ? graph.actor : *document->Selected().begin(), key, {});
            break;
        case Action::GraphPart: part = part == value ? 0 : value; break;
        case Action::GraphComponent:
            part = document->AddComponent(graph.asset, part, registry.Create(key));
            break;
        case Action::GraphAttach: document->Reparent(graph.asset, part, value); break;
        case Action::GraphRoot: document->Reparent(graph.asset, part, 0); break;
        case Action::GraphRemovePart: document->RemoveComponent(graph.asset, part); part = 0; break;
        default: break;
        }
    }

    void Workspace::CommitGraph(const Button& field)
    {
        const auto key = Key(field.value);
        if (field.action == Action::GraphSaveMacro)
            SaveMacro(text);
        else if (field.action == Action::GraphArg)
        {
            const auto& variables = graphOpen ? graph.source.variables : inspector.variables;
            const auto& initial = variables.at(key).data.initial;
            document->Argument(graphOpen ? graph.actor : *document->Selected().begin(), key, Reflect::Parse(initial, text));
        }
        else if (field.action != Action::GraphFilter)
            graph.Change(*document, "Edited graph property", [&](auto& draft) {
                switch (field.action)
                {
                case Action::GraphNote: draft.nodes.at(key).note = text; break;
                case Action::GraphName: draft.variables.at(key).name = text; break;
                case Action::GraphValue:
                {
                    auto& initial = draft.variables.at(key).data.initial;
                    initial = Reflect::Parse(initial, text);
                    break;
                }
                case Action::GraphLiteral:
                {
                    auto& literal = draft.nodes.at(key).action.literal;
                    literal = Reflect::Parse(literal, text);
                    break;
                }
                default: throw std::invalid_argument("Unexpected graph field");
                }
            });
    }

    void Workspace::GraphDown(Button control)
    {
        pressed = control;
        if (control.action == Action::GraphNode)
        {
            const auto key = Key(control.value);
            if (additive)
            {
                if (!graph.selection.erase(key))
                    graph.selection.insert(key);
            }
            else if (!graph.selection.contains(key))
                graph.selection = {key};
            inspectorScroll = 0;
        }
    }

    void Workspace::GraphRelease(Button control, Point end)
    {
        const auto revision = document->Revision();
        const int dx = end.x - down.x, dy = end.y - down.y;
        const bool dragged = std::abs(dx) + std::abs(dy) > 3;
        switch (control.action)
        {
        case Action::GraphNode:
            if (dragged && CanEditGraph())
                graph.Move(*document, Round(float(dx) / zoom), Round(float(dy) / zoom));
            else if (!dragged && !additive)
                graph.selection = {Key(control.value)};
            break;
        case Action::GraphPan:
            pan.x += dx;
            pan.y += dy;
            if (!dragged) graph.selection.clear();
            break;
        case Action::GraphPort:
        {
            if (!CanEditGraph())
                return;
            const auto from = ToPort(control.value);
            const auto hit = Hit(end);
            if (!dragged)
                graph.Disconnect(*document, from);
            else if (hit.action == Action::GraphPort)
                graph.Connect(*document, from, ToPort(hit.value));
            else if (hit.action == Action::GraphPan)
                ShowGraphMenu(end, from);
            break;
        }
        case Action::GraphAdd:
        case Action::GraphInsertMacro:
            if (viewRect.Has(end) && CanEditGraph())
                AddPaletteItem(control.action, control.value, end);
            else if (control.rect.Has(end))
                Click(control);
            break;
        default:
            if (control.rect.Has(end))
                Click(control);
            return;
        }
        if (document->Revision() != revision)
            AfterEdit();
    }

    void Workspace::FrameGraph()
    {
        fitGraph = false;
        std::vector<GraphCanvas::Bounds> nodes;
        for (const auto& [id, n] : graph.source.nodes)
            nodes.push_back({n.x, n.y, 170, 108});
        GraphCanvas::View view;
        view.Fit(viewRect.w, viewRect.h, nodes);
        pan = {view.pan.x, view.pan.y};
        zoom = view.zoom;
    }

    void Workspace::ZoomGraph(Point mouse, int direction)
    {
        GraphCanvas::View view{{pan.x, pan.y}, zoom};
        view.Zoom({mouse.x - viewRect.x, mouse.y - viewRect.y}, direction);
        pan = {view.pan.x, view.pan.y};
        zoom = view.zoom;
    }
}
