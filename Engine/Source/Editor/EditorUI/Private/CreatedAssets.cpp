#include "Workspace.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    std::vector<Workspace::BrowserItem> Workspace::BrowserItems() const
    {
        std::vector<BrowserItem> result;
        for (const auto id : browser.library.Find(browser.location, browser.filter, browser.collection))
            result.push_back({Action::BrowseAsset, id});
        if (!browser.collection.empty())
            return result;

        std::istringstream queryText(AssetsUI::Fold(browser.filter));
        std::vector<std::string> terms;
        for (std::string word; queryText >> word;)
            terms.push_back(word);
        std::vector<std::pair<std::string, BrowserItem>> matches;
        const auto append = [&](const auto& asset, AssetsUI::Kind kind) {
            const auto& type = AssetsUI::Describe(kind);
            const auto path = AssetsUI::LogicalPath(asset.folder, asset.name);
            if (!browser.location.empty() && !path.starts_with(browser.location + "/"))
                return;
            const auto folded = AssetsUI::Fold(path);
            for (const auto& term : terms)
            {
                if (term.starts_with("type:"))
                {
                    if (term.substr(5) != type.key && !(type.placeable && term == "type:class"))
                        return;
                }
                else if (term.starts_with('#') ? term != "#" + std::to_string(asset.id) : folded.find(term) == folded.npos)
                    return;
            }
            matches.emplace_back(folded, BrowserItem{type.placeable ? Action::PickVisual : Action::PickRecord, asset.id});
        };
        for (const auto& [id, asset] : classes.library.Entries())
            append(asset, asset.base);
        for (const auto& [id, item] : created.library.Entries())
            append(item, item.kind);
        std::ranges::sort(matches, {}, &decltype(matches)::value_type::first);
        for (const auto& pair : matches)
            result.push_back(pair.second);
        return result;
    }

    void Workspace::CheckName(const std::string& path, Id visual, Id record, Id imported) const
    {
        const auto key = AssetsUI::Fold(path);
        const auto check = [&](const std::string& other) {
            if (AssetsUI::Fold(other) == key)
                throw std::invalid_argument("An asset named " + path + " already exists here");
        };
        for (const auto& [id, asset] : classes.library.Entries())
            if (id != visual)
                check(AssetsUI::LogicalPath(asset.folder, asset.name));
        for (const auto& [id, item] : created.library.Entries())
            if (id != record)
                check(AssetsUI::LogicalPath(item.folder, item.name));
        // A mesh and its texture can share a stem (Arrow.obj and Arrow.tga).
        // The import library checks full filenames, including the source suffix.
        if (!imported)
            for (const auto& [id, entry] : browser.library.Entries())
                check(AssetsUI::DisplayPath(entry.path));
    }

    void Workspace::PickCreated(bool visual, Id id, bool reveal)
    {
        InspectAsset(0);
        const auto& location = visual ? classes.library.At(id).folder : created.library.At(id).folder;
        if (visual)
            created.visual = classes.selected = id;
        else
            created.record = id;
        if (reveal)
        {
            browser.location = location;
            browser.filter.clear();
            browser.collection.clear();
            created.reveal = true;
        }
    }

    void Workspace::CreatedAction(Action action, Id value)
    {
        if (action == Action::PickRecord || action == Action::PickVisual)
        {
            PickCreated(action == Action::PickVisual, value);
            return;
        }
        if (classes.active || Playing() || !browser.available || savedError || !levels.pending.empty())
            throw std::invalid_argument("Resolve load errors, pending changes and play sessions before editing content");
        if (action >= Action::DefinitionBack)
        {
            DefinitionAction(action, value);
            return;
        }
        const auto visual = created.visual;
        const auto record = created.record;
        if (action != Action::ConfirmCreated)
            created.confirm = false;
        switch (action)
        {
        case Action::AddAsset:
            ShowCreateMenu(down);
            break;
        case Action::CreateAsset:
        case Action::DeriveClass:
        {
            if (!created.error.empty() || !classes.error.empty())
                throw std::invalid_argument(!created.error.empty() ? created.error : classes.error);
            created.parent = action == Action::DeriveClass ? visual : 0;
            created.kind = created.parent ? classes.library.At(visual).base : AssetsUI::Kind(value);
            const auto& type = AssetsUI::Describe(created.kind);
            if (type.placeable && !created.parent && !classes.actorEvents)
                throw std::invalid_argument("Register actor events in the project's editor and game before creating a scripted class");
            Begin({{}, Action::NameAsset, 0, {}}, created.parent ?
                classes.library.At(visual).name.substr(0, 42) + " child" : std::string("New ") + type.name);
            break;
        }
        case Action::EditCreated:
            if (visual)
            {
                EditClass(visual);
                GraphAction(Action::GraphTab);
            }
            else if (record)
                OpenDefinition(record);
            break;
        case Action::ApplyRecord: ApplyRecord(); break;
        case Action::MoveCreated:
        {
            const auto path = visual ? AssetsUI::LogicalPath(classes.library.At(visual).folder, classes.library.At(visual).name)
                : AssetsUI::LogicalPath(created.library.At(record).folder, created.library.At(record).name);
            Begin({{}, action, 0, {}}, path);
            break;
        }
        case Action::DeleteCreated:
            created.confirm = visual || record;
            break;
        case Action::ConfirmCreated:
            if (!created.confirm)
                return;
            created.confirm = false;
            if (visual)
            {
                auto draft = classes.library;
                draft.Remove(visual);
                PublishClasses(std::move(draft));
                classes.selected = 0;
            }
            else
            {
                if (created.library.At(record).kind == AssetsUI::Kind::StateTree)
                {
                    if (document->UsesTree(record) || std::ranges::any_of(levels.inactive,
                        [&](const auto& tab) { return tab.second.doc->UsesTree(record); }))
                        throw std::invalid_argument("State Tree is used by a level or its undo history");
                    for (const auto& name : levels.files.Names())
                        for (const auto& path : {levels.files.File(name), levels.files.Recovery(name)})
                            if (fs::exists(path) && std::ranges::any_of(Scene::Map::Load(path, registry).agentTrees,
                                [&](const auto& link) { return link.second == record; }))
                                throw std::invalid_argument("State Tree is used by " + path.filename().string());
                }
                auto draft = created.library;
                draft.Remove(record);
                draft.Save();
                created.library = std::move(draft);
            }
            InspectAsset(0);
            Log("Removed unused asset");
            break;
        default: break;
        }
    }

    void Workspace::CreatedCommit(Action action, Id value)
    {
        if (action >= Action::DefinitionBack)
        {
            DefinitionCommit(action, value);
            return;
        }
        const bool move = action == Action::MoveCreated;
        std::string location = created.parent && !move ? classes.library.At(created.parent).folder : browser.location;
        std::string name = text;
        if (move)
        {
            const auto slash = text.rfind('/');
            location = slash == text.npos ? "" : text.substr(0, slash);
            name = text.substr(slash + 1);
            if (slash == 0 || (!location.empty() && std::ranges::find(browser.folders, location) == browser.folders.end()))
                throw std::invalid_argument("Choose an existing Content folder or create the folder first");
        }
        CheckName(AssetsUI::LogicalPath(location, name), move ? created.visual : 0, move ? created.record : 0);
        const bool visual = move ? created.visual != 0 : AssetsUI::Describe(created.kind).placeable;
        Id id{};
        if (visual)
        {
            auto draft = classes.library;
            if (move)
            {
                id = created.visual;
                draft.Move(id, location, name);
            }
            else if (created.parent)
                id = draft.Child(name, created.parent);
            else
                id = draft.NewClass(created.kind, location, name, registry);
            PublishClasses(std::move(draft));
        }
        else
        {
            auto draft = created.library;
            if (move)
            {
                id = created.record;
                auto item = draft.At(id);
                item.name = name;
                item.folder = location;
                draft.Update(std::move(item));
            }
            else
            {
                id = draft.Create(created.kind, location, name);
                // Companion assets share the same namespace as classes and imports.
                for (const auto& [entry, asset] : draft.Entries())
                    if (entry != id && !created.library.Entries().contains(entry))
                        CheckName(AssetsUI::LogicalPath(asset.folder, asset.name));
            }
            draft.Save();
            created.library = std::move(draft);
        }
        created.parent = 0;
        PickCreated(visual, id, true);
        if (!move)
            CreatedAction(Action::EditCreated, 0);
        else
            Log("Moved asset to " + AssetsUI::LogicalPath(location, name));
    }
}
