#pragma once

#include <AgentAI/Session.h>
#include <GraphCompiler/Source.h>
#include <GraphRuntime/Session.h>
#include <World/Map.h>

#include <deque>
#include <functional>
#include <set>
#include <span>

namespace Ace::Edit
{
    namespace fs = std::filesystem;
    using Scene::Id;
    using Selection = std::set<Id>;
    class ClassLibrary;
    namespace AssetsUI { class Definitions; }
    enum class Mode { Edit, Play, Simulate };

    struct Detail
    {
        Id component;
        Reflect::Field field;
        Reflect::Value value;
        bool mixed{}, overridden{};
        bool native{};
    };

    // Each transaction validates a private copy and mounts a new edit world.
    // Actor IDs survive undo and play. Borrowed handles and references do not.
    class Document
    {
    public:
        explicit Document(Scene::Map map);
        const Scene::Map& Map() const { return Current().map; }
        const Selection& Selected() const { return mode == Mode::Edit ? Current().selection : inspected; }
        void Select(Selection ids);
        void Inspect(Id actor);
        Scene::World& World() const;
        const Scene::World& Editor() const { return game->Editor(); }
        Id Revision() const { return Current().revision; }
        bool Dirty() const { return Revision() != saved; }
        std::string LastEdit() const { return Current().action; }
        bool CanUndo() const { return cursor != 0 && mode == Mode::Edit; }
        bool CanRedo() const { return cursor + 1 < history.size() && mode == Mode::Edit; }
        bool Undo();
        bool Redo();

        // A plugin can supply a missing prefab, name and graph for an older
        // scene. Import and placement form one undoable change.
        Id Place(Id prefab, const Scene::Transform& transform, const Scene::Map* source = nullptr);
        Id PlaceMesh(Id asset, const std::string& name, const Scene::Transform& transform);
        Selection PlaceClass(const ClassLibrary& classes, Id asset, std::span<const Scene::Transform> poses);
        void ResetClassGraph(const ClassLibrary& classes, Id child);
        std::unique_ptr<Document> Rebased(const ClassLibrary& classes) const;
        Selection PlaceBatch(Id prefab, std::span<const Scene::Transform> poses, const Scene::Map* source = nullptr);
        Selection PlaceParts(const std::string& name, const std::vector<Scene::Component>& parts,
                             std::span<const Scene::Transform> poses);
        bool UsesMesh(Id asset) const;
        void SetWorld(Scene::WorldSettings settings);
        void Move(const std::map<Id, Scene::Transform>& worldPoses);
        void Translate(Scene::Vec3 delta);
        void Duplicate();
        void Remove();
        void Rename(std::string name);
        void Link(Id target);
        void ReparentSelection(Id parent);
        void MoveToFolder(std::string path);
        void Group(std::string name);
        void Hide(Selection actors, bool hidden);
        void Lock(Selection actors, bool locked);
        Selection WithGroups(Selection actors) const;
        Id MakePrefab(std::string name);
        std::vector<Detail> Details(bool defaults = false, bool includeNative = false) const;
        void Set(Id component, Reflect::Id field, const Reflect::Value& value, bool defaults = false);
        void Reset(Id component, Reflect::Id field, bool defaults = false);

        void Save(const fs::path& path);
        void MarkSaved();
        void Autosave(const fs::path& path) const;
        void Recover(const fs::path& path, const Reflect::Registry& types);
        void Recover(Scene::Map map);
        void Reload(const fs::path& path, const Reflect::Registry& types);
        std::vector<std::string> Validate(const std::set<Id>& meshes) const;

        Graph::Source Script(Id prefab) const;
        void Script(Id prefab, const Graph::Source& source, std::string action);
        void Argument(Id actor, Graph::Key variable, std::optional<Reflect::Value> value);
        // Apply matching exposed variables in a single, all-or-nothing selection edit.
        std::size_t ApplyData(const std::map<std::string, Reflect::Value>& fields);
        Id AddComponent(Id prefab, Id parent, Reflect::Object component);
        Id AddInteraction(Id prefab, Id parent, const Reflect::Registry& types);
        Id AddPart(Id prefab, Id parent, Scene::Data data);
        void OffsetPart(Id prefab, Id part, Scene::Vec3 offset);
        void TransformPart(Id prefab, Id part, const Scene::Transform& local);
        void Reparent(Id prefab, Id part, Id parent);
        void RemoveComponent(Id prefab, Id part);
        Graph::Session& Scripts() const;
        // A zero tree ID removes the assignment, including across multi-selection.
        void AssignTree(Id tree);
        bool UsesTree(Id tree) const;
        const AI::Agent* Agent(Id actor) const;
        Scene::Map Cook(const AssetsUI::Definitions* definitions = nullptr) const;
        void Start(Mode purpose, const AssetsUI::Definitions* definitions = nullptr);
        void Stop();
        void Pause();
        void Step(Scene::Handle controlled = {});
        void Tick(float seconds, Scene::Handle controlled = {});
        Mode State() const { return mode; }
        bool Paused() const { return paused; }
        std::uint64_t Steps() const { return ticks; }
        std::size_t PlayActors() const { return game->Playing() ? game->Playing()->Size() : 0; }

    private:
        struct Snapshot
        {
            Scene::Map map;
            Selection selection;
            std::string action;
            Id revision;
        };
        std::deque<Snapshot> history;
        std::unique_ptr<Scene::GameInstance> game;
        std::unique_ptr<Graph::Session> scripts;
        std::unique_ptr<AI::Session> agents;
        std::size_t cursor{};
        Id saved{}, serial{}, nextActor{}, nextPrefab{};
        Mode mode = Mode::Edit;
        Selection inspected;
        bool paused{};
        std::uint64_t ticks{};

        const Snapshot& Current() const { return history.at(cursor); }
        void CheckEditable() const;
        void CheckLocal(Id prefab) const;
        void Restore(std::size_t index);
        void Install(Scene::Map map);
        void ReserveIds();
        void Change(std::string name, const std::function<void(Scene::Map&, Selection&)>& action);
        void Attach(Id parent, const std::string& path);
        void Property(Id component, Reflect::Id field, const Reflect::Value* value, bool defaults);
    };
}
