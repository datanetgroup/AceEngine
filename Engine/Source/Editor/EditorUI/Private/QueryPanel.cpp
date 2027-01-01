#include "Workspace.h"
#include "PanelStyle.h"

#include <algorithm>
#include <cmath>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::DrawQuery(Canvas& c, const AssetsUI::Definition& item)
    {
        const auto& sensing = item.query;
        const auto& map = document->Map();
        const auto& world = document->Editor();
        const auto candidates = AI::Snapshot(world, map.agentTrees);
        if (!definition.origin && !candidates.empty())
        {
            const auto first = std::ranges::find_if(candidates, [&](const auto& option) {
                return option.assigned && created.library.Entries().contains(map.agentTrees.at(option.actor.actor))
                    && created.library.At(map.agentTrees.at(option.actor.actor)).environment == item.id;
            });
            definition.origin = (first == candidates.end() ? candidates.front() : *first).actor.actor;
        }
        const auto owner = world.Find(definition.origin);
        const auto origin = owner ? world.Global(owner).position : Scene::Vec3{};
        const auto hits = owner ? AI::Evaluate(sensing, owner, origin, candidates) : std::vector<AI::Match>{};
        const int splitA = std::clamp(width / 5, 219, 291);
        const int splitB = width - std::clamp(width / 4, 246, 347);
        const int bottom = height - 33;
        const int x = 19, w = splitA - 2 * x;
        c.Fill({splitA, 60, splitB - splitA, bottom - 60}, Deep);
        Separator(c, splitA, 60, bottom - 60);
        Separator(c, splitB, 60, bottom - 60);
        c.Text({x, 76, w, 26}, "Query settings", Text, 16, true);
        c.Text({x, 116, w, 21}, "Preview from", Subtle, 12, true);
        AssetButton(c, {x, 142, w, 31}, Action::AIOrigin, 0,
            owner ? map.Name(definition.origin) : "Place an actor first",
            "Choose a preview origin. The owner is excluded.", true, bool(owner));
        c.Text({x, 192, w, 21}, "Candidates", Subtle, 12, true);
        AssetButton(c, {x, 218, w, 31}, Action::AICandidates, 0, AI::Name(sensing.candidates),
            "Filter other actors by type and assignment");
        c.Text({x, 269, w, 21}, "Distance in meters", Subtle, 12, true);
        c.Text({x, 297, w - 98, 29}, "Minimum", Subtle, 12);
        InputBox(c, {x + w - 92, 297, 92, 29}, Action::AIMinimum, Reflect::Format(sensing.minimum));
        c.Text({x, 333, w - 98, 29}, "Maximum", Subtle, 12);
        InputBox(c, {x + w - 92, 333, 92, 29}, Action::AIMaximum, Reflect::Format(sensing.maximum));
        c.Text({x, 382, w, 21}, "Rank by distance", Subtle, 12, true);
        AssetButton(c, {x, 408, w, 31}, Action::AIRank, 0, AI::Name(sensing.rank),
            "Switch between nearest and farthest. Actor ID breaks ties.");
        if (bottom > 520)
        {
            Rule(c, x, 461, w);
            c.Text({x, 476, w, 21}, "In play, each agent runs this", Subtle, 12);
            c.Text({x, 497, w, 21}, "query from its own position.", Subtle, 12);
        }

        const int inner = splitB - splitA - 44;
        c.Text({splitA + 22, 76, inner - 100, 26}, "Level preview", Text, 16, true);
        c.Text({splitB - 128, 76, 106, 26}, "TOP   /   XZ", Dim, 11, true, Align::Right);
        const Rect plot{splitA + 8, 120, splitB - splitA - 16, bottom - 198};
        const auto pivot = plot.Center();
        const int radius = std::max(20, std::min(plot.h, plot.w) / 2 - 26);
        const float scale = float(radius) / std::max(sensing.maximum, .001f);
        const int excluded = std::min(radius, int(std::round(sensing.minimum * scale)));
        c.Clip(plot);
        c.Dot(pivot, radius, Mint);
        c.Dot(pivot, radius - 1, Active);
        if (excluded > 1)
        {
            c.Dot(pivot, excluded, Dim);
            c.Dot(pivot, excluded - 1, Deep);
        }
        for (int i = -4; i <= 4; ++i)
        {
            const int d = i * radius / 4;
            const auto color = i ? Edge : Dim;
            c.Line({pivot.x + d, pivot.y - radius - 6}, {pivot.x + d, pivot.y + radius + 6}, color);
            c.Line({pivot.x - radius - 6, pivot.y + d}, {pivot.x + radius + 6, pivot.y + d}, color);
        }
        c.Text({pivot.x - 42, pivot.y - radius - 26, 84, 20}, "+Z", Dim, 11, true, Align::Center);
        c.Text({pivot.x + radius + 6, pivot.y - 10, 23, 20}, "+X", Dim, 11, true);
        if (owner)
        {
            const auto projectPoint = [&](Scene::Vec3 position) {
                return Point{pivot.x + int(std::round((position.x - origin.x) * scale)),
                             pivot.y - int(std::round((position.z - origin.z) * scale))};
            };
            // Only project in-range coordinates so distant scenery cannot overflow the UI.
            for (const auto& candidate : candidates)
            {
                auto delta = candidate.position - origin;
                if (Scene::Dot(delta, delta) <= sensing.maximum * sensing.maximum)
                    c.Dot(projectPoint(candidate.position), 4, Dim);
            }
            for (const auto& hit : hits)
                c.Dot(projectPoint(hit.position), 6, Orange);
            c.Dot(pivot, 9, Deep);
            c.Dot(pivot, 6, Text);
            if (!hits.empty())
            {
                const auto point = projectPoint(hits.front().position);
                c.Line(pivot, point, Mint, 2);
                c.Dot(point, 11, Deep);
                c.Dot(point, 8, Mint);
                const auto label = map.Name(hits.front().actor.actor);
                const int size = std::min(144, inner);
                const int at = std::clamp(point.x - size / 2, splitA + 14, splitB - size - 14);
                Pill(c, {at, point.y < pivot.y ? point.y + 16 : point.y - 42, size, 25}, label, Paper, Mint);
            }
        }
        c.Unclip();
        c.Text({splitA + 21, bottom - 64, inner, 23}, hits.empty() ? "No target in range" :
            "Best match    /    " + map.Name(hits.front().actor.actor) + "     " + Decimal(hits.front().distance) + " m",
            hits.empty() ? Subtle : Mint, 14, true, Align::Center);
        c.Text({splitA + 21, bottom - 39, inner, 22}, "Origin in white    /    Other matches in orange",
            Subtle, 12, false, Align::Center);

        const int a = splitB + 19, length = width - a - 19;
        c.Text({a, 76, length, 26}, "Ranked results    " + std::to_string(hits.size()), Text, 16, true);
        c.Text({a, 116, length, 24}, AI::Name(sensing.rank), Subtle, 12);
        Rule(c, a, 147, length);
        definition.area = {splitB + 1, 150, width - splitB - 1, bottom - 150};
        const int rows = std::max(1, (definition.area.h - 10) / 44);
        definition.listScroll = std::clamp(definition.listScroll, 0, std::max(0, int(hits.size()) - rows));
        if (hits.empty())
        {
            c.Text({a, 170, length, 23}, "Try another origin, range", Subtle, 13);
            c.Text({a, 193, length, 23}, "or candidate type.", Subtle, 13);
        }
        for (int i = definition.listScroll; i < int(hits.size()) && i < definition.listScroll + rows; ++i)
        {
            const int y = 159 + (i - definition.listScroll) * 44;
            c.Fill({a, y, length, 39}, i ? Tile : Active, 5);
            c.Text({a + 9, y, 34, 39}, std::to_string(i + 1), i ? Orange : Mint, 12, true);
            c.Text({a + 42, y, length - 129, 39}, map.Name(hits[i].actor.actor), i ? Text : Mint, 13, true);
            c.Text({a + length - 87, y, 78, 39}, Decimal(hits[i].distance) + " m", Subtle, 12, false, Align::Right);
        }
        Scrollbar(c, definition.area, definition.listScroll, rows, int(hits.size()));
    }
}
