#include "Workspace.h"
#include "PanelStyle.h"

#include <World/Fields.h>

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace Ace::Edit
{
    using namespace Style;

    namespace
    {
        std::string TypeName(const Scene::Component& component)
        {
            const auto& type = Scene::DescribePart(component);
            return type.display.empty() ? type.name : type.display;
        }

        Color Contrast(Color rgb)
        {
            return ((rgb >> 16) * 299 + ((rgb >> 8) & 255) * 587 + (rgb & 255) * 114) >= 145000 ? Deep : Text;
        }
    }

    void Workspace::DrawDetails(Canvas& c, Rect panel)
    {
        const int x = panel.x, y = panel.y, w = panel.w;
        const auto& selection = document->Selected();
        const int a = x + 13, length = w - 26;
        if (selection.empty())
        {
            c.Text({a, y + 55, length, 32}, "No selection", Text, 14, true);
            c.Text({a, y + 88, length, 23}, "Select an actor in the Outliner", Subtle, 12);
            c.Text({a, y + 111, length, 23}, "or click an object in the viewport.", Subtle, 12);
            return;
        }

        const auto first = *selection.begin();
        const auto& world = document->World();
        if (Playing() && std::ranges::any_of(selection, [&](Id id) { return !world.Alive(world.Find(id)); }))
        {
            c.Text({a, y + 55, length, 32}, "Instance no longer active", Subtle, 14, true);
            return;
        }
        const auto& map = document->Map();
        const auto& item = map.At(first);
        const bool single = selection.size() == 1;
        const auto& prefab = map.library.at(item.prefab);
        const auto editor = inspector.tint.has_value() || inspector.parts;
        if (editor)
        {
            const auto label = inspector.parts ? "Prefab components" : "Choose color";
            c.Text({a, y + 49, length - 32, 30}, label, Text, 13, true);
            Tool(c, {a + length - 29, y + 49, 29, 29}, inspector.parts ? Action::Parts : Action::CancelColor,
                Icon::Close, "Return to Details");
        }
        else
        {
            InputBox(c, {a, y + 50, length - (single ? 33 : 0), 28}, Action::DetailFilter,
                inspector.filter.empty() ? "Search details" : inspector.filter, 0, true);
            if (single && !classes.active)
            {
                const auto link = map.classes.find(item.prefab);
                if (link != map.classes.end())
                    Tool(c, {a + length - 30, y + 49, 30, 30}, Action::OpenClass, Icon::Link,
                        "Edit the linked visual class", link->second, false, !Playing());
                else
                    Tool(c, {a + length - 30, y + 49, 30, 30}, Action::Parts, Icon::Boxes,
                        "Manage components on the shared prefab", 0, false, !Playing());
            }
        }
        const Rect body{x, y + 84, w, panel.h - 84};
        c.Clip(body);
        const auto buttonStart = buttons.size();
        int top = body.y + 3 - detailScroll;
        if (inspector.tint)
            top = DrawColor(c, a, top, length);
        else if (classes.active)
        {
            c.Text({a, top, length, 28}, defaults ? "Class defaults" : "Child overrides", Mint, 13, true);
            top = DrawFields(c, a, top + 32, length);
        }
        else if (inspector.parts)
            top = DrawComponents(c, a, top, length, item.prefab);
        else
        {
            const bool search = !inspector.filter.empty();
            if (!search)
            {
                const int nameWidth = Playing() ? length : length - 66;
                if (single)
                    InputBox(c, {a, top, nameWidth, 32}, Action::Rename, map.Name(first));
                else
                    c.Text({a, top, nameWidth, 32}, std::to_string(selection.size()) + " selected", Text, 15, true);
                if (!Playing())
                {
                    Tool(c, {a + length - 62, top, 30, 31}, Action::Duplicate, Icon::Boxes, "Duplicate selected actors    Ctrl+D");
                    Tool(c, {a + length - 30, top, 30, 31}, Action::Remove, Icon::Close, "Remove selected actors    Delete");
                }
                top += 39;
                c.Mark(Icon::Cube, {a, top, 19, 22}, Orange);
                c.Text({a + 26, top, length - 26, 22}, single ? map.prefabNames.at(prefab.id)
                    + "   /   #" + std::to_string(first) : "Shared properties", Subtle, 12);
                top += 33;
            }
            if (Playing())
                Pill(c, {a, top, length, 29}, "Live instance    /    Read only", Active, Mint);
            for (int side = 0; !Playing() && side < 2; ++side)
            {
                const bool active = defaults == bool(side);
                Rect tab{a + side * (length / 2), top, length / 2 - 2, 29};
                const bool linked = side && single && map.classes.contains(item.prefab);
                Pill(c, tab, side ? (linked ? "Edit class" : "Prefab") : "Instance", active ? Active : Tile, active ? Mint : Subtle);
                if (!Playing())
                    Zone(tab, linked ? Action::OpenClass : side ? Action::ShowDefaults : Action::ShowInstance,
                        linked ? "Open the visual class" : side ? "Edit the defaults of selected prefabs" : "Edit instance overrides",
                        linked ? map.classes.at(item.prefab) : 0);
            }
            top += 35;
            if (!search || Match("Transform Position XYZ", inspector.filter))
            {
                top += 5;
                Rule(c, x, top, w);
                top += 6;
                c.Text({a, top, length, 29}, "Position", Text, 14, true);
                c.Text({a + length - 68, top, 66, 29}, "meters", Dim, 11, false, Align::Right);
                top += 32;
                const auto position = world.Global(world.Find(first)).position;
                const std::array coords{position.x, position.y, position.z};
                constexpr std::array colors{0xf47975u, 0x7ad59eu, 0x79a9f2u};
                for (int i = 0; i < 3; ++i)
                {
                    const int px = a + i * (length / 3);
                    c.Text({px, top, 16, 29}, std::string(1, char('X' + i)), colors[i], 11, true);
                    InputBox(c, {px + 14, top, length / 3 - 19, 28}, Action::Axis,
                        single ? Decimal(coords[std::size_t(i)]) : "Mixed", static_cast<Id>(i));
                }
                top += 39;
            }
            if (single && (!defaults || Playing()) && (!search || Match("State Tree AI Blackboard Target", inspector.filter)))
                top = DrawAgentDetails(c, a, top, length, first);
            bool heading = false;
            for (const auto& [key, variable] : inspector.variables)
            {
                if (!variable.data.exposed || !Match("Class variables " + variable.name, inspector.filter))
                    continue;
                if (!heading)
                {
                    heading = true;
                    Rule(c, x, top, w);
                    c.Text({a, top + 5, length, 26}, "Class variables", Mint, 13, true);
                    top += 34;
                }
                const auto arg = map.arguments.find({first, key});
                const bool changed = arg != map.arguments.end();
                const auto shown = changed ? arg->second : Reflect::Format(variable.data.initial);
                const int split = length / 2;
                c.Text({a, top, split - 6, 27}, variable.name, changed ? Mint : Text, 12, changed);
                InputBox(c, {a + split, top, length - split - 26, 27}, Action::GraphArg, shown, key);
                Tool(c, {a + length - 24, top, 24, 27}, Action::GraphReset, Icon::Reset,
                    "Restore the class value", key, false, changed);
                top += 34;
            }
            top = DrawFields(c, a, top, length);
            if (!search || Match("Target ID", inspector.filter))
            {
                if (single)
                {
                    top += 12;
                    Rule(c, x, top, w);
                    top += 14;
                    const auto linked = world.Read(world.Find(first)).target;
                    const Rect drop{a + 72, top, length - 98, 28};
                    const bool dragging = pressed && pressed->action == Action::Select && !Playing();
                    c.Text({a, top, 71, 28}, "Target ID", dragging ? Mint : Subtle, 12);
                    const auto name = linked ? std::to_string(linked) + "   " + map.Name(linked) : "0   None";
                    InputBox(c, drop, Action::SetTarget, dragging ? "Drop actor here" : name, linked);
                    if (dragging)
                        c.Stroke(drop, drop.Has(cursor) ? Mint : Subtle, 4);
                    if (!Playing())
                        Zone({a, top, length - 26, 28}, Action::SetTarget,
                            "Drag an actor from the Outliner here or enter its ID. Use 0 to clear.", linked);
                    Tool(c, {a + length - 22, top, 25, 28}, Action::Follow, Icon::Link,
                        linked ? "Select " + map.Name(linked) : "No linked actor", linked, false,
                        linked && !Playing());
                    top += 45;
                    Rect make{a, top, length, 32};
                    Pill(c, make, "Create prefab", make.Has(cursor) ? Active : Tile, Playing() ? Dim : Mint);
                    if (!Playing())
                        Zone(make, Action::NewPrefab, "Make a reusable variant from this instance");
                    top += 41;
                }
                const auto uses = std::ranges::count(map.level.placements, item.prefab, &Scene::Placement::prefab);
                const auto source = single ? "Revision " + std::to_string(prefab.revision) + "    /    "
                    + std::to_string(uses) + (uses == 1 ? " placement" : " placements") : "Edits apply to all selected actors.";
                c.Text({a, top, length, 22}, source, Dim, 12);
                top += 30;
            }
        }
        c.Unclip();
        ClipZones(buttonStart, body);
        const int content = top + detailScroll - body.y + 10;
        detailScroll = std::clamp(detailScroll, 0, std::max(0, content - body.h));
        Scrollbar(c, body, detailScroll, body.h, content);
    }

    int Workspace::DrawFields(Canvas& c, int x, int y, int w)
    {
        const auto first = *document->Selected().begin();
        const auto& actor = document->World().Read(document->World().Find(first));
        struct Section
        {
            Id component{};
            std::string category, title;
            std::vector<std::size_t> members;
        };
        std::vector<Section> sections;
        for (std::size_t i = 0; i < fields.size(); ++i)
        {
            const auto& f = fields[i];
            const auto type = TypeName(actor.Part(f.component));
            const auto& category = f.field.category;
            const auto title = type + (category.empty() || category == type ? "" : " / " + category);
            if (!Match(title + " " + f.field.name + " " + f.field.display + " " + f.field.units, inspector.filter))
                continue;
            auto section = std::ranges::find_if(sections, [&](const auto& entry) {
                return entry.component == f.component && entry.category == category;
            });
            if (section == sections.end())
                sections.push_back({f.component, category, title, {i}});
            else
                section->members.push_back(i);
        }
        if (sections.empty())
        {
            c.Text({x, y, w, 26}, !inspector.filter.empty() ? "No matching fields" : "No shared editable fields", Subtle, 12);
            return y + 32;
        }

        for (const auto& section : sections)
        {
            const bool closed = inspector.filter.empty() && inspector.folded.contains({section.component, section.category});
            Rule(c, x, y, w);
            const Rect header{x, y + 4, w, 28};
            if (header.Has(cursor))
                c.Fill(header, Tile, 4);
            c.Mark(closed ? Icon::Right : Icon::Down, {x, header.y, 19, header.h}, Dim);
            c.Text({x + 21, header.y, w - 61, header.h}, section.title, Orange, 12, true);
            c.Text({x + w - 40, header.y, 37, header.h}, "#" + std::to_string(section.component), Dim, 11, false, Align::Right);
            if (inspector.filter.empty())
                Zone(header, Action::Category, section.title + "    Expand or collapse", section.members.front());
            y += 37;
            if (closed)
                continue;
            for (auto i : section.members)
            {
                const auto& f = fields[i];
                const auto label = f.field.display.empty() ? f.field.name : f.field.display;
                const bool color = (f.native && (f.field.id == Scene::MeshTint || f.field.id == Scene::LightColor))
                    || (f.field.units == "RGB" && std::holds_alternative<int>(f.value));
                const bool mesh = f.native && f.field.id == Scene::MeshAsset;
                const auto value = f.mixed ? "Mixed" : Reflect::Format(f.value);
                const int mid = x + (mesh || color ? w / 3 : w / 2);
                const Rect box{mid, y, x + w - mid - 24, 28};
                if (f.overridden)
                    c.Dot({x - 6, y + 14}, 2, Orange);
                c.Text({x, y, mid - x - 3, 28}, label, Subtle, 12);
                if (color)
                {
                    const auto tint = Color(std::get<int>(f.value));
                    std::ostringstream hex;
                    hex << '#' << std::uppercase << std::hex << std::setfill('0') << std::setw(6) << tint;
                    Pill(c, box, f.mixed ? "Mixed" : hex.str(), f.mixed ? Edge : tint, f.mixed ? Text : Contrast(tint));
                    if (!Playing())
                        Zone(box, Action::PickColor, "Choose " + label + " with RGB sliders, swatches or a hex value", i);
                }
                else if (mesh)
                {
                    const auto id = std::get<Reflect::AssetRef>(f.value).id;
                    const Rect select{box.x, y, box.w - 24, 28};
                    Pill(c, select, f.mixed ? "Mixed" : MeshName(id), select.Has(cursor) ? Active : Tile,
                        knownMeshes.contains(id) ? Text : Red);
                    if (!Playing())
                        Zone(select, Action::PickMesh, "Choose a mesh in Content", i);
                    Tool(c, {box.x + box.w - 23, y, 23, 28}, Action::FindMesh, Icon::Search,
                        "Find " + MeshName(id) + " in Content", i, false, !f.mixed && !Playing());
                }
                else if (std::holds_alternative<bool>(f.value))
                {
                    const Rect toggle{mid, y + 4, 33, 19};
                    const auto on = std::get<bool>(f.value);
                    c.Fill(toggle, f.mixed ? Tile : on ? Mint : Edge, 9);
                    if (f.mixed)
                        c.Fill({mid + 9, y + 12, 15, 2}, Subtle);
                    else
                        c.Dot({mid + (on ? 23 : 10), y + 13}, 6, on ? Deep : Text);
                    if (!Playing())
                        Zone(toggle, Action::Property, "Toggle " + label, i);
                }
                else
                    InputBox(c, box, Action::Property, value + (f.field.units.empty() || f.mixed ? "" : " " + f.field.units), i);
                Tool(c, {x + w - 22, y, 25, 28}, Action::Reset, Icon::Reset, "Reset " + label, i,
                    f.overridden, f.overridden && !Playing());
                y += 35;
            }
            y += 4;
        }
        return y;
    }

    int Workspace::DrawColor(Canvas& c, int x, int y, int w)
    {
        const auto& f = fields.at(inspector.tint.value());
        const auto title = f.field.display.empty() ? f.field.name : f.field.display;
        c.Text({x, y, w, 26}, title + (defaults ? "    /    Prefab" : "    /    Instance"), Subtle, 12, true);
        y += 32;
        c.Fill({x, y, w / 2, 55}, f.mixed ? Tile : Color(std::get<int>(f.value)), 5);
        c.Fill({x + w / 2, y, w - w / 2, 55}, inspector.rgb, 5);
        c.Text({x, y + 56, w / 2, 23}, f.mixed ? "Mixed" : "Before", Dim, 11, false, Align::Center);
        c.Text({x + w / 2, y + 56, w / 2, 23}, "After", Dim, 11, false, Align::Center);
        y += 91;
        constexpr std::array names{"R", "G", "B"};
        constexpr std::array colors{0xf47975u, 0x7ad59eu, 0x79a9f2u};
        for (unsigned i = 0; i < 3; ++i)
        {
            const auto v = (inspector.rgb >> (16 - 8 * i)) & 255;
            const Rect slider{x + 20, y, w - 62, 28};
            c.Text({x, y, 20, 28}, names[i], colors[i], 12, true);
            c.Fill({slider.x, y + 12, slider.w, 4}, Edge, 2);
            const int pos = int((v * unsigned(slider.w - 1) + 127) / 255);
            c.Fill({slider.x, y + 12, pos, 4}, colors[i], 2);
            c.Dot({slider.x + pos, y + 14}, 6, colors[i]);
            c.Text({x + w - 36, y, 36, 28}, std::to_string(v), Text, 12, false, Align::Right);
            Zone(slider, Action::ColorChannel, "Drag to change the channel", i);
            y += 33;
        }
        constexpr std::array palette{0xffffffu, 0xa2afbdu, 0x121820u, 0xff7777u,
            0xffb06au, 0x58dec5u, 0x4695ffu, 0xb794f4u};
        const int sw = w / int(palette.size());
        for (int i = 0; i < int(palette.size()); ++i)
        {
            const Rect area{x + i * sw, y + 8, sw - 3, 23};
            const auto choice = palette[std::size_t(i)];
            c.Fill(area, choice, 3);
            if (area.Has(cursor) || choice == inspector.rgb)
                c.Stroke(area.Inset(-1), Text, 3);
            Zone(area, Action::Swatch, "Use this swatch", choice);
        }
        y += 45;
        c.Text({x, y, 41, 28}, "Hex", Subtle, 12);
        InputBox(c, {x + 43, y, w - 43, 28}, Action::HexColor, HexColor());
        y += 44;
        const Rect cancel{x, y, w / 2 - 3, 31}, apply{x + w / 2 + 3, y, w / 2 - 3, 31};
        Pill(c, cancel, "Cancel");
        Pill(c, apply, "Apply", Mint, Deep);
        Zone(cancel, Action::CancelColor, "Discard this color");
        Zone(apply, Action::AcceptColor, "Apply to the selection in one edit");
        return y + 41;
    }

    int Workspace::DrawComponents(Canvas& c, int x, int y, int w, Id prefab)
    {
        const auto& map = document->Map();
        const auto& components = map.library.at(prefab).components;
        const auto chosen = std::ranges::find(components, inspector.component, &Scene::Component::id);
        if (chosen == components.end())
            inspector.component = 0;
        c.Text({x, y, w, 26}, map.prefabNames.at(prefab), Orange, 14, true);
        c.Text({x, y + 26, w, 24}, "Changes affect all instances", Subtle, 12);
        y += 59;
        std::map<Id, int> depths;
        for (auto it = components.begin(); it != components.end(); ++it)
        {
            const auto& entry = *it;
            const auto depth = entry.parent ? depths.at(entry.parent) + 1 : 0;
            depths[entry.id] = depth;
            const int indent = std::min(depth * 12, 42);
            Rect r{x, y, w - 32, 29};
            const bool active = entry.id == inspector.component;
            if (r.Has(cursor) || active)
                c.Fill(r, active ? Active : Tile, 4);
            c.Mark(Icon::Cube, {x + indent, y, 23, 29}, active ? Mint : Dim);
            const auto label = TypeName(entry) + "   #" + std::to_string(entry.id);
            c.Text({x + 25 + indent, y, r.w - indent - 26, 29}, label, active ? Mint : Text, 12);
            Zone(r, Action::SelectPart, "Select " + label + " as parent for an added component", entry.id);
            if (chosen != components.end() && it < chosen && entry.id != chosen->parent && (!classes.active || defaults))
                Tool(c, {x + w - 30, y, 29, 29}, Action::AttachPart, Icon::Link,
                    "Attach selected component below " + label, entry.id);
            y += 32;
        }
        if (classes.active && !defaults)
        {
            c.Text({x, y + 5, w, 26}, "Inherited from parent", Subtle, 12);
            return y + 38;
        }
        if (chosen != components.end())
        {
            const bool removable = chosen != components.begin() && (classes.active || std::holds_alternative<Reflect::Object>(chosen->data))
                && std::ranges::none_of(components, [&](const auto& entry) { return entry.parent == chosen->id; });
            if (chosen->parent)
            {
                const Rect detach{x, y + 3, w / 2 - 3, 29};
                Pill(c, detach, "Detach");
                Zone(detach, Action::RootPart, "Make the component a root");
            }
            if (removable)
            {
                const Rect remove{x + w / 2 + 3, y + 3, w / 2 - 3, 29};
                Pill(c, remove, "Remove", Tile, Red);
                Zone(remove, Action::RemovePart, "Remove the selected childless component");
            }
            if (chosen->parent || removable)
                y += 37;
        }
        y += 12;
        Rule(c, x, y, w);
        c.Text({x, y + 5, w, 26}, "Add component", Subtle, 13, true);
        y += 38;
        for (auto type : registry.Types())
        {
            const auto& info = registry.Describe(type);
            if (info.kind != Reflect::Kind::Component
                || (!std::ranges::any_of(info.functions, [](const auto& f) { return f.info.script; })
                && !std::ranges::any_of(info.properties, [](const auto& p) { return p.info.script; })))
                continue;
            const Rect add{x, y, w, 29};
            const auto name = info.display.empty() ? info.name : info.display;
            Pill(c, add, "+   " + name, add.Has(cursor) ? Active : Tile, Mint);
            Zone(add, Action::AddPart, "Add " + name + " to the shared prefab", type);
            y += 34;
        }
        return y;
    }
}
