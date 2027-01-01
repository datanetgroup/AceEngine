#include <GraphEditor/Board.h>
#include <TestSupport/Checks.h>

namespace
{
    struct Trigger
    {
        bool enabled{};
        void Emit(bool) {}
    };
}

void RunBoardTests()
{
    using namespace Ace;
    using namespace Ace::Edit;
    using namespace Ace::Graph;
    using Test::Check;
    using Test::ExpectThrow;

    Reflect::Registry registry;
    Reflect::Schema<Trigger> schema(501, 1, Reflect::Kind::Component, "Trigger", "");
    schema.Add(Reflect::Field{1, "enabled", "", "", "", true, true, true, {}, 0}, &Trigger::enabled);
    schema.Add({3, "emit", "", true, true}, &Trigger::Emit);
    registry.Register(std::move(schema));
    Scene::Map map;
    map.library.emplace(71, Scene::Prefab{71, 1, {{10, 0, Scene::Group::Simulation, {}, registry.Create(501)}}});
    map.prefabNames.emplace(71, "Trigger");
    map.level = {1, {{8, 0, 0, 71, 1, {}, {}}}};
    Document doc(map);
    doc.Select({8});
    Board board;
    board.Open(doc, 8);
    const auto event = board.Add(doc, {Op::Event, Pin::Bool, {0, 10, 501, 3}}, 0, 0);
    const auto write = board.Add(doc, {Op::Write, Pin::Bool, {0, 10, 501, 1}}, 200, 0);
    board.Connect(doc, {write, Socket::In}, {event, Socket::Next});
    Check(!board.compiled && board.problem == write, "Required input missing");
    Check(!board.Compile(doc) && board.lastCompile.starts_with("Compile failed") && board.compileCount == 1
        && board.problem == write, "Explicit failure did not report the broken node");
    board.Connect(doc, {event, Socket::Output}, {write, Socket::Input});
    Check(board.compiled && board.Wired({write, Socket::In}), "Palette wiring");
    Check(board.lastCompile.empty() && board.compileCount == 1, "Edits kept stale feedback");
    Check(board.Compile(doc) && board.lastCompile.starts_with("Compile succeeded"), "Success feedback");
    const auto firstReport = board.lastCompile;
    Check(board.Compile(doc) && board.lastCompile != firstReport && board.compileCount == 3, "Repeated compile feedback");
    const Port input{write, Socket::Input}, execute{event, Socket::Next};
    const Operation boolean{Op::Literal, Pin::Bool, {}, 0, true};
    const Operation integer{Op::Literal, Pin::Int, {}, 0, 1};
    Check(board.Compatible(input, boolean) && !board.Compatible(input, integer) &&
        !board.Compatible(execute, boolean) && board.Compatible(execute, board.source.nodes.at(write).action),
        "Contextual pin suggestions");
    const auto previous = board.source.Encode();
    const auto inserted = board.Add(doc, boolean, 0, 180, input);
    Check(board.source.nodes.at(write).input == inserted && doc.Undo(), "Drop-to-add did not connect");
    board.Sync(doc);
    Check(board.source.Encode() == previous, "Insert and connect must undo together");
    const auto unchanged = doc.Revision();
    ExpectThrow<Error>([&] { board.Add(doc, integer, 0, 180, input); }, "Bad auto-connection");
    Check(unchanged == doc.Revision() && board.source.Encode() == previous, "Invalid insertion changed history");
    board.Break(write);
    board.Disconnect(doc, {event, Socket::Output});
    Check(!board.compiled && board.problem == write && doc.Undo(), "Detach was not undoable");
    board.Sync(doc);
    Check(board.compiled && board.stops.contains({71, write}), "Lost breakpoint on undo");
    const auto number = board.Add(doc, {Op::Literal, Pin::Int, {}, 0, 1}, 0, 90);
    const auto before = doc.Revision();
    ExpectThrow<Error>([&] { board.Connect(doc, {number, Socket::Output}, {write, Socket::Input}); },
        "Connected number to bool");
    Check(before == doc.Revision(), "Bad pin added to history");
    board.Remove(doc);
    board.selection = {event, write};
    board.Copy();
    board.Paste(doc);
    Check(board.selection.size() == 2 && !board.compiled, "Duplicate entry accepted");
    const auto earlier = *board.selection.begin(), later = *board.selection.rbegin();
    Check(board.source.nodes.at(earlier).next == later && board.source.nodes.at(later).input == earlier,
        "Pasted wires point to original nodes");
    board.Move(doc, 10, 20);
    Check(board.source.nodes.at(later).x == 242 && board.source.nodes.at(earlier).y == 68, "Group move");
    board.Remove(doc);
    Check(board.compiled && board.source.nodes.size() == 2, "Remove did not restore graph");
    board.Change(doc, "Declare", [](auto& source) { source.Declare("Cycle", 3); });
    const auto get = board.Add(doc, {Op::Load, Pin::Int, {}, 1}, 100, 140);
    board.selection = {event, write, get};
    const auto macro = Source::Decode(board.Macro().Encode());
    auto other = map;
    other.library.at(71).components.front().id = 20;
    Document destination(other);
    Board receiver;
    receiver.Open(destination, 8);
    receiver.Expand(destination, macro, 80, 120);
    Check(receiver.compiled && receiver.selection.size() == 3
        && receiver.source.nodes.at(2).action.target.component == 20
        && receiver.source.nodes.at(2).input == 1 && receiver.source.nodes.at(1).next == 2,
        "Macro failed to bind to the destination component or lost its wires");
    receiver.selection = {3};
    const auto read = receiver.Macro();
    receiver.Expand(destination, read, 300, 240);
    Check(receiver.source.variables.at(2).name == "Cycle 2" && receiver.source.nodes.at(4).action.symbol == 2
        && std::get<int>(receiver.source.variables.at(2).data.initial) == 3, "Shared a variable by name");
    const auto atInsert = destination.Revision();
    auto broken = macro;
    broken.nodes.at(write).action.target.type = 999;
    ExpectThrow([&] { receiver.Expand(destination, broken, 80, 120); }, "Macro accepted a missing component");
    broken.nodes.at(write).action.target = {8, 20, 501, 1};
    ExpectThrow([&] { receiver.Expand(destination, broken, 80, 120); }, "Macro kept an external actor");
    Check(destination.Revision() == atInsert && destination.Undo() && destination.Undo()
        && destination.Map().scripts.empty() && !destination.Dirty(), "Macro undo left a partial graph");
    board.selection = {write};
    Check(!board.Macro().nodes.at(write).input, "A crossing wire leaked into a macro");
    board.selection = {get};
    board.Remove(doc);
    doc.Argument(8, 1, 12);
    doc.Duplicate();
    const auto copy = *doc.Selected().begin();
    const auto variant = doc.MakePrefab("Variant");
    const auto sibling = doc.Place(variant, {});
    Check(doc.Script(variant).Encode() == doc.Script(71).Encode(), "Lost behavior creating prefab");
    const auto added = doc.AddComponent(variant, 10, registry.Create(501));
    doc.Reparent(variant, added, 0);
    Check(!doc.Editor().Read(doc.Editor().Find(copy)).Part(added).parent, "Reparent ignored");
    ExpectThrow([&] { doc.Reparent(variant, added, added); }, "Component cycle accepted");
    doc.RemoveComponent(variant, added);
    Check(doc.Undo() && doc.Redo(), "Component changes not undoable");
    doc.Start(Mode::Play);
    Check(std::get<int>(doc.Scripts().Get(copy, 1)) == 12 && std::get<int>(doc.Scripts().Get(sibling, 1)) == 3,
        "Lost copied variable or propagated override to fresh placement");
    ExpectThrow([&] { board.Remove(doc); doc.Script(71, {}, "Change"); }, "Recompiled during play");
    doc.Stop();
    doc.Select({copy});
    doc.Remove();
    Check(!doc.Map().arguments.contains({copy, 1}), "Deleted instance kept argument");
    board.Open(doc, 8);
    board.Disconnect(doc, {write, Socket::Input});
    ExpectThrow<Error>([&] { doc.Start(Mode::Play); }, "Invalid graph started");
    Check(doc.State() == Mode::Edit && !doc.PlayActors(), "Compilation failure left play copy");
}
