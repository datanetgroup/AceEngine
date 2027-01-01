#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <cmath>

namespace Ace::Edit
{
    namespace
    {
        const std::string& MasterAt(const Materials::Document& doc, Id index)
        {
            const auto& graphs = doc.Draft().graphs;
            if (index >= graphs.size())
                throw std::invalid_argument("Select an existing master graph");
            return std::next(graphs.begin(), std::ptrdiff_t(index))->first;
        }

        Materials::Surfaces ImportedSurfaces(const Assets::Model& model, const AssetTools::Entry& entry)
        {
            Materials::Surfaces originals;
            for (const auto& [name, id] : entry.recipe.slots)
            {
                const auto& slot = model.Surface(id);
                originals.emplace(name, Materials::Source::Compiled{slot.color, slot.cutoff, slot.finish});
            }
            return originals;
        }
    }

    void Workspace::OpenMaterial()
    {
        auto& view = assetView;
        if (!view.Mesh() || view.page != AssetViewState::Page::Materials || surfaceEditor.doc)
            return;
        const auto& entry = browser.library.At(view.id);
        auto originals = ImportedSurfaces(view.model, entry);
        if (!entry.recipe.materials.slots.empty())
        {
            // Recover the actual imported surfaces so removing a binding has a truthful preview.
            auto unbound = browser.library;
            unbound.SetMaterials(view.id, {});
            auto roots = unbound.Uses(view.id);
            roots.insert(view.id);
            const auto build = unbound.Build(folder / "Cache/Assets", roots);
            const auto model = std::ranges::find(build.package.models, view.id, &Assets::Model::id);
            if (model == build.package.models.end())
                throw std::invalid_argument("Could not load original mesh surfaces");
            originals = ImportedSurfaces(*model, entry);
        }
        surfaceEditor = {};
        surfaceEditor.prior = view;
        surfaceEditor.doc.emplace(entry.recipe.materials, std::move(originals), view.slots.at(view.slot).first);
        view.mode = 0;
        view.pivot = view.boxes = view.isolate = false;
        view.choices = view.inspectorArea = {};
        view.Reset();
        MaterialChanged(true);
    }

    void Workspace::MaterialChanged(bool focus)
    {
        auto& ui = surfaceEditor;
        const auto& doc = *ui.doc;
        auto& view = assetView;
        const auto slot = std::ranges::find(view.slots, doc.Slot(), &decltype(view.slots)::value_type::first);
        if (slot == view.slots.end())
            throw std::invalid_argument("Missing mesh slot " + doc.Slot());
        view.slot = std::size_t(slot - view.slots.begin());
        if (focus || !doc.Master() || !doc.Master()->nodes.contains(ui.node))
            ui.node = Materials::Surface;
        ui.fit = ui.fit || focus;
        ui.renderError.clear();
        ui.failedSlot.clear();
        noticeUntil = {};
        view.Invalidate();
    }

    bool Workspace::RenderMaterial()
    {
        auto& ui = surfaceEditor;
        if (!ui.renderError.empty())
            return false;
        try
        {
            const auto& image = assetView.image;
            const auto& viewport = assetView.viewport;
            const bool update = image.width != viewport.w || image.height != viewport.h;
            assetView.RenderMesh(renderer, gallery, target, ui.doc->Preview());
            if (update)
                ui.lastPreview = image;
            return true;
        }
        catch (const SurfacePreviewError& e)
        {
            ui.failedSlot = e.slot;
            ui.renderError = e.slot + " / Surface / " + Materials::ShadingName(e.shading) + "    " + e.what();
            Log(ui.renderError);
            return false;
        }
        catch (const std::exception& e)
        {
            ui.renderError = std::string("Mesh preview failed. ") + e.what();
            Log(ui.renderError);
            return false;
        }
    }

    void Workspace::SaveMaterial()
    {
        auto& ui = surfaceEditor;
        const auto& materials = ui.doc->ForSave();
        if (!RenderMaterial())
            throw std::runtime_error(ui.renderError);
        const auto id = assetView.id;
        if (ui.doc->Dirty())
        {
            auto draft = browser.library;
            draft.SetMaterials(id, materials);
            CommitAsset(std::move(draft), id, true);
            ui.doc->MarkSaved();
            MaterialChanged(false);
        }
        Log("Saved material graphs and slot overrides");
    }

