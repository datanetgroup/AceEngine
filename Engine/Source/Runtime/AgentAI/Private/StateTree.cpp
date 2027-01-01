#include <AgentAI/StateTree.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace Ace::AI
{
    namespace
    {
        void Require(bool good, const std::string& reason)
        {
            if (!good)
                throw std::invalid_argument(reason);
        }

        std::string Label(std::string name)
        {
            Require(!name.empty() && name.size() <= 48 && name.front() != ' ' && name.back() != ' ',
                "Use 1 to 48 characters for an AI name");
            for (auto& ch : name)
            {
                const auto c = static_cast<unsigned char>(ch);
                Require(c < 128 && (std::isalnum(c) || c == ' ' || c == '_' || c == '-'), "Invalid AI name");
                ch = char(std::tolower(c));
            }
            return name;
        }

        const char* Lookup(const auto& labels, auto value)
        {
            const auto index = std::size_t(value);
            Require(index < labels.size(), "Unknown AI option");
            return labels[index];
        }
    }

    bool Field::operator==(const Field& other) const
    {
        if (name != other.name || value.index() != other.value.index())
            return false;
        switch (value.index())
        {
        case 0: return std::get<bool>(value) == std::get<bool>(other.value);
        case 1: return std::get<int>(value) == std::get<int>(other.value);
        case 2: return std::get<float>(value) == std::get<float>(other.value);
        case 3: return std::get<std::string>(value) == std::get<std::string>(other.value);
        default: throw std::invalid_argument("Unsupported Blackboard value");
        }
    }

    const char* Name(Candidates value)
    {
        constexpr std::array labels{"Pawns without AI", "Other pawns", "Other actors"};
        return Lookup(labels, value);
    }

    const char* Name(Rank value)
    {
        constexpr std::array labels{"Nearest first", "Farthest first"};
        return Lookup(labels, value);
    }

    const char* Name(Condition value)
    {
        constexpr std::array labels{"Always", "Has target", "No target", "Remembers target", "Memory expired",
            "Distance <=", "Distance >", "Time in state >=", "Key is true", "Key is false", "Key <", "Key >=", "Key has text"};
        return Lookup(labels, value);
    }

    const char* Name(Task value)
    {
        constexpr std::array labels{"Wait", "Follow target", "Go to last sighting", "Return home", "Set key true", "Set key false"};
        return Lookup(labels, value);
    }

    bool NeedsValue(Condition test)
    {
        return test == Condition::Near || test == Condition::Far || test == Condition::Elapsed
            || test == Condition::Below || test == Condition::AtLeast;
    }

    bool NeedsField(Condition test)
    {
        return test >= Condition::True;
    }

    bool Accepts(Condition test, const Reflect::Value& value)
    {
        if (test == Condition::True || test == Condition::False)
            return std::holds_alternative<bool>(value);
        if (test == Condition::Below || test == Condition::AtLeast)
            return std::holds_alternative<int>(value) || std::holds_alternative<float>(value);
        return test == Condition::HasText && std::holds_alternative<std::string>(value);
    }

    bool WritesBool(Task task)
    {
        return task == Task::SetTrue || task == Task::SetFalse;
    }

    void Query::Validate() const
    {
        Name(candidates);
        Name(rank);
        Require(std::isfinite(minimum) && std::isfinite(maximum) && minimum >= 0 && maximum >= minimum
            && maximum <= 100000.f, "Use a minimum and maximum distance between 0 and 100000 meters");
    }

    StateTree StateTree::Guard()
    {
        using C = Condition;
        StateTree tree;
        tree.states = {
            {1, 0, "Root"},
            {2, 1, "Contact", {C::HasTarget}, Task::Wait, 0, {{1, {C::NoTarget}}}},
            {3, 2, "Observe", {C::False, 0, 1}, Task::Wait, 0, {{2, {C::True, 0, 1}}}},
            {4, 2, "Follow", {C::Far, 1.5f}, Task::Follow, 0, {{5, {C::Near, 1.5f}}, {3, {C::False, 0, 1}}}},
            {5, 2, "Hold", {}, Task::Wait, 0, {{4, {C::Far, 1.75f}}, {3, {C::False, 0, 1}}}},
            {6, 1, "Search", {C::Remembered}, Task::Investigate, 0, {{1, {C::HasTarget}}, {1, {C::Forgotten}}}},
            {7, 1, "Idle", {}, Task::ReturnHome, 0, {{1, {C::HasTarget}}}}
        };
        return tree;
    }

    const State& StateTree::At(Key id) const
    {
        const auto it = std::ranges::find(states, id, &State::id);
        if (it == states.end())
            throw std::invalid_argument("Missing State Tree state #" + std::to_string(id));
        return *it;
    }

    State& StateTree::At(Key id)
    {
        return const_cast<State&>(std::as_const(*this).At(id));
    }

    void StateTree::Validate(const Defaults& fields) const
    {
        Require(std::isfinite(memorySeconds) && memorySeconds >= 0 && memorySeconds <= 600,
            "Memory must be between 0 and 600 seconds");
        Require(std::isfinite(stopDistance) && stopDistance >= 0 && stopDistance <= 100000,
            "Stopping distance must be between 0 and 100000 meters");
        Require(!states.empty() && states.size() <= 64 && !states.front().parent, "Expected a root and at most 64 states");
        std::set<Key> ids;
        std::set<std::string> names;
        for (const auto& state : states)
        {
            Require(state.id && state.id <= 65535 && ids.insert(state.id).second, "Invalid or duplicate state ID");
            Require(names.insert(Label(state.name)).second, "Duplicate State Tree name");
        }
        for (const auto& state : states)
        {
            const auto check = [&](const Test& test) {
                Name(test.kind);
                Require(std::isfinite(test.value) && std::abs(test.value) <= 1000000 &&
                    (test.kind == Condition::Below || test.kind == Condition::AtLeast || test.value >= 0),
                    state.name + " has an invalid threshold");
                if (NeedsField(test.kind))
                    Require(fields.contains(test.field) && Accepts(test.kind, fields.at(test.field).value),
                        state.name + " needs a matching Blackboard key");
                else
                    Require(!test.field, "Unexpected Blackboard key");
            };
            check(state.enter);
            Require(state.enter.kind != Condition::Elapsed, "Use time in state on a transition");
            Name(state.task);
            if (WritesBool(state.task))
                Require(fields.contains(state.write) && std::holds_alternative<bool>(fields.at(state.write).value),
                    state.name + " needs a Boolean Blackboard key");
            else
                Require(state.write == 0, "Unexpected task key");
            const auto* cursor = &state;
            for (unsigned depth = 1; cursor->parent; ++depth)
            {
                Require(depth < 8, "State Tree cycle or more than eight levels");
                cursor = &At(cursor->parent);
            }
            Require(cursor == &states.front(), "A State Tree has one root");
            Require(state.transitions.size() <= 8, "At most eight transitions per state");
            for (const auto& link : state.transitions)
            {
                Require(ids.contains(link.target), "Missing transition target");
                check(link.when);
            }
        }
    }

    void Program::Validate() const
    {
        Require(fields.size() <= 128, "Too many Blackboard keys");
        std::set<std::string> names;
        for (const auto& [id, field] : fields)
        {
            Require(id && id <= 65535 && names.insert(Label(field.name)).second, "Invalid or duplicate Blackboard key");
            Require(field.value.index() < 4, "Expected Bool, Int, Float or Text");
            if (const auto* number = std::get_if<float>(&field.value))
                Require(std::isfinite(*number), "Invalid Blackboard number");
            if (const auto* text = std::get_if<std::string>(&field.value))
                Require(text->size() <= 1024 && std::ranges::none_of(*text, [](unsigned char ch) { return ch < 32; }),
                    "Invalid Blackboard text");
        }
        tree.Validate(fields);
        query.Validate();
    }
}
