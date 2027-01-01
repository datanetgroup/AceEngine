#include "CheckDriver.h"

#include <iostream>

namespace Ace::Edit
{
    void Workspace::ExerciseAI(bool reopened, bool capture)
    {
        using AssetsUI::Kind;
        const CheckDriver test{*this, capture};
        test.Draw();
        test.Require(!savedError && created.error.empty() && classes.error.empty(), "load AI libraries");
        if (reopened)
        {
            const auto& map = document->Map();
            test.Require(levels.active == "AI Lab" && map.agentTrees.size() == 1 && map.treePrograms.empty()
                && created.library.Entries().size() == 3, "State Tree links after restart");
            const auto [actor, tree] = *map.agentTrees.begin();
            const auto hero = map.level.placements.front().id;
            const auto plan = created.library.Plan(tree);
            const auto cooked = document->Cook(&created.library);
            test.Require(cooked.treePrograms.size() == 1 && cooked.treePrograms.at(tree) == plan.Encode() &&
                plan.tree.memorySeconds == 2.5f && plan.query.maximum == 9.f &&
                plan.fields.at(2).name == "Alert" && plan.tree.At(4).name == "Follow", "resolved AI program");
            Select({actor});
            test.Draw();
            test.Click(Action::AIClear);
            test.Require(document->Map().agentTrees.empty() && document->Cook().treePrograms.empty(), "clear assignment");
            test.Click(Action::Undo);
            test.Require(document->Map().agentTrees.at(actor) == tree && !document->Dirty(), "undo detach");
            test.Click(Action::Simulate);
            test.Require(Playing() && document->Agent(actor), "start agent simulation");
            auto& world = document->World();
            const auto pawn = world.Find(actor), courier = world.Find(hero);
            const auto start = world.Global(pawn).position;
            const auto& agent = *document->Agent(actor);
            const auto inState = [&](Key id) { return !agent.path.empty() && agent.path.back() == id; };
            test.Click(Action::Pause);
            test.Click(Action::Step);
            test.Require(agent.path == std::vector<Key>{1, 2, 4} && agent.memory.target == courier &&
                world.Global(pawn).position.x < start.x, "paused AI decision step");
            test.Screenshot("RunningAI");
            const auto place = world.Global(pawn).position;
            document->Tick(.2f);
            test.Require(world.Global(pawn).position == place, "agent moved while paused");
            test.Click(Action::Pause);
            for (int i = 0; i < 20; ++i)
                document->Tick(.05f);
            test.Require(inState(5) && agent.memory.target == courier, "agent did not hold near the courier");
            const auto home = world.Read(courier).local;
            auto away = home;
            away.position.x -= 24.f;
            world.Move(courier, away);
            document->Tick(.05f);
            test.Require(inState(6) && !agent.memory.target && agent.memory.lastSeen == home.position &&
                agent.memory.remaining > 2.f, "remember the last sighting");
            for (int i = 0; i < 51; ++i)
                document->Tick(.05f);
            test.Require(inState(7) && !agent.memory.lastSeen && !agent.memory.remaining, "forget the target");
            // Wait until Scout has returned. Respawning the target at the last
            // sighting earlier can correctly select Hold instead of Follow.
            for (int i = 0; i < 20; ++i)
                document->Tick(.05f);
            test.Require(world.Global(pawn).position == start && inState(7), "return to the starting position");
            world.Move(courier, home);
            document->Tick(.05f);
            test.Require(inState(4) && agent.memory.target == courier, "reacquire the courier");
            test.Key(VK_F4);
            test.Frame({}, {});
            document->Tick(.05f, play->controlled);
            test.Require(agent.suspended, "player possession must suspend AI");
            test.Key(VK_F4);
            document->Tick(.05f, play->controlled);
            test.Require(!agent.suspended, "AI did not resume after eject");
            test.Key(VK_ESCAPE);
            test.Require(!Playing() && !document->Agent(actor) && !document->Dirty() &&
                document->Editor().Global(document->Editor().Find(actor)).position == start, "stop did not release play memory");
            ExercisePlay();
            std::cout << "State Tree editing, Blackboard, query, restart, follow, loss, memory, return and possession passed\n";
            return;
        }

        test.Click(Action::ShowLevels);
        test.Enter(Action::NewLevel, "AI Lab");
        test.Click(Action::ShowAssets);
        test.Click(Action::AddAsset);
        test.Choose(Action::ChooseBase);
        test.Choose(Action::CreateAsset, Id(Kind::Character));
        test.Type("Courier");
        const auto character = classes.active;
        test.Click(Action::ClassBack);
        const std::array poses{Scene::Transform::Local({-2.f, 0, 0}), Scene::Transform::Local({2.f, 0, 0})};
        const auto placed = document->PlaceClass(classes.library, character, poses);
        AfterEdit();
        const auto actor = *placed.rbegin();
        Select({actor});
        document->Rename("Scout");
        AfterEdit();
        test.Draw();
        test.Context(test.Find(Action::BrowseFolder));
        test.Choose(Action::CreateAsset, Id(Kind::StateTree));
        test.Type("Lookout");
        const auto tree = definition.id;
        test.Require(tree && created.library.Entries().size() == 3 && definition.node == 1, "new State Tree");
        const auto original = created.library.At(tree);
        test.Click(Action::AIAssign, tree);
        test.Require(document->Map().agentTrees.at(actor) == tree, "assign selected character");
        test.Enter(Action::AIMemory, "2.5");
        test.Enter(Action::AIStopDistance, "-1");
        test.Require(created.library.At(tree).tree.stopDistance == 1.25f, "invalid stop distance was saved");
        test.Click(Action::AIPickState, 4);
        test.Click(Action::AIEdit, original.blackboard);
        test.Click(Action::RemoveField, 1);
        test.Require(created.library.At(original.blackboard).fields.contains(1), "deleted a required key");
        test.Click(Action::AddField, 0);
        test.Type("Alert");
        test.Click(Action::FieldValue, 2);
        test.Click(Action::DefinitionUndo);
        test.Screenshot("Blackboard");
        test.Click(Action::DefinitionBack);
        test.Require(definition.id == tree && definition.node == 4 && !definition.undo.empty(), "restore parent inspector");
        test.Click(Action::AIEdit, original.environment);
        test.Click(Action::AIOrigin);
        test.Choose(Action::AISetOrigin, actor);
        test.Click(Action::AICandidates);
        test.Choose(Action::AISetCandidates, Id(AI::Candidates::Actors));
        test.Click(Action::DefinitionUndo);
        test.Enter(Action::AIMaximum, "9");
        test.Click(Action::AIRank);
        test.Click(Action::DefinitionUndo);
        const auto sensing = created.library.At(original.environment).query;
        test.Require(sensing.rank == AI::Rank::Nearest && sensing.candidates == AI::Candidates::FreePawns &&
            sensing.maximum == 9 && definition.origin == actor, "query edit and undo");
        test.Screenshot("Query");
        test.Click(Action::DefinitionBack);

        // Create a branch, select its task and destination, edit and reorder
        // transitions, then remove the branch and round-trip the operation.
        test.Context(test.Find(Action::AIPickState, 2));
        test.Choose(Action::AIAddState);
        test.Type("Signal");
        const auto extra = definition.node;
        test.Click(Action::AITask);
        test.Choose(Action::AISetTask, Id(AI::Task::SetTrue));
        test.Click(Action::AIWrite);
        test.Choose(Action::AISetWrite, 2);
        test.Click(Action::AITest);
        test.Choose(Action::AISetTest, Id(AI::Condition::True));
        test.Click(Action::AITestKey);
        test.Choose(Action::AISetTestKey, 2);
        test.Click(Action::AIAddLink);
        test.Choose(Action::AISetTarget, 1);
        test.Enter(Action::AIValue, "3", 1);
        test.Click(Action::AIAddLink);
        test.Choose(Action::AISetTarget, 5);
        test.Click(Action::AITest, 2);
        test.Choose(Action::AISetTest, Id(AI::Condition::NoTarget));
        test.Click(Action::AIUpLink, 2);
        test.Click(Action::AIEarlier);
        test.Click(Action::AIParent);
        test.Choose(Action::AISetParent, 1);
        const auto edited = created.library.At(tree).tree.At(extra);
        test.Require(edited.name == "Signal" && edited.parent == 1 && edited.write == 2 &&
            edited.enter.field == 2 && edited.transitions.at(0).target == 5 &&
            edited.transitions.at(0).when.kind == AI::Condition::NoTarget &&
            edited.transitions.at(1).when.value == 3, "state, task, key or link editing");
        test.Click(Action::AIRemoveState);
        test.Click(Action::DefinitionUndo);
        test.Require(created.library.At(tree).tree.At(extra) == edited, "undo removed state");
        test.Click(Action::DefinitionRedo);
        test.Click(Action::AIPickState, 4);
        test.Click(Action::DefinitionSave);
        test.Screenshot("StateTree");
        Draw(1040, 660, 1);
        test.Screenshot("TreeCompact");
        test.Draw();
        test.Key(VK_ESCAPE);
        test.Enter(Action::BrowseFilter, "type:statetree");
        test.Require(BrowserItems().size() == 1, "type filter for State Trees");
        test.Click(Action::PickRecord, tree);
        test.Click(Action::DeleteCreated);
        test.Click(Action::ConfirmCreated);
        test.Require(created.library.Entries().contains(tree), "removed a State Tree used by this level");
        test.Click(Action::Undo);
        test.Require(document->Map().agentTrees.empty(), "tree edits leaked into level history");
        test.Click(Action::Redo);
        test.Click(Action::Save);
        test.Require(!document->Dirty() && document->Map().agentTrees.at(actor) == tree, "save AI Lab");
    }
}
