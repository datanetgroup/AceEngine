#pragma once

#include <AgentAI/StateTree.h>
#include <AssetEditor/Types.h>
#include <GraphCanvas/Graph.h>
#include <Reflection/Registry.h>

#include <filesystem>
#include <map>
#include <vector>

namespace Ace::Edit::AssetsUI
{
    using Id = std::uint64_t;
    using Key = GraphCanvas::Key;
    using Field = AI::Field;

    struct State
    {
        std::string name;
        int x{}, y{};
        bool operator==(const State&) const = default;
    };

    struct Transition
    {
        Key from{}, to{};
        float speed{};
        bool below{};
        bool operator==(const Transition&) const = default;
    };

    // Preview transitions are evaluated once per step in authored order.
    // Motion states are deliberately independent of a skeleton or live world.
    struct Motion
    {
        Key entry{};
        std::map<Key, State> states;
        std::vector<Transition> links;

        Key Step(Key current, float speed) const;
        void Connect(Transition transition);
        void Remove(Key key);
        void Validate() const;
        bool operator==(const Motion&) const = default;
    };

    struct Definition
    {
        Id id{};
        Kind kind = Kind::Data;
        std::string folder, name;
        std::map<Key, Field> fields;
        Motion motion;
        AI::Query query;
        AI::StateTree tree;
        Id blackboard{}, environment{};
        void Validate() const;
        bool operator==(const Definition&) const = default;
    };

    class Definitions
    {
    public:
        static Definitions Open(const std::filesystem::path& project);
        const auto& Entries() const { return assets; }
        const Definition& At(Id id) const { return assets.at(id); }
        Id Create(Kind kind, std::string folder, std::string name);
        void Update(Definition item);
        void Remove(Id id);
        AI::Program Plan(Id tree) const;
        void Save();

    private:
        std::filesystem::path file;
        std::string original;
        std::map<Id, Definition> assets;
        void Validate() const;
        Id Insert(Definition item);
    };

    Reflect::Value DefaultField(unsigned type);
    const char* FieldType(const Reflect::Value& value);
}
