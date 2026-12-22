#include "GraphStyle.h"

#include <algorithm>
#include <cmath>

namespace Ace::Edit
{
    namespace
    {
        int Pixels(int length, float zoom) { return int(std::lround(float(length) * zoom)); }

        void Wire(Canvas& c, Point start, Point end, Color color, float zoom, bool active)
        {
            const int dx = end.x - start.x;
            const auto weight = active ? 3.2f : 2.f;
            const int reach = std::clamp(std::abs(dx) / 2, 18, 110);
            if (dx > Pixels(380, zoom))
            {
                const int r = Pixels(27, zoom);
                const int low = std::max(start.y, end.y) + Pixels(145, zoom);
                c.Curve(start, {start.x + r, start.y}, {start.x + r, low}, {start.x + r * 2, low}, color, weight);
                c.Line({start.x + r * 2, low}, {end.x - r * 2, low}, color, weight);
                c.Curve({end.x - r * 2, low}, {end.x - r, low}, {end.x - r, end.y}, end, color, weight);
            }
            else
                c.Curve(start, {start.x + reach, start.y}, {end.x - reach, end.y}, end, color, weight);
        }
    }

    Point Workspace::GraphPoint(int x, int y) const
    {
        Point p{viewRect.x + pan.x + Pixels(x, zoom), viewRect.y + pan.y + Pixels(y, zoom)};
        if (hasPointer && pressed && pressed->action == Action::GraphPan)
        {
            p.x += cursor.x - down.x;
            p.y += cursor.y - down.y;
        }
        return p;
    }

    Point Workspace::NodePosition(Key key) const
    {
        const auto& node = graph.source.nodes.at(key);
        auto p = GraphPoint(node.x, node.y);
        if (CanEditGraph() && hasPointer && pressed && pressed->action == Action::GraphNode && graph.selection.contains(key))
        {
            p.x += cursor.x - down.x;
            p.y += cursor.y - down.y;
        }
        return p;
    }

    Point Workspace::PinPosition(Port port) const
    {
        auto p = NodePosition(port.node);
        const auto socket = port.socket;
        if (socket != Socket::In && socket != Socket::Input)
            p.x += Pixels(170, zoom);
        p.y += Pixels(socket == Socket::In || socket == Socket::Next ? 54 : 84, zoom);
        return p;
    }

    void Workspace::ClipZones(std::size_t start, Rect area)
    {
        for (auto i = start; i < buttons.size(); ++i)
        {
            auto& box = buttons[i].rect;
            const auto x1 = std::min(box.x + box.w, area.x + area.w);
            const auto y1 = std::min(box.y + box.h, area.y + area.h);
            box.x = std::max(box.x, area.x);
            box.y = std::max(box.y, area.y);
            box.w = std::max(0, x1 - box.x);
            box.h = std::max(0, y1 - box.y);
        }
    }

