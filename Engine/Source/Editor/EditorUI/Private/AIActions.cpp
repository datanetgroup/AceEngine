#include "Workspace.h"

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        AI::Test& ConditionAt(AI::State& state, Id slot)
        {
            return slot ? state.transitions.at(slot - 1).when : state.enter;
        }

        Key MatchingKey(const AI::Defaults& keys, AI::Condition kind, Key previous)
        {
            if (!AI::NeedsField(kind))
                return 0;
            if (keys.contains(previous) && AI::Accepts(kind, keys.at(previous).value))
                return previous;
            for (const auto& [id, field] : keys)
                if (AI::Accepts(kind, field.value))
                    return id;
            throw std::invalid_argument("Add a compatible key to the Blackboard first");
        }

        void Reorder(std::vector<AI::State>& states, const AI::State& state, int step)
        {
            const auto index = int(&state - states.data());
            for (int i = index + step; i >= 0 && i < int(states.size()); i += step)
                if (states[i].parent == state.parent)
                {
                    std::swap(states[index], states[i]);
                    return;
                }
        }
    }

    void Workspace::AIAction(Action action, Id value)
    {
        using AssetsUI::Kind;
        switch (action)
        {
        case Action::AIEdit:
        {
            const auto kind = created.library.At(value).kind;
            if (definition.id && created.library.At(definition.id).kind == Kind::StateTree && kind != Kind::StateTree)
                parentTree = definition;
            else
                parentTree.reset();
            PickCreated(false, value, true);
            OpenDefinition(value);
            return;
        }
        case Action::AIAssign:
        case Action::AIClear:
        {
            const auto id = action == Action::AIClear ? 0 : value;
            if (id)
                created.library.Plan(id);
            document->AssignTree(id);
            AfterEdit();
            Log((id ? "Assigned " + created.library.At(id).name : "Removed State Tree") +
                std::string(". Save the level to keep this change."));
            return;
        }
        case Action::AIChooseTree: case Action::AIChooseBoard: case Action::AIChooseQuery:
        case Action::AIOrigin: case Action::AICandidates: case Action::AIParent: case Action::AITask:
        case Action::AITest: case Action::AITestKey: case Action::AIWrite: case Action::AITarget:
        case Action::AIAddLink:
            return AIChoices(action, value);
        default: break;
        }
        auto item = created.library.At(definition.id);
        const auto begin = [&](const std::string& initial) { Begin({{}, action, value, {}}, initial); };
        if (item.kind == Kind::Query)
        {
            switch (action)
            {
            case Action::AISetOrigin: definition.origin = value; definition.listScroll = 0; return;
            case Action::AISetCandidates: item.query.candidates = AI::Candidates(value); break;
            case Action::AIRank:
                item.query.rank = item.query.rank == AI::Rank::Nearest ? AI::Rank::Farthest : AI::Rank::Nearest;
                break;
            case Action::AIMinimum: return begin(Reflect::Format(item.query.minimum));
            case Action::AIMaximum: return begin(Reflect::Format(item.query.maximum));
            default: return;
            }
            definition.listScroll = 0;
            return SaveDefinition(std::move(item));
        }
        if (item.kind != Kind::StateTree)
            return;
        auto& tree = item.tree;
        auto& state = tree.At(definition.node);
        auto& links = state.transitions;
        const auto& keys = created.library.At(item.blackboard).fields;
        using C = AI::Condition;
        switch (action)
        {
        case Action::AISetBoard: item.blackboard = value; break;
        case Action::AISetQuery: item.environment = value; break;
        case Action::AIMemory: return begin(Reflect::Format(tree.memorySeconds));
        case Action::AIStopDistance: return begin(Reflect::Format(tree.stopDistance));
        case Action::AIPickState:
            definition.node = tree.At(Key(value)).id;
            definition.scroll = 0;
            return;
        case Action::AIName: return begin(state.name);
        case Action::AIAddState:
        {
            Key id = 1;
            while (std::ranges::find(tree.states, id, &AI::State::id) != tree.states.end())
                ++id;
            std::string label;
            for (unsigned i = 1;; ++i)
            {
                label = "State " + std::to_string(i);
                if (std::ranges::none_of(tree.states, [&](const auto& other) {
                    return AssetsUI::Fold(other.name) == AssetsUI::Fold(label);
                }))
                    break;
            }
            tree.states.push_back({id, state.id, label});
            SaveDefinition(std::move(item));
            definition.node = id;
            definition.scroll = 0;
            definition.fit = true;
            Begin({{}, Action::AIName, 0, {}}, label);
            return;
        }
        case Action::AIRemoveState:
        {
            if (!state.parent || std::ranges::any_of(tree.states,
                    [&](const auto& child) { return child.parent == state.id; }))
                throw std::invalid_argument("Only a leaf state can be removed");
            const auto parent = state.parent, removed = state.id;
            for (auto& other : tree.states)
                std::erase_if(other.transitions, [&](const auto& link) { return link.target == removed; });
            std::erase_if(tree.states, [&](const auto& other) { return other.id == removed; });
            SaveDefinition(std::move(item));
            definition.node = parent;
            definition.scroll = 0;
            definition.fit = true;
            return;
        }
        case Action::AIEarlier: case Action::AILater:
            Reorder(tree.states, state, action == Action::AIEarlier ? -1 : 1);
            definition.fit = true;
            break;
        case Action::AISetParent:
            state.parent = Key(value);
            definition.fit = true;
            break;
        case Action::AISetTest:
        {
            auto& test = ConditionAt(state, definition.pending);
            const auto kind = C(value);
            if (kind == test.kind)
                return;
            test = {kind, AI::NeedsValue(kind) ? 1.f : 0.f, MatchingKey(keys, kind, test.field)};
            break;
        }
        case Action::AISetTestKey: ConditionAt(state, definition.pending).field = Key(value); break;
        case Action::AIValue: return begin(Reflect::Format(ConditionAt(state, value).value));
        case Action::AISetTask:
            state.task = AI::Task(value);
            state.write = AI::WritesBool(state.task) ? MatchingKey(keys, C::True, state.write) : 0;
            break;
        case Action::AISetWrite: state.write = Key(value); break;
        case Action::AISetTarget:
            if (definition.pending)
                links.at(definition.pending - 1).target = Key(value);
            else
            {
                links.push_back({Key(value), {C::Elapsed, 1.f}});
                definition.scroll = 4000; // Clamp to the new transition on the next draw.
            }
            break;
        case Action::AIRemoveLink:
            if (!value || value > links.size())
                return;
            links.erase(links.begin() + std::ptrdiff_t(value - 1));
            break;
        case Action::AIUpLink:
            if (value > 1)
                std::swap(links.at(value - 1), links.at(value - 2));
            break;
        default: return;
        }
        SaveDefinition(std::move(item));
    }

    void Workspace::AICommit(Action action, Id value)
    {
        auto item = created.library.At(definition.id);
        const auto number = [&] { return std::get<float>(Reflect::Parse(0.f, text)); };
        switch (action)
        {
        case Action::AIMinimum: item.query.minimum = number(); break;
        case Action::AIMaximum: item.query.maximum = number(); break;
        case Action::AIMemory: item.tree.memorySeconds = number(); break;
        case Action::AIStopDistance: item.tree.stopDistance = number(); break;
        case Action::AIName: item.tree.At(definition.node).name = text; break;
        case Action::AIValue: ConditionAt(item.tree.At(definition.node), value).value = number(); break;
        default: return;
        }
        SaveDefinition(std::move(item));
    }
}
