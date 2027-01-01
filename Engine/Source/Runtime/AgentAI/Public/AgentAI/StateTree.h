#pragma once

#include <Reflection/Registry.h>

#include <cstdint>
#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace Ace::AI
{
    using Key = std::uint32_t;
    struct Field
    {
        std::string name;
        Reflect::Value value;
        bool operator==(const Field& other) const;
    };
    using Defaults = std::map<Key, Field>;

    enum class Candidates { FreePawns, Pawns, Actors };
    enum class Rank { Nearest, Farthest };

    struct Query
    {
        Candidates candidates = Candidates::FreePawns;
        Rank rank = Rank::Nearest;
        float minimum{}, maximum = 8.f; // Inclusive distances in world meters.
        void Validate() const;
        void Write(std::ostream& out) const;
        static Query Read(std::istream& in);
        bool operator==(const Query&) const = default;
    };

    enum class Condition
    {
        Always, HasTarget, NoTarget, Remembered, Forgotten, Near, Far, Elapsed,
        True, False, Below, AtLeast, HasText
    };
    enum class Task { Wait, Follow, Investigate, ReturnHome, SetTrue, SetFalse };

    const char* Name(Candidates value);
    const char* Name(Rank value);
    const char* Name(Condition value);
    const char* Name(Task value);
    bool NeedsValue(Condition test);
    bool NeedsField(Condition test);
    bool Accepts(Condition test, const Reflect::Value& value);
    bool WritesBool(Task task);

    struct Test
    {
        Condition kind{};
        float value{};
        Key field{};
        bool operator==(const Test&) const = default;
    };

    struct Transition
    {
        Key target{};
        Test when{};
        bool operator==(const Transition&) const = default;
    };

    struct State
    {
        Key id{}, parent{};
        std::string name;
        Test enter{};
        Task task{};
        Key write{};
        std::vector<Transition> transitions{};
        bool operator==(const State&) const = default;
    };

    // Vector order defines child priority, independent of the persistent state IDs.
    struct StateTree
    {
        float memorySeconds = 2.f;
        float stopDistance = 1.25f;
        std::vector<State> states;
        static StateTree Guard();
        const State& At(Key id) const;
        State& At(Key id);
        void Validate(const Defaults& fields) const;
        void Write(std::ostream& out) const;
        static StateTree Read(std::istream& in);
        bool operator==(const StateTree&) const = default;
    };

    // Cooked data is self-contained. No file paths, project asset registry or UI.
    struct Program
    {
        Defaults fields;
        StateTree tree;
        Query query;

        void Validate() const;
        std::string Encode() const;
        static Program Decode(const std::string& data);
    };
}
