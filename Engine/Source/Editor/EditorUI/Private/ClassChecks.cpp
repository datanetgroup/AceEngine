#include "Workspace.h"
#include <GraphRuntime/ActorEvents.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const std::string& reason)
        {
            if (!good)
                throw std::runtime_error("Visual class check failed - " + reason);
        }

        void VerifyBeacon(const Scene::Map& scene)
        {
            const auto resolved = scene.Bake();
            Require(scene.classes.size() == 1 && resolved.actors.size() == 1, "class link lost");
            const auto& actor = resolved.actors.front();
            const auto& part = std::get<Scene::Mesh>(actor.Part(1).data);
            Require(part.asset == 502 && part.color == 0xffbb60 && actor.components.size() == 2
                && actor.components[1].parent == 1 && actor.components[1].local.position.y == .9f,
                "parent mesh, child tint or component offset lost");
        }
    }

    void Workspace::ExerciseClasses(bool reopened)
    {
        using App::Event;
        using App::Input;
        const auto draw = [&] { Draw(1440, 900, 1); };
        const auto click = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                {
                    const auto p = button.rect.Center();
                    const std::array events{Event{Input::Down, p.x, p.y}, Event{Input::Up, p.x, p.y}, Event{Input::Cancel}};
                    this->Input({true, false, false, 0, {}, Render::Pixel{float(p.x), float(p.y)}, events});
                    draw();
                    return;
                }
            throw std::runtime_error("Missing visual class control " + std::to_string(int(action)) +
                "/" + std::to_string(value) + " after " + notice);
        };
        const auto enter = [&](Action action, const std::string& value, Id field = 0) {
            click(action, field);
            Require(Editing(action, field), "text field not active");
            std::vector<Event> events{{Input::Key, 0, 0, 8}};
            for (char ch : value)
                events.push_back({Input::Text, 0, 0, ch});
            events.push_back({Input::Key, 0, 0, 13});
            this->Input({true, false, false, 0, {}, {}, events});
            draw();
        };
        const auto open = [&](const std::string& name) {
            const auto pos = std::ranges::find(levels.names, name);
            Require(pos != levels.names.end(), "missing " + name);
            click(Action::OpenLevel, std::size_t(pos - levels.names.begin()));
        };
        const auto provider = std::ranges::find_if(project.actors, [](const auto& entry) {
            return entry.name == "Lantern beacon";
        });
        const bool lantern = provider != project.actors.end() && project.standalone && project.use;
        const bool supportsInput = classes.actorEvents && project.standalone && project.use;
        draw();
        click(Action::ShowLevels);
        if (reopened)
        {
            const auto count = 2u + (lantern ? 2u : 0u) + (supportsInput ? 2u : 0u);
            Require(!savedError && levels.active == "South" && classes.library.Entries().size() == count,
                "restart lost the class library or startup map " + notice);
            VerifyBeacon(document->Map());
            VerifyBeacon(ReadScene(levels.files.File("North")));
            const auto data = StartupData();
            Require(Scene::Map::Decode(data, registry).classes.empty(), "class links leaked into cooked scene");
            AssetTools::Publish(folder / "Expected.acescene", Assets::Bytes(data.begin(), data.end()));
            if (supportsInput)
            {
                const auto switches = ReadScene(levels.files.File("Switch room"));
                Require(switches.classes.size() == 1 && switches.scripts.size() == 1
                    && switches.level.placements.size() == 2, "lost built-in class interaction on restart");
                Require(switches.scripts.begin()->second.starts_with("AceGraph 2 "),
                    "the child lost its typed function and event on restart");
                ScanMacros();
                Require(macros.size() == 1 && macros.front() == "Light response", "missing macro after restart");
                const auto compiled = Graph::Cook(switches).Encode();
                AssetTools::Publish(folder / "Switches.acescene", Assets::Bytes(compiled.begin(), compiled.end()));
            }
            if (lantern)
            {
                const auto signals = ReadScene(levels.files.File("Signal room"));
                Require(signals.classes.size() == 1 && signals.scripts.size() == 1
                    && signals.level.placements.size() == 2, "lost scripted class instances on restart");
                const auto compiled = Graph::Cook(signals).Encode();
                AssetTools::Publish(folder / "Signals.acescene", Assets::Bytes(compiled.begin(), compiled.end()));
            }
            open("North");
            VerifyBeacon(document->Map());
            std::cout << "Visual classes, component offsets, two levels, inherited mesh and child tint passed\n";
            return;
        }

        enter(Action::NewLevel, "South");
        click(Action::ShowAssets);
        click(Action::ShowClasses);
        enter(Action::NewClass, "Beacon");
        const auto parent = classes.active;
        Require(parent && defaults && !document->Dirty(), "new class " + notice);
        click(Action::SelectPart, 1);
        click(Action::ClassPart, 1);
        Require(inspector.component > 1, "add child mesh " + notice);
        enter(Action::ClassOffset, "0.9", 1);
        click(Action::PickColor, 3);
        enter(Action::HexColor, "#4DCFB0");
        click(Action::AcceptColor);
        click(Action::Focus);
        View().view.Zoom(-3.5f);
        draw();
        target.CaptureBmp(folder / "VisualClass.bmp");
        click(Action::GraphTab);
        Require(graphOpen, "class graph did not open");
        click(Action::Camera);
        click(Action::ClassBack);
        Require(classes.closing && classes.active, "closed a dirty class without asking");
        click(Action::ClassCancel);
        Require(!classes.closing && document->Dirty(), "cancel lost the class edit");
        click(Action::Save);
        Require(!document->Dirty(), "save class " + notice);
        const auto frame = [&](Point p, std::initializer_list<Event> events) {
            this->Input({true, false, false, .016f, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            draw();
        };
        click(Action::SelectPart, 1);
        Require(inspector.component == 1 && View().options.selected == Selection{1}, "class gizmo selection");
        const auto& camera = View().view;
        const auto end = camera.Project({50.f * camera.MetersPerPixel({}), 0, 0}).value();
        const Point handle{physical.x + int(std::round(end.x)), physical.y + int(std::round(end.y))};
        const Point moved{handle.x + 82, handle.y};
        frame(handle, {{Input::Down, handle.x, handle.y}});
        frame(moved, {});
        std::vector<Render::Item> previewItems;
        PreviewChildren(previewItems);
        Require(View().Dragging() && !document->Dirty() && previewItems.size() == 2 &&
            previewItems[1].transform.position.x > 0, "descendant missing from class drag preview");
        frame(moved, {{Input::Key, 0, 0, 27}});
        Require(!View().Dragging() && !document->Dirty(), "class drag cancel");
        frame(handle, {{Input::Down, handle.x, handle.y}});
        frame(moved, {{Input::Up, moved.x, moved.y}, {Input::Cancel}});
        const auto& editWorld = document->Editor();
        Require(document->Dirty() && editWorld.Global(editWorld.Find(1), 2).position.x > 0,
            "class component transform was lost");
        click(Action::Undo);
        Require(!document->Dirty(), "class gizmo generated multiple transactions");
        click(Action::ClassBack);
        Require(!classes.active && !document->Dirty() && document->Editor().Size() == 0, "class preview leaked into level");
        enter(Action::ChildClass, "Brass beacon");
        const auto child = classes.active;
        Require(child && child != parent && !defaults, "new child " + notice);
        click(Action::PickColor, 1);
        enter(Action::HexColor, "#FFBB60");
        click(Action::AcceptColor);
        Require(fields[1].overridden, "child override missing");
        click(Action::ClassBack);
        click(Action::SaveClassAndBack);
        const auto card = std::ranges::find_if(buttons, [child](const auto& entry) {
            return entry.action == Action::PickClass && entry.value == child;
        });
        Require(card != buttons.end(), "missing class card");
        const auto sourceCard = card->rect.Center();
        const auto targetPoint = viewRect.Center();
        const auto dragCard = [&] {
            frame(sourceCard, {{Input::Down, sourceCard.x, sourceCard.y}});
            frame(targetPoint, {});
        };
        dragCard();
        Require(PlacementCursor() && !document->Dirty() && placement.visualClass == child
            && placement.offsets.size() == 1, "class card preview");
        frame(targetPoint, {{Input::Key, 0, 0, 27}, {Input::Up, targetPoint.x, targetPoint.y}});
        Require(!document->Dirty() && document->Map().classes.empty(), "cancelled class drag added a link");
        dragCard();
        frame(targetPoint, {{Input::Up, targetPoint.x, targetPoint.y}, {Input::Cancel}});
        Require(document->Map().classes.size() == 1 && document->Map().classes.begin()->second == child,
            "class card drag did not create an instance");
        click(Action::Undo);
        Require(!document->Dirty() && document->Map().classes.empty(), "class placement undo left an orphan");
        click(Action::PlaceClass);
        click(Action::Save);
        click(Action::ShowLevels);
        click(Action::StartupLevel);
        enter(Action::CopyLevel, "North");
        open("North");
        click(Action::ShowAssets);
        click(Action::ShowClasses);
        click(Action::PickClass, parent);
        click(Action::OpenClass);
        click(Action::PickMesh);
        click(Action::SelectMesh, 502);
        click(Action::AssignMesh);
        Require(document->Dirty(), "parent mesh picker " + notice);
        click(Action::Save);
        click(Action::ClassBack);
        Require(!classes.active && !document->Dirty(), "class update dirtied a level " + notice);
        VerifyBeacon(document->Map());
        VerifyBeacon(levels.inactive.at("South").doc->Map());
        const auto model = [](unsigned tint) { return Render::Item{1, 502, {}, {tint}}; };
        const auto base = gallery.Expand(std::array{model(0xffffff)});
        const auto tinted = gallery.Expand(std::array{model(0xffbb60)});
        Require(!base.empty() && base.size() == tinted.size() && base.front().material.tint != tinted.front().material.tint,
            "model expansion ignored the inherited tint");
        click(Action::PickClass, child);
        click(Action::OpenClass);
        click(Action::Reset, 1);
        Require(!fields[1].overridden, "child reset did not reveal parent");
        click(Action::Undo);
        Require(fields[1].overridden && !document->Dirty(), "class undo failed");
        click(Action::ClassBack);
        Draw(1040, 660, 1.5f);
        draw();
        Select({document->Map().level.placements.front().id});
        Execute(Action::Focus);
        draw();
        target.CaptureBmp(folder / "ClassBrowser.bmp");
        if (supportsInput)
        {
            using A = Graph::ActorEvents;
            enter(Action::NewClass, "Switch");
            click(Action::SelectPart, 1);
            click(Action::ClassInteraction);
            Require(graphOpen && graph.compiled && graph.source.nodes.size() == 2, "starter graph " + notice);
            target.CaptureBmp(folder / "Interaction.bmp");
            click(Action::Undo);
            Require(document->Map().scripts.empty() && document->Map().library.at(1).components.size() == 1,
                "interaction undo left a graph or a component");
            click(Action::Redo);
            const auto partId = graph.source.nodes.at(1).action.target.component;
            graph.Change(*document, "Wire actor events", [&](auto& source) {
                for (const auto event : {A::Construct, A::Begin, A::Timer})
                {
                    const int y = int(source.nodes.size()) * 72;
                    const auto from = source.Add({Graph::Op::Event, Graph::Pin::None,
                        {0, partId, A::Type, event}}, 0, y);
                    const auto to = source.Add({Graph::Op::Call, Graph::Pin::None,
                        {0, partId, A::Type, A::Toggle}}, 268, y);
                    source.nodes.at(from).next = to;
                }
            });
            AfterEdit();
            draw();
            click(Action::Camera);
            const auto unchanged = document->Map().Encode();
            for (int pass = 0; pass < 2; ++pass)
            {
                click(Action::ClassRebuild);
                Require(classes.constructed && classes.previewError.empty() && unchanged == document->Map().Encode()
                    && items.front().material.tint == 0xffbb60 && items.front().material.unlit,
                    "construction preview should run exactly once and keep defaults " + classes.previewError);
            }
            click(Action::Save);
            click(Action::ClassBack);
            enter(Action::ChildClass, "Amber switch");
            click(Action::ClassBack);
            click(Action::ShowLevels);
            enter(Action::NewLevel, "Switch room");
            click(Action::ShowAssets);
            click(Action::ShowClasses);
            click(Action::PlaceClass);
            const auto first = *document->Selected().begin();
            document->Move({{first, Scene::Transform::Local({-1.1f, .55f, 0})}});
            document->Set(partId, A::Color, 0x4abbee);
            AfterEdit();
            click(Action::PlaceClass);
            const auto second = *document->Selected().begin();
            document->Move({{second, Scene::Transform::Local({1.1f, .55f, 0})}});
            AfterEdit();
            Select({first});
            click(Action::Save);
            const auto clean = document->Map().Encode();
            document->Set(partId, A::Interval, 50);
            AfterEdit();
            const auto localId = document->Map().At(first).prefab;
            Execute(Action::GraphTab);
            graph.stops.insert({localId, 2});
            Execute(Action::Play);
            const auto tint = [&](Id id) {
                return Graph::Highlight(document->World().Read(document->World().Find(id)));
            };
            Require(!tint(first) && !tint(second), "Begin play should toggle off the construction highlight");
            Execute(Action::Use);
            Require(document->Scripts().Paused() && document->Scripts().Debug().actor == first,
                "activation missed the selected instance");
            draw();
            click(Action::GraphInstance, second);
            const auto* otherTrace = document->Scripts().Debug(second);
            Require(graph.actor == second && otherTrace && otherTrace->actor == second && !otherTrace->current
                && document->Scripts().Debug().actor == first, "switching instances changed the paused instruction");
            click(Action::GraphInstance, first);
            Execute(Action::GraphResume);
            Require(tint(first) == 0x4abbee && !tint(second), "actor input ignored the instance override");
            const auto highlighted = [&] {
                const auto field = std::ranges::find_if(fields, [&](const Detail& row) {
                    return row.component == partId && row.field.id == A::Highlighted;
                });
                return field != fields.end() && std::get<bool>(field->value);
            };
            Require(highlighted(), "Details showed saved data instead of live state");
            draw();
            target.CaptureBmp(folder / "LiveGraph.bmp");
            click(Action::Camera);
            View().view.Zoom(-1.5f);
            draw();
            target.CaptureBmp(folder / "LiveDetails.bmp");
            click(Action::GraphInstance, second);
            Require(document->Selected() == Selection{second} && !highlighted(), "Outliner did not inspect the second actor");
            click(Action::GraphInstance, first);
            Require(highlighted(), "switching instances lost live values");
            Execute(Action::Pause);
            document->Tick(.1f);
            Require(tint(first).has_value(), "paused timer fired");
            Execute(Action::Step);
            Require(!tint(first) && !tint(second), "single-step missed the 50 ms timer");
            Execute(Action::GraphInstance, second);
            Execute(Action::Stop);
            Require(document->Selected() == Selection{first} && !highlighted(), "stop lost the original edit selection");
            Execute(Action::Undo);
            Require(!document->Dirty() && document->Map().Encode() == clean, "timer or play state persisted");
            Execute(Action::Camera);
            draw();
            std::cout << "Built-in interaction, repeat construction, begin play, selected input and paused timer passed\n";

            // Override the child's activation flow through the same palette and
            // wiring operations as the editor. Its parent keeps the simple graph.
            const auto derived = document->Map().classes.at(localId);
            const auto baseClass = classes.library.At(derived).parent;
            const auto originalGraph = classes.library.Script(baseClass);
            Execute(Action::OpenClass, derived);
            draw();
            click(Action::GraphTab);
            const auto fromPalette = [&](Graph::Op op, int x, int y, Key symbol = 0) {
                const auto entry = std::ranges::find_if(graph.palette, [&](const Graph::Choice& choice) {
                    return choice.action.op == op && choice.action.pin == Graph::Pin::Bool && choice.action.symbol == symbol;
                });
                Require(entry != graph.palette.end(), "missing typed palette choice");
                const auto action = entry->action;
                const auto key = graph.Add(*document, action, x, y);
                AfterEdit();
                draw();
                return key;
            };
            const auto function = fromPalette(Graph::Op::Function, 0, 0);
            enter(Action::GraphNote, "Update switch", function);
            const auto handler = fromPalette(Graph::Op::CustomEvent, 0, 144);
            enter(Action::GraphNote, "Change light", handler);
            const auto run = fromPalette(Graph::Op::Invoke, 268, -144, function);
            const auto emit = fromPalette(Graph::Op::Emit, 268, 0, handler);
            graph.Change(*document, "Arrange switch graph", [](auto& source) {
                source.nodes.at(1).y = -144;
                source.nodes.at(2).y = 144;
                for (Key key = 3; key <= 8; ++key)
                {
                    source.nodes.at(key).x += 560;
                    source.nodes.at(key).y -= 288;
                }
            });
            const auto wire = [&](Key from, Key to) {
                graph.Connect(*document, {from, Socket::Next}, {to, Socket::In});
                graph.Connect(*document, {from, Socket::Output}, {to, Socket::Input});
            };
            wire(1, run);
            wire(function, emit);
            wire(handler, 2);
            Require(graph.compiled && graph.Label(document->Map(), run) == "Run Update switch"
                && graph.Label(document->Map(), emit) == "Emit Change light", "custom graph " + graph.message);
            graph.selection = {function};
            graph.Remove(*document);
            Require(!graph.compiled && graph.problem == run, "missing function diagnostic did not point at call");
            Execute(Action::Undo);
            Require(graph.compiled, "undo failed to restore the call");
            Execute(Action::GraphFrame);
            draw();
            target.CaptureBmp(folder / "GraphCalls.bmp");
            graph.selection = {function, emit, handler, 2};
            draw();
            enter(Action::GraphSaveMacro, "Light response");
            Require(macros.size() == 1 && macros.front() == "Light response", "failed to save a macro " + notice);
            click(Action::Save);
            click(Action::ClassBack);
            Require(classes.library.Script(baseClass) == originalGraph && !document->Dirty(),
                "child graph changed parent or dirtied the level");
            Execute(Action::OpenClass, baseClass);
            draw();
            click(Action::GraphTab);
            click(Action::GraphInsertMacro);
            Require(graph.compiled && graph.selection.size() == 4 && document->Dirty(), "insert macro " + graph.message);
            const auto& copied = graph.source.nodes.at(*graph.selection.rbegin());
            Require(copied.action.op == Graph::Op::Emit && graph.selection.contains(copied.action.symbol)
                && graph.source.nodes.at(copied.action.symbol).action.op == Graph::Op::CustomEvent,
                "macro call escaped the copied block");
            click(Action::Undo);
            Require(graph.compiled && !document->Dirty() && document->Script(1).Encode() == originalGraph,
                "macro undo changed the original class");
            click(Action::ClassBack);
            std::cout << "Project macro saved, inserted in a different class and undone in one step\n";
            Execute(Action::GraphTab);
            draw();
            Require(!CanEditGraph() && std::ranges::none_of(buttons, [](const auto& button) {
                return button.action == Action::GraphAdd || button.action == Action::GraphInsertMacro
                    || button.action == Action::GraphPort || button.action == Action::GraphDeclare;
            }), "linked graph offered local structural edits");
            click(Action::OpenClass, derived);
            Require(classes.active == derived && graphOpen && CanEditGraph(), "class graph shortcut");
            click(Action::ClassBack);
            Execute(Action::GraphTab);
            graph.stops.insert({localId, emit});
            draw();
            click(Action::PlayWindow);
            Require(play && play->window && graphOpen, "separate play lost the live graph");
            click(Action::Possess);
            const std::array useKey{Event{Input::Key, 0, 0, 32}};
            PlayWindowInput({true, false, false, 0, {}, {}, useKey});
            Require(document->Scripts().Paused() && document->Scripts().Debug().stack == std::vector<Key>{run},
                "function breakpoint lost its call stack");
            draw();
            target.CaptureBmp(folder / "PlayStack.bmp");
            click(Action::GraphLocate, run);
            Require(graph.selection == std::set<Key>{run} && viewRect.Has(NodePosition(run))
                && document->Scripts().Paused() && document->Scripts().Debug().current == emit,
                "locating a caller changed execution");
            Execute(Action::GraphResume);
            Require(tint(first) == 0x4abbee && !tint(second) && !document->Scripts().Busy(),
                "typed event did not reach its own actor");
            Execute(Action::GraphInstance, second);
            PlayWindowInput({true, false, false, 0, {}, {}, useKey});
            Require(!tint(first) && !tint(second) && graph.actor == second && play->controlled.actor == first,
                "changing inspection redirected the controlled actor's input");
            Execute(Action::Possess);
            PlayWindowInput({true, false, false, 0, {}, {}, useKey});
            Require(document->Scripts().Paused() && document->Scripts().Debug().actor == second,
                "ejection did not restore inspected actor input");
            Execute(Action::Stop);
            Execute(Action::Camera);
            draw();
            std::cout << "Typed child function, call repair, custom event and instance stack passed\n";

            // Wire two local variants through their per-placement target. The
            // receiver's ID must never become part of the sender's graph.
            const auto prior = document->Revision();
            const auto original = document->Map().Encode();
            const auto variant = [&](Id id) {
                Select({id});
                Execute(Action::NewPrefab);
                Execute(Action::GraphTab);
                Execute(Action::GraphSelectAll);
                Execute(Action::GraphDelete);
            };
            variant(second);
            const auto receive = fromPalette(Graph::Op::Receive, 0, 0);
            enter(Action::GraphLiteral, "Power", receive);
            const auto lamp = fromPalette(Graph::Op::Write, 264, 0);
            wire(receive, lamp);
            Require(graph.compiled, "receiver " + graph.message);
            variant(first);
            const auto activate = fromPalette(Graph::Op::Event, 0, 0);
            const auto indicator = fromPalette(Graph::Op::Write, 260, 0);
            const auto send = fromPalette(Graph::Op::Send, 520, 0);
            enter(Action::GraphLiteral, "Power", send);
            wire(activate, indicator);
            graph.Connect(*document, {indicator, Socket::Next}, {send, Socket::In});
            graph.Connect(*document, {activate, Socket::Output}, {send, Socket::Input});
            Require(graph.compiled, "sender " + graph.message);
            Execute(Action::Camera);
            layout.Show(Pane::Scene);
            draw();
            enter(Action::DetailFilter, "Target ID");
            const auto point = [&](Action action, Id value) {
                for (const auto& button : buttons)
                    if (button.action == action && button.value == value && button.rect.h > 0)
                        return button.rect.Center();
                throw std::runtime_error("Missing actor link control " + std::to_string(int(action)));
            };
            const auto drag = point(Action::Select, second);
            const auto drop = point(Action::SetTarget, 0);
            frame(drag, {{Input::Down, drag.x, drag.y}});
            frame(drop, {{Input::Up, drop.x, drop.y}, {Input::Cancel}});
            Require(document->Selected() == Selection{first} && document->Map().At(first).target == second,
                "Outliner drop did not link the targeted actor " + notice);
            enter(Action::SetTarget, "0", second);
            Require(!document->Map().At(first).target, "clearing an existing target failed");
            click(Action::Undo);
            Require(document->Map().At(first).target == second, "undo failed to restore target");
            enter(Action::DetailFilter, "");
            Snapshot(folder / "Power.acescene");
            Execute(Action::Play);
            Execute(Action::Use);
            Require(tint(first) && tint(second) && document->Scripts().Debug().actor == second,
                "Power did not reach the linked instance");
            Execute(Action::Use);
            Require(!tint(first) && !tint(second), "false payload lost");
            Execute(Action::Stop);
            while (document->Revision() != prior && document->Undo()) {}
            AfterEdit();
            Require(document->Map().Encode() == original && !document->Dirty(), "interface test changed the saved level");
            draw();
            std::cout << "Outliner target and typed Power interface between two actors passed\n";
        }
        if (!lantern)
            return;

        // The installed Blank project provides the signal component outside
        // the engine. Copy its self-bound graph, derive a child and exercise
        // two placements independently before cooking the saved level.
        click(Action::ShowLevels);
        open(project.level);
        const auto& actors = document->Map().level.placements;
        const auto owner = std::ranges::find(actors, provider->prefab, &Scene::Placement::prefab);
        Require(owner != actors.end(), "missing plugin signal");
        Select({owner->id});
        click(Action::ShowAssets);
        click(Action::ShowClasses);
        enter(Action::ClassFromActor, "Signal");
        click(Action::GraphTab);
        Require(graphOpen && graph.compiled && !graph.source.nodes.empty(), "class lost the original graph");
        graph.Change(*document, "Label event", [](auto& source) { source.nodes.at(1).note = "Activate beacon"; });
        AfterEdit();
        draw();
        click(Action::Save);
        click(Action::ClassBack);
        enter(Action::ChildClass, "Night signal");
        click(Action::GraphTab);
        Require(graphOpen && graph.compiled && graph.source.nodes.at(1).note == "Activate beacon",
            "child did not inherit the edited graph");
        graph.Change(*document, "Child event", [](auto& source) { source.nodes.at(1).note = "Night override"; });
        AfterEdit();
        draw();
        click(Action::Save);
        Require(!classes.library.At(classes.active).script.empty(), "missing child override");
        click(Action::Camera);
        click(Action::ClassInheritGraph);
        click(Action::Undo);
        Require(document->Script(1).nodes.at(1).note == "Night override", "graph reset undo lost override");
        click(Action::Redo);
        click(Action::Save);
        Require(classes.library.At(classes.active).script.empty()
            && document->Script(1).nodes.at(1).note == "Activate beacon", "graph still overridden after reset");
        click(Action::ClassBack);
        click(Action::ShowLevels);
        enter(Action::NewLevel, "Signal room");
        click(Action::ShowAssets);
        click(Action::ShowClasses);
        click(Action::PlaceClass);
        const auto a = *document->Selected().begin();
        document->Move({{a, Scene::Transform::Local({-1.3f, 0, 0})}});
        document->Set(1, 11, 53.f);
        AfterEdit();
        click(Action::PlaceClass);
        const auto b = *document->Selected().begin();
        document->Move({{b, Scene::Transform::Local({1.3f, 0, 0})}});
        AfterEdit();
        Select({a});
        click(Action::Save);
        const auto beforePlay = document->Map().Encode();
        const auto local = document->Map().At(a).prefab;
        Execute(Action::GraphTab);
        draw();
        click(Action::OpenClass, document->Map().classes.at(local));
        Require(classes.active && classes.library.At(classes.active).name == "Night signal", "graph opened wrong class");
        click(Action::ClassBack);
        Execute(Action::GraphTab);
        graph.stops.insert({local, 6});
        for (int cycle = 0; cycle < 10; ++cycle)
        {
            Execute(Action::Play);
            Execute(Action::Use);
            auto& scripts = document->Scripts();
            Require(scripts.Size() == 2 && scripts.Paused() && scripts.Debug().actor == a
                && scripts.Debug().current == 6, "breakpoint failed on selected class instance");
            Execute(Action::GraphResume);
            Require(!scripts.Busy() && std::get<float>(scripts.Get(a, 1)) == 53.f
                && std::get<float>(scripts.Get(b, 1)) == 0.f, "instance state crossed class placements");
            Execute(Action::Stop);
            Require(!document->PlayActors() && !document->Dirty() && beforePlay == document->Map().Encode(),
                "play state leaked into the class level");
        }
        std::cout << "Inherited class graph, two isolated instances, breakpoint and 10 play cycles passed\n";
    }
}
