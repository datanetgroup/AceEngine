#include <LevelEditor/Document.h>
#include <LevelEditor/VisualClasses.h>

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace Ace::Edit
{
    void Document::CheckLocal(Id prefab) const
    {
        if (Map().classes.contains(prefab))
            throw std::invalid_argument("Open the visual class to change its components, defaults or graph");
    }

    Selection Document::PlaceClass(const ClassLibrary& classes, Id asset, std::span<const Scene::Transform> poses)
    {
        CheckEditable();
        for (const auto& [prefab, linked] : Map().classes)
            if (linked == asset)
                return PlaceBatch(prefab, poses);
        if (nextPrefab == std::numeric_limits<Id>::max())
            throw std::length_error("Scene ID space exhausted");
        const auto local = nextPrefab;
        auto prototype = classes.Prototype(asset);
        prototype.id = local;
        Scene::Map source;
        source.library.emplace(local, std::move(prototype));
        source.prefabNames.emplace(local, classes.At(asset).name);
        source.classes.emplace(local, asset);
        if (const auto& graph = classes.Script(asset); !graph.empty())
            source.scripts.emplace(local, graph);
        return PlaceBatch(local, poses, &source);
    }

    void Document::ResetClassGraph(const ClassLibrary& classes, Id child)
    {
        const auto& asset = classes.At(child);
        if (!asset.parent || Map().library.size() != 1 || Map().level.placements.size() != 1
            || !Map().classes.empty() || Map().prefabNames.at(1) != asset.name || !Map().arguments.empty())
            throw std::invalid_argument("Open the child class to restore its parent graph");
        const auto& inherited = classes.Script(asset.parent);
        Change("Restored parent graph", [&](Scene::Map& map, Selection&) {
            if (inherited.empty())
                map.scripts.erase(1);
            else
                map.scripts[1] = inherited;
        });
    }

    std::unique_ptr<Document> Document::Rebased(const ClassLibrary& classes) const
    {
        CheckEditable();
        if (std::ranges::none_of(history, [](const Snapshot& snapshot) { return !snapshot.map.classes.empty(); }))
            return {};
        // Rebase undo and redo as well. Undoing a local transform must never
        // bring back an old version of a shared class. Leave this document
        // intact until every affected tab and the library write succeed.
        auto update = std::make_unique<Document>(Map());
        update->history = history;
        for (auto& snapshot : update->history)
            classes.Resolve(snapshot.map);
        update->serial = serial;
        update->saved = saved;
        update->nextActor = nextActor;
        update->nextPrefab = nextPrefab;
        update->Restore(cursor);
        return update;
    }
}
