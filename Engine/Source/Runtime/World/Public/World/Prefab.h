#pragma once

#include <World/World.h>

#include <iosfwd>
#include <string>

namespace Ace::Scene
{
    struct Prefab
    {
        Id id{};
        unsigned revision{};
        std::vector<Component> components;
        static Prefab Load(std::istream& input, const Reflect::Registry& registry);
        void Save(std::ostream& output) const;
        void Validate() const;
    };

    using Library = std::map<Id, Prefab>;
    using FieldKey = std::pair<Id, Reflect::Id>;

    struct Override
    {
        Reflect::Id type;
        std::string tag, text;
    };

    struct Placement
    {
        Id id{}, parent{}, target{}, prefab{};
        unsigned revision{};
        Transform local;
        std::map<FieldKey, Override> changes;
    };

    struct Level
    {
        Id id{};
        std::vector<Placement> placements;

        static Level Load(std::istream& input);
        void Save(std::ostream& output) const;
        void Set(const Library& library, Id actor, Id component, Reflect::Id field, Reflect::Value value);
        void Reset(Id actor, Id component, Reflect::Id field);
        // Rebuild from current defaults, preserving only explicit overrides.
        // On conflict the editable level and the last usable world stay intact.
        CookedLevel Bake(const Library& library) const;
    };
}
