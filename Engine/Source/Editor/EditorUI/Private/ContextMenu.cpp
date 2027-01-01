#include "Workspace.h"
#include "PanelStyle.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace Ace::Edit
{
    using namespace Style;
    namespace
    {
        constexpr int Header = 72, Row = 42, Footer = 30;
        Rect MenuRow(Rect area, int index)
        {
            return {area.x + 8, area.y + Header + index * Row, area.w - 16, Row};
        }
    }

    void Workspace::ShowCreateMenu(Point point, bool bases, bool selection)
    {
        using AssetsUI::Kind;
        menu = {};
        menu.origin = point;
        menu.title = bases ? "Choose a base class" : "Content/" + browser.location;
        auto& choices = menu.items;
        if (selection && (created.visual || created.record))
        {
            choices.push_back({Action::EditCreated, 0, "Edit", "Open this asset in its editor", Icon::Settings});
            if (created.visual)
            {
                choices.push_back({Action::DeriveClass, 0, "Create child class", "Inherit this class and its graph", Icon::Link});
                choices.push_back({Action::PlaceClass, created.visual, "Place in level", "Add an instance at the view pivot", Icon::Cube});
            }
            else if (created.library.At(created.record).kind == Kind::StateTree && !document->Selected().empty())
                choices.push_back({Action::AIAssign, created.record, "Assign to selection", "Drive the selected pawns in play", Icon::Group});
            choices.push_back({Action::MoveCreated, 0, "Move / rename", "Keep this asset's identity", Icon::Move});
            choices.push_back({Action::DeleteCreated, 0, "Delete...", "Confirm in the asset details", Icon::Close});
        }
        else if (selection && browser.selected)
        {
            choices.push_back({Action::OpenAsset, 0, "Inspect", "Open this mesh or texture", Icon::Eye});
            choices.push_back({Action::MoveAsset, 0, "Move / rename", "Keep references to this asset", Icon::Move});
            choices.push_back({Action::ReimportAsset, 0, "Reimport", "Select replacement artwork", Icon::Reset});
            choices.push_back({Action::DeleteAsset, 0, "Delete...", "Check references and confirm", Icon::Close});
        }
        if (!bases)
            choices.push_back({Action::ChooseBase, 0, "Visual Class", "Choose Actor, Pawn, Character or another base", Icon::Boxes});
        for (const auto& type : AssetsUI::Types)
        {
            if (type.placeable != bases)
                continue;
            const auto icon = type.kind == Kind::Blackboard ? Icon::List : type.kind == Kind::StateTree ? Icon::Group :
                type.kind == Kind::Query ? Icon::Focus : type.kind == Kind::Animation ? Icon::Link : type.kind == Kind::Data ? Icon::List :
                type.kind == Kind::Camera ? Icon::Camera : type.kind == Kind::Character ? Icon::Group : Icon::Cube;
            choices.push_back({Action::CreateAsset, Id(type.kind), type.name, type.description, icon});
        }
        if (!bases)
        {
            choices.push_back({Action::NewFolder, 0, "Folder", "Organize assets in a new folder", Icon::Folder});
            choices.push_back({Action::NewTexture, 0, "Solid texture", "Create a single-color texture", Icon::Grid});
            choices.push_back({Action::ImportAsset, 0, "Import...", "Choose a glTF, OBJ, PNG or TGA file", Icon::Plus});
        }
        UpdateMenu();
    }

    void Workspace::ShowGraphMenu(Point point, std::optional<Port> from)
    {
        menu = {};
        menu.origin = point;
        menu.originPin = from;
        menu.title = from ? "Add and connect a node" : "Add a node";
        const auto hit = Hit(point);
        if (!from && hit.action == Action::GraphNode)
        {
            if (!graph.selection.contains(Key(hit.value)))
                graph.selection = {Key(hit.value)};
            menu.items.push_back({Action::GraphBreak, 0, "Toggle breakpoint", "Pause here during play", Icon::Pause});
            menu.items.push_back({Action::GraphCopy, 0, "Copy", "Copy selected nodes", Icon::Boxes});
            menu.items.push_back({Action::GraphDelete, 0, "Delete", "Remove selected nodes and their links", Icon::Close});
        }
        if (!from && graph.asset != graph.ruleAsset)
            for (std::size_t i = 0; i < macros.size(); ++i)
                menu.items.push_back({Action::GraphInsertMacro, i, macros[i], "Project macro", Icon::Group});
        for (std::size_t i = 0; i < graph.palette.size(); ++i)
        {
            const auto& choice = graph.palette[i];
            if (from ? graph.Compatible(*from, choice.action) : graph.Allows(choice.action))
                menu.items.push_back({Action::GraphAdd, i, choice.title, choice.group, Icon::Plus});
        }
        UpdateMenu();
    }

    bool Workspace::RightClick(Point point)
    {
        if (pointerHost != Dock::Main || pressed || Playing() || assetView.id)
            return false;
        if (definition.id)
        {
            if (definition.area.Has(point) && created.library.At(definition.id).kind == AssetsUI::Kind::StateTree)
            {
                const auto hit = Hit(point);
                if (hit.action == Action::AIPickState)
                {
                    LeaveField();
                    AIAction(Action::AIPickState, hit.value);
                    menu = {};
                    menu.origin = point;
                    menu.title = "State Tree";
                    menu.items.push_back({Action::AIAddState, 0, "Add child", "Create a nested state", Icon::Plus});
                    menu.items.push_back({Action::AIAddLink, 0, "Add transition", "Choose a destination state", Icon::Link});
                    menu.items.push_back({Action::AIName, 0, "Rename state", "Keep incoming transitions", Icon::Settings});
                    UpdateMenu();
                }
            }
            else if (definition.area.Has(point) && created.library.At(definition.id).kind == AssetsUI::Kind::Animation)
            {
                LeaveField();
                menu = {};
                menu.origin = point;
                menu.title = "Animation Graph";
                menu.items.push_back({Action::AddState, 0, "Add state", "Insert a motion state here", Icon::Plus});
                menu.items.push_back({Action::StateFrame, 0, "Frame all", "Fit the graph in the editor", Icon::Focus});
                UpdateMenu();
            }
            return true;
        }
        if (graphOpen)
        {
            if (viewRect.Has(point) && CanEditGraph())
            {
                LeaveField();
                ShowGraphMenu(point);
            }
            return true;
        }
        if (classes.active || savedError || !browser.available || layout.collapsed ||
            !shelf.Has(point) || point.y < shelf.y + 43 ||
            (layout.page != Shelf::Browser && layout.page != Shelf::Content))
            return false;
        LeaveField();
        const auto hit = Hit(point);
        bool selection = false;
        if (layout.page == Shelf::Content || classes.browsing)
            Browse(Action::ShowAssets, 0);
        if (hit.action == Action::BrowseFolder)
            Browse(hit.action, hit.value);
        else if (hit.action == Action::PickVisual || hit.action == Action::PickRecord || hit.action == Action::PickClass)
        {
            PickCreated(hit.action != Action::PickRecord, hit.value);
            selection = true;
        }
        else if (hit.action == Action::BrowseMesh || hit.action == Action::BrowseAsset)
        {
            InspectAsset(hit.value);
            selection = true;
        }
        ShowCreateMenu(point, false, selection);
        return true;
    }

    void Workspace::UpdateMenu()
    {
        menu.visible.clear();
        for (std::size_t i = 0; i < menu.items.size(); ++i)
        {
            const auto& entry = menu.items[i];
            if (Match(entry.title + " " + entry.description, menu.filter))
                menu.visible.push_back(i);
        }
        menu.selected = menu.scroll = 0;
        menu.rows = std::clamp(int(menu.items.size()), 1, 10);
        constexpr int w = 344;
        const int h = Header + menu.rows * Row + Footer;
        menu.area = {std::clamp(menu.origin.x, 6, width - w - 6),
            std::clamp(menu.origin.y, 6, height - h - 6), w, h};
        canvasFocus = false;
    }

    void Workspace::InvokeMenu(std::size_t index)
    {
        const auto item = menu.items.at(menu.visible.at(index));
        const auto point = menu.origin;
        const auto from = menu.originPin;
        menu = {};
        if (item.action == Action::ChooseBase)
            ShowCreateMenu(point, true);
        else if (item.action == Action::GraphAdd || item.action == Action::GraphInsertMacro)
        {
            if (!CanEditGraph())
                return;
            const auto revision = document->Revision();
            AddPaletteItem(item.action, item.value, point, from);
            if (document->Revision() != revision)
                AfterEdit();
        }
        else
        {
            down = point;
            Execute(item.action, item.value);
        }
    }

    void Workspace::MenuInput(const App::Event& event, Point point)
    {
        using App::Input;
        const int count = int(menu.visible.size());
        if (event.input == Input::Right || pointerHost != Dock::Main)
            menu = {};
        else if (event.input == Input::Down)
        {
            if (!menu.area.Has(point))
                menu = {};
            else
                for (int i = 0; i < menu.rows && i + menu.scroll < count; ++i)
                    if (MenuRow(menu.area, i).Has(point))
                    {
                        InvokeMenu(std::size_t(i + menu.scroll));
                        return;
                    }
        }
        else if (event.input == Input::Wheel)
        {
            menu.scroll = std::clamp(menu.scroll + (event.value < 0 ? 2 : -2), 0, std::max(0, count - menu.rows));
            menu.selected = menu.scroll;
        }
        else if (event.input == Input::Text && event.value >= 32 && event.value < 127 && menu.filter.size() < 60)
        {
            menu.filter.push_back(char(event.value));
            UpdateMenu();
        }
        else if (event.input == Input::Key)
        {
            if (event.value == VK_ESCAPE)
                menu = {};
            else if (event.value == VK_BACK && !menu.filter.empty())
            {
                menu.filter.pop_back();
                UpdateMenu();
            }
            else if (count && event.value == VK_RETURN)
                InvokeMenu(std::size_t(menu.selected));
            else if (count && (event.value == VK_DOWN || event.value == VK_UP))
            {
                menu.selected = (menu.selected + count + (event.value == VK_DOWN ? 1 : -1)) % count;
                menu.scroll = std::clamp(menu.scroll, menu.selected - menu.rows + 1, menu.selected);
            }
        }
    }

    void Workspace::DrawMenu(Canvas& c)
    {
        if (!menu.Open())
            return;
        auto& rect = menu.area;
        rect.x = std::clamp(rect.x, 6, width - rect.w - 6);
        rect.y = std::clamp(rect.y, 6, height - rect.h - 6);
        c.Fill(rect, Top);
        c.Stroke(rect.Inset(1), Edge);
        c.Text({rect.x + 14, rect.y + 3, rect.w - 28, 29}, menu.title, Text, 14, true);
        c.Fill({rect.x + 10, rect.y + 34, rect.w - 20, 30}, Deep, 4);
        c.Mark(Icon::Search, {rect.x + 14, rect.y + 34, 24, 30}, Mint);
        c.Text({rect.x + 44, rect.y + 34, rect.w - 62, 30},
            menu.filter.empty() ? "Type to search..." : menu.filter + "|", menu.filter.empty() ? Dim : Text, 13);
        const int count = int(menu.visible.size());
        if (!count)
            c.Text(MenuRow(rect, 0), "No matching actions", Subtle, 13, false, Align::Center);
        for (int i = 0; i < menu.rows && menu.scroll + i < count; ++i)
        {
            const auto& item = menu.items.at(menu.visible[std::size_t(menu.scroll + i)]);
            const auto row = MenuRow(rect, i);
            const bool focus = menu.scroll + i == menu.selected;
            if (row.Has(cursor) || focus)
                c.Fill(row, row.Has(cursor) ? Active : Tile, 5);
            c.Mark(item.icon, {row.x + 4, row.y, 26, row.h}, item.icon == Icon::Close ? Red : Mint);
            c.Text({row.x + 37, row.y + 1, row.w - 53, 21}, item.title, Text, 13, true);
            c.Text({row.x + 37, row.y + 20, row.w - 44, 19}, item.description, Subtle, 11);
            if (item.action == Action::ChooseBase)
                c.Mark(Icon::Right, {row.x + row.w - 24, row.y + 1, 20, 20}, Mint);
        }
        Scrollbar(c, {rect.x, rect.y + Header, rect.w, menu.rows * Row}, menu.scroll, menu.rows, count);
        Rule(c, rect.x + 8, rect.y + rect.h - Footer + 3, rect.w - 16);
        c.Text({rect.x + 14, rect.y + rect.h - 26, rect.w - 28, 24}, "Up / Down    Select      Enter    Choose      Esc    Close", Dim, 11);
    }
}
