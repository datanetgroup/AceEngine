#include <LevelEditor/Document.h>

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Update(Scene::Map& scene, Id id, const auto& edit)
        {
            auto& info = scene.outliner[id];
            edit(info);
            if (info.Empty())
                scene.outliner.erase(id);
        }
    }

    Selection Document::WithGroups(Selection actors) const
    {
        std::set<std::string> groups;
        for (auto id : actors)
        {
            const auto& info = Map().Info(id);
            if (info.Selectable() && !info.group.empty())
                groups.insert(info.group);
        }
        if (!groups.empty())
            for (const auto& [id, info] : Map().outliner)
                if (info.Selectable() && groups.contains(info.group))
                    actors.insert(id);
        std::erase_if(actors, [&](Id id) { return !Map().Info(id).Selectable(); });
        return actors;
    }

    void Document::ReparentSelection(Id parent)
    {
        Attach(parent, {});
    }

    void Document::MoveToFolder(std::string path)
    {
        Attach(0, path);
    }

    void Document::Attach(Id parent, const std::string& path)
    {
        CheckEditable();
        if (Selected().empty())
            throw std::invalid_argument("Select actors to move first");
        const auto& scene = Map();
        std::map<Id, Id> parents;
        for (const auto& actor : scene.level.placements)
            parents.emplace(actor.id, actor.parent);
        if (parent)
        {
            if (!parents.contains(parent) || !scene.Info(parent).Selectable())
                throw std::invalid_argument("Choose a visible, unlocked parent");
            for (auto ancestor = parent; ancestor; ancestor = parents.at(ancestor))
                if (Selected().contains(ancestor))
                    throw std::invalid_argument("Cannot attach an actor to itself or its descendants");
        }
        // Move only the topmost members. A descendant inside a moved branch
        // retains its parent, local matrix and the branch's new world pose.
        Selection roots;
        for (auto id : Selected())
        {
            auto ancestor = parents.at(id);
            while (ancestor && !Selected().contains(ancestor))
                ancestor = parents.at(ancestor);
            if (!ancestor && (parents.at(id) != parent || scene.Info(id).folder != path))
                roots.insert(id);
        }
        if (roots.empty())
            return;
        const auto inverse = parent ? Editor().Global(Editor().Find(parent)).Inverse() : Scene::Transform{};
        Change(parent ? "Attached actors" : path.empty() ? "Moved actors to level root" : "Moved actors to " + path,
            [&](auto& draft, auto&) {
                for (auto& actor : draft.level.placements)
                {
                    if (!roots.contains(actor.id))
                        continue;
                    if (actor.parent != parent)
                    {
                        actor.local = inverse * Editor().Global(Editor().Find(actor.id));
                        actor.parent = parent;
                    }
                    Update(draft, actor.id, [&](auto& info) { info.folder = path; });
                }
            });
    }

    void Document::Group(std::string name)
    {
        CheckEditable();
        if (Selected().empty())
            throw std::invalid_argument("Select actors to group first");
        if (std::ranges::all_of(Selected(), [&](Id id) { return Map().Info(id).group == name; }))
            return;
        Change(name.empty() ? "Ungrouped actors" : "Grouped actors as " + name, [&](auto& scene, auto& selection) {
            for (auto id : selection)
                Update(scene, id, [&](auto& info) { info.group = name; });
        });
    }

    void Document::Hide(Selection actors, bool hidden)
    {
        CheckEditable();
        std::erase_if(actors, [&](Id id) { return Map().Info(id).hidden == hidden; });
        if (actors.empty())
            return;
        Change(hidden ? "Hid actors in editor" : "Revealed actors", [&](auto& scene, auto& selection) {
            for (auto id : actors)
            {
                Update(scene, id, [&](auto& info) { info.hidden = hidden; });
                if (hidden)
                    selection.erase(id);
            }
        });
    }

    void Document::Lock(Selection actors, bool locked)
    {
        CheckEditable();
        std::erase_if(actors, [&](Id id) { return Map().Info(id).locked == locked; });
        if (actors.empty())
            return;
        Change(locked ? "Locked selection" : "Unlocked selection", [&](auto& scene, auto& selection) {
            for (auto id : actors)
            {
                Update(scene, id, [&](auto& info) { info.locked = locked; });
                if (locked)
                    selection.erase(id);
            }
        });
    }
}
