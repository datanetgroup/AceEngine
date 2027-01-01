#include "Workspace.h"

#include <algorithm>
#include <stdexcept>

namespace Ace::Edit
{
    void Workspace::AIChoices(Action action, Id value)
    {
        using AssetsUI::Kind;
        using C = AI::Condition;
        menu = {};
        menu.origin = down;
        auto& choices = menu.items;
        definition.pending = value; // Zero denotes entry or a new link. Other slots are one-based.
        if (action == Action::AIChooseTree || action == Action::AIChooseBoard || action == Action::AIChooseQuery)
        {
            const auto kind = action == Action::AIChooseTree ? Kind::StateTree :
                action == Action::AIChooseBoard ? Kind::Blackboard : Kind::Query;
            const auto pick = kind == Kind::StateTree ? Action::AIAssign :
                kind == Kind::Blackboard ? Action::AISetBoard : Action::AISetQuery;
            menu.title = std::string("Choose a ") + AssetsUI::Describe(kind).name;
            for (const auto& [id, asset] : created.library.Entries())
                if (asset.kind == kind)
                    choices.push_back({pick, id, asset.name, "Content/" + asset.folder, Icon::Link});
            std::ranges::sort(choices, {}, &MenuItem::title);
        }
        else if (action == Action::AIOrigin)
        {
            menu.title = "Preview from actor";
            for (const auto& option : AI::Snapshot(document->Editor(), document->Map().agentTrees))
                choices.push_back({Action::AISetOrigin, option.actor.actor, document->Map().Name(option.actor.actor),
                    option.assigned ? "AI agent" : option.pawn ? "Pawn" : "Actor", Icon::Focus});
        }
        else if (action == Action::AICandidates)
        {
            menu.title = "Find candidates";
            for (auto kind : {AI::Candidates::FreePawns, AI::Candidates::Pawns, AI::Candidates::Actors})
                choices.push_back({Action::AISetCandidates, Id(kind), AI::Name(kind),
                    kind == AI::Candidates::FreePawns ? "Exclude pawns that have a State Tree" :
                    kind == AI::Candidates::Pawns ? "Include other AI agents" : "Include props and scenery", Icon::Group});
        }
        else
        {
            const auto& item = created.library.At(definition.id);
            const auto& tree = item.tree;
            const auto& state = tree.At(definition.node);
            const auto& keys = created.library.At(item.blackboard).fields;
            const auto compatible = [&](C kind) {
                return std::ranges::any_of(keys, [&](const auto& pair) { return AI::Accepts(kind, pair.second.value); });
            };
            if (action == Action::AITask)
            {
                menu.title = "Task while active";
                for (int i = 0; i <= int(AI::Task::SetFalse); ++i)
                {
                    const auto task = AI::Task(i);
                    if (!AI::WritesBool(task) || compatible(C::True))
                        choices.push_back({Action::AISetTask, Id(task), AI::Name(task),
                            AI::WritesBool(task) ? "Write a Blackboard Bool" : "Runs on each decision step", Icon::Play});
                }
            }
            else if (action == Action::AITest)
            {
                menu.title = value ? "Transition condition" : "Entry condition";
                for (int i = 0; i <= int(C::HasText); ++i)
                {
                    const auto kind = C(i);
                    if ((!value && kind == C::Elapsed) || (AI::NeedsField(kind) && !compatible(kind)))
                        continue;
                    choices.push_back({Action::AISetTest, Id(kind), AI::Name(kind),
                        AI::NeedsField(kind) ? "Blackboard key" : kind == C::Elapsed ? "Seconds" :
                        AI::NeedsValue(kind) ? "Distance to the target in meters" :
                        kind == C::Always ? "No condition" : "Sensing and memory", Icon::Check});
                }
            }
            else if (action == Action::AITestKey || action == Action::AIWrite)
            {
                const auto kind = action == Action::AIWrite ? C::True :
                    value ? state.transitions.at(value - 1).when.kind : state.enter.kind;
                const auto pick = action == Action::AIWrite ? Action::AISetWrite : Action::AISetTestKey;
                menu.title = "Choose a memory key";
                for (const auto& [id, field] : keys)
                    if (AI::Accepts(kind, field.value))
                        choices.push_back({pick, id, field.name, AssetsUI::FieldType(field.value), Icon::List});
            }
            else
            {
                const bool parent = action == Action::AIParent;
                menu.title = parent ? "Choose parent" : "Transition to";
                for (const auto& option : tree.states)
                {
                    if (parent)
                    {
                        auto id = option.id;
                        while (id && id != state.id)
                            id = tree.At(id).parent;
                        if (id)
                            continue;
                    }
                    choices.push_back({parent ? Action::AISetParent : Action::AISetTarget, option.id, option.name,
                        option.parent ? "Under " + tree.At(option.parent).name : "Root of the tree", Icon::Link});
                }
            }
        }
        if (choices.empty())
        {
            menu = {};
            throw std::invalid_argument(action == Action::AIOrigin ? "Place an actor in this level first" :
                "Create a compatible asset in the Content Browser first");
        }
        UpdateMenu();
    }
}
