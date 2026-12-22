#include "Workspace.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        void Require(bool good, const char* message)
        {
            if (!good)
                throw std::runtime_error(std::string("Outliner check failed - ") + message);
        }
    }

    void Workspace::ExerciseOutliner()
    {
        using App::Event;
        using App::Input;
        const auto initial = document->Revision();
        const auto asset = selectedAsset;
        const auto original = document->Map().Encode();
        const auto find = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing Outliner control " + std::to_string(int(action)) + "/" + std::to_string(value));
        };
        const auto render = [&] { Draw(1440, 900, 1); };
        const auto gesture = [&](Point a, Point b, bool control = false, bool shift = false) {
            const std::array events{Event{Input::Down, a.x, a.y, 0, shift, control}, Event{Input::Up, b.x, b.y},
                Event{Input::Cancel}};
            this->Input({true, false, false, 0, {}, Render::Pixel{float(b.x), float(b.y)}, events});
            render();
        };
        const auto click = [&](Action action, Id value = 0, bool control = false, bool shift = false) {
            const auto p = find(action, value);
            gesture(p, p, control, shift);
        };
        const auto enter = [&](Action action, const std::string& value) {
            click(action);
            Require(Editing(action), "field was not active");
            std::vector<Event> events{{Input::Key, 0, 0, 8}};
            for (char c : value)
                events.push_back({Input::Text, 0, 0, c});
            events.push_back({Input::Key, 0, 0, 13});
            this->Input({true, false, false, 0, {}, {}, events});
            render();
        };

        const auto create = [&](int i) {
            const auto id = document->Place(501, Scene::Transform::Local({float(i * 2), 5, 0}));
            document->Rename("TreeTest " + std::to_string(i));
            return id;
        };
        const auto a = create(1), b = create(2), base = create(3);
        AfterEdit();
        render();
        enter(Action::ActorFilter, "type:mesh name:treetest");
        Require(outlineRows.size() == 3, "filtered list");
        click(Action::Select, a);
        click(Action::Select, b, true);
        enter(Action::GroupName, "Pair");
        enter(Action::FolderName, "Props/Test");
        Require(document->Map().Info(b).group == "Pair" && document->Map().Info(a).folder == "Props/Test"
            && outlineRows.size() == 5, "folder or group not applied");
        click(Action::Select, base);
        click(Action::Select, b);
        Require(document->Selected() == Selection{a, b}, "group click did not select both actors");
        const auto grouped = document->Map().Encode();
        gesture(find(Action::Select, a), find(Action::Select, base));
        Require(document->Map().At(a).parent == base && document->Map().At(b).parent == base
            && document->Editor().Global(document->Editor().Find(a)).position.x == 2, "group drag changed pose");
        const auto attached = document->Revision();
        gesture(find(Action::Select, base), find(Action::Select, a));
        Require(document->Revision() == attached && document->Selected() == Selection{a, b}, "failed cycle changed history");
        click(Action::Undo);
        Require(document->Map().Encode() == grouped, "group drop was not one transaction");
        click(Action::Select, a, false, true);
        Require(document->Selected() == Selection{a}, "individual selection inside group");
        click(Action::ToggleLock, a);
        click(Action::ToggleHidden, b);
        Require(document->Selected().empty()
            && std::ranges::any_of(items, [&](const auto& item) { return item.id == a && !item.selectable; })
            && std::ranges::any_of(items, [&](const auto& item) { return item.id == b && item.hidden; }),
            "outliner state missing from edit view");
        enter(Action::ActorFilter, "state:hidden name:TreeTest");
        Require(outlineRows.size() == 3 && outlineRows.back().actor == b, "state filter lost its folder");
        click(Action::ToggleHidden, b);
        Execute(Action::UnlockAll);
        enter(Action::ActorFilter, "");
        while (document->Revision() != initial && document->CanUndo())
            document->Undo();
        Require(document->Revision() == initial && document->Map().Encode() == original, "scene did not undo");
        selectedAsset = asset;
        AfterEdit();
        render();
        std::cout << "Outliner filters, selection, grouping, folder, parent drag, cycle refusal and hide/lock passed\n";
    }
}
