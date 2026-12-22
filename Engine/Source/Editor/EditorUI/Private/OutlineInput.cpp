#include "Workspace.h"

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Toggle(auto& set, const auto& key)
        {
            if (!set.erase(key))
                set.insert(key);
        }
    }

    void Workspace::ViewSelection(const Selection& ids)
    {
        if (individual)
        {
            Select(ids);
            return;
        }
        auto next = document->WithGroups(ids);
        if (toggleSelection)
        {
            Selection removed;
            for (auto id : document->Selected())
                if (!ids.contains(id))
                    removed.insert(id);
            for (auto id : document->WithGroups(std::move(removed)))
                next.erase(id);
        }
        Select(std::move(next));
    }

    void Workspace::OutlineAction(Action action, Id value)
    {
        const auto& scene = document->Map();
        const auto& selected = document->Selected();
        switch (action)
        {
        case Action::ActorFilter:
            graphOpen = false;
            layout.Show(Pane::Scene);
            Begin({{}, action, 0, {}}, actorFilter);
            break;
        case Action::FoldActor: Toggle(outliner.folded, value); outlineDirty = true; break;
        case Action::FoldFolder: Toggle(outliner.closed, outlineRows.at(value).folder); outlineDirty = true; break;
        case Action::SceneRoot:
            outliner = {};
            actorScroll = 0;
            outlineDirty = true;
            break;
        case Action::Select:
        {
            const auto group = individual ? Selection{value} : document->WithGroups({value});
            auto next = toggleSelection ? selected : Selection{};
            if (next.contains(value))
                for (auto id : group) next.erase(id);
            else
                next.insert(group.begin(), group.end());
            Select(std::move(next));
            break;
        }
        case Action::FolderName:
        case Action::GroupName:
        {
            if (selected.empty() || Playing())
                throw std::invalid_argument("Select actors in edit mode first");
            const auto& info = scene.Info(*selected.begin());
            graphOpen = false;
            layout.Show(Pane::Scene);
            Begin({{}, action, 0, {}}, action == Action::FolderName ? info.folder : info.group);
            break;
        }
        case Action::ToggleHidden: document->Hide({value}, !scene.Info(value).hidden); break;
        case Action::ToggleLock: document->Lock({value}, !scene.Info(value).locked); break;
        case Action::RevealAll:
        case Action::UnlockAll:
        {
            Selection affected;
            for (const auto& [id, info] : scene.outliner)
                if (action == Action::RevealAll ? info.hidden : info.locked)
                    affected.insert(id);
            if (action == Action::RevealAll) document->Hide(std::move(affected), false);
            else document->Lock(std::move(affected), false);
            break;
        }
        default: break;
        }
    }

    void Workspace::DropActor(Id id, const Button& destination)
    {
        if (Playing() || destination.host != pointerHost)
            return;
        const auto action = destination.action;
        if (action == Action::SetTarget && document->Selected().size() == 1)
        {
            const auto owner = *document->Selected().begin();
            if (document->Map().At(owner).target != id)
            {
                document->Link(id);
                AfterEdit();
            }
            return;
        }
        if (action != Action::Select && action != Action::FoldActor && action != Action::FoldFolder
            && action != Action::SceneRoot)
            return;
        const auto previous = document->Selected();
        const auto before = document->Revision();
        if (!previous.contains(id))
            Select(individual ? Selection{id} : document->WithGroups({id}));
        try
        {
            if (action == Action::Select || action == Action::FoldActor)
            {
                document->ReparentSelection(destination.value);
                outliner.folded.erase(destination.value);
            }
            else
            {
                const auto path = action == Action::SceneRoot ? std::string{} : outlineRows.at(destination.value).folder;
                document->MoveToFolder(path);
                outliner.closed.erase(path);
            }
        }
        catch (...)
        {
            Select(previous);
            throw;
        }
        outlineDirty = true;
        if (document->Revision() != before)
            AfterEdit();
    }
}
