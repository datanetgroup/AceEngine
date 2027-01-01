#include "Workspace.h"
#include "GraphDrawing.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;

    namespace
    {
        constexpr Color Violet = 0xbc9afd, Blue = 0x7cc6fb;
        constexpr GraphCanvas::Bounds Output{405, 109, 188, 254};
        constexpr int NodeWidth = 164;

        Color TypeColor(const std::string& type)
        {
            return type == "Color" ? Violet : type == "Scalar" ? Blue : Subtle;
        }

        GraphCanvas::Bounds BoundsFor(const Materials::Source::Node& node)
        {
            const int count = int(Materials::Source::Inputs(node.op));
            return {node.x, node.y, NodeWidth, count ? 41 + count * 26 : 72};
        }

        const char* PortLabel(Materials::Op op, Materials::Key socket)
        {
            using enum Materials::Op;
            if (op == Power)
                return socket == 0 ? "Base" : "Exponent";
            if (op == Invert || op == Clamp)
                return "Value";
            return socket == 0 ? "A" : socket == 1 ? "B" : "Factor";
        }
    }

    void Workspace::DrawMaterialGraph(Canvas& c)
    {
        auto& ui = surfaceEditor;
        const auto& doc = *ui.doc;
        const auto* master = doc.Master();
        if (!master)
        {
            Drawing::Grid(c, ui.area, ui.area.Center(), 1);
            const auto [x, y] = ui.area.Center();
            const int span = std::min(ui.area.w - 24, 340);
            c.Fill({x - span / 2, y - 93, span, 186}, Paper, 10);
            c.Stroke({x - span / 2, y - 93, span, 186}, Edge, 10);
            c.Text({x - span / 2, y - 77, span, 29}, "Imported surface", Text, 18, true, Align::Center);
            c.Text({x - span / 2, y - 44, span, 25}, "Choose a graph for " + doc.Slot(), Subtle, 13, false, Align::Center);
            AssetButton(c, {x - 91, y - 3, 182, 32}, Action::MatNew, 0,
                "+ New master graph", "Start with this surface's base tint and mask", true);
            AssetButton(c, {x - 91, y + 42, 182, 30}, Action::MatMenu, 0,
                "Assign existing", "Reuse a graph from another slot", false, !doc.Draft().graphs.empty());
            return;
        }
        if (ui.fit)
        {
            std::vector<GraphCanvas::Bounds> bounds{Output};
            for (const auto& [id, node] : master->nodes)
                bounds.push_back(BoundsFor(node));
            ui.view.Fit(ui.area.w, ui.area.h, bounds);
            ui.fit = false;
        }
        Drawing::Surface space{ui.area, ui.view};
        if (hasPointer && pressed && pressed->action == Action::MatPan)
        {
            space.view.pan.x += cursor.x - down.x;
            space.view.pan.y += cursor.y - down.y;
        }
        const float factor = space.view.zoom;
        const auto px = [factor](int n) { return Drawing::Pixels(n, factor); };
        const auto box = [&](Materials::Key id) {
            const auto [x, y, w, h] = id == Materials::Surface ? Output : BoundsFor(master->nodes.at(id));
            auto rect = space.Box(x, y, w, h);
            if (id != Materials::Surface && hasPointer && pressed && pressed->action == Action::MatNode && pressed->value == id)
            {
                rect.x += cursor.x - down.x;
                rect.y += cursor.y - down.y;
            }
            return rect;
        };
        const auto position = [&](Materials::Port port) {
            const auto rect = box(port.node);
            const int socket = int(port.socket);
            if (port.node == Materials::Surface)
                return Point{rect.x, rect.y + px(67 + socket * 39)};
            if (port.output)
                return Point{rect.x + rect.w, rect.y + px(51)};
            return Point{rect.x, rect.y + px(49 + socket * 26)};
        };
        const auto firstButton = buttons.size();
        c.Clip(ui.area);
        space.Grid(c);
        Zone(ui.area, Action::MatPan, "Right-click to add a node    Drag to pan    Wheel to zoom    F to fit");
        const auto links = doc.Links();
        for (const auto& [from, to] : links)
            Drawing::Wire(c, position(from), position(to), TypeColor(doc.Type(from)), factor, from.node == ui.node || to.node == ui.node);
        if (hasPointer && pressed && pressed->action == Action::MatPort)
        {
            const auto port = MaterialPort(pressed->value);
            const auto pos = position(port);
            Drawing::Wire(c, port.output ? pos : cursor, port.output ? cursor : pos, Mint, factor, true);
        }
        const auto pin = [&](Materials::Port port) {
            const auto point = position(port);
            const auto type = doc.Type(port);
            const auto color = TypeColor(type);
            const auto key = MaterialPortId(port);
            const int radius = std::clamp(px(6), 4, 9);
            const int reach = std::clamp(px(11), 7, 14);
            const Rect hit{point.x - reach, point.y - reach, 2 * reach, 2 * reach};
            const bool connected = std::ranges::any_of(links, [&](const auto& pair) {
                return pair.first == port || pair.second == port;
            });
            c.Dot(point, radius + 2, Deep);
            c.Dot(point, radius, hit.Has(cursor) ? Mint : color);
            if (!connected)
                c.Dot(point, radius - 2, Deep);
            Zone(hit, Action::MatPort, type + (port.output ? " output" : " input") +
                "    Drag to connect    Click to disconnect", key);
        };
        const auto frame = [&](Materials::Key id, Rect rect, Color color, const std::string& label) {
            const bool selected = ui.node == id;
            const bool problem = (doc.Problem() == id && doc.ErrorGraph() == doc.Binding()->graph) ||
                (id == Materials::Surface && ui.failedSlot == doc.Slot());
            const auto edge = problem ? Red : selected ? Mint : rect.Has(cursor) ? Subtle : Edge;
            c.Fill({rect.x + 3, rect.y + 4, rect.w, rect.h}, Deep, 7);
            c.Fill(rect, Tile, 7);
            c.Stroke(rect, edge, 7);
            if (selected || problem)
                c.Stroke(rect.Inset(1), edge, 7);
            const int inset = px(13);
            c.Fill({rect.x + inset, rect.y + px(11), px(4), px(13)}, problem ? Red : color, 1);
            c.Text({rect.x + inset + px(10), rect.y + px(2), rect.w - px(31), px(31)}, label,
                Text, std::clamp(px(14), 9, 22), true);
            Rule(c, rect.x + 2, rect.y + px(33), rect.w - 4);
            Zone(rect, Action::MatNode, label + (id == Materials::Surface ? "    Surface output" : "    Drag to move"), id);
        };
        const auto& overrides = doc.Binding()->overrides;
        const int font = std::clamp(px(13), 9, 20);
        for (const auto& [id, node] : master->nodes)
        {
            const auto rect = box(id);
            const Materials::Port out{id, 0, true};
            const auto count = Materials::Source::Inputs(node.op);
            const auto type = doc.Type(out);
            frame(id, rect, TypeColor(type), node.parameter.empty() ? Materials::Source::Name(node.op) : node.parameter);
            if (!count)
            {
                const bool changed = overrides.contains(id);
                const auto& value = changed ? overrides.at(id) : node.value;
                const int y = position(out).y;
                auto offset = px(14);
                if (const auto* color = std::get_if<std::uint32_t>(&value))
                {
                    c.Fill({rect.x + offset, y - px(8), px(17), px(17)}, *color, 3);
                    offset += px(24);
                }
                c.Text({rect.x + offset, y - px(14), rect.w - offset - px(10), px(28)},
                    Materials::Format(value) + (changed ? "   *" : ""), changed ? Orange : Subtle, font, true);
            }
            for (Materials::Key i = 0; i < count; ++i)
            {
                const Materials::Port input{id, i, false};
                c.Text({rect.x + px(15), position(input).y - px(12), rect.w - px(28), px(24)},
                    PortLabel(node.op, i), Subtle, font);
                pin(input);
            }
            pin(out);
        }
        const auto rect = box(Materials::Surface);
        frame(Materials::Surface, rect, Mint, "Surface");
        for (Materials::Key i = 0; i < Materials::Source::Outputs.size(); ++i)
        {
            const Materials::Port input{Materials::Surface, i, false};
            c.Text({rect.x + px(17), position(input).y - px(15), rect.w - px(28), px(30)},
                Materials::Source::Outputs.at(i), master->outputs.at(i) ? Text : Red, font, true);
            pin(input);
        }
        ClipZones(firstButton, ui.area);
        c.Unclip();
    }
}
