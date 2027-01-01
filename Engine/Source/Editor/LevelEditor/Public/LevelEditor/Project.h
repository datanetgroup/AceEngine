#pragma once

#include <AssetEditor/Inspectors.h>
#include <LevelEditor/Document.h>
#include <Projects/Descriptor.h>
#include <Renderer/Renderer.h>

namespace Ace::Edit
{
    // Providers can supply a missing prefab and script to an older level.
    struct ActorType
    {
        Id prefab;
        std::string name;
        std::function<void(Scene::Map&, const fs::path&, const Reflect::Registry&)> define;
    };

    struct ToolPanel
    {
        std::string name, action;
        std::function<std::string(const Document&)> summary;
        std::function<void(Document&, const fs::path&, const Reflect::Registry&)> apply;
    };

    // A project extension supplies its construction and simulation hooks. The
    // editor neither links a default game nor special-cases an actor type.
    struct Project
    {
        std::string name, level, actionName;
        Projects::Definition linked;
        fs::path descriptor, external, catalog{"Engine/Content/Tests/Gallery.acecatalog"};
        fs::path File(const fs::path& root) const { return external.empty() ? root / descriptor : external; }
        std::map<fs::path, fs::path> packs;
        std::vector<ToolPanel> panels;
        AssetsUI::Inspectors inspectors;
        std::vector<ActorType> actors;
        Render::Camera camera;
        std::set<Id> meshes{Render::Box, Render::Spindle};
        std::function<void(Reflect::Registry&)> registerTypes;
        std::function<Scene::Map(const fs::path&, const Reflect::Registry&)> initial;
        std::function<std::vector<Render::Item>(const Scene::World&)> extract;
        std::function<void(Scene::World&, const Selection&, Graph::Session&)> use;
        std::function<std::string(const Scene::World&)> report;
        // Optional fixed-tick rule. Check the same policy on compile and export.
        Id ruleAsset{};
        std::string ruleFile;
        std::function<void(const std::string&)> checkRule;
        bool standalone{}, grid{}, supportsAgents{};
        void CheckClient(const Scene::Map& scene) const;
    };

    // Generated per target. Only editor roots listed by the game bind here.
    void BindProject(Project& project);
    std::vector<std::string> ProjectsIn(const fs::path& root);
    void AddModel(Scene::Map& scene, Id id);
    void AddGallery(Scene::Map& scene, const Assets::Package& package);
    void CheckDocument(const Project& project, const fs::path& root, const fs::path& scratch,
        const std::set<Id>& meshes);
}
