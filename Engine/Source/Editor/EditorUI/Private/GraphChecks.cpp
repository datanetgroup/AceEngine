#include "Workspace.h"

#include <algorithm>
#include <iostream>

namespace Ace::Edit
{
    void Workspace::InspectGraph()
    {
        for (const auto& item : document->Map().level.placements)
            if (document->Map().scripts.contains(item.prefab))
            {
                Select({item.id});
                break;
            }
        Execute(Action::GraphTab);
        if (!graph.compiled || !project.use)
            return;
        Execute(Action::Play);
        Execute(Action::Use);
        graph.selection = {document->Scripts().Debug().last};
        graph.selection.erase(0);
    }

    void Workspace::ExerciseGraph()
    {
        using App::Event;
        using App::Input;
        const auto check = [&](bool ok, const std::string& reason) {
            if (!ok)
                throw std::runtime_error("Graph UI check failed - " + reason + " / " + notice);
        };
        const auto frame = [&](Point p, std::initializer_list<Event> events) {
            this->Input({true, false, false, .016f, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            Draw(1440, 900, 1);
        };
        const auto find = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing graph UI control " + std::to_string(int(action)));
        };
        const auto drag = [&](Point a, Point b) {
            frame(a, {{Input::Down, a.x, a.y}});
            frame(b, {{Input::Up, b.x, b.y}, {Input::Cancel}});
        };
        const auto click = [&](Action action, Id value = 0) {
            const auto p = find(action, value);
            drag(p, p);
        };
        const auto saved = document->Map().Encode();
        click(Action::GraphTab);
        check(graphOpen && graph.compiled, "open sample");
        const auto defaultsBefore = preferences;
        const auto rebind = [&](Action action, int chord) {
            std::ranges::find(preferences.keys, action, &Shortcut::action)->binding = chord;
        };
        rebind(Action::GraphTab, Preferences::Shift + 'G');
        rebind(Action::ActorFilter, 'J');
        rebind(Action::ShowAssets, 'F');
        preferences.Validate();
        frame({}, {{Input::Key, 0, 0, 'J', false, true}});
        check(Editing(Action::GraphFilter), "remapped search did not focus the palette");
        frame({}, {{Input::Key, 0, 0, 27}, {Input::Key, 0, 0, 'G', true, true}});
        check(!graphOpen, "remapped graph toggle did not return to the camera");
        frame({}, {{Input::Key, 0, 0, 'G', true, true}});
        check(graphOpen, "remapped graph toggle did not reopen the graph");
        frame({}, {{Input::Key, 0, 0, 'F', false, true}});
        check(!graphOpen && layout.page == Shelf::Browser, "graph intercepted a reassigned shortcut");
        preferences = defaultsBefore;
        click(Action::ShowContent);
        click(Action::GraphTab);
        const auto node = [&](Graph::Op op) {
            for (const auto& [id, n] : graph.source.nodes)
                if (n.action.op == op)
                    return id;
            throw std::runtime_error("Expected entry, branch and property read in graph fixture");
        };
        const auto branch = node(Graph::Op::Branch), event = node(Graph::Op::Event), read = node(Graph::Op::Read);
        const auto targetPin = PortId({branch, Socket::Input});
        click(Action::GraphPort, targetPin);
        check(!graph.compiled && graph.problem == branch && document->Dirty(), "bad connection location");
        click(Action::Play);
        check(!Playing() && !document->PlayActors(), "invalid graph entered play");
        drag(find(Action::GraphPort, PortId({read, Socket::Output})), find(Action::GraphPort, targetPin));
        check(!graph.compiled && !graph.source.nodes.at(branch).input, "type mismatch connected");
        drag(find(Action::GraphPort, PortId({event, Socket::Output})), find(Action::GraphPort, targetPin));
        check(graph.compiled && document->Map().Encode() == saved, "wire repair");
        click(Action::Undo);
        click(Action::Undo);
        check(!document->Dirty() && graph.compiled, "pin change undo");
        const auto n = find(Action::GraphNode, branch);
        const auto x = graph.source.nodes.at(branch).x;
        drag(n, {n.x + 14, n.y - 12});
        check(graph.source.nodes.at(branch).x > x, "node move");
        click(Action::Undo);
        click(Action::GraphFilter);
        frame({}, {{Input::Text, 0, 0, 'r'}, {Input::Text, 0, 0, 'e'}, {Input::Text, 0, 0, 'p'},
            {Input::Key, 0, 0, 13}});
        check(paletteFilter == "rep", "palette filter");
        const auto repeat = std::ranges::find_if(graph.palette, [](const auto& item) {
            return item.action.op == Graph::Op::Repeat;
        });
        check(repeat != graph.palette.end(), "repeat palette");
        const auto before = graph.source.nodes.size();
        click(Action::GraphAdd, Id(repeat - graph.palette.begin()));
        check(graph.source.nodes.size() == before + 1, "palette insertion");
        click(Action::Undo);
        click(Action::GraphBreak, read);
        click(Action::Play);
        frame({}, {{Input::Key, 0, 0, ' '}});
        check(Playing() && document->Scripts().Paused() && document->Scripts().Debug().current == read,
            "break on property access");
        const auto ticks = document->Steps();
        click(Action::GraphStep);
        const auto& trace = document->Scripts().Debug();
        const auto& a = graph.source.nodes.at(read).action;
        const auto& world = document->Editor();
        const auto& object = std::get<Reflect::Object>(world.Read(world.Find(graph.actor)).Part(a.target.component).data);
        check(Reflect::Format(trace.watches.at(read)) == Reflect::Format(object.Get(a.target.member))
            && document->Steps() == ticks, "watch disagrees with instance override");
        click(Action::GraphResume);
        check(!document->Scripts().Busy() && trace.fault.empty(), "continue");
        std::cout << "AceGraph UI verified, " << trace.steps << " instructions, actor " << trace.actor
                  << ", watched " << Reflect::Format(trace.watches.at(read)) << '\n';
        click(Action::Stop);
        click(Action::GraphBreak, read);
        graph.Change(*document, "Exercise the event budget", [&](auto& draft) {
            using Graph::Op;
            const auto count = draft.Add({Op::Literal, Graph::Pin::Int, {}, 0, 100}, -200, -180);
            const auto outer = draft.Add({Op::Repeat}, 0, -180);
            const auto inner = draft.Add({Op::Repeat}, 200, -180);
            const auto done = draft.Add({Op::Return}, 400, -180);
            auto& first = draft.nodes.at(event);
            auto& loop = draft.nodes.at(outer);
            loop.input = count;
            loop.next = inner;
            loop.other = first.next;
            first.next = outer;
            auto& nested = draft.nodes.at(inner);
            nested.input = count;
            nested.next = done;
            nested.other = done;
        });
        AfterEdit();
        Draw(1440, 900, 1);
        click(Action::Play);
        click(Action::Use);
        const auto& fault = document->Scripts().Debug();
        check(fault.steps == 4096 && fault.fault.find("Instruction budget") != std::string::npos
            && !document->Scripts().Busy(), "runaway did not stop");
        std::cout << "AceGraph runaway stopped, " << fault.fault << '\n';
        click(Action::Stop);
        click(Action::Undo);
        click(Action::Camera);
        check(!graphOpen && document->Map().Encode() == saved && !document->Dirty(), "editor graph isolation");
    }
}
