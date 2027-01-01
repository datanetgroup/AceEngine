#include "Workspace.h"
#include "PanelStyle.h"

#include <algorithm>

namespace Ace::Edit
{
    using namespace Style;
    namespace
    {
        struct Row
        {
            const AI::State& state;
            int depth;
            bool earlier{}, later{};
        };

        // Draw siblings in the same order used for selection in the runtime.
        void Append(std::vector<Row>& rows, const AI::StateTree& tree, Key parent, int depth)
        {
            std::optional<std::size_t> previous;
            for (const auto& state : tree.states)
                if (state.parent == parent)
                {
                    if (previous)
                        rows[*previous].later = true;
                    const bool earlier = previous.has_value();
                    previous = rows.size();
                    rows.push_back({state, depth, earlier});
                    Append(rows, tree, state.id, depth + 1);
                }
        }

        std::string Label(const AI::Test& test, const AI::Defaults& keys)
        {
            auto result = std::string(AI::Name(test.kind));
            if (AI::NeedsField(test.kind))
                result = keys.at(test.field).name + result.substr(3);
            if (AI::NeedsValue(test.kind))
                result += " " + Reflect::Format(test.value) + (AI::NeedsField(test.kind) ? "" :
                    test.kind == AI::Condition::Elapsed ? " s" : " m");
            return result;
        }

        int TestHeight(const AI::Test& test)
        {
            return AI::NeedsField(test.kind) || AI::NeedsValue(test.kind) ? 70 : 36;
        }
    }

