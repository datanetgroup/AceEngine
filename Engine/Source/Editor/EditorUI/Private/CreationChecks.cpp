#include "CheckDriver.h"
#include <GraphRuntime/ActorEvents.h>

#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    void Workspace::ExerciseCreation(bool reopened, bool capture)
    {
        using App::Input;
        using AssetsUI::Kind;
        const CheckDriver test{*this, capture};
        test.Draw();
        test.Require(!savedError && classes.actorEvents && created.error.empty() && classes.error.empty(), "load asset libraries");
        if (reopened)
        {
            test.Require(levels.active == "Proving ground" && classes.library.Entries().size() == 2 &&
                created.library.Entries().size() == 2, "restart lost level or assets");
            for (const auto& [id, asset] : classes.library.Entries())
            {
                const auto source = Graph::Source::Decode(classes.library.Script(id));
                test.Require(source.variables.size() == 1 && std::get<float>(source.variables.begin()->second.data.initial) == (asset.parent ? 6.25f : 5.f),
                    "independent graph defaults did not survive restart");
                test.Require(asset.base == Kind::Character && asset.folder == "People" &&
                    (asset.name == "Courier" || (asset.name == "Scout" && asset.parent &&
                        classes.library.At(asset.parent).name == "Courier")), "lost hierarchy");
            }
            for (const auto& [id, item] : created.library.Entries())
            {
                if (item.kind == Kind::Animation)
                    test.Require(item.name == "Locomotion" && item.motion.states.at(3).name == "Run" &&
                        item.motion.Step(2, 6.f) == 3 && item.motion.Step(2, 4.f) == 2, "lost transitions");
                else
                    test.Require(item.name == "Fast" && item.folder.empty() && std::get<float>(item.fields.at(1).value) == 7.5f &&
                        std::get<bool>(item.fields.at(2).value), "lost moved data asset");
            }
            const auto cooked = Graph::Cook(document->Map());
            test.Require(cooked.classes.empty() && cooked.arguments.size() == 1 && cooked.level.placements.size() == 2,
                "linked classes or preset were not cooked correctly");
            Document game(document->Map());
            game.Start(Mode::Play);
            game.Scripts().Run();
            auto& world = game.World();
            const auto movement = [&](Id id) {
                const auto* partData = Graph::Movement(world.Read(world.Find(id)));
                test.Require(partData && partData->grounded, "missing character movement in play");
                return partData->speed;
            };
            test.Require(movement(cooked.level.placements.at(0).id) == 5.f &&
                movement(cooked.level.placements.at(1).id) == 7.5f, "data preset leaked across actors");
            game.Stop();

            // Exercise the real viewport and separate window on a grounded child
            // with an offset camera and a speed that differs from the editor default.
            Select({cooked.level.placements.at(1).id});
            ExercisePlay();
            std::cout << "Creation, independent class graphs, data overrides, animation preview and restart passed\n";
            return;
        }
        test.Click(Action::ShowLevels);
        test.Enter(Action::NewLevel, "Proving ground");
        test.Click(Action::ShowAssets);
        test.Enter(Action::NewFolder, "People");
        test.Click(Action::BrowseFolder);
        test.Context(test.Find(Action::BrowseFolder));
        test.Frame({}, {{Input::Key, 0, 0, VK_ESCAPE}});
        test.Require(!menu.Open() && !typing && browser.location.empty(), "cancel root context menu");
        const auto place = test.Find(Action::BrowseFolder, 1);
        {
            App::Window window(L"Content Browser check", 1440, 900, false);
            const auto handle = static_cast<HWND>(window.Handle());
            PostMessageW(handle, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(place.x, place.y));
            test.Require(window.Poll(), "native right-click input");
            this->Input({true, false, false, 0, {}, Render::Pixel{float(place.x), float(place.y)}, window.Events()});
            test.Draw();
        }
        test.Require(menu.Open() && browser.location == "People", "right-click ignored the target folder");
        test.Screenshot("Add");
        test.Type("visual", false);
        test.Require(menu.Open() && menu.items.size() == 6, "base picker");
        test.Screenshot("Bases");
        test.Tap({menu.area.x + 98, menu.area.y + 72 + 2 * 42 + 17});
        test.Require(!menu.Open() && created.kind == Kind::Character, "mouse base selection");
        test.Require(Editing(Action::NameAsset), "character name prompt");
        test.Type("Courier.obj");
        test.Require(Editing(Action::NameAsset) && classes.library.Entries().empty(),
            "an invalid class name left the creation prompt or wrote a file");
        test.Type("Courier");
        const auto hero = classes.active;
        test.Require(hero && graphOpen && classes.library.At(hero).base == Kind::Character &&
            classes.library.At(hero).folder == "People" && graph.source.variables.size() == 1, "scripted Character");
        test.Screenshot("Character");
        test.Click(Action::GraphDeclare, Id(Graph::Pin::Bool));
        const auto falling = graph.source.variables.rbegin()->first;
        test.Enter(Action::GraphName, "IsFalling", falling);
        test.Click(Action::Save);
        const auto saved = classes.library.Script(hero);
        test.Require(!document->Dirty() && saved.find("IsFalling") != saved.npos, "saved Boolean missing");
        test.Click(Action::GraphCompile);
        test.Require(graph.compiled && notice.starts_with("Compile succeeded") && notice.find("Courier") != notice.npos
            && graph.lastCompile.find("2 variables") != graph.lastCompile.npos, "missing explicit compile confirmation");
        const auto firstReport = graph.lastCompile;
        test.Click(Action::GraphCompile);
        test.Require(graph.lastCompile != firstReport && !document->Dirty() && classes.library.Script(hero) == saved,
            "repeat compile changed the class or gave no feedback");
        test.Screenshot("CompileSuccess");
        test.Click(Action::GraphDeleteVariable, falling);
        test.Require(graph.lastCompile.empty() && document->Dirty(), "stale compile feedback");
        test.Click(Action::Save);
        const auto before = graph.source.Encode();
        const auto blank = Point{viewRect.x + 14, viewRect.y + 28};
        test.Context(blank);
        const auto literal = std::ranges::find_if(graph.palette, [](const auto& entry) {
            return entry.action.op == Graph::Op::Literal;
        });
        test.Require(literal != graph.palette.end(), "no literal node");
        const auto title = literal->title;
        test.Type(title, false);
        test.Require(!menu.Open() && document->Dirty() && graph.source.Encode() != before, "insert node at context point");
        test.Click(Action::Undo);
        test.Require(graph.source.Encode() == before && !document->Dirty(), "graph edit undo");
        const auto set = std::ranges::find_if(graph.source.nodes, [](const auto& pair) {
            return pair.second.action.op == Graph::Op::Write && pair.second.action.pin == Graph::Pin::Bool;
        });
        test.Require(set != graph.source.nodes.end(), "missing highlight setter");
        const auto setter = set->first;
        const Port sourcePin{setter, Socket::Input};
        test.Click(Action::GraphPort, PortId(sourcePin));
        test.Click(Action::GraphCompile);
        test.Require(!graph.compiled && graph.problem == setter && graph.selection.contains(setter) &&
            notice.starts_with("Compile failed"), "compile did not find the disconnected node");
        test.Screenshot("CompileFailure");
        test.Click(Action::GraphLocate, setter);
        test.Click(Action::Undo);
        test.Require(graph.compiled && graph.lastCompile.empty(), "repair left a stale compile error");
        test.Click(Action::GraphFrame);
        test.Drag(test.Find(Action::GraphPort, PortId(sourcePin)), blank);
        test.Require(menu.Open() && menu.originPin && !menu.items.empty() &&
            std::ranges::all_of(menu.items, [&](const auto& option) {
                return option.action == Action::GraphAdd && graph.Compatible(sourcePin, graph.palette.at(option.value).action);
            }), "incompatible menu after pin drag");
        test.Frame({}, {{Input::Key, 0, 0, VK_RETURN}});
        test.Require(graph.selection.size() == 1 && graph.source.nodes.at(setter).input == *graph.selection.begin(),
            "auto-connected node");
        test.Click(Action::Undo);
        test.Require(graph.source.Encode() == before && !document->Dirty(), "pin drop undo");
        test.Click(Action::ClassBack);
        test.Require(!classes.active && !graphOpen && document->Map().level.placements.empty(), "class leaked into the level");
        test.Click(Action::PickVisual, hero);
        test.Tap(test.Find(Action::PickVisual, hero), true);
        test.Require(graphOpen && classes.active == hero && graph.source.Encode() == before, "double-click reopen");
        test.Click(Action::ClassBack);
        test.Context(test.Find(Action::PickVisual, hero));
        test.Choose(Action::DeriveClass);
        test.Type("Scout");
        const auto child = classes.active;
        test.Require(child && hero != child && classes.library.At(child).parent == hero && graphOpen &&
            graph.source.Encode() == before, "derived class");
        test.Enter(Action::GraphValue, "6.25", graph.source.variables.begin()->first);
        test.Require(document->Dirty() && graph.source.Encode() != before, "edit a child's graph");
        test.Click(Action::Undo);
        test.Require(graph.source.Encode() == before && !document->Dirty(), "child undo lost the inherited graph");
        test.Click(Action::Redo);
        test.Click(Action::GraphCompile);
        test.Click(Action::Save);
        test.Require(graph.compiled && !document->Dirty() && classes.library.Script(hero) == before &&
            classes.library.Script(child) == graph.source.Encode() && !classes.library.At(child).script.empty(),
            "saving a child graph changed the parent");
        test.Click(Action::ClassBack);
        test.Drag(test.Find(Action::PickVisual, hero), viewRect.Center());
        test.Require(document->Map().level.placements.size() == 1, "drag class onto level");
        test.Click(Action::PickVisual, child);
        test.Click(Action::PlaceClass, child);
        test.Require(document->Map().level.placements.size() == 2 && document->Selected().size() == 1, "place second actor");
        test.Click(Action::AddAsset);
        test.Require(menu.Open(), "Add button did not open a menu");
        test.Type("data asset", false);
        test.Type("courier");
        test.Require(Editing(Action::NameAsset) && created.library.Entries().empty(),
            "a Data Asset shadowed a class in the same folder");
        test.Type("Movement");
        const auto movement = definition.id;
        test.Require(movement && created.library.At(movement).folder == "People", "create Data Asset");
        test.Enter(Action::FieldValue, "7.5", 1);
        test.Click(Action::AddField, 0);
        test.Type("Use sprint");
        test.Click(Action::FieldValue, 2);
        test.Click(Action::DefinitionUndo);
        test.Require(!std::get<bool>(created.library.At(movement).fields.at(2).value), "data undo");
        test.Click(Action::DefinitionRedo);
        test.Screenshot("Data");
        test.Click(Action::ApplyRecord);
        test.Require(document->Map().arguments.size() == 1, "apply data to selected actor");
        test.Click(Action::DefinitionBack);
        test.Click(Action::Undo);
        test.Require(document->Map().arguments.empty() && document->Map().level.placements.size() == 2, "data undo crossed documents");
        test.Click(Action::Redo);
        test.Require(inspector.variables.size() == 1, "class variables missing in Details");
        test.Click(Action::GraphReset, inspector.variables.begin()->first);
        test.Require(document->Map().arguments.empty(), "reset graph override in Details");
        test.Enter(Action::GraphArg, "7.5", inspector.variables.begin()->first);
        test.Require(document->Map().arguments.size() == 1, "edit graph override in Details");
        test.Click(Action::Save);
        test.Enter(Action::MoveCreated, "Fast");
        test.Require(created.library.At(movement).name == "Fast" && created.library.At(movement).folder.empty(), "move to root");
        test.Click(Action::BrowseFolder, 1);
        test.Context({shelf.w / 2, shelf.y + shelf.h - 10});
        test.Choose(Action::CreateAsset, Id(Kind::Animation));
        test.Type("Locomotion");
        const auto anim = definition.id;
        test.Require(anim && definition.current == 1, "open animation");
        test.Context(definition.area.Center());
        test.Require(std::ranges::none_of(menu.items, [](const auto& option) { return option.action == Action::GraphAdd; }),
            "Actor nodes leaked into the motion graph");
        test.Frame({}, {{Input::Key, 0, 0, VK_ESCAPE}});
        test.Click(Action::AddState);
        test.Type("Run");
        test.Drag(test.Find(Action::StatePort, 2), test.Find(Action::StateNode, 3));
        test.Require(created.library.At(anim).motion.links.size() == 3, "drag transition");
        test.Enter(Action::LinkSpeed, "5", 2);
        test.Enter(Action::StateSpeed, "6");
        test.Click(Action::StateStep);
        test.Require(definition.current == 2, "first step skipped Walk");
        test.Click(Action::StateStep);
        test.Require(definition.current == 3, "preview did not reach Run");
        test.Click(Action::StateFrame);
        test.Screenshot("Animation");
        const auto start = test.Find(Action::StateNode, 3);
        const auto original = created.library.At(anim);
        test.Drag(start, {start.x + 47, start.y - 26});
        test.Require(created.library.At(anim) != original, "move a state");
        test.Click(Action::DefinitionUndo);
        test.Require(created.library.At(anim) == original, "undo state movement");
        test.Click(Action::DefinitionBack);
        test.Click(Action::BrowseFolder);
        test.Screenshot("Browser");
        test.Enter(Action::BrowseFilter, "type:character");
        test.Require(BrowserItems().size() == 2, "base type filter");
        test.Click(Action::PickVisual, child);
        test.Click(Action::DeleteCreated);
        test.Click(Action::ConfirmCreated);
        test.Require(classes.library.Entries().contains(child) && document->Map().classes.size() == 2,
            "removed a class in use");
        test.Enter(Action::MoveCreated, "People/Courier");
        test.Require(Editing(Action::MoveCreated) && classes.library.At(child).name == "Scout", "duplicate rename");
        test.Key(VK_ESCAPE);
        test.Click(Action::BrowseFolder);
        test.Click(Action::PickRecord, anim);
        test.Tap(test.Find(Action::PickRecord, anim), true);
        test.Require(definition.id == anim && created.library.At(anim) == original, "animation graph reopen");
        test.Click(Action::DefinitionBack);
        Draw(1040, 660, 1);
        test.Screenshot("Compact");
        Draw(1728, 1080, 1.5f);
        test.Screenshot("HighDPI");
    }
}
