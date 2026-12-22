#include "Workspace.h"

#include <World/Fields.h>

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
                throw std::runtime_error(std::string("Details check failed - ") + message);
        }
    }

    void Workspace::ExerciseDetails()
    {
        using App::Event;
        using App::Input;
        const auto initial = document->Revision();
        const auto asset = selectedAsset;
        const auto original = document->Map().Encode();
        const auto render = [&] { Draw(1440, 900, 1); };
        const auto find = [&](Action action, Id value = 0) {
            for (const auto& button : buttons)
                if (button.action == action && button.value == value && button.rect.h > 0)
                    return button.rect.Center();
            throw std::runtime_error("Missing Details control " + std::to_string(int(action)) + "/" + std::to_string(value));
        };
        const auto click = [&](Action action, Id value = 0) {
            const auto p = find(action, value);
            const std::array events{Event{Input::Down, p.x, p.y}, Event{Input::Up, p.x, p.y}, Event{Input::Cancel}};
            this->Input({true, false, false, 0, {}, Render::Pixel{float(p.x), float(p.y)}, events});
            render();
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

        const auto one = document->Place(501, Scene::Transform::Local({1, 2, 0}));
        document->Set(1, Scene::MeshTint, 0x997755);
        const auto two = document->Place(501, Scene::Transform::Local({3, 2, 0}));
        Select({one, two});
        AfterEdit();
        render();
        Require(fields.size() == 2 && fields[1].mixed, "wrong shared mesh fields");
        click(Action::Category);
        Require(std::ranges::none_of(buttons, [](const auto& entry) { return entry.action == Action::PickMesh; }),
            "collapsed category still accepts edits");
        click(Action::Category);
        enter(Action::DetailFilter, "tint");
        Require(std::ranges::none_of(buttons, [](const auto& entry) { return entry.action == Action::PickMesh; }),
            "field search did not hide unrelated controls");
        const auto before = document->Revision();
        click(Action::PickColor, 1);
        click(Action::Swatch, 0x58dec5);
        click(Action::ColorChannel);
        Require(inspector.rgb != 0x58dec5 && (inspector.rgb & 0xffff) == 0xdec5, "color channel isolation");
        click(Action::CancelColor);
        Require(before == document->Revision(), "cancelled color created an undo step");
        click(Action::PickColor, 1);
        enter(Action::HexColor, "#12aBcD");
        Require(inspector.rgb == 0x12abcd && document->Revision() == before, "hex input committed prematurely");
        click(Action::AcceptColor);
        Require(!fields[1].mixed && std::get<int>(fields[1].value) == 0x12abcd, "color did not apply to both actors");
        click(Action::Undo);
        Require(document->Revision() == before && fields[1].mixed, "multi-edit undo");
        click(Action::Reset, 1);
        Require(!fields[1].mixed && !fields[1].overridden && std::get<int>(fields[1].value) == 0xffffff,
            "reset did not restore the mesh default");
        enter(Action::DetailFilter, "appearance");
        click(Action::PickMesh);
        click(Action::SelectMesh, 502);
        click(Action::AssignMesh);
        Require(!fields[0].mixed && std::get<Reflect::AssetRef>(fields[0].value).id == 502 && fields[0].overridden,
            "asset picker assignment");
        click(Action::FindMesh);
        Require(inspector.meshes && !inspector.mesh && inspector.asset == 502 && meshThumbnails.contains(502),
            "referenced mesh missing from Content");
        click(Action::ToggleMeshes);
        click(Action::Reset);
        Require(!fields[0].overridden && std::get<Reflect::AssetRef>(fields[0].value).id == 501,
            "mesh reset did not restore reference");
        enter(Action::DetailFilter, "");
        Select({one});
        render();
        click(Action::Parts);
        click(Action::SelectPart, 1);
        Require(defaults && inspector.component == 1, "wrong component or instance scope");
        const auto add = std::ranges::find(buttons, Action::AddPart, &Button::action);
        if (add != buttons.end())
        {
            click(Action::AddPart, add->value);
            const auto& components = document->Map().library.at(501).components;
            Require(components.size() == 2 && components.back().parent == 1, "new component did not attach");
            click(Action::RootPart);
            Require(!document->Map().library.at(501).components.back().parent, "detach");
            click(Action::AttachPart, 1);
            click(Action::RemovePart);
            Require(document->Map().library.at(501).components.size() == 1, "remove component");
        }
        click(Action::Parts);
        while (document->Revision() != initial && document->CanUndo())
            document->Undo();
        Require(document->Revision() == initial && document->Map().Encode() == original, "scene did not undo");
        defaults = false;
        selectedAsset = asset;
        inspector = {};
        AfterEdit();
        render();
        std::cout << "Details search, mixed colors, mesh binding, reset and component controls passed\n";
    }
}