    void Workspace::DrawStateTree(Canvas& c, const AssetsUI::Definition& item)
    {
        const auto& tree = item.tree;
        const auto& state = tree.At(definition.node);
        const auto& board = created.library.At(item.blackboard);
        const auto& sensing = created.library.At(item.environment);
        const int splitA = std::clamp(width / 5, 194, 268);
        const int splitB = width - std::clamp(width / 4, 298, 396);
        const int bottom = height - 33, w = splitA - 32;
        c.Fill({splitA, 60, splitB - splitA, bottom - 60}, Deep);
        Separator(c, splitA, 60, bottom - 60);
        Separator(c, splitB, 60, bottom - 60);

        c.Text({16, 76, w, 26}, "Agent settings", Text, 16, true);
        const auto binding = [&](int y, const AssetsUI::Definition& asset, Action choose) {
            c.Text({16, y, w, 23}, AssetsUI::Describe(asset.kind).name, Subtle, 12, true);
            AssetButton(c, {16, y + 26, w - 35, 29}, Action::AIEdit, asset.id, asset.name,
                "Open " + AssetsUI::LogicalPath(asset.folder, asset.name) + ". Esc returns to this tree.");
            Tool(c, {16 + w - 29, y + 26, 29, 29}, choose, Icon::Down, "Choose another compatible asset");
        };
        binding(116, board, Action::AIChooseBoard);
        binding(181, sensing, Action::AIChooseQuery);
        const auto number = [&](int y, const char* label, Action edit, float value) {
            c.Text({16, y, w - 68, 29}, label, Subtle, 12);
            InputBox(c, {splitA - 78, y, 62, 29}, edit, Reflect::Format(value));
        };
        number(255, "Memory (s)", Action::AIMemory, tree.memorySeconds);
        number(291, "Stop at (m)", Action::AIStopDistance, tree.stopDistance);
        Rule(c, 16, 339, w);
        c.Text({16, 352, w, 24}, "Level selection", Text, 14, true);
        const auto& selected = document->Selected();
        const auto& map = document->Map();
        const auto assigned = std::ranges::count_if(selected, [&](Id id) {
            return map.agentTrees.contains(id) && map.agentTrees.at(id) == item.id;
        });
        c.Text({16, 379, w, 22}, selected.empty() ? "Select a Pawn or Character" :
            selected.size() == 1 ? map.Name(*selected.begin()) : std::to_string(selected.size()) + " actors", Subtle, 12);
        const bool bound = !selected.empty() && std::size_t(assigned) == selected.size();
        AssetButton(c, {16, 411, w, 31}, bound ? Action::AIClear : Action::AIAssign, item.id,
            bound ? "Detach from selection" : "Assign to selection",
            "Change the selected instances. Save or undo in the level.", !bound, !selected.empty());
        const auto agents = std::ranges::count_if(map.agentTrees, [&](const auto& pair) { return pair.second == item.id; });
        c.Text({16, 452, w, 22}, std::to_string(agents) + (agents == 1 ? " agent in this level" : " agents in this level"),
            agents ? Mint : Dim, 12, true);
        if (bottom > 537)
        {
            c.Text({16, 481, w, 20}, "Save the level after changing", Subtle, 12);
            c.Text({16, 501, w, 20}, "an assignment.", Subtle, 12);
        }

        if (!project.supportsAgents && bottom > 585)
        {
            c.Text({16, 543, w, 20}, "Editor play only", Orange, 12, true);
            c.Text({16, 563, w, 20}, "Client requires AgentAI.", Subtle, 12);
        }

        std::vector<Row> rows;
        Append(rows, tree, 0, 0);
        const auto index = int(std::ranges::find_if(rows,
            [&](const auto& row) { return row.state.id == state.id; }) - rows.begin());
        const auto& current = rows.at(index);
        const bool leaf = index + 1 == int(rows.size()) || rows[index + 1].depth <= current.depth;
        const int inner = splitB - splitA - 32;
        c.Text({splitA + 16, 72, inner - 232, 32}, "Hierarchy", Text, 16, true);
        AssetButton(c, {splitB - 244, 73, 82, 30}, Action::AIAddState, 0, "+ Child",
            "Add a child to " + state.name, true, rows.size() < 64 && current.depth < 7);
        AssetButton(c, {splitB - 156, 73, 48, 30}, Action::AIEarlier, 0, "Up", "Try this branch earlier", false, current.earlier);
        AssetButton(c, {splitB - 103, 73, 52, 30}, Action::AILater, 0, "Down", "Try this branch later", false, current.later);
        Tool(c, {splitB - 46, 73, 30, 30}, Action::AIRemoveState, Icon::Close,
            "Delete this leaf and its incoming transitions", 0, false, state.parent && leaf);
        c.Text({splitA + 17, 114, inner / 2, 20}, "STATE   /   TASK", Dim, 11, true);
        c.Text({splitA + 16 + inner / 2, 114, inner / 2 - 12, 20}, "ENTER WHEN", Dim, 11, true, Align::Right);
        Rule(c, splitA + 16, 139, inner);

        const int stride = std::clamp((bottom - 163) / 7, 54, 74);
        const int visible = std::max(1, (bottom - 158) / stride);
        definition.area = {splitA + 1, 142, splitB - splitA - 2, bottom - 142};
        if (definition.fit)
        {
            definition.listScroll = std::clamp(definition.listScroll, index - visible + 1, index);
            definition.fit = false;
        }
        definition.listScroll = std::clamp(definition.listScroll, 0, std::max(0, int(rows.size()) - visible));
        const int indent = std::clamp((inner - 224) / 7, 12, 27);
        c.Clip(definition.area);
        std::map<Key, int> centers;
        for (int i = 0; i < int(rows.size()); ++i)
        {
            const auto& row = rows[i];
            const auto& node = row.state;
            const int y = 151 + (i - definition.listScroll) * stride;
            const int x = splitA + 16 + row.depth * indent;
            const Rect card{x, y, splitB - x - 16, stride - 7};
            const int mid = card.Center().y;
            centers[node.id] = mid;
            if (i < definition.listScroll || i >= definition.listScroll + visible)
                continue;
            const bool active = node.id == state.id;
            const auto color = active ? Mint : node.task == AI::Task::Wait ? Dim : Orange;
            if (node.parent)
            {
                const int spine = x - indent / 2;
                const int start = centers.at(node.parent) + card.h / 2;
                c.Line({spine, start}, {spine, mid}, Edge, 2);
                c.Line({spine, mid}, {x, mid}, active ? Mint : Edge, 2);
            }
            c.Fill(card, active ? Active : card.Has(cursor) ? Edge : Paper, 6);
            c.Stroke(card, active ? Mint : Edge, 6);
            c.Fill({x + 1, y + 10, 3, card.h - 20}, color, 1);
            const int badge = std::min(card.w / 2 - 6, 196);
            const int room = card.w - badge - 31;
            c.Text({x + 15, mid - 21, room, 22}, node.name, active ? Mint : Text, 14, true);
            c.Text({x + 15, mid, room, 21}, AI::Name(node.task), Subtle, 12);
            const auto test = Label(node.enter, board.fields);
            c.Text({x + card.w - badge - 13, mid - 12, badge, 24}, test,
                node.enter.kind == AI::Condition::Always ? Dim : Text, 12, false, Align::Right);
            Zone(card, Action::AIPickState, node.name + "    /    " + AI::Name(node.task) +
                "    /    " + test + "    /    " + std::to_string(node.transitions.size()) + " transitions", node.id);
        }
        c.Unclip();
        Scrollbar(c, definition.area, definition.listScroll, visible, int(rows.size()));
        DrawStateInspector(c, {splitB + 1, 60, width - splitB - 1, bottom - 60}, item);
    }

