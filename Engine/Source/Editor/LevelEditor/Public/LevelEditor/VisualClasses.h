#pragma once

#include <AssetEditor/Types.h>
#include <World/Map.h>

#include <filesystem>
#include <set>
#include <string>

namespace Ace::Edit
{
    // One project transaction covers a parent and all of its descendants.
    // Roots own a component tree. Children store only explicit field changes
    // and an optional replacement graph. Placement changes live in the level.
    class ClassLibrary
    {
    public:
        using Id = Scene::Id;
        struct Asset
        {
            Id id{}, parent{};
            std::string name;
            unsigned revision{};
            Scene::Prefab root;
            std::map<Scene::FieldKey, Scene::Override> changes;
            std::string script;
            AssetsUI::Kind base = AssetsUI::Kind::Actor;
            std::string folder{};
        };

        static ClassLibrary Open(const std::filesystem::path& project, const Reflect::Registry& types);
        const auto& Entries() const { return assets; }
        const Asset& At(Id id) const;
        const Scene::Prefab& Prototype(Id id) const;
        const std::string& Script(Id id) const;
        bool UsesMesh(Id id, Scene::Id mesh) const;
        Scene::Map Preview(Id id) const;
        void Resolve(Scene::Map& scene) const;
        void Validate(const std::set<Id>& meshes) const;
        Id Create(std::string name, std::vector<Scene::Component> components, std::string graph = {});
        Id FromActor(std::string name, const Scene::Map& level, Id actor);
        Id Child(std::string name, Id parent);
        Id NewClass(AssetsUI::Kind base, std::string folder, std::string name, const Reflect::Registry& types);
        void Move(Id id, std::string folder, std::string name);
        void Remove(Id id);
        void Update(Id id, const Scene::Map& preview);
        void Save();

    private:
        struct Definition
        {
            Scene::Prefab prefab;
            std::string script;
            unsigned depth{1};
        };
        std::map<Id, Asset> assets;
        std::map<Id, Definition> resolved;
        std::filesystem::path directory;
        std::string original;
        unsigned serial{};
        void Build();
        Id Insert(Asset draft);
        std::string Encode() const;
    };
}
