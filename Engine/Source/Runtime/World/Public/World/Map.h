#pragma once

#include <World/Prefab.h>

#include <filesystem>

namespace Ace::Scene
{
    // Authoring metadata is saved with the source scene. Baking and play
    // ignore it, and the cooker removes it from standalone snapshots.
    struct Organization
    {
        std::string folder, group;
        bool hidden{}, locked{};
        bool Empty() const { return folder.empty() && group.empty() && !hidden && !locked; }
        bool Selectable() const { return !hidden && !locked; }
        bool operator==(const Organization&) const = default;
    };

    struct WorldSettings
    {
        Vec3 sun{.47f, .9f, .58f};
        float intensity = .7f;
        bool operator==(const WorldSettings&) const = default;
    };

    // One edit snapshot. The library stores shared defaults, the level stores
    // references and overrides, and play gets a separate resolved copy.
    struct Map
    {
        Library library;
        Level level;
        std::map<Id, std::string> prefabNames, actorNames;
        // Opaque per-prefab behavior. Editor scenes hold source, standalone
        // scenes hold compiled bytes. No compiler dependency in World.
        std::map<Id, std::string> scripts{};
        std::map<std::pair<Id, Reflect::Id>, std::string> arguments{};
        std::map<Id, Organization> outliner{};
        WorldSettings settings{};
        // Local prefab to project class. The embedded prefab is a resolved
        // snapshot. Cooking keeps the snapshot and removes these editor links.
        std::map<Id, Id> classes{};
        // A placed actor can opt into a State Tree independently of its class.
        // Authored levels keep stable IDs. Cooked levels also carry one opaque
        // program per referenced tree, so World never depends on the AI module.
        std::map<Id, Id> agentTrees{};
        std::map<Id, std::string> treePrograms{};

        const Organization& Info(Id actor) const;
        std::string Name(Id actor) const;
        const Placement& At(Id actor) const;
        Placement& At(Id actor);
        CookedLevel Bake() const;
        std::string Encode() const;
        static Map Decode(const std::string& data, const Reflect::Registry& registry);
        static Map Load(const std::filesystem::path& path, const Reflect::Registry& registry);
    };
}
