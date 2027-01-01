#include "Workspace.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        fs::path ClassRecovery(const fs::path& folder, const ClassLibrary& library, Id id)
        {
            return folder / "ClassRecovery" / (std::to_string(id) + "-" +
                std::to_string(library.Prototype(id).revision) + ".autosave.acescene");
        }
    }

    void Workspace::PublishClasses(ClassLibrary draft)
    {
        draft.Validate(knownMeshes);
        // Preflight stored maps and every revision of every open tab before
        // publishing. Closed maps resolve the links next time they are read.
        for (const auto& name : levels.files.Names())
        {
            const auto path = levels.files.File(name);
            if (!fs::exists(path))
                continue;
            try
            {
                auto source = Scene::Map::Load(path, registry);
                draft.Resolve(source);
            }
            catch (const std::exception& e)
            {
                throw std::invalid_argument(name + " - " + e.what());
            }
        }
        using Slot = std::unique_ptr<Document>;
        std::vector<std::pair<Slot*, Slot>> updates;
        const auto prepare = [&](Slot& existing) {
            if (auto changed = existing->Rebased(draft))
                updates.emplace_back(&existing, std::move(changed));
        };
        prepare(classes.active ? classes.level : document);
        for (auto& [name, tab] : levels.inactive)
            prepare(tab.doc);
        draft.Save();
        classes.library = std::move(draft);
        for (auto& [slot, replacement] : updates)
            slot->swap(replacement);
        classes.images.clear();
    }

    void Workspace::ResetPreview()
    {
        graphOpen = false;
        graph = {};
        if (!classes.active)
        {
            graph.ruleAsset = project.ruleAsset;
            graph.checkRule = project.checkRule;
        }
        inspector = {};
        defaults = classes.active && !classes.library.At(classes.active).parent;
        detailScroll = assetScroll = classes.treeScroll = 0;
        selectedAsset = document->Selected().empty() ? 0 : document->Map().At(*document->Selected().begin()).prefab;
        for (auto& view : views)
            view.Cancel(items);
        dirtyItems = true;
        pendingRevision = 0;
        Refresh(true);
    }

    void Workspace::SelectClassPart(Id id)
    {
        if (id && std::ranges::find(items, id, &Render::Item::id) == items.end())
            id = 0;
        inspector.component = id;
        for (auto& view : views)
            view.options.selected = defaults && id ? Selection{id} : Selection{};
    }

    void Workspace::RouteClass(Render::InputFrame input)
    {
        auto& port = View();
        const auto id = inspector.component;
        if (!port.Update(renderer, items, input))
            SelectClassPart(0);
        if (!defaults || port.Dragging())
            return;
        const auto& selected = port.options.selected;
        if (selected.empty() || !selected.contains(id) || selected.size() > 1)
        {
            SelectClassPart(selected.empty() ? 0 : *selected.begin());
            return;
        }
        const auto item = std::ranges::find(items, id, &Render::Item::id);
        if (item == items.end() || !item->pivot)
            return;
        const auto& world = document->Editor();
        const auto actor = world.Find(1);
        const auto old = world.Global(actor, id);
        const auto pose = *item->pivot;
        if (old.position == pose.position && old.x == pose.x && old.y == pose.y && old.z == pose.z)
            return;
        const auto parent = world.Read(actor).Part(id).parent;
        document->TransformPart(1, id, world.Global(actor, parent).Inverse() * pose);
        AfterEdit();
    }

    void Workspace::PreviewChildren(std::vector<Render::Item>& previewItems) const
    {
        const auto id = inspector.component;
        const auto item = std::ranges::find(items, id, &Render::Item::id);
        if (item == items.end() || !item->pivot)
            return;
        const auto& world = document->Editor();
        const auto actor = world.Find(1);
        const auto delta = *item->pivot * world.Global(actor, id).Inverse();
        std::set<Id> children;
        for (const auto& component : world.Read(actor).components)
            if (component.parent == id || children.contains(component.parent))
                children.insert(component.id);
        if (children.empty())
            return;
        previewItems = items;
        for (auto& model : previewItems)
            if (children.contains(model.id))
                model.transform = delta * model.transform;
    }

    void Workspace::EditClass(Id id)
    {
        if (savedError || Playing() || !levels.pending.empty())
            throw std::invalid_argument("Finish the current level operation before editing a class");
        auto fresh = std::make_unique<Document>(classes.library.Preview(id));
        fresh->Select({1});
        if (!classes.active)
        {
            if (document->Dirty() && layout.autosave)
                document->Autosave(recoveryPath);
            RememberWindows();
            classes.layout = layout;
            classes.cameras = views;
            classes.level = std::move(document);
        }
        else if (document->Dirty())
            throw std::invalid_argument("Save the current class first");
        classes.selected = classes.active = id;
        classes.recovery = ClassRecovery(folder, classes.library, id);
        classes.closing = false;
        document = std::move(fresh);
        const bool autosave = layout.autosave;
        layout = {};
        layout.left = 247;
        layout.right = 318;
        layout.autosave = autosave;
        layout.shelf = 196;
        views[0].view.Set(project.camera);
        views[0].options.grid = true;
        ResetPreview();
        Execute(Action::Focus);
        Log("Editing " + classes.library.At(id).name + ". Save to update all linked levels.");
    }

    void Workspace::SaveClass()
    {
        if (!classes.active || Playing())
            throw std::invalid_argument("Stop play and open a class before saving");
        if (!document->Dirty())
        {
            Log("Class is up to date");
            return;
        }
        auto draft = classes.library;
        draft.Update(classes.active, document->Map());
        PublishClasses(std::move(draft));
        document->MarkSaved();
        pendingRevision = 0;
        classes.recovery = ClassRecovery(folder, classes.library, classes.active);
        Log("Saved " + classes.library.At(classes.active).name + " and refreshed linked levels");
    }

    void Workspace::LeaveClass()
    {
        if (!classes.active)
            return;
        document->Stop();
        document = std::move(classes.level);
        classes.active = 0;
        classes.closing = false;
        layout = classes.layout;
        views = std::move(classes.cameras);
        ResetPreview();
        if (browser.selected)
            InspectAsset(browser.selected);
        if (document->Dirty())
        {
            pendingRevision = document->Revision();
            autoAt = Clock::now() + std::chrono::seconds(preferences.interval);
        }
        Log("Returned to " + levels.active);
    }

    bool Workspace::CloseClass()
    {
        if (document->Dirty())
        {
            const auto result = MessageBoxW(static_cast<HWND>(mainWindow),
                L"Save changes to the visual class before returning to the level?\n\nNo discards class edits.",
                L"Ace Editor", MB_YESNOCANCEL | MB_ICONQUESTION);
            if (result == IDYES)
                SaveClass();
            else if (result != IDNO)
                return false;
        }
        LeaveClass();
        return true;
    }

    bool Workspace::AllowClassAction(Action action, Id)
    {
        const auto& asset = classes.library.At(classes.active);
        if (action == Action::Save)
        {
            SaveClass();
            return false;
        }
        if (action == Action::Undo || action == Action::Redo)
        {
            if (action == Action::Undo ? document->Undo() : document->Redo())
            {
                document->Select({1});
                AfterEdit();
            }
            return false;
        }
        if (action == Action::GraphArg || action == Action::GraphReset)
            throw std::invalid_argument("Set instance variables on a placed actor");
        if (asset.parent && ((action >= Action::AddPart && action <= Action::RemovePart)
            || (action >= Action::GraphAttach && action <= Action::GraphComponent)))
            throw std::invalid_argument("Edit inherited components on the parent class");
        if (action == Action::ShowAssets)
        {
            InspectMesh(knownMeshes.empty() ? 0 : *knownMeshes.begin(), std::nullopt);
            return false;
        }
        if (action == Action::ToggleMeshes)
        {
            inspector.meshes = false;
            inspector.mesh.reset();
            return false;
        }
        if (action == Action::Tool || action == Action::Local || action == Action::Snap
            || action == Action::Camera || action == Action::Focus || action == Action::FrameAll
            || action == Action::SplitViews || action == Action::FlySpeed || action == Action::Projection
            || action == Action::Lighting || action == Action::Grid || action == Action::Wire || action == Action::Shot
            || action == Action::AssetFilter || action == Action::Property || action == Action::Reset
            || action == Action::LeftEdge || action == Action::RightEdge || action == Action::BottomEdge
            || (action >= Action::DetailFilter && action <= Action::RemovePart && action != Action::Parts)
            || action >= Action::GraphTab)
            return true;
        Log("Return to the level to run this command");
        return false;
    }

    void Workspace::ClassAction(Action action, Id value)
    {
        if (Playing())
            throw std::invalid_argument("Stop play before editing a class");
        const auto id = value ? value : classes.selected;
        if (action == Action::ShowClasses && !classes.active)
        {
            graphOpen = false;
            layout.page = Shelf::Browser;
            layout.collapsed = false;
            classes.browsing = true;
            return;
        }
        if (!classes.error.empty())
            throw std::invalid_argument(classes.error);
        if (!classes.active)
        {
            if (savedError || !levels.pending.empty())
                throw std::invalid_argument("Resolve the current scene or pending level change first");
            const auto begin = [&](const std::string& label) { Begin({{}, action, 0, {}}, label); };
            switch (action)
            {
            case Action::NewClass: begin("New actor"); break;
            case Action::ClassFromActor:
                if (document->Selected().size() != 1)
                    throw std::invalid_argument("Select one actor to make a visual class");
                begin(document->Map().prefabNames.at(document->Map().At(*document->Selected().begin()).prefab));
                break;
            case Action::ChildClass: begin(classes.library.At(id).name + " child"); break;
            case Action::FilterClasses: begin(classes.filter); break;
            case Action::PickClass: classes.selected = id; break;
            case Action::OpenClass:
            {
                const bool openGraph = graphOpen;
                EditClass(id);
                if (openGraph)
                    GraphAction(Action::GraphTab);
                break;
            }
            case Action::PlaceClass:
            {
                const auto pivot = View().view.State().pivot;
                const auto pose = Scene::Transform::Local({pivot.x, 0, pivot.z});
                const auto placed = document->PlaceClass(classes.library, id, {&pose, 1});
                selectedAsset = document->Map().At(*placed.begin()).prefab;
                defaults = false;
                AfterEdit();
                break;
            }
            default: break;
            }
            return;
        }
        switch (action)
        {
        case Action::ClassBack:
            if (document->Dirty())
                classes.closing = true;
            else
                LeaveClass();
            break;
        case Action::ClassCancel: classes.closing = false; break;
        case Action::ClassDiscard: LeaveClass(); break;
        case Action::SaveClassAndBack: SaveClass(); LeaveClass(); break;
        case Action::ClassParent: EditClass(classes.library.At(classes.active).parent); break;
        case Action::ClassInheritGraph:
            document->ResetClassGraph(classes.library, classes.active);
            AfterEdit();
            break;
        case Action::ClassInteraction:
            if (!defaults)
                throw std::invalid_argument("Add the interaction to the parent class");
            inspector.component = document->AddInteraction(1, inspector.component, registry);
            AfterEdit();
            Execute(Action::GraphTab);
            break;
        case Action::ClassRebuild:
            dirtyItems = true;
            Refresh();
            Log(classes.previewError.empty() ? "Preview rebuilt from class defaults" : classes.previewError);
            break;
        case Action::ClassRecover:
        {
            auto recovered = Scene::Map::Load(classes.recovery, registry);
            if (recovered.level.placements.size() != 1 || recovered.At(1).prefab != 1
                || recovered.library.size() != 1 || !recovered.classes.empty()
                || recovered.prefabNames.at(1) != classes.library.At(classes.active).name)
                throw std::invalid_argument("This recovery file belongs to a different class");
            document->Recover(std::move(recovered));
            document->Select({1});
            AfterEdit();
            break;
        }
        case Action::ClassPart:
        {
            if (!defaults)
                throw std::invalid_argument("Add components to the parent class");
            Scene::Data data;
            switch (value)
            {
            case 0: data = Scene::Mesh{Render::Box, 0xffffff}; break;
            case 1: data = Scene::Mesh{Render::Spindle, 0xffffff}; break;
            case 2: data = Scene::Light{0xffe6a3, 1}; break;
            case 3: data = Scene::Camera{}; break;
            case 4: data = Scene::Volume{{2, 2, 2}, true}; break;
            case 5: data = Scene::Volume{}; break;
            default: throw std::invalid_argument("Unknown class component");
            }
            inspector.component = document->AddPart(1, inspector.component, std::move(data));
            AfterEdit();
            break;
        }
        case Action::ClassOffset:
        {
            if (!defaults)
                throw std::invalid_argument("Edit inherited offsets on the parent class");
            const auto p = document->Editor().Read(document->Editor().Find(1)).Part(inspector.component).local.position;
            Begin({{}, action, value, {}}, Reflect::Format(value == 0 ? p.x : value == 1 ? p.y : p.z));
            break;
        }
        default: break;
        }
    }

    void Workspace::ClassCommit(Action action, Id value)
    {
        if (action == Action::FilterClasses)
            return;
        if (action == Action::ClassOffset)
        {
            const auto amount = std::get<float>(Reflect::Parse(0.f, text));
            if (!std::isfinite(amount))
                throw std::invalid_argument("Choose a finite component offset");
            auto p = document->Editor().Read(document->Editor().Find(1)).Part(inspector.component).local.position;
            (value == 0 ? p.x : value == 1 ? p.y : p.z) = amount;
            document->OffsetPart(1, inspector.component, p);
            AfterEdit();
            return;
        }
        auto draft = classes.library;
        Id id{};
        if (action == Action::NewClass)
            id = draft.Create(text, {{1, 0, Scene::Group::Presentation, {}, Scene::Mesh{Render::Box, 0xffffff}}});
        else if (action == Action::ClassFromActor && document->Selected().size() == 1)
            id = draft.FromActor(text, document->Map(), *document->Selected().begin());
        else if (action == Action::ChildClass)
            id = draft.Child(text, classes.selected);
        else
            throw std::invalid_argument("Select a class or a single actor first");
        const auto& asset = draft.At(id);
        CheckName(AssetsUI::LogicalPath(asset.folder, asset.name));
        PublishClasses(std::move(draft));
        classes.filter.clear();
        classes.scroll = 0;
        EditClass(id);
    }
}