    void Workspace::DrawGraph(Canvas& c)
    {
        using namespace Ink;
        const int x = center.x, y = center.y, w = center.w;
        const int traceHeight = std::min(161, height / 5);
        left.h = height - 83;
        viewRect = {x, y + 78, w, height - 26 - traceHeight - (y + 78)};
        shelf = {x, viewRect.y + viewRect.h, w, traceHeight};
        if (fitGraph)
            FrameGraph();
        if (Playing())
        {
            const auto& map = document->Map();
            const auto& placements = map.level.placements;
            const auto& world = document->World();
            const auto current = std::ranges::find(placements, graph.actor, &Scene::Placement::id);
            const auto index = std::size_t(current - placements.begin());
            for (std::size_t n = 1; n < placements.size(); ++n)
            {
                const auto& other = placements[(index + n) % placements.size()];
                if (other.prefab != graph.asset || !world.Alive(world.Find(other.id)))
                    continue;
                const int span = std::min(139, w - 409);
                const auto hint = "Inspect " + map.Name(other.id) + "    #" + std::to_string(other.id);
                if (span >= 114)
                {
                    const Rect next{x + w - span - 8, y + 5, span, 27};
                    Pill(c, next, "Next instance   >", Active, Mint);
                    Zone(next, Action::GraphInstance, hint, other.id);
                }
                else if (span >= 27)
                    Tool(c, {x + w - 35, y + 5, 27, 27}, Action::GraphInstance, Icon::Next, hint, other.id);
                break;
            }
        }
        else if (graph.checkRule && graph.asset == graph.ruleAsset)
        {
            const Rect exportRule{x + w - 116, y + 5, 108, 27};
            Pill(c, exportRule, "Export rule", Active, Mint);
            Zone(exportRule, Action::ExportRule, "Validate and export " + project.ruleFile);
        }
        else
            c.Text({x + 400, y, w - 416, 37}, "Visual class", Subtle, 12, false, Align::Right);
        c.Fill({x, y + 37, w, 41}, Tile);
        const int bar = y + 43;
        c.Mark(Icon::Cube, {x + 8, bar, 24, 28}, Amber);
        c.Text({x + 38, bar, w - 362, 28}, document->Map().prefabNames.at(graph.asset)
            + "   /   " + document->Map().Name(graph.actor), Text, 13, true);
        const auto end = x + w - 8;
        Tool(c, {end - 308, bar, 31, 28}, Action::GraphFrame, Icon::Focus, "Frame all nodes    F");
        c.Text({end - 276, bar, 53, 28}, std::to_string(Pixels(100, zoom)) + "%", Subtle, 12, true, Align::Center);
        if (Playing() && document->Scripts().Paused() && document->Scripts().Debug().actor != graph.actor)
        {
            const auto owner = document->Scripts().Debug().actor;
            const Rect follow{end - 210, bar, 210, 28};
            Pill(c, follow, "Paused on actor #" + std::to_string(owner), Panel, Amber);
            Zone(follow, Action::GraphInstance, "Return to the paused instance", owner);
        }
        else if (Playing())
        {
            const bool busy = document->Scripts().Busy();
            Pill(c, {end - 210, bar, 100, 28}, "Step   F10", Panel, busy ? Text : Dim);
            Pill(c, {end - 104, bar, 104, 28}, "Run   F11", busy ? Active : Panel, busy ? Mint : Dim);
            if (busy)
            {
                Zone({end - 210, bar, 100, 28}, Action::GraphStep, "Execute one instruction");
                Zone({end - 104, bar, 104, 28}, Action::GraphResume, "Continue to next breakpoint");
            }
        }
        else
        {
            const Rect migrate{end - 214, bar, 102, 28}, compile{end - 106, bar, 106, 28};
            if (const auto link = document->Map().classes.find(graph.asset); link != document->Map().classes.end())
            {
                Pill(c, migrate, "Edit class", Panel, Mint);
                Zone(migrate, Action::OpenClass, "Edit the shared definition of this instance graph", link->second);
            }
            else
            {
                Pill(c, migrate, "Migrate pins", Panel, Subtle);
                Zone(migrate, Action::GraphMigrate, "Update compatible field IDs using reflection aliases");
            }
            Pill(c, compile, "Compile", graph.compiled ? Active : Panel, graph.compiled ? Mint : Amber);
            Zone(compile, Action::GraphCompile, "Check types, bindings, execution and required inputs");
        }
        DrawNodes(c);
        DrawPalette(c);
        DrawInspector(c);
        DrawTrace(c);
    }

