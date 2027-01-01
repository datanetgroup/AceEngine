#include "Workspace.h"

#include <World/Fields.h>

#include <algorithm>
#include <charconv>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    std::string Workspace::HexColor() const
    {
        std::ostringstream s;
        s << '#' << std::uppercase << std::hex << std::setfill('0') << std::setw(6) << inspector.rgb;
        return s.str();
    }

    void Workspace::SetHex()
    {
        std::string_view input = text;
        if (input.starts_with('#'))
            input.remove_prefix(1);
        Color color{};
        const auto end = input.data() + input.size();
        const auto [pos, error] = std::from_chars(input.data(), end, color, 16);
        if (input.size() != 6 || error != std::errc{} || pos != end)
            throw std::invalid_argument("Use six hexadecimal digits for a color, for example #55CCAA");
        inspector.rgb = color;
    }

    void Workspace::SetChannel(const Button& button, Point point)
    {
        if (!inspector.tint)
            return;
        const int span = std::max(1, button.rect.w - 1);
        const int x = std::clamp(point.x - button.rect.x, 0, span);
        const auto value = Color((255 * x + span / 2) / span);
        const auto shift = 16 - 8 * unsigned(button.value);
        inspector.rgb = (inspector.rgb & ~(255u << shift)) | (value << shift);
    }

    std::string Workspace::MeshName(Id id) const
    {
        if (browser.library.Entries().contains(id))
            return AssetsUI::DisplayPath(browser.library.At(id).path);
        if (id == Render::Box) return "Box";
        if (id == Render::Spindle) return "Spindle";
        const auto& names = document->Map().prefabNames;
        if (const auto it = names.find(id); it != names.end())
            return it->second;
        return "Mesh " + std::to_string(id);
    }

    void Workspace::InspectMesh(Id id, std::optional<std::size_t> field)
    {
        inspector.meshes = true;
        inspector.asset = id;
        inspector.mesh = field;
        assetFilter.clear();
        const auto selected = knownMeshes.find(id);
        assetScroll = selected == knownMeshes.end() ? 0 : int(std::distance(knownMeshes.begin(), selected));
        graphOpen = false;
        layout.Show(Pane::Content);
        if (selected == knownMeshes.end())
            Log("Mesh #" + std::to_string(id) + " is missing. Choose a replacement.");
    }

    void Workspace::DetailAction(Action action, Id value)
    {
        const auto prefab = [&] {
            if (document->Selected().size() != 1)
                throw std::invalid_argument("Select one actor to edit its prefab components");
            return document->Map().At(*document->Selected().begin()).prefab;
        };
        switch (action)
        {
        case Action::DetailFilter:
            graphOpen = false;
            layout.Show(Pane::Details);
            inspector.tint.reset();
            inspector.parts = false;
            Begin({{}, action, 0, {}}, inspector.filter);
            break;
        case Action::Category:
        {
            const auto& f = fields.at(value);
            const auto key = std::pair{f.component, f.field.category};
            if (!inspector.folded.erase(key))
                inspector.folded.insert(key);
            break;
        }
        case Action::PickColor:
            inspector.tint = value;
            inspector.rgb = Color(std::get<int>(fields.at(value).value));
            detailScroll = 0;
            break;
        case Action::Swatch: inspector.rgb = Color(value); break;
        case Action::HexColor: Begin({{}, action, 0, {}}, HexColor()); break;
        case Action::AcceptColor:
        {
            const auto& f = fields.at(inspector.tint.value());
            document->Set(f.component, f.field.id, int(inspector.rgb), defaults);
            inspector.tint.reset();
            detailScroll = 0;
            break;
        }
        case Action::CancelColor: inspector.tint.reset(); detailScroll = 0; break;
        case Action::PickMesh:
        case Action::FindMesh:
        {
            const auto asset = std::get<Reflect::AssetRef>(fields.at(value).value).id;
            if (!classes.active && action == Action::FindMesh && browser.library.Entries().contains(asset))
            {
                Browse(Action::BrowseLink, asset);
                break;
            }
            InspectMesh(asset, action == Action::PickMesh ? std::optional<std::size_t>(value) : std::nullopt);
            break;
        }
        case Action::ToggleMeshes:
        {
            const bool selecting = inspector.mesh.has_value();
            inspector.meshes = !inspector.meshes;
            inspector.mesh.reset();
            assetScroll = 0;
            assetFilter.clear();
            graphOpen = false;
            layout.Show(selecting ? Pane::Details : Pane::Content);
            break;
        }
        case Action::SelectMesh: inspector.asset = value; break;
        case Action::AssignMesh:
        {
            if (!knownMeshes.contains(inspector.asset))
                throw std::invalid_argument("Choose an available mesh");
            const auto& f = fields.at(inspector.mesh.value());
            document->Set(f.component, f.field.id, Reflect::AssetRef{inspector.asset, 0}, defaults);
            inspector.mesh.reset();
            if (classes.active)
                inspector.meshes = false;
            layout.Show(Pane::Details);
            break;
        }
        case Action::Parts:
            prefab();
            graphOpen = false;
            layout.Show(Pane::Details);
            defaults = true;
            inspector.filter.clear();
            inspector.tint.reset();
            inspector.component = 0;
            inspector.parts = !inspector.parts;
            detailScroll = 0;
            Refresh();
            break;
        case Action::SelectPart:
            inspector.component = inspector.component == value ? 0 : value;
            if (classes.active)
                SelectClassPart(inspector.component);
            break;
        case Action::AddPart:
            inspector.component = document->AddComponent(prefab(), inspector.component, registry.Create(Reflect::Id(value)));
            break;
        case Action::AttachPart: document->Reparent(prefab(), inspector.component, value); break;
        case Action::RootPart: document->Reparent(prefab(), inspector.component, 0); break;
        case Action::RemovePart: document->RemoveComponent(prefab(), inspector.component); inspector.component = 0; break;
        default: break;
        }
    }
}
