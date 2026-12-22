#include "Workspace.h"
#include "PanelStyle.h"

#include <charconv>
#include <stdexcept>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::ListActorTypes()
    {
        auto& choices = placer.choices;
        choices.clear();
        const auto add = [&](ActorKind kind, Id key, const std::string& name, const std::string& category, Icon icon) {
            if (Match(category + " " + name, placer.filter))
                choices.push_back({kind, key, name, category, icon});
        };
        for (auto id : {Render::Box, Render::Spindle})
            add(ActorKind::Mesh, id, MeshName(id), "Basic mesh", Icon::Cube);
        add(ActorKind::Camera, 0, "Camera", "Cinematic", Icon::Camera);
        add(ActorKind::Light, 0, "Point light", "Lighting", Icon::Eye);
        add(ActorKind::Trigger, 0, "Box trigger", "Trigger", Icon::Snap);
        add(ActorKind::Volume, 0, "Box volume", "Volume", Icon::Grid);
        std::set<Id> provided;
        for (std::size_t i = 0; i < project.actors.size(); ++i)
        {
            const auto& type = project.actors[i];
            if (type.prefab && !type.name.empty() && type.define && provided.insert(type.prefab).second)
                add(ActorKind::Provider, i, type.name, "Plugin", Icon::Boxes);
        }
        for (const auto& [id, asset] : classes.library.Entries())
            add(ActorKind::VisualClass, id, asset.name, "Visual class", Icon::Link);
        for (const auto& [id, label] : document->Map().prefabNames)
            if (!provided.contains(id) && !document->Map().classes.contains(id))
                add(ActorKind::Prefab, id, label, "Project prefab", Icon::Boxes);
        for (const auto id : knownMeshes)
            if (id != Render::Box && id != Render::Spindle)
                add(ActorKind::Mesh, id, MeshName(id), "Mesh", Icon::Cube);
        for (const auto id : registry.Types())
        {
            const auto& desc = registry.Describe(id);
            if (desc.kind == Reflect::Kind::Component)
                add(ActorKind::Component, id, desc.display.empty() ? desc.name : desc.display, "Component", Icon::Link);
        }
        if (placer.selected >= choices.size())
            placer.selected = 0;
    }

    void Workspace::ActorChoice(Action action, Id value)
    {
        if (Playing())
            return;
        switch (action)
        {
        case Action::ShowActors:
            graphOpen = false;
            layout.page = Shelf::Actors;
            layout.collapsed = false;
            ListActorTypes();
            break;
        case Action::ActorQuery: Begin({{}, action, 0, {}}, placer.filter); break;
        case Action::ActorCount: placer.count = std::clamp(placer.count + (value ? 1 : -1), 1, 16); break;
        case Action::ActorSpacing: Begin({{}, action, 0, {}}, Decimal(placer.spacing)); break;
        case Action::PickActor: placer.selected = value; break;
        case Action::PlaceRow:
        {
            if (placer.choices.empty())
                return;
            StartActorPlace(placer.selected);
            const auto p = View().view.State().pivot;
            PlaceActors(Scene::Transform::Local({p.x, -placement.lowest, p.z}));
            break;
        }
        default: break;
        }
    }

    void Workspace::SetActorSpacing()
    {
        float spacing{};
        const auto end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, spacing);
        if (result.ec != std::errc{} || result.ptr != end || !(spacing >= .01f && spacing <= 1000.f))
            throw std::invalid_argument("Enter spacing from 0.01 to 1000 meters");
        placer.spacing = spacing;
    }

    void Workspace::DrawActorChoices(Canvas& c, int top, int w, int h)
    {
        ListActorTypes();
        const auto& choices = placer.choices;
        const int search = std::min(296, w - 524);
        c.Text({14, top, 118, 29}, "PLACE ACTORS", Mint, 13, true);
        InputBox(c, {127, top, search, 29}, Action::ActorQuery,
            placer.filter.empty() ? "Search by name or type" : placer.filter, 0, true);
        const int x = w - 375;
        c.Text({x, top, 38, 29}, "Row", Subtle, 12, true);
        const auto button = [&](int a, int length, Action action, Id key, const std::string& label, bool enabled) {
            const Rect r{a, top, length, 29};
            Pill(c, r, label, enabled && r.Has(cursor) ? Edge : Tile, enabled ? Text : Dim);
            if (enabled)
                Zone(r, action, action == Action::PlaceRow ? "Place the row centered at the camera pivot"
                    : "Choose the number of copies in a row", key);
        };
        button(x + 33, 25, Action::ActorCount, 0, "-", placer.count > 1 && !Playing());
        c.Text({x + 59, top, 27, 29}, std::to_string(placer.count), Text, 13, true, Align::Center);
        button(x + 86, 25, Action::ActorCount, 1, "+", placer.count < 16 && !Playing());
        c.Text({x + 126, top, 73, 29}, "Spacing (m)", Subtle, 12);
        InputBox(c, {x + 198, top, 60, 29}, Action::ActorSpacing, Decimal(placer.spacing));
        button(x + 267, 96, Action::PlaceRow, 0, "Place " + std::to_string(placer.count), !choices.empty() && !Playing());
        const int y = top + 44, body = h - 44;
        Rule(c, 0, y - 8, w);
        const int columns = std::max(1, (w - 17) / 195), rows = std::max(1, body / 54);
        const int total = (int(choices.size()) + columns - 1) / columns;
        const int dx = (w - 17) / columns;
        placer.scroll = std::min(placer.scroll, std::max(0, total - rows));
        if (choices.empty())
            c.Text({16, y, w - 32, body}, "No matching actors", Subtle, 14, false, Align::Center);
        for (int i = 0; i < rows * columns; ++i)
        {
            const auto index = std::size_t(placer.scroll * columns + i);
            if (index >= choices.size())
                break;
            const auto& entry = choices[index];
            const bool highlighted = index == placer.selected;
            const Rect tile{12 + i % columns * dx, y + i / columns * 54, dx - 7, 48};
            c.Fill(tile, highlighted ? Active : tile.Has(cursor) ? Edge : Tile, 5);
            c.Mark(entry.icon, {tile.x + 7, tile.y + 3, 35, 42}, highlighted ? Mint : Subtle);
            c.Text({tile.x + 47, tile.y + 4, tile.w - 51, 21}, entry.name, highlighted ? Mint : Text, 13, true);
            c.Text({tile.x + 47, tile.y + 24, tile.w - 51, 20}, entry.category, Subtle, 11);
            if (!Playing())
                Zone(tile, Action::PickActor, entry.name + "    Drag into a viewport to preview and place", index);
        }
        Scrollbar(c, {0, y, w, body}, placer.scroll, rows, total);
    }
}
