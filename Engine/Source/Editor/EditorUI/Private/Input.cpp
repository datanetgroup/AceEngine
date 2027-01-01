#include "Workspace.h"

#include <AssetTools/Cook.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace Ace::Edit
{
    namespace
    {
        std::map<Id, Scene::Transform> Pivots(std::span<const Render::Item> models, const Selection& selection)
        {
            std::map<Id, Scene::Transform> result;
            for (const auto& model : models)
                if (selection.contains(model.id))
                    result.try_emplace(model.id, model.pivot.value_or(model.transform));
            return result;
        }
    }

    Button Workspace::Hit(Point point) const
    {
        for (auto it = buttons.rbegin(); it != buttons.rend(); ++it)
            if (it->host == pointerHost && it->rect.Has(point))
                return *it;
        return {};
    }

    void Workspace::Click(Button button)
    {
        if (browser.doubleClick && !Playing() && browser.available && !savedError &&
            ((button.action == Action::PickVisual && created.visual == button.value)
            || (button.action == Action::PickRecord && created.record == button.value)))
        {
            Execute(Action::EditCreated);
            return;
        }
        const bool asset = button.action == Action::BrowseAsset || button.action == Action::BrowseMesh;
        if (asset && browser.doubleClick && browser.selected == button.value &&
            !Playing() && browser.available && !savedError)
        {
            Execute(Action::OpenAsset);
            return;
        }
        if (button.action == Action::Inspect)
        {
            if (selectedAsset == button.value)
                Execute(Action::Place, button.value);
            else
                selectedAsset = button.value;
            return;
        }
        Execute(button.action, button.value);
    }

    void Workspace::Release(Point point)
    {
        if (!pressed)
            return;
        const auto button = *pressed;
        pressed.reset();
        if (graphOpen && button.action >= Action::GraphTab)
        {
            GraphRelease(button, point);
            return;
        }
        if (button.host != pointerHost)
            return;
        if (surfaceEditor.doc && (button.action == Action::MatNode || button.action == Action::MatPort ||
            button.action == Action::MatPan))
        {
            MaterialRelease(button, point);
            return;
        }
        if (definition.id && (button.action == Action::StateNode || button.action == Action::StatePan ||
            button.action == Action::StatePort))
        {
            StateRelease(button, point);
            return;
        }
        if (button.action == Action::ColorChannel)
        {
            SetChannel(button, point);
            return;
        }
        if (button.action == Action::Select && std::abs(point.x - down.x) + std::abs(point.y - down.y) > 6)
        {
            DropActor(button.value, Hit(point));
            return;
        }
        if (button.tab != Pane::None)
        {
            if (std::abs(point.x - down.x) + std::abs(point.y - down.y) > 6)
                DockDrop(button.tab, point);
            else
                layout.Show(button.tab);
            return;
        }
        auto drop = point;
        if (button.PlacesActor() && !Playing() && Destination(drop) == Dock::Main)
        {
            if (const auto index = CameraAt(drop))
            {
                PlaceAsset(button.value, *index, drop);
                return;
            }
        }
        if (button.rect.Has(point))
            Click(button);
    }

    void Workspace::LeaveField()
    {
        if (!typing)
            return;
        // Commands, new files and asset operations require an explicit Enter.
        const auto action = typing->action;
        if (action == Action::Search || (action >= Action::NewLevel && action <= Action::SaveLevelAs)
            || action == Action::NameAsset || action == Action::MoveCreated
            || action == Action::MatNew || action == Action::MatRename
            || (action >= Action::NewClass && action <= Action::ChildClass)
            || (action >= Action::NewFolder && action <= Action::StoreSearch))
            typing.reset();
        else
            Commit();
    }

    void Workspace::KeyInput(const App::Event& key, std::vector<App::Event>& navigation)
    {
        const auto code = key.value;
        if (shortcutCapture)
        {
            CaptureShortcut(key);
            return;
        }
        if (typing)
        {
            if (code == 27 && key.input == App::Input::Key)
                typing.reset();
            else if (code == 13)
            {
                const auto field = *typing;
                try { Commit(); }
                catch (const std::invalid_argument&)
                {
                    // A rejected name should be editable without reopening the creation menu.
                    if (field.action == Action::NameAsset || field.action == Action::MoveCreated ||
                        field.action == Action::MatNew || field.action == Action::MatRename)
                    {
                        typing = field;
                        replaceText = true;
                    }
                    throw;
                }
            }
            else if (key.control && code == 'A')
                replaceText = true;
            else if (code == 8 || key.input == App::Input::Text)
            {
                if (replaceText)
                    text.clear();
                replaceText = false;
                if (code == 8)
                {
                    if (!text.empty())
                        text.pop_back();
                }
                else if (code >= 32 && code < 127 && text.size() < 96)
                    text.push_back(char(code));
                if (Editing(Action::ActorFilter))
                {
                    actorFilter = text;
                    actorScroll = 0;
                    outlineDirty = true;
                }
                if (Editing(Action::DetailFilter))
                {
                    inspector.filter = text;
                    detailScroll = 0;
                }
                if (Editing(Action::GraphFilter))
                {
                    paletteFilter = text;
                    paletteScroll = 0;
                }
                if (Editing(Action::ActorQuery))
                {
                    placer.filter = text;
                    placer.scroll = 0;
                    placer.selected = 0;
                }
                if (Editing(Action::BrowseFilter))
                {
                    browser.filter = text;
                    browser.scroll = 0;
                }
                if (Editing(Action::AssetQuery))
                {
                    assetView.filter = text;
                    assetView.scroll = 0;
                }
                if (Editing(Action::FilterClasses))
                {
                    classes.filter = text;
                    classes.scroll = 0;
                }
                if (Editing(Action::AssetFilter))
                {
                    assetFilter = text;
                    assetScroll = 0;
                }
                if (Editing(Action::Search))
                {
                    query = text;
                    commandScroll = 0;
                }
            }
            return;
        }
        if (key.input != App::Input::Key)
            return;
        const auto command = key.control ? preferences.Resolve(code, key.shift) : Action::None;
        if (surfaceEditor.doc)
        {
            if (code == VK_ESCAPE || command == Action::ShowAssets || (key.control && code == 'W'))
            {
                pressed.reset();
                Execute(surfaceEditor.closing ? Action::MatCancel : Action::MatBack);
            }
            else if (command == Action::Save)
                Execute(surfaceEditor.closing ? Action::MatSaveBack : Action::MatSave);
            else if (surfaceEditor.closing || pressed)
                return;
            else if (command == Action::Undo)
                Execute(Action::MatUndo);
            else if (command == Action::Redo)
                Execute(Action::MatRedo);
            else if (!key.control && code == 'F')
                Execute(Action::MatFrame);
            else if (code == VK_DELETE)
                Execute(Action::MatDelete);
            return;
        }
        if (definition.id)
        {
            if (code == VK_ESCAPE || command == Action::ShowAssets || (key.control && code == 'W'))
                Execute(Action::DefinitionBack);
            else if (command == Action::Undo)
                Execute(Action::DefinitionUndo);
            else if (command == Action::Redo)
                Execute(Action::DefinitionRedo);
            else if (command == Action::Save)
                Execute(Action::DefinitionSave);
            else if (created.library.At(definition.id).kind == AssetsUI::Kind::StateTree)
            {
                if (code == VK_DELETE)
                    Execute(Action::AIRemoveState);
            }
            else if (definition.node && !key.control && code == 'F')
                Execute(Action::StateFrame);
            else if (definition.node && code == VK_DELETE)
                Execute(Action::RemoveState);
            return;
        }
        if (assetView.id)
        {
            if (code == VK_ESCAPE || command == Action::ShowAssets)
            {
                pressed.reset();
                Execute(Action::ShowAssets);
            }
            else if (command == Action::Undo)
                Execute(Action::AssetUndo);
            else if (command == Action::Redo)
                Execute(Action::AssetRedo);
            else if (command == Action::Save)
                Execute(Action::AssetSave);
            else if (key.control && code == 'W' && !key.shift)
            {
                pressed.reset();
                Execute(Action::CloseAssetTab, assetView.id);
            }
            else if (key.control && code == VK_TAB && browser.tabs.size() > 1)
            {
                pressed.reset();
                const auto& tabs = browser.tabs;
                const auto tab = std::ranges::find(tabs, assetView.id, &AssetTab::id);
                const auto offset = key.shift ? tabs.size() - 1 : 1;
                Execute(Action::SelectAssetTab, tabs[(std::size_t(tab - tabs.begin()) + offset) % tabs.size()].id);
            }
            else if (!key.control && code == 'F')
                Execute(Action::AssetFrame);
            return;
        }
        if (View().Dragging())
        {
            navigation.push_back(key);
            return;
        }
        if (code == 27 && pressed) { pressed.reset(); return; }
        if (code == 27 && classes.closing) { Execute(Action::ClassCancel); return; }
        if (code == 27 && !levels.pending.empty()) { Execute(Action::CancelSwitch); return; }
        if (code == 27 && !graphOpen && inspector.tint) { Execute(Action::CancelColor); return; }
        if (code == 27 && !graphOpen && inspector.mesh) { Execute(Action::ToggleMeshes); return; }
        if (graphOpen && key.control)
        {
            if (!key.shift && code == 'C') { Execute(Action::GraphCopy); return; }
            if (!key.shift && code == 'V') { Execute(Action::GraphPaste); return; }
            if (!key.shift && code == 'A') { Execute(Action::GraphSelectAll); return; }
            if (command == Action::Duplicate) { Execute(Action::GraphCopy); Execute(Action::GraphPaste); return; }
            if (command == Action::ActorFilter) { Execute(Action::GraphFilter); return; }
            if (command == Action::GraphTab) { Execute(Action::Camera, layout.tab); return; }
        }
        if (graphOpen && !key.control)
        {
            if (code == VK_DELETE) { Execute(Action::GraphDelete); return; }
            if (code == VK_F9) { Execute(Action::GraphBreak); return; }
            if (code == VK_F10) { Execute(Action::GraphStep); return; }
            if (code == VK_F11) { Execute(Action::GraphResume); return; }
            if (code == 'F') { Execute(Action::GraphFrame); return; }
            if (code == 27 && !Playing()) { graph.selection.clear(); return; }
        }
        if (key.control)
        {
            if (command != Action::None)
            {
                Execute(command);
                return;
            }
            // Removed chords must not fall through to unmodified viewport commands.
            if (canvasFocus && !key.shift && (code == '0' || (code >= '6' && code <= '9')))
                navigation.push_back(key);
            return;
        }
        // After using a panel, start navigating under the pointer without
        // requiring a click that would replace the current selection.
        const bool viewportKey = (code >= VK_LEFT && code <= VK_DOWN) || code == 'F' || code == 'R' ||
            code == 'W' || code == 'A' || code == 'S' || code == 'D' || code == 'Q' || code == 'E';
        if (viewportKey && !canvasFocus && !pressed && pointerHost == Dock::Main && (!play || play->freeCamera))
            if (const auto index = CameraAt(cursor))
                Activate(*index);
        if (code == VK_F4 && Playing()) Execute(Action::Possess);
        else if (code == VK_F5) Execute(Playing() ? Action::Stop : key.shift ? Action::PlayWindow : Action::Play);
        else if (code == VK_F6) Execute(Action::Simulate);
        else if (code == VK_F7) Execute(Action::Pause);
        else if (code == VK_F8) Execute(Action::Step);
        else if (code == VK_DELETE) Execute(Action::Remove);
        else if (code == VK_TAB) Execute(Action::Camera, 1 - layout.tab);
        else if (code == VK_SPACE && Playing() && canvasFocus) Execute(Action::Use);
        else if (code == 27)
        {
            if (Playing()) Execute(Action::Stop);
            else Select({});
        }
        else if (canvasFocus && (code == VK_OEM_PLUS || code == VK_ADD))
            Execute(Action::FlySpeed);
        else if (canvasFocus && (code == VK_OEM_MINUS || code == VK_SUBTRACT))
            Execute(Action::FlySpeed, 1);
        else if (canvasFocus)
            navigation.push_back(key);
    }

    void Workspace::Wheel(Point point, int amount, std::vector<App::Event>& navigation)
    {
        const int steps = amount > 0 ? -1 : 1;
        if (surfaceEditor.doc)
        {
            const auto& area = surfaceEditor.area;
            if (!surfaceEditor.closing && area.Has(point))
                surfaceEditor.view.Zoom({point.x - area.x, point.y - area.y}, -steps);
            else if (!surfaceEditor.closing && assetView.viewport.Has(point))
                assetView.Zoom(-steps);
            return;
        }
        if (definition.id)
        {
            const auto& area = definition.area;
            const auto kind = created.library.At(definition.id).kind;
            if (kind == AssetsUI::Kind::StateTree || kind == AssetsUI::Kind::Query)
            {
                auto& offset = area.Has(point) ? definition.listScroll : definition.scroll;
                offset = std::max(0, offset + steps * (area.Has(point) ? 1 : 32));
            }
            else if (area.Has(point) && definition.node)
                definition.view.Zoom({point.x - area.x, point.y - area.y}, -steps);
            else
                definition.scroll = std::max(0, definition.scroll + steps);
            return;
        }
        if (assetView.id)
        {
            if (assetView.inspectorArea.Has(point))
                assetView.inspectorOffset = std::max(0, assetView.inspectorOffset + 28 * steps);
            else if (assetView.choices.Has(point))
                assetView.scroll = std::max(0, assetView.scroll + steps);
            else if (assetView.viewport.Has(point))
                assetView.Zoom(-steps);
            return;
        }
        if (graphOpen)
        {
            if (left.Has(point)) paletteScroll = std::max(0, paletteScroll + steps * 2);
            if (right.Has(point)) inspectorScroll = std::max(0, inspectorScroll + steps * 26);
            if (viewRect.Has(point)) ZoomGraph(point, -steps);
            return;
        }
        if (classes.active && left.Has(point))
        {
            classes.treeScroll = std::max(0, classes.treeScroll + steps * 30);
            return;
        }
        switch (PanelAt(point))
        {
        case Pane::Scene: actorScroll = std::max(0, actorScroll + steps * 2); return;
        case Pane::Details: detailScroll = std::max(0, detailScroll + steps * 25); return;
        case Pane::Content: assetScroll = std::max(0, assetScroll + steps * 2); return;
        case Pane::Output: logScroll = std::max(0, logScroll - steps); return;
        case Pane::None: break;
        }
        if (shelf.Has(point) && layout.page == Shelf::Preferences && preferencePage == 2)
            shortcutScroll = std::max(0, shortcutScroll + steps);
        else if (point.y >= 57 && point.y < 89 && levels.tabs.size() > 1 && !classes.active)
            levels.offset = std::max(0, levels.offset + steps);
        else if (shelf.Has(point) && layout.page == Shelf::Levels)
            levels.scroll = std::max(0, levels.scroll + steps);
        else if (shelf.Has(point) && layout.page == Shelf::Browser)
            BrowseWheel(point, steps);
        else if (shelf.Has(point) && layout.page == Shelf::Actors)
            placer.scroll = std::max(0, placer.scroll + steps);
        else if (shelf.Has(point) && layout.page == Shelf::Commands)
            commandScroll = std::max(0, commandScroll + steps);
        else if (const auto index = CameraAt(point))
        {
            Activate(*index);
            navigation.push_back({App::Input::Wheel, 0, 0, amount});
        }
    }

    void Workspace::Route(Render::InputFrame input)
    {
        const bool available = input.focused && !pressed && !typing && !shortcutCapture && !View().Dragging();
        // Keep a mouse gesture with the camera it started in, even over
        // the split divider or when the cursor reaches the window edge.
        const bool mouseNavigation = input.Turning() || input.pan;
        if (!available || !mouseNavigation)
            navigating = false;
        else if (!navigating && input.cursor)
            if (const auto index = CameraAt(cursor))
            {
                Activate(*index);
                navigating = true;
            }
        auto& port = View();
        auto& v = port.view;
        if (!v.Ready())
            return;
        const bool inside = input.cursor && (navigating || viewAreas[layout.tab].Has(cursor));
        if (!inside)
            input.cursor.reset();
        else
            input.cursor = Render::Pixel{input.cursor->x - float(physical.x), input.cursor->y - float(physical.y)};
        const bool keyboardNavigation = !mouseNavigation && (!play || play->freeCamera);
        input.movementEnabled = input.movementEnabled && available && canvasFocus && (navigating || keyboardNavigation);
        input.look = navigating && input.look;
        input.orbit = navigating && input.orbit;
        input.pan = navigating && input.pan;
        if (classes.active)
        {
            RouteClass(input);
            return;
        }
        if (!port.Dragging())
            startPoses = Pivots(items, document->Selected());
        if (!port.Update(renderer, items, input))
            Select({});
        if (Playing())
        {
            port.options.selected.clear();
            return;
        }
        if (!port.Dragging())
        {
            if (port.options.selected != document->Selected())
                ViewSelection(port.options.selected);
            else if (!startPoses.empty())
            {
                auto moved = Pivots(items, document->Selected());
                std::erase_if(moved, [&](const auto& entry) {
                    const auto& pose = entry.second;
                    const auto& old = startPoses.at(entry.first);
                    return pose.position == old.position && pose.x == old.x && pose.y == old.y && pose.z == old.z;
                });
                if (!moved.empty())
                {
                    document->Move(moved);
                    AfterEdit();
                }
            }
            startPoses.clear();
        }
    }

    void Workspace::Input(Render::InputFrame frame)
    {
        PollWindows(frame);
        HandleInput(frame);
    }

    void Workspace::HandleInput(Render::InputFrame frame)
    {
        try
        {
            PollPlayWindow(frame.seconds);
            const bool primary = pointerHost == Dock::Main;
            const float scale = primary ? dpi : windows[Index(pointerHost)].scale;
            hasPointer = frame.cursor.has_value();
            if (hasPointer)
                cursor = {int(frame.cursor->x / scale), int(frame.cursor->y / scale)};
            else
                cursor = {-1, -1};
            std::vector<App::Event> navigation;
            if (!frame.focused)
            {
                pressed.reset();
                typing.reset();
                shortcutCapture.reset();
                menu = {};
                frame.events = {};
            }
            for (auto event : frame.events)
            {
                const Point point{int(float(event.x) / scale), int(float(event.y) / scale)};
                if (menu.Open())
                {
                    MenuInput(event, point);
                    continue;
                }
                switch (event.input)
                {
                case App::Input::Down:
                    browser.doubleClick = event.value == 2;
                    shortcutCapture.reset();
                    LeaveField();
                    additive = event.control || event.shift;
                    individual = event.shift;
                    toggleSelection = event.control;
                    down = point;
                    if (definition.id)
                    {
                        canvasFocus = false;
                        pressed = Hit(point);
                        if (pressed->action == Action::StateNode)
                        {
                            definition.node = Key(pressed->value);
                            definition.scroll = 0;
                        }
                        break;
                    }
                    if (assetView.id)
                    {
                        canvasFocus = false;
                        pressed = Hit(point);
                        if (pressed->action == Action::MatNode)
                            surfaceEditor.node = Materials::Key(pressed->value);
                        assetView.last = point;
                        break;
                    }
                    canvasFocus = primary && (graphOpen ? viewRect.Has(point) : CameraAt(point).has_value());
                    if (graphOpen)
                        GraphDown(Hit(point));
                    else if (canvasFocus && !Playing() && (!classes.active || defaults))
                    {
                        Activate(*CameraAt(point));
                        event.x -= physical.x;
                        event.y -= physical.y;
                        navigation.push_back(event);
                    }
                    else if (!canvasFocus)
                    {
                        pressed = Hit(point);
                        if (pressed->action == Action::Inspect || pressed->action == Action::BrowseMesh)
                            StartPlacement(pressed->value, pressed->action == Action::BrowseMesh);
                        if (pressed->action == Action::PickActor)
                            StartActorPlace(pressed->value);
                        if (pressed->action == Action::PickClass || pressed->action == Action::PickVisual)
                            StartClassPlace(pressed->value);
                    }
                    break;
                case App::Input::Up:
                    if (assetView.id && pressed && pressed->action == Action::AssetViewport)
                    {
                        assetView.Drag(point);
                        pressed.reset();
                    }
                    else if (pressed)
                        Release(point);
                    else if (canvasFocus && !Playing() && !graphOpen && (!classes.active || defaults))
                    {
                        event.x -= physical.x;
                        event.y -= physical.y;
                        navigation.push_back(event);
                    }
                    break;
                case App::Input::Cancel:
                    pressed.reset();
                    navigation.push_back(event);
                    break;
                case App::Input::Right:
                    if (surfaceEditor.doc && !surfaceEditor.closing && primary && surfaceEditor.area.Has(point) && !pressed)
                    {
                        LeaveField();
                        ShowMaterialMenu(point, !surfaceEditor.doc->Master());
                        break;
                    }
                    if (assetView.id || (definition.id && !primary) || RightClick(point))
                        break;
                    canvasFocus = primary && viewRect.Has(point);
                    if (canvasFocus && !graphOpen)
                        if (const auto index = CameraAt(point))
                        {
                            Activate(*index);
                            event.x -= physical.x;
                            event.y -= physical.y;
                            navigation.push_back(event);
                        }
                    break;
                case App::Input::Wheel: Wheel(point, event.value, navigation); break;
                case App::Input::Key:
                case App::Input::Text: KeyInput(event, navigation); break;
                }
            }
            if (primary && pressed && hasPointer)
            {
                if (assetView.id && pressed->action == Action::AssetViewport)
                    assetView.Drag(cursor);
                if (pressed->action == Action::LeftEdge) layout.left = std::clamp(cursor.x, 180, width / 3);
                if (pressed->action == Action::RightEdge) layout.right = std::clamp(width - cursor.x, 180, width / 3);
                if (pressed->action == Action::BottomEdge) layout.shelf = std::clamp(height - cursor.y - 26, 150, height / 2);
            }
            if (pressed && pressed->action == Action::ColorChannel && hasPointer && pressed->host == pointerHost)
                SetChannel(*pressed, cursor);
            frame.events = navigation;
            if (!primary)
                frame = {false, false, false, frame.seconds, {}, {}, {}};
            if (play && !play->window && play->controlled && !graphOpen && canvasFocus && !typing && !pressed)
                ControlActor(frame);
            if (play && !play->window && !play->freeCamera)
            {
                frame.look = frame.orbit = frame.pan = false;
                frame.events = {};
            }
            if (!graphOpen && !assetView.id && !definition.id && !menu.Open())
                Route(frame);
            else
                navigating = false;
            if (Playing())
            {
                if (!document->Scripts().Paused())
                {
                    document->Tick(std::clamp(frame.seconds, 0.f, .08f), play->controlled);
                    if (document->Scripts().Busy())
                        DebugGraph(false);
                }
                FollowActor();
                Refresh();
            }
            if (pendingRevision && !savedError && !Playing() && layout.autosave && document->Dirty() && Clock::now() >= autoAt)
            {
                pendingRevision = 0;
                document->Autosave(classes.active ? classes.recovery : recoveryPath);
                if (!classes.active)
                    hasRecovery = true;
            }
        }
        catch (const std::exception& error)
        {
            if (layout.page == Shelf::Preferences)
            {
                preferenceStatus = error.what();
                conflict = true;
            }
            pressed.reset();
            View().Cancel(items);
            dirtyItems = true;
            Refresh();
            Log(error.what());
        }
    }

    void Workspace::Close()
    {
        if (classes.active)
        {
            if (document->Dirty() && layout.autosave)
                document->Autosave(classes.recovery);
            LeaveClass();
        }
        StopPlay();
        WriteRecovery();
        SaveSession();
    }

    void Workspace::SaveSession()
    {
        if (!savedError)
            levels.files.Remember(levels.active);
        RememberWindows();
        layout.Save(configPath, views);
    }
}
