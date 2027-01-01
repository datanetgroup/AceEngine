#include "Workspace.h"
#include "PanelStyle.h"

#include <algorithm>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::DrawClassList(Canvas& c, int top, int w, int h)
    {
        const auto button = [&](Rect r, Action action, const std::string& label, const std::string& hint,
                                bool enabled = true, Color color = Text) {
            Pill(c, r, label, enabled && r.Has(cursor) ? Edge : Tile, enabled ? color : Dim);
            if (enabled)
                Zone(r, action, hint);
        };
        const auto& library = classes.library;
        const bool valid = !savedError && !Playing() && classes.error.empty();
        const int infoX = w - std::clamp(w / 4, 260, 340);
        if (typing && typing->action >= Action::NewClass && typing->action <= Action::ChildClass)
        {
            const auto label = typing->action == Action::ChildClass ? "New child class" :
                typing->action == Action::ClassFromActor ? "From selection" : "New visual class";
            c.Text({13, top, 132, 28}, label, Mint, 13, true);
            InputBox(c, {147, top, w - 367, 28}, typing->action, {});
            c.Text({w - 209, top, 198, 28}, "Enter to create    /    Esc to cancel", Subtle, 12);
        }
        else
        {
            button({12, top, 78, 28}, Action::ShowAssets, "< Assets", "Back to models and textures");
            button({96, top, 95, 28}, Action::NewClass, "+ Class", "Start a class with a box mesh", valid, Mint);
            button({197, top, 109, 28}, Action::ClassFromActor, "From actor", "Copy the selected actor's components and graph",
                valid && document->Selected().size() == 1);
            InputBox(c, {315, top, infoX - 328, 28}, Action::FilterClasses,
                classes.filter.empty() ? "Search classes" : classes.filter, 0, true);
            c.Mark(Icon::Link, {infoX + 12, top, 25, 28}, Mint);
            c.Text({infoX + 45, top, w - infoX - 60, 28}, "VISUAL CLASSES", Subtle, 12, true);
        }
        const int y = top + 39, body = h - 39;
        Rule(c, 0, y - 6, w);
        Separator(c, infoX, y - 5, body + 9);
        if (!classes.error.empty())
        {
            c.Text({14, y, w - 28, 32}, "Cannot load classes. " + classes.error, Red, 14, true);
            return;
        }

        std::vector<Id> ids;
        for (const auto& [id, entry] : library.Entries())
            if (Match(entry.name, classes.filter))
                ids.push_back(id);
        std::ranges::sort(ids, [&](Id a, Id b) { return library.At(a).name < library.At(b).name; });
        if (std::ranges::find(ids, classes.selected) == ids.end())
            classes.selected = ids.empty() ? 0 : ids.front();
        if (ids.empty())
        {
            const int mid = y + body / 2;
            c.Text({10, mid - 32, infoX - 20, 32}, classes.filter.empty() ? "Build a reusable actor" : "No matching classes",
                Text, 17, true, Align::Center);
            c.Text({10, mid + 1, infoX - 20, 28}, "Start with a box or select one actor in the level.",
                Subtle, 13, false, Align::Center);
            c.Text({infoX + 16, y + 6, w - infoX - 28, 26}, "Shared across levels", Mint, 14, true);
            c.Text({infoX + 16, y + 37, w - infoX - 28, 24}, "Edit the parent once. Children", Subtle, 13);
            c.Text({infoX + 16, y + 59, w - infoX - 28, 24}, "keep their own overrides.", Subtle, 13);
            return;
        }
        const int columns = std::max(1, (infoX - 22) / 140), rows = std::max(1, body / 149);
        const int dx = (infoX - 18) / columns, dy = std::min(body, 180 * rows) / rows;
        const int total = (int(ids.size()) + columns - 1) / columns;
        classes.scroll = std::clamp(classes.scroll, 0, std::max(0, total - rows));
        for (int i = 0; i < columns * rows; ++i)
        {
            const auto index = std::size_t(classes.scroll * columns + i);
            if (index >= ids.size())
                break;
            const auto id = ids[index];
            const auto& entry = library.At(id);
            const Rect card{12 + i % columns * dx, y + i / columns * dy, dx - 10, dy - 4};
            const bool active = classes.selected == id;
            c.Fill(card, active ? Active : Tile, 6);
            const auto& image = ModelImage(id, false, true);
            const int area = card.h - 46;
            c.Fill({card.x + 2, card.y + 2, card.w - 4, area}, Deep, 4);
            const int size = std::min(card.w - 6, area * 3 / 2);
            c.Picture({card.x + (card.w - size) / 2, card.y + 2 + (area - size * 2 / 3) / 2, size, size * 2 / 3}, image);
            c.Text({card.x + 8, card.y + card.h - 42, card.w - 16, 23}, entry.name, active ? Mint : Text, 13, true);
            c.Text({card.x + 8, card.y + card.h - 21, card.w - 16, 19},
                entry.parent ? "Child of " + library.At(entry.parent).name : AssetsUI::Describe(entry.base).name, Subtle, 11);
            if (active || card.Has(cursor))
                c.Stroke(card, active ? Mint : Subtle, 6);
            if (valid && levels.pending.empty())
                Zone(card, Action::PickClass, entry.name + "    Drag into a viewport to place an instance", id);
        }
        Scrollbar(c, {0, y, infoX, body}, classes.scroll, rows, total);
        const auto id = classes.selected;
        const auto& entry = library.At(id);
        const int x = infoX + 13, span = w - x - 13;
        c.Text({x, y, span, 27}, entry.name, Text, 15, true);
        c.Text({x, y + 25, span, 21}, std::to_string(library.Prototype(id).components.size()) +
            " components    /    " + (library.Script(id).empty() ? "No graph" : "AceGraph"), Subtle, 12);
        button({x, y + 50, span / 2 - 3, 29}, Action::OpenClass, "Edit class", "Open the class preview and graph", valid, Mint);
        button({x + span / 2 + 3, y + 50, span / 2 - 3, 29}, Action::PlaceClass, "+ Place", "Place at the view pivot", valid);
        button({x, y + 85, span, 28}, Action::ChildClass, "Create child class", "Inherit the selected defaults and graph", valid);
        if (body >= 145)
            c.Text({x, y + 121, span, 24}, entry.parent ? "Parent    " + library.At(entry.parent).name :
                "Root class    /    revision " + std::to_string(entry.revision), Dim, 12);
    }

    void Workspace::DrawClassHeader(Canvas& c)
    {
        const auto& asset = classes.library.At(classes.active);
        c.Fill({0, 0, width, 56}, Top);
        c.Mark(Icon::Logo, {10, 4, 43, 46}, Orange);
        const auto button = [&](int x, int w, Action action, const std::string& label, Color color, bool enabled = true) {
            const Rect rect{x, 12, w, 32};
            Pill(c, rect, label, enabled && rect.Has(cursor) ? Edge : Tile, enabled ? color : Dim);
            if (enabled)
                Zone(rect, action, label);
        };
        c.Text({59, 2, 218, 22}, "VISUAL CLASS", Mint, 11, true);
        c.Text({59, 21, 218, 30}, asset.name + (document->Dirty() ? "  *" : ""), Text, 15, true);
        Separator(c, 278, 14, 28);
        if (classes.closing)
        {
            c.Text({302, 11, width - 718, 34}, "Save this class before leaving?", Text, 14, true);
            button(width - 405, 159, Action::SaveClassAndBack, "Save and return", Mint);
            button(width - 237, 110, Action::ClassDiscard, "Discard edits", Red);
            button(width - 118, 102, Action::ClassCancel, "Cancel", Text);
            return;
        }
        Tool(c, {291, 12, 32, 32}, Action::Undo, Icon::Undo, "Undo    Ctrl+Z", 0, false, document->CanUndo());
        Tool(c, {326, 12, 32, 32}, Action::Redo, Icon::Redo, "Redo    Ctrl+Y", 0, false, document->CanRedo());
        if (asset.parent)
            button(379, 195, Action::ClassParent, "Parent    " + classes.library.At(asset.parent).name, Subtle, !document->Dirty());
        else
            c.Text({378, 10, 168, 36}, std::string(AssetsUI::Describe(asset.base).name) + "    /    Root class", Subtle, 13);
        if (fs::exists(classes.recovery))
            button(width - 425, 123, Action::ClassRecover, "Recover draft", Orange);
        button(width - 294, 119, Action::Save, "Save class", Mint, document->Dirty());
        button(width - 167, 153, Action::ClassBack, "Back to level", Text);
    }

    void Workspace::DrawClassTree(Canvas& c)
    {
        c.Fill(left, Paper);
        c.Fill({left.x, left.y, left.w, 42}, Top);
        c.Mark(Icon::Boxes, {12, left.y, 26, 42}, Mint);
        c.Text({44, left.y, left.w - 50, 42}, "Components", Text, 14, true);
        const Rect body{left.x, left.y + 43, left.w, left.h - 43};
        c.Clip(body);
        const auto first = buttons.size();
        const int end = DrawComponents(c, 13, body.y + 5 - classes.treeScroll, left.w - 26, 1);
        c.Unclip();
        ClipZones(first, body);
        const int size = end + classes.treeScroll - body.y + 9;
        classes.treeScroll = std::clamp(classes.treeScroll, 0, std::max(0, size - body.h));
        Scrollbar(c, body, classes.treeScroll, body.h, size);
    }

    void Workspace::DrawClassShelf(Canvas& c)
    {
        c.Fill(shelf, Paper);
        const int y = shelf.y;
        if (inspector.meshes)
        {
            c.Text({14, y, 117, 42}, "Meshes", Mint, 14, true);
            DrawPanel(c, Pane::Content, shelf, 117);
            return;
        }
        c.Mark(Icon::Link, {10, y, 26, 42}, Mint);
        c.Text({43, y, 213, 42}, defaults ? "Component settings" : "Inheritance", Text, 14, true);
        if (classes.actorEvents && defaults && !document->Map().scripts.contains(1))
        {
            const Rect action{218, y + 7, 147, 28};
            Pill(c, action, "+  Interaction", action.Has(cursor) ? Edge : Tile, Mint);
            Zone(action, Action::ClassInteraction, "Create an editable Activate graph that switches the actor highlight");
        }
        else if (classes.actorEvents && document->Map().scripts.contains(1))
        {
            const Rect rebuild{218, y + 7, 154, 28};
            Pill(c, rebuild, "Rebuild preview", rebuild.Has(cursor) ? Edge : Tile, Mint);
            Zone(rebuild, Action::ClassRebuild, "Rebuild from defaults and run only Construction");
            const bool failed = !classes.previewError.empty();
            c.Text({384, y, shelf.w - 398, 42}, failed ? classes.previewError : classes.constructed
                ? "Construction complete" : "No Construction event. Showing defaults.", failed ? Red : Subtle, 12);
        }
        Rule(c, 0, y + 42, shelf.w);
        if (!defaults)
        {
            const auto& asset = classes.library.At(classes.active);
            c.Text({16, y + 51, shelf.w - 32, 30}, "Parent    /    " + classes.library.At(asset.parent).name, Mint, 14, true);
            c.Text({16, y + 83, shelf.w - 32, 26}, "Edit fields in Details to override inherited values. Reset a field to follow the parent again.",
                Subtle, 13);
            const auto& scripts = document->Map().scripts;
            const auto& parent = classes.library.Script(asset.parent);
            const bool inherited = scripts.contains(1) ? scripts.at(1) == parent : parent.empty();
            if (inherited)
                c.Text({16, y + 112, shelf.w - 32, 26}, "The graph follows the parent until you save your own changes.", Subtle, 13);
            else
            {
                c.Text({16, y + 112, 211, 27}, "This class uses its own graph.", Subtle, 13);
                const Rect reset{232, y + 112, 156, 27};
                Pill(c, reset, "Use parent graph", reset.Has(cursor) ? Edge : Tile, Mint);
                Zone(reset, Action::ClassInheritGraph, "Remove the graph override. Undo restores the child graph.");
            }
            return;
        }
        constexpr std::array names{"Box", "Spindle", "Point light", "Camera", "Trigger", "Volume"};
        const int dx = std::min(124, (shelf.w - 29) / 6);
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            const Rect r{14 + int(i) * dx, y + 56, dx - 7, 29};
            Pill(c, r, "+  " + std::string(names[i]), r.Has(cursor) ? Edge : Tile, Mint);
            Zone(r, Action::ClassPart, "Add a component below the current selection", i);
        }
        if (!inspector.component)
        {
            c.Text({15, y + 100, shelf.w - 30, 28}, "Select a component to set its local position or attach a new component to it.", Subtle, 13);
            return;
        }
        const auto p = document->Editor().Read(document->Editor().Find(1)).Part(inspector.component).local.position;
        c.Text({15, y + 102, 188, 28}, "Local offset   /   #" + std::to_string(inspector.component), Text, 13, true);
        const std::array values{p.x, p.y, p.z};
        constexpr std::array colors{0xf47975u, 0x7ad59eu, 0x79a9f2u};
        for (int i = 0; i < 3; ++i)
        {
            const int x = 209 + i * 135;
            c.Text({x, y + 102, 20, 28}, std::string(1, char('X' + i)), colors[i], 12, true);
            InputBox(c, {x + 20, y + 102, 99, 28}, Action::ClassOffset, Decimal(values[std::size_t(i)]), Id(i));
        }
        c.Text({625, y + 102, 78, 28}, "meters", Dim, 12);
    }
}