    void Workspace::DrawStateInspector(Canvas& c, Rect area, const AssetsUI::Definition& item)
    {
        const auto& tree = item.tree;
        const auto& state = tree.At(definition.node);
        const auto& keys = created.library.At(item.blackboard).fields;
        const int x = area.x + 17, w = area.w - 34;
        const auto start = buttons.size();
        const int label = std::min(w / 3, 92);
        int total = 226 + TestHeight(state.enter) + (state.write ? 34 : 0);
        for (const auto& link : state.transitions)
            total += 57 + TestHeight(link.when);
        definition.scroll = std::clamp(definition.scroll, 0, std::max(0, total - area.h));
        c.Clip(area);
        int y = area.y + 13 - definition.scroll;
        c.Text({x, y, w - 70, 30}, "State details", Text, 16, true);
        c.Text({x + w - 70, y, 70, 30}, "#" + std::to_string(state.id), Dim, 12, true, Align::Right);
        y += 42;
        const auto caption = [&](const char* title) { c.Text({x, y, label, 28}, title, Subtle, 12); };
        const auto choice = [&](Action action, Id slot, const std::string& value, const std::string& hint) {
            AssetButton(c, {x + label, y, w - label, 28}, action, slot, value, hint);
        };
        caption("Name");
        InputBox(c, {x + label, y, w - label, 28}, Action::AIName, state.name);
        y += 35;
        caption("Parent");
        if (state.parent)
            choice(Action::AIParent, 0, tree.At(state.parent).name, "Move this branch to another parent");
        else
            c.Text({x + label, y, w - label, 28}, "Tree root", Dim, 12);
        y += 35;
        const auto test = [&](const AI::Test& condition, Id slot) {
            caption(slot ? "When" : "Enter if");
            choice(Action::AITest, slot, AI::Name(condition.kind), "Choose a condition. Key options depend on Blackboard types.");
            y += 36;
            const bool threshold = AI::NeedsValue(condition.kind);
            const bool field = AI::NeedsField(condition.kind);
            if (!threshold && !field)
                return;
            caption(field ? "Key" : condition.kind == AI::Condition::Elapsed ? "Seconds" : "Meters");
            if (field)
                AssetButton(c, {x + label, y, w - label - (threshold ? 76 : 0), 28}, Action::AITestKey,
                    slot, keys.at(condition.field).name, "Choose a Blackboard key");
            if (threshold)
            {
                const int size = field ? 70 : w - label;
                InputBox(c, {x + w - size, y, size, 28}, Action::AIValue, Reflect::Format(condition.value), slot);
            }
            y += 34;
        };
        test(state.enter, 0);
        caption("Task");
        choice(Action::AITask, 0, AI::Name(state.task), "Run this task while the state is active");
        y += 36;
        if (state.write)
        {
            caption("Write to");
            choice(Action::AIWrite, 0, keys.at(state.write).name, "Choose a Bool to write");
            y += 34;
        }
        Rule(c, x, y + 5, w);
        y += 18;
        c.Text({x, y, w - 78, 28}, "Transitions   " + std::to_string(state.transitions.size()), Text, 14, true);
        AssetButton(c, {x + w - 72, y, 72, 28}, Action::AIAddLink, 0, "+ Add",
            "Try transitions in order, from the leaf up to the root", true, state.transitions.size() < 8);
        y += 43;
        if (state.transitions.empty())
            c.Text({x, y, w, 24}, "Add a destination, then set its condition.", Subtle, 12);
        Id slot = 0;
        for (const auto& link : state.transitions)
        {
            ++slot;
            c.Text({x, y, label, 28}, std::to_string(slot) + "    To", Mint, 12, true);
            AssetButton(c, {x + label, y, w - label - 77, 28}, Action::AITarget, slot, tree.At(link.target).name,
                "Choose the destination state");
            AssetButton(c, {x + w - 72, y, 39, 28}, Action::AIUpLink, slot, "Up", "Test earlier", false, slot > 1);
            Tool(c, {x + w - 28, y, 28, 28}, Action::AIRemoveLink, Icon::Close, "Remove transition", slot);
            y += 35;
            test(link.when, slot);
            Rule(c, x, y + 3, w);
            y += 22;
        }
        c.Unclip();
        ClipZones(start, area);
        Scrollbar(c, area, definition.scroll, area.h, total);
    }
}
