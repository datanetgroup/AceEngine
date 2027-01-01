#include "Workspace.h"
#include "PanelStyle.h"

namespace Ace::Edit
{
    using namespace Style;
    namespace
    {
        Color Accent(AssetsUI::Kind kind)
        {
            if (kind == AssetsUI::Kind::Data)
                return Orange;
            if (kind == AssetsUI::Kind::Animation)
                return 0xbc9afd;
            if (kind == AssetsUI::Kind::Blackboard)
                return 0x7abdf7;
            if (kind == AssetsUI::Kind::Query)
                return 0xd9d479;
            return Mint;
        }
    }

    void Workspace::DrawCreatedCard(Canvas& c, Rect rect, BrowserItem item)
    {
        const auto id = item.id;
        const bool visual = item.action == Action::PickVisual;
        const auto kind = visual ? classes.library.At(id).base : created.library.At(id).kind;
        const auto& name = visual ? classes.library.At(id).name : created.library.At(id).name;
        const auto& location = visual ? classes.library.At(id).folder : created.library.At(id).folder;
        const auto& type = AssetsUI::Describe(kind);
        const auto color = Accent(kind);
        const bool selected = (visual ? created.visual : created.record) == id;
        const Rect previewArea{rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 50};
        c.Fill(rect, selected ? Active : Tile, 6);
        c.Fill(previewArea, Deep, 4);
        const auto centerPoint = previewArea.Center();
        if (visual)
        {
            const auto& image = ModelImage(id, false, true);
            const int size = std::min(rect.w - 6, previewArea.h * 3 / 2);
            if (image.width && image.height && size > 1)
                c.Picture({centerPoint.x - size / 2, centerPoint.y - size / 3, size, size * 2 / 3}, image);
            c.Mark(classes.library.At(id).parent ? Icon::Link : Icon::Boxes,
                {rect.x + 5, rect.y + 5, 20, 20}, color);
        }
        else if (kind == AssetsUI::Kind::Query)
        {
            const auto [x, y] = centerPoint;
            for (const int radius : {22, 12})
            {
                c.Dot(centerPoint, radius, color);
                c.Dot(centerPoint, radius - 1, Deep);
            }
            c.Line(centerPoint, {x + 15, y - 16}, color, 2);
            c.Dot({x + 12, y - 12}, 4, color);
            c.Dot({x - 6, y + 4}, 3, Mint);
        }
        else if (kind == AssetsUI::Kind::StateTree)
        {
            const auto [x, y] = centerPoint;
            for (int i = -1; i <= 1; ++i)
            {
                const int child = x + i * 24;
                c.Line({x, y}, {child, y}, color, 2);
                c.Line({child, y}, {child, y + 11}, color, 2);
                c.Fill({child - 9, y + 10, 18, 12}, color, 3);
            }
            c.Line({x, y - 12}, {x, y}, color, 2);
            c.Fill({x - 14, y - 23, 28, 14}, color, 3);
        }
        else if (kind == AssetsUI::Kind::Data || kind == AssetsUI::Kind::Blackboard)
        {
            const Rect page{centerPoint.x - 19, centerPoint.y - 22, 38, 44};
            c.Fill(page, Tile, 4);
            c.Stroke(page, color, 4);
            for (int i = 0; i < 3; ++i)
            {
                const int y = page.y + 11 + i * 11;
                c.Dot({page.x + 9, y}, 2, color);
                c.Line({page.x + 15, y}, {page.x + 28 - (i == 2 ? 5 : 0), y}, color, 2);
            }
        }
        else
        {
            const auto [x, y] = centerPoint;
            for (int sign : {-1, 1})
            {
                const int offset = sign * 13;
                c.Curve({x - 14, y}, {x + 4, y}, {x - 5, y + offset}, {x + 12, y + offset}, color);
                c.Fill({x + 10, y + offset - 8, 24, 16}, Tile, 3);
                c.Stroke({x + 10, y + offset - 8, 24, 16}, color, 3);
            }
            c.Fill({x - 34, y - 9, 24, 18}, color, 3);
        }
        c.Fill({rect.x + 4, rect.y + rect.h - 47, rect.w - 8, 2}, color);
        c.Text({rect.x + 7, rect.y + rect.h - 43, rect.w - 14, 22}, name, selected ? Mint : Text, 13, true);
        c.Text({rect.x + 7, rect.y + rect.h - 23, rect.w - 14, 20}, type.name, Subtle, 11);
        if (selected || rect.Has(cursor))
            c.Stroke(rect, selected ? Mint : Subtle, 6);
        if (!Playing())
            Zone(rect, item.action, AssetsUI::LogicalPath(location, name) +
                (visual ? "    Double-click to edit the graph or drag to place" : "    Double-click to edit"), id);
    }

