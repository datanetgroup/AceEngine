#include "Workspace.h"
#include "GraphDrawing.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;
    namespace
    {
        constexpr Color Purple = 0xbc9afd;
        constexpr int NodeWidth = 172, NodeHeight = 76;

        void TransitionLine(Canvas& c, Rect start, Rect end, Color color, float scale)
        {
            // Offset each directed edge in its own local normal. Opposing links then
            // stay distinct even if the states trade places or are vertically aligned.
            const auto a = start.Center(), b = end.Center();
            const auto len = std::hypot(float(b.x - a.x), float(b.y - a.y));
            if (len < 1.f)
                return;
            const auto dx = float(b.x - a.x) / len, dy = float(b.y - a.y) / len;
            const auto point = [&](float offset, float side) {
                const auto along = len * .5f + offset;
                const auto normal = 13.f * scale + side;
                return Point{a.x + int(std::lround(dx * along - dy * normal)),
                    a.y + int(std::lround(dy * along + dx * normal))};
            };
            c.Line(point(-len * .5f, 0), point(len * .5f, 0), color, 2);
            const auto size = std::clamp(scale * 7.f, 4.f, 10.f);
            for (float side : {-size, size})
                c.Line(point(-size, side), point(size * .45f, 0), color, 2.5f);
        }
    }

    void Workspace::DrawStates(Canvas& c, const AssetsUI::Definition& item)
    {
        auto& ui = definition;
        const auto& motion = item.motion;
        const int split = width - 318;
        const int x = split + 16, w = width - x - 16;
        ui.area = {0, 115, split, height - 185};
        if (ui.fit)
        {
            std::vector<GraphCanvas::Bounds> bounds;
            for (const auto& [id, state] : motion.states)
                bounds.push_back({state.x, state.y, NodeWidth, NodeHeight});
            ui.view.Fit(ui.area.w, ui.area.h, bounds);
            ui.fit = false;
        }
        AssetButton(c, {16, 73, 95, 29}, Action::AddState, 0, "+ State", "Add and name a motion state", true, motion.states.size() < 64);
        AssetButton(c, {118, 73, 78, 29}, Action::StateFrame, 0, "Fit    F", "Frame the entire graph");
        c.Text({220, 73, 52, 29}, "Speed", Subtle, 12, true);
        InputBox(c, {275, 73, 83, 29}, Action::StateSpeed, Reflect::Format(ui.speed));
        AssetButton(c, {365, 73, 77, 29}, Action::StateStep, 0, "Step", "Evaluate one transition", true);
        AssetButton(c, {449, 73, 69, 29}, Action::StateReset, 0, "Reset", "Return to the entry state");
        c.Text({533, 73, split - 547, 29}, "Preview   /   " + motion.states.at(ui.current).name, Mint, 13, true);

        Drawing::Surface surfaceView{ui.area, ui.view};
        if (pressed && pressed->action == Action::StatePan && hasPointer)
        {
            surfaceView.view.pan.x += cursor.x - down.x;
            surfaceView.view.pan.y += cursor.y - down.y;
        }
        const auto box = [&](Key id) {
            const auto& node = motion.states.at(id);
            auto area = surfaceView.Box(node.x, node.y, NodeWidth, NodeHeight);
            if (hasPointer && pressed && pressed->action == Action::StateNode && pressed->value == id)
            {
                area.x += cursor.x - down.x;
                area.y += cursor.y - down.y;
            }
            return area;
        };
        const auto outlet = [](Rect area) { return Point{area.x + area.w, area.Center().y}; };
        const auto firstButton = buttons.size();
        c.Clip(ui.area);
        surfaceView.Grid(c);
        Zone(ui.area, Action::StatePan, "Right-click to add a state    Drag to pan    Wheel to zoom");
        for (const auto& link : motion.links)
            TransitionLine(c, box(link.from), box(link.to), link.from == ui.node ? Purple : Subtle, ui.view.zoom);
        if (pressed && pressed->action == Action::StatePort && hasPointer && motion.states.contains(Key(pressed->value)))
            Drawing::Wire(c, outlet(box(Key(pressed->value))), cursor, Mint, ui.view.zoom, true);
        for (const auto& [id, state] : motion.states)
        {
            const Rect area = box(id);
            const bool active = ui.current == id;
            const bool selected = ui.node == id;
            const bool hovering = area.Has(cursor);
            c.Fill(area, active ? Active : Tile, 7);
            c.Stroke(area, selected ? Purple : active ? Mint : hovering ? Subtle : Edge, 7);
            if (selected)
                c.Stroke(area.Inset(1), Purple, 7);
            const int font = std::clamp(Drawing::Pixels(15, ui.view.zoom), 10, 23);
            if (ui.view.zoom >= .6f)
            {
                c.Text({area.x + 10, area.y + 3, area.w - 20, area.h / 2}, state.name, Text, font, true, Align::Center);
                const std::string label = motion.entry == id ? active ? "ENTRY    /    PREVIEW" : "ENTRY"
                    : active ? "PREVIEW" : "STATE";
                c.Text({area.x + 8, area.y + area.h / 2, area.w - 16, area.h / 2 - 3},
                    label, active ? Mint : Subtle, std::max(9, font - 4), true, Align::Center);
            }
            else
                c.Text(area.Inset(3), state.name, Text, 10, true, Align::Center);
            Zone(area, Action::StateNode, state.name + "    Drag to move", id);
            const auto p = outlet(area);
            c.Dot(p, 8, Deep);
            c.Dot(p, 5, Purple);
            Zone({p.x - 10, p.y - 10, 20, 20}, Action::StatePort, "Drag onto another state to add a transition", id);
        }
        ClipZones(firstButton, ui.area);
        c.Unclip();
        c.Text({16, height - 69, split - 124, 34}, "Drag a purple pin to another state to create a transition.", Subtle, 12);
        c.Text({split - 108, height - 69, 92, 34}, std::to_string(int(ui.view.zoom * 100)) + "%", Dim, 12, true, Align::Right);

        Separator(c, split, 60, height - 93);
        c.Text({x, 78, w, 26}, "Selected state", Text, 16, true);
        InputBox(c, {x, 116, w, 32}, Action::StateName, motion.states.at(ui.node).name, ui.node);
        const auto entry = motion.entry == ui.node;
        AssetButton(c, {x, 158, 142, 30}, Action::StateEntry, 0, entry ? "Entry state" : "Set as entry",
            "Use this state on reset", entry, !entry);
        AssetButton(c, {x + 149, 158, w - 149, 30}, Action::RemoveState, 0, "Remove state",
            "Remove this state and all its transitions", false, !entry);
        Rule(c, x, 208, w);
        c.Text({x, 220, w, 26}, "Outgoing transitions", Purple, 14, true);
        c.Text({x, 249, w, 22}, "Step follows the first matching condition.", Subtle, 12);
        std::vector<std::size_t> links;
        for (std::size_t i = 0; i < motion.links.size(); ++i)
            if (motion.links[i].from == ui.node)
                links.push_back(i);
        const int rows = (height - 318) / 86;
        ui.scroll = std::clamp(ui.scroll, 0, std::max(0, int(links.size()) - rows));
        if (links.empty())
            c.Text({x, 298, w, 26}, "No outgoing transitions", Dim, 13);
        const auto next = motion.Step(ui.current, ui.speed);
        for (int i = 0; i < rows && i + ui.scroll < int(links.size()); ++i)
        {
            const auto index = links[std::size_t(i + ui.scroll)];
            const auto& link = motion.links[index];
            const int y = 282 + i * 86;
            const bool follows = ui.current == link.from && next == link.to;
            c.Fill({x, y, w, 79}, follows ? Active : Top, 5);
            c.Text({x + 12, y + 5, w - 54, 27}, "To   " + motion.states.at(link.to).name,
                follows ? Mint : Text, 13, true);
            Tool(c, {x + w - 35, y + 3, 28, 27}, Action::RemoveLink, Icon::Close, "Remove transition", index);
            AssetButton(c, {x + 10, y + 38, 120, 30}, Action::LinkTest, index, link.below ? "Speed <" : "Speed >=",
                "Toggle below or at least");
            InputBox(c, {x + 138, y + 38, w - 148, 30}, Action::LinkSpeed, Reflect::Format(link.speed), index);
        }
        Scrollbar(c, {split, 282, width - split, rows * 86}, ui.scroll, rows, int(links.size()));
    }
}