    void Workspace::LeaveMaterial()
    {
        const auto slot = assetView.slot;
        static_cast<AssetViewState&>(assetView) = surfaceEditor.prior;
        assetView.slot = slot;
        assetView.Invalidate();
        surfaceEditor = {};
        pressed.reset();
        typing.reset();
        menu = {};
    }

    bool Workspace::CloseMaterial()
    {
        if (surfaceEditor.doc->Dirty())
        {
            const auto result = MessageBoxW(static_cast<HWND>(mainWindow), L"Save material changes before closing?\n\nNo discards the draft.",
                L"Ace Editor", MB_YESNOCANCEL | MB_ICONQUESTION);
            if (result == IDYES)
                SaveMaterial();
            else if (result != IDNO)
                return false;
        }
        LeaveMaterial();
        return true;
    }

    void Workspace::ShowMaterialMenu(Point point, bool masters)
    {
        const auto& doc = *surfaceEditor.doc;
        menu = {};
        menu.origin = point;
        menu.title = masters ? "Assign to " + doc.Slot() : "Add material node";
        if (masters)
        {
            menu.items.push_back({Action::MatNew, 0, "New master graph", "Start from the imported slot", Icon::Plus});
            Id index = 0;
            for (const auto& [name, graphData] : doc.Draft().graphs)
            {
                const bool bound = doc.Binding() && doc.Binding()->graph == name;
                menu.items.push_back({Action::MatBind, index, name, bound ? "Currently assigned" :
                    "Assign this master and reset slot overrides", bound ? Icon::Check : Icon::Link});
                if (std::ranges::none_of(doc.Draft().slots, [&](const auto& pair) { return pair.second.graph == name; }))
                    menu.items.push_back({Action::MatRemove, index, "Remove " + name, "Remove unused master graph", Icon::Close});
                ++index;
            }
            if (doc.Binding())
                menu.items.push_back({Action::MatUnbind, 0, "Use imported surface", "Detach this slot from the master graph", Icon::Reset});
        }
        else
        {
            using namespace Materials::Source;
            for (const auto op : Operations)
                menu.items.push_back({Action::MatAdd, Id(op), Name(op), Inputs(op) ?
                    std::to_string(Inputs(op)) + " inputs" : "Constant or exposed parameter", Icon::Plus});
        }
        UpdateMenu();
    }