    void Workspace::DrawCreatedInfo(Canvas& c, Rect rect, bool edit)
    {
        const auto [x, y, w, h] = rect;
        const auto visual = created.visual;
        const auto record = created.record;
        const auto kind = visual ? classes.library.At(visual).base : created.library.At(record).kind;
        const auto& type = AssetsUI::Describe(kind);
        const auto& name = visual ? classes.library.At(visual).name : created.library.At(record).name;
        const auto button = [&](Rect area, Action action, const std::string& label, const std::string& hint,
                                bool enabled, Color color, Id id = 0) {
            Pill(c, area, label, enabled && area.Has(cursor) ? Edge : Tile, enabled ? color : Dim);
            if (enabled)
                Zone(area, action, hint, id);
        };
        c.Text({x, y, w - 76, 25}, name, Text, 14, true);
        button({x + w - 70, y, 70, 25}, Action::EditCreated, "Edit", type.description, edit, Mint);
        c.Text({x, y + 26, w, 21}, type.name, Accent(kind), 12, true);
        const int half = (w - 6) / 2;
        if (visual)
        {
            button({x, y + 51, half, 25}, Action::PlaceClass, "+ Place", "Place this class at the view pivot", edit, Mint, visual);
            button({x + half + 6, y + 51, half, 25}, Action::DeriveClass, "Create child", "Inherit defaults and graph", edit, Text);
            const auto parent = classes.library.At(visual).parent;
            if (h >= 138)
                c.Text({x, y + 110, w, 22}, parent ? "Parent    " + classes.library.At(parent).name :
                    "Drag into a viewport to place.", Subtle, 12);
        }
        else if (kind == AssetsUI::Kind::Data)
        {
            button({x, y + 51, w, 25}, Action::ApplyRecord, "Apply to selection",
                "Copy matching fields to exposed graph variables", edit && !document->Selected().empty(), Mint);
            if (h >= 138)
                c.Text({x, y + 110, w, 22}, std::to_string(created.library.At(record).fields.size()) + " fields", Subtle, 12);
        }
        else if (kind == AssetsUI::Kind::StateTree)
            button({x, y + 51, w, 25}, Action::AIAssign, "Assign to selection", "Drive the selected pawns in play",
                edit && !document->Selected().empty(), Mint, record);
        else if (kind == AssetsUI::Kind::Blackboard)
            c.Text({x, y + 51, w, 25}, std::to_string(created.library.At(record).fields.size()) + " memory keys", Subtle, 12);
        else if (kind == AssetsUI::Kind::Query)
        {
            const auto& sensing = created.library.At(record).query;
            c.Text({x, y + 51, w, 25}, std::string(AI::Name(sensing.rank)) + "    " +
                Reflect::Format(sensing.maximum) + " m", Subtle, 12);
        }
        else
            c.Text({x, y + 51, w, 25}, std::to_string(created.library.At(record).motion.states.size()) + " motion states", Subtle, 12);
        button({x, y + 81, half, 25}, Action::MoveCreated, "Move / rename", "Edit the path relative to Content", edit, Text);
        button({x + half + 6, y + 81, half, 25}, created.confirm ? Action::ConfirmCreated : Action::DeleteCreated,
            created.confirm ? "Confirm delete" : "Delete", "Delete an unused asset", edit, Red);
    }
}
