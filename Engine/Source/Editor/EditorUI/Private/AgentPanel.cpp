#include "Workspace.h"
#include "PanelStyle.h"

#include <GraphRuntime/ActorEvents.h>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::DrawBlackboard(Canvas& c, Rect area, Id id)
    {
        const auto [x, y, w, h] = area;
        c.Text({x, y, w, 26}, "Agent memory", Text, 16, true);
        c.Text({x, y + 38, w, 22}, "Each agent starts with its own copy", Subtle);
        c.Text({x, y + 60, w, 22}, "of these keys when play begins.", Subtle);
        c.Text({x, y + 94, w, 22}, "In play, select an agent and open", Subtle);
        c.Text({x, y + 116, w, 22}, "Details to see live values.", Subtle);
        Rule(c, x, y + 162, w);
        c.Text({x, y + 179, w, 22}, "AUTOMATIC MEMORY", Mint, 11, true);
        int row = y + 211;
        const auto describe = [&](const char* name, const char* type) {
            c.Text({x, row, w - 85, 23}, name, Text, 13);
            c.Text({x + w - 85, row, 85, 23}, type, Subtle, 12, false, Align::Right);
            row += 28;
        };
        describe("Target", "Actor");
        describe("Distance", "Meters");
        describe("Last sighting", "Position");
        describe("Memory left", "Seconds");
        Rule(c, x, row + 10, w);
        row += 25;
        c.Text({x, row, w, 24}, "USED BY", Dim, 11, true);
        row += 30;
        bool used = false;
        for (const auto& [tree, asset] : created.library.Entries())
            if (asset.blackboard == id)
            {
                if (row + 28 > y + h)
                    break;
                AssetButton(c, {x, row, w, 28}, Action::AIEdit, tree, asset.name, "Open State Tree");
                row += 34;
                used = true;
            }
        if (!used && row + 24 <= y + h)
            c.Text({x, row, w, 24}, "No linked trees", Subtle, 12);
    }

    int Workspace::DrawAgentDetails(Canvas& c, int x, int y, int w, Id actor)
    {
        const auto& map = document->Map();
        const auto& all = created.library.Entries();
        const auto tree = map.agentTrees.contains(actor) ? map.agentTrees.at(actor) : 0;
        if (!tree && (Playing() || !Graph::Movement(document->Editor().Read(document->Editor().Find(actor)))
            || std::ranges::none_of(all, [](const auto& pair) { return pair.second.kind == AssetsUI::Kind::StateTree; })))
            return y;
        const bool valid = all.contains(tree) && all.at(tree).kind == AssetsUI::Kind::StateTree;
        Rule(c, x, y, w);
        y += 6;
        c.Text({x, y, w, 29}, "State Tree", Text, 14, true);
        y += 33;
        if (!Playing())
        {
            if (tree)
            {
                AssetButton(c, {x, y, w - 66, 28}, Action::AIEdit, tree,
                    valid ? all.at(tree).name : "Missing tree", "Open State Tree", valid, valid);
                Tool(c, {x + w - 62, y, 28, 28}, Action::AIChooseTree, Icon::Down, "Replace the State Tree");
                Tool(c, {x + w - 28, y, 28, 28}, Action::AIClear, Icon::Close, "Detach from this actor");
            }
            else
                AssetButton(c, {x, y, w, 28}, Action::AIChooseTree, 0, "Assign State Tree", "Choose a tree for this instance");
            return y + 40;
        }
        const auto* agent = document->Agent(actor);
        if (!agent || !valid)
        {
            c.Text({x, y, w, 25}, "No active agent", Orange);
            return y + 36;
        }
        const auto& asset = all.at(tree);
        std::string path;
        for (const auto id : agent->path)
            path += (path.empty() ? "" : "  /  ") + asset.tree.At(id).name;
        c.Text({x, y, w, 25}, agent->suspended ? "Player control   /   AI paused" :
            path.empty() ? "Awaiting selection" : path, agent->suspended ? Orange : Mint, 13, true);
        y += 26;
        const auto line = [&](const std::string& name, const std::string& value) {
            const int label = std::min(w / 2, 102);
            c.Text({x, y, label, 22}, name, Subtle, 12);
            c.Text({x + label, y, w - label, 22}, value, Text, 12, true, Align::Right);
            y += 23;
        };
        line(asset.name, agent->reason);
        const auto& memory = agent->memory;
        line("Target", memory.target ? map.Name(memory.target.actor) : "None");
        if (memory.target)
            line("Distance", Decimal(memory.distance) + " m");
        if (memory.lastSeen)
        {
            const auto& at = *memory.lastSeen;
            line("Last sighting", Decimal(at.x, 1) + ", " + Decimal(at.y, 1) + ", " + Decimal(at.z, 1));
            line("Memory left", Decimal(memory.remaining) + " s");
        }
        for (const auto& [id, field] : memory.fields)
            line(field.name, Reflect::Format(field.value));
        return y + 10;
    }
}