    void Workspace::MaterialAction(Action action, Id value)
    {
        if (action == Action::MatOpen)
        {
            OpenMaterial();
            return;
        }
        auto& ui = surfaceEditor;
        if (!ui.doc)
            return;
        auto& doc = *ui.doc;
        using namespace Materials;
        switch (action)
        {
        case Action::MatBack:
            if (doc.Dirty())
                ui.closing = true;
            else
                LeaveMaterial();
            return;
        case Action::MatCancel: ui.closing = false; return;
        case Action::MatDiscard: LeaveMaterial(); return;
        case Action::MatSaveBack:
            SaveMaterial();
            LeaveMaterial();
            return;
        case Action::MatSave: SaveMaterial(); return;
        case Action::MatUndo: doc.Undo(); break;
        case Action::MatRedo: doc.Redo(); break;
        case Action::MatSlot: doc.Select(assetView.slots.at(std::size_t(value)).first); break;
        case Action::MatIsolate:
            assetView.isolate = !assetView.isolate;
            assetView.Invalidate();
            return;
        case Action::MatMenu: ShowMaterialMenu(down, true); return;
        case Action::MatBind: doc.Bind(MasterAt(doc, value)); break;
        case Action::MatRemove: doc.RemoveMaster(MasterAt(doc, value)); break;
        case Action::MatUnbind: doc.Unbind(); break;
        case Action::MatNew: Begin({{}, action, 0, {}}, "New material"); return;
        case Action::MatFrame: ui.fit = true; return;
        default:
        {
            const auto* master = doc.Master();
            if (!master)
                return;
            const auto& binding = *doc.Binding();
            const auto id = Materials::Key(value);
            switch (action)
            {
            case Action::MatRename: Begin({{}, action, 0, {}}, binding.graph); return;
            case Action::MatShading: doc.SetShading(Assets::Shading(value)); break;
            case Action::MatCutoff: Begin({{}, action, 0, {}}, std::to_string(master->cutoff)); return;
            case Action::MatAdd:
            {
                const auto point = ui.area.Has(down) ? down : ui.area.Center();
                auto local = ui.view.Local({point.x - ui.area.x, point.y - ui.area.y});
                local.x -= 82;
                local.y -= 36;
                // Keep repeated palette insertions independently selectable.
                while (local.y < 3950 && std::ranges::any_of(master->nodes, [&](const auto& pair) {
                    return std::abs(pair.second.x - local.x) < 20 && std::abs(pair.second.y - local.y) < 20;
                }))
                    local.y += 32;
                ui.node = doc.Add(Op(value), local.x, local.y);
                break;
            }
            case Action::MatDelete:
                if (ui.node != Surface)
                    doc.Remove(ui.node);
                break;
            case Action::MatReset: doc.Override(id, std::nullopt); break;
            case Action::MatParameter:
                Begin({{}, action, value, {}}, master->nodes.at(id).parameter);
                return;
            case Action::MatOverride:
            case Action::MatValue:
            {
                const auto& overrides = binding.overrides;
                const auto& initial = action == Action::MatOverride && overrides.contains(id)
                    ? overrides.at(id) : master->nodes.at(id).value;
                Begin({{}, action, value, {}}, Materials::Format(initial));
                return;
            }
            default: return;
            }
        }
        }
        MaterialChanged(action == Action::MatSlot || action == Action::MatBind || action == Action::MatUnbind);
    }

    void Workspace::MaterialCommit(Action action, Id value)
    {
        auto& doc = surfaceEditor.doc.value();
        const auto id = Materials::Key(value);
        switch (action)
        {
        case Action::MatNew: doc.Create(text); break;
        case Action::MatRename: doc.Rename(text); break;
        case Action::MatParameter: doc.Expose(id, text); break;
        case Action::MatValue:
        case Action::MatOverride:
        {
            const auto parsed = Materials::Parse(text, doc.Master()->nodes.at(id).op == Materials::Op::Color);
            if (action == Action::MatValue)
                doc.SetValue(id, parsed);
            else
                doc.Override(id, parsed);
            break;
        }
        case Action::MatCutoff:
        {
            std::uint32_t threshold{};
            const auto* end = text.data() + text.size();
            const auto [pos, error] = std::from_chars(text.data(), end, threshold);
            if (pos != end || error != std::errc{})
                throw std::invalid_argument("Enter a cutoff from 1 to 255");
            doc.SetCutoff(threshold);
            break;
        }
        default: return;
        }
        MaterialChanged(action == Action::MatNew);
    }

    void Workspace::MaterialRelease(const Button& button, Point point)
    {
        auto& ui = surfaceEditor;
        auto& doc = *ui.doc;
        const auto dx = point.x - down.x, dy = point.y - down.y;
        const bool drag = std::abs(dx) + std::abs(dy) > 4;
        if (button.action == Action::MatPan)
        {
            ui.view.pan.x += dx;
            ui.view.pan.y += dy;
            if (!drag)
                ui.node = Materials::Surface;
            return;
        }
        if (!doc.Master())
            return;
        if (button.action == Action::MatNode)
        {
            if (!drag || ui.node == Materials::Surface)
                return;
            const auto& node = doc.Master()->nodes.at(ui.node);
            doc.Move(ui.node, node.x + int(std::lround(float(dx) / ui.view.zoom)),
                node.y + int(std::lround(float(dy) / ui.view.zoom)));
        }
        else
        {
            const auto pin = MaterialPort(button.value);
            const auto hit = Hit(point);
            if (!drag)
                doc.Disconnect(pin);
            else if (hit.action == Action::MatPort)
                doc.Connect(pin, MaterialPort(hit.value));
            else
            {
                Log("Drag between an output and an input to connect. Click a pin to disconnect.");
                return;
            }
        }
        MaterialChanged();
    }
}