    void Workspace::DrawNodes(Canvas& c)
    {
        using namespace Ink;
        using Graph::Op;
        using Graph::Pin;
        const auto& nodes = graph.source.nodes;
        const auto scale = [&](int n) { return Pixels(n, zoom); };
        const auto* trace = Playing() ? document->Scripts().Debug(graph.actor) : nullptr;
        const bool showing = trace && trace->steps;
        const auto visited = [&](Key id) { return showing && trace->visited.contains(id); };
        const auto firstButton = buttons.size();
        c.Clip(viewRect);
        c.Fill(viewRect, 0x0e141b);
        Zone(viewRect, Action::GraphPan, "Drag to pan    Wheel to zoom    F to fit");
        const auto origin = GraphPoint(0, 0);
        const auto step = std::max(11, scale(28));
        for (int x = viewRect.x + (origin.x - viewRect.x) % step; x < viewRect.x + viewRect.w; x += step)
            for (int y = viewRect.y + (origin.y - viewRect.y) % step; y < viewRect.y + viewRect.h; y += step)
                c.Fill({x, y, 2, 2}, 0x24303b);
        if (nodes.empty())
        {
            const auto p = viewRect.Center();
            c.Text({p.x - 212, p.y - 47, 424, 36}, "Start with a switch or another event", Text, 17, true, Align::Center);
            c.Text({p.x - 240, p.y - 9, 480, 36}, "Drag a node from the palette to this grid.", Subtle, 14, false, Align::Center);
        }
        for (const auto& [key, node] : nodes)
        {
            const auto link = [&](Key dest, Socket socket) {
                if (!nodes.contains(dest))
                    return;
                const bool active = visited(key) && visited(dest);
                Wire(c, PinPosition({key, socket}), PinPosition({dest, Socket::In}),
                    active ? Yellow : showing ? 0x526372 : 0xadbfd1, zoom, active);
            };
            link(node.next, Socket::Next);
            link(node.other, Socket::Other);
            if (nodes.contains(node.input))
                Wire(c, PinPosition({node.input, Socket::Output}), PinPosition({key, Socket::Input}),
                    Tint(node.action.Input()), zoom, visited(key));
        }

        for (const auto& [key, node] : nodes)
        {
            const auto& a = node.action;
            const auto [x, y] = NodePosition(key);
            const Rect card{x, y, scale(170), scale(108)};
            if (x + card.w + 12 < viewRect.x || x > viewRect.x + viewRect.w + 12
                || y + card.h < viewRect.y || y > viewRect.y + viewRect.h + scale(28))
                continue;
            const bool selected = graph.selection.contains(key);
            const bool current = trace && trace->current == key;
            bool broken = graph.problem == key;
            std::string label;
            try { label = graph.Label(document->Map(), key); }
            catch (const std::exception&)
            {
                label = "Unresolved #" + std::to_string(a.Native() ? a.target.member : a.symbol);
                broken = true;
            }
            const auto accent = broken ? Red : Accent(a.op);
            const auto border = broken ? Red : current ? Yellow : selected ? Mint : visited(key) ? Amber : 0x3c4a59;
            const auto font = std::clamp(scale(14), 9, 20);
            const auto small = std::clamp(scale(12), 8, 17);
            Zone(card, Action::GraphNode, label + "    #" + std::to_string(key) + "    F9 breakpoint", key);
            c.Fill({x + 2, y + 5, card.w, card.h}, 0x090d12, 8);
            c.Fill(card, selected ? 0x233640 : 0x1d2631, 7);
            c.Fill({x + 1, y + 1, card.w - 2, scale(32)}, 0x263342, 6);
            c.Stroke(card, border, 7);
            if (current || selected || broken)
                c.Stroke(card.Inset(-2), border, 8);
            if (!node.note.empty() && !a.NamedEntry() && zoom > .45f)
                c.Text({x, y - scale(27), card.w, scale(24)}, node.note, Subtle, small, false, Align::Center);
            if (zoom >= .45f)
            {
                c.Text({x + scale(13), y + 1, card.w - scale(47), scale(31)}, Category(a.op), accent, small, true);
                c.Text({x + scale(12), y + scale(38), card.w - scale(a.Split() ? 57 : 24), scale(29)},
                    label, Text, font, true);
                const auto input = a.Input();
                const auto outputType = a.Output();
                const auto type = input != Pin::None ? input : outputType;
                std::string detail;
                if (a.Native())
                    detail = a.target.actor ? document->Map().actorNames.contains(a.target.actor)
                        ? document->Map().actorNames.at(a.target.actor) : "#" + std::to_string(a.target.actor) : "Self";
                if (a.op == Op::Literal) detail = Reflect::Format(a.literal);
                if (!a.Split() && !a.target.actor && trace && trace->watches.contains(key))
                    detail = Reflect::Format(trace->watches.at(key));
                const auto info = Rect{x + scale(13), y + scale(70), card.w - scale(26), scale(27)};
                if (type != Pin::None)
                    c.Text(info, std::string(Graph::Name(type)), Tint(type), small, true,
                        outputType != Pin::None ? Align::Right : Align::Left);
                if (!detail.empty())
                {
                    const auto pad = type != Pin::None ? scale(47) : 0;
                    c.Text({info.x + (input != Pin::None ? pad : 0), info.y, info.w - pad, info.h},
                        detail, visited(key) ? Text : Subtle, small, false, input != Pin::None ? Align::Right : Align::Left);
                }
                if (a.Split())
                {
                    const int x1 = x + card.w - scale(56);
                    c.Text({x1, y + scale(39), scale(44), scale(27)}, a.op == Op::Branch ? "True" : "Body",
                        Subtle, small, false, Align::Right);
                    c.Text({x1, info.y, scale(44), info.h}, a.op == Op::Branch ? "False" : "Done", Subtle, small, false, Align::Right);
                }
            }

            const Point dot{x + card.w - scale(17), y + scale(16)};
            const bool brk = graph.stops.contains({graph.asset, key});
            const Rect hit{dot.x - 9, dot.y - 9, 18, 18};
            c.Dot(dot, std::max(3, scale(6)), brk || hit.Has(cursor) ? Red : 0x57697c);
            if (!brk) c.Dot(dot, std::max(1, scale(4)), 0x263342);
            Zone(hit, Action::GraphBreak, "Toggle breakpoint    F9", key);
            const auto pin = [&](Socket socket, Pin type) {
                const Port port{key, socket};
                const auto point = PinPosition(port);
                const auto color = broken ? Red : Tint(type);
                const Rect area{point.x - 8, point.y - 8, 16, 16};
                const auto r = std::clamp(scale(6), 4, 8);
                if (area.Has(cursor)) c.Dot(point, r + 3, 0x5c7080);
                if (type == Pin::None)
                {
                    c.Fill({point.x - r, point.y - r, r * 2, r * 2}, color, 2);
                    if (!graph.Wired(port)) c.Fill({point.x - r + 2, point.y - r + 2, r * 2 - 4, r * 2 - 4}, Deep);
                }
                else
                {
                    c.Dot(point, r + 1, color);
                    if (!graph.Wired(port)) c.Dot(point, r - 1, Deep);
                }
                if (CanEditGraph())
                    Zone(area, Action::GraphPort, std::string(Graph::Name(type)) + "    Drag to connect or click to detach",
                        PortId(port));
            };
            if (!a.Pure() && !a.Entry()) pin(Socket::In, Pin::None);
            if (!a.Pure() && a.op != Op::Return) pin(Socket::Next, Pin::None);
            if (a.Split()) pin(Socket::Other, Pin::None);
            if (a.Input() != Pin::None) pin(Socket::Input, a.Input());
            if (a.Output() != Pin::None) pin(Socket::Output, a.Output());
        }
        if (pressed && pressed->action == Action::GraphPort && hasPointer)
        {
            const auto port = ToPort(pressed->value);
            if (nodes.contains(port.node))
            {
                const bool reverse = port.socket == Socket::In || port.socket == Socket::Input;
                const auto p = PinPosition(port);
                Wire(c, reverse ? cursor : p, reverse ? p : cursor, Mint, zoom, true);
            }
        }
        c.Unclip();
        ClipZones(firstButton, viewRect);
    }
}
