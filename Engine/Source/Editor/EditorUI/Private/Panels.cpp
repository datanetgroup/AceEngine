#include "Workspace.h"
#include "PanelStyle.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace Ace::Edit
{
    using namespace Style;

    void Workspace::Arrange(int w, int h, float scale)
    {
        const auto factor = std::min({scale, float(w) / 1040, float(h) / 660});
        if (!canvas || dpi != factor || w != canvasWidth || h != canvasHeight)
        {
            canvas = std::make_unique<Canvas>(w, h, factor);
            canvasWidth = w;
            canvasHeight = h;
        }
        dpi = factor;
        width = int(float(w) / dpi);
        height = int(float(h) / dpi);
        const int cap = std::min(width / 3, (width - 522) / 2);
        const int a = graphOpen || layout.Count(Dock::Left) ? std::clamp(layout.left, 184, cap) : 0;
        const int b = graphOpen || layout.Count(Dock::Right) ? std::clamp(layout.right, 184, cap) : 0;
        const int requested = layout.page == Shelf::Browser || layout.page == Shelf::Actors || layout.page == Shelf::Levels
            || layout.page == Shelf::Preferences
            ? std::max(316, layout.shelf) : layout.shelf;
        const int bottom = layout.collapsed ? 42 : std::clamp(requested, 162, std::min(height / 2, height - 420));
        const int split = height - 26 - bottom;
        const int top = levels.tabs.size() > 1 && !graphOpen && !classes.active ? 89 : 57;
        left = {0, top, a, split - top - 1};
        right = {width - b, top, b, height - top - 26};
        center = {a + 1, top, width - a - b - 2, split - top - 1};
        viewRect = {center.x, center.y + 78, center.w, center.h - 102};
        shelf = {0, split, right.x - 1, bottom};
        ArrangeViews();
    }

    void Workspace::Zone(Rect rect, Action action, std::string hint, Id value)
    {
        buttons.push_back({rect, action, value, preferences.Hint(action, std::move(hint)), host});
    }

    void Workspace::Tool(Canvas& c, Rect rect, Action action, Icon icon, std::string hint, Id value,
                         bool active, bool enabled)
    {
        if (active || (enabled && rect.Has(cursor)))
            c.Fill(rect, active ? Active : Edge, 5);
        c.Mark(icon, rect, enabled ? (active ? Mint : Text) : 0x48525c);
        if (enabled)
            Zone(rect, action, std::move(hint), value);
    }

    void Workspace::InputBox(Canvas& c, Rect rect, Action action, const std::string& value, Id field, bool filter)
    {
        const bool active = Editing(action, field);
        c.Fill(rect, Deep, 4);
        c.Stroke(rect, active ? Mint : rect.Has(cursor) ? Subtle : Edge, 4);
        const int pad = filter ? 31 : 9;
        if (filter)
            c.Mark(Icon::Search, {rect.x + 4, rect.y, 23, rect.h}, Dim);
        const auto label = active ? text + "|" : value;
        c.Text({rect.x + pad, rect.y, rect.w - pad - 4, rect.h}, label,
            active ? Mint : (filter ? Subtle : Text), 12, false);
        const bool shared = action == Action::GraphName || action == Action::GraphValue
            || action == Action::GraphNote || action == Action::GraphLiteral;
        if (filter || (!Playing() && (!shared || CanEditGraph())))
            Zone(rect, action, filter ? "Type to filter. Esc closes the field." : "Edit value. Enter applies, Esc cancels.", field);
    }

    void Workspace::Draw(int w, int h, float scale)
    {
        Style::editorPalette = Style::Themes.at(preferences.theme);
        PollPackage();
        if (!w || !h)
            return;
        target.Resize(w, h);
        SyncWindows();
        Arrange(w, h, scale);
        if (definition.id)
        {
            buttons.clear();
            DrawDefinition(*canvas);
            DrawMenu(*canvas);
            target.Compose(canvas->Pixels(), nullptr, 0, 0);
            return;
        }
        if (assetView.id)
        {
            buttons.clear();
            if (surfaceEditor.doc)
            {
                DrawMaterial(*canvas);
                DrawMenu(*canvas);
            }
            else
                DrawAsset(*canvas);
            target.Compose(canvas->Pixels(), nullptr, 0, 0);
            return;
        }
        DrawPlayWindow();
        if (!graphOpen)
            RenderViews();
        buttons.clear();
        const auto pointer = cursor;
        if (!graphOpen)
            DrawWindows();
        if (pointerHost != Dock::Main)
            cursor = {-1, -1};
        auto& c = *canvas;
        c.Fill({0, 0, width + 2, height + 2}, Edge);
        if (classes.active)
            DrawClassHeader(c);
        else
            DrawTop(c);
        if (levels.tabs.size() > 1 && !graphOpen && !classes.active)
            DrawLevelTabs(c);
        DrawView(c);
        if (graphOpen)
        {
            DrawStatus(c);
            DrawMenu(c);
            target.Compose(c.Pixels(), nullptr, 0, 0);
            cursor = pointer;
            return;
        }
        if (left.w)
        {
            if (classes.active)
                DrawClassTree(c);
            else
                DrawGroup(c, Dock::Left, left);
            Zone({left.w - 3, left.y, 7, left.h}, Action::LeftEdge, "Drag to resize the left dock");
        }
        if (right.w)
        {
            if (classes.active)
            {
                c.Fill(right, Paper);
                c.Fill({right.x, right.y, right.w, 42}, Top);
                c.Mark(Icon::Settings, {right.x + 10, right.y, 27, 42}, Mint);
                c.Text({right.x + 44, right.y, right.w - 56, 42}, "Details", Text, 14, true);
                DrawDetails(c, right);
            }
            else
                DrawGroup(c, Dock::Right, right);
            Zone({right.x - 3, right.y, 7, right.h}, Action::RightEdge, "Drag to resize the right dock");
        }
        if (classes.active)
            DrawClassShelf(c);
        else
            DrawShelf(c);
        if (!layout.collapsed)
            Zone({shelf.x, shelf.y - 3, shelf.w, 6}, Action::BottomEdge, "Drag to resize the shelf");
        cursor = pointer;
        DrawDockGuide(c);
        DrawStatus(c);
        DrawMenu(c);
        ComposeViews();
    }

    void Workspace::DrawTop(Canvas& c)
    {
        c.Fill({0, 0, width, 56}, Top);
        c.Mark(Icon::Logo, {10, 4, 43, 46}, Orange);
        c.Text({56, 1, 60, 53}, "ACE", Text, 20, true);
        Separator(c, 107, 15, 26);
        Rect projectTab{117, 10, 152, 36};
        if (projectTab.Has(cursor))
            c.Fill(projectTab, Tile, 5);
        c.Text({130, 9, 114, 36}, project.name, Text, 15, true);
        c.Mark(Icon::Down, {237, 10, 22, 36}, Subtle);
        Zone(projectTab, Action::ShowProjects, "Project browser    Ctrl+P");
        Separator(c, 277, 15, 26);
        Tool(c, {290, 12, 34, 32}, Action::Save, Icon::Save, "Save current scene    Ctrl+S", 0, false, !Playing());
        Tool(c, {328, 12, 32, 32}, Action::Undo, Icon::Undo, "Undo    Ctrl+Z", 0, false, document->CanUndo());
        Tool(c, {362, 12, 32, 32}, Action::Redo, Icon::Redo, "Redo    Ctrl+Y", 0, false, document->CanRedo());

        int x = std::max(496, width / 2 - 105);
        const bool live = Playing();
        const bool placing = layout.page == Shelf::Actors && !layout.collapsed && !graphOpen;
        const Rect actors{410, 12, x >= 574 ? 116 : 34, 32};
        c.Fill(actors, placing ? Active : Tile, 5);
        c.Mark(Icon::Plus, {actors.x + 3, 12, 27, 32}, live ? Dim : Mint);
        if (actors.w > 34)
            c.Text({actors.x + 31, 12, 83, 32}, "Place actors", live ? Dim : Text, 12, true);
        if (!live)
            Zone(actors, Action::ShowActors, "Place actors    Ctrl+Shift+A");
        const bool managing = layout.page == Shelf::Levels && !layout.collapsed && !graphOpen;
        const Rect maps{actors.x + actors.w + 6, 12, x >= 614 ? 76 : 34, 32};
        c.Fill(maps, managing ? Active : Tile, 5);
        c.Mark(Icon::Folder, {maps.x + 3, 12, 27, 32}, live ? Dim : managing ? Mint : Text);
        if (maps.w > 34)
            c.Text({maps.x + 31, 12, 43, 32}, "Levels", live ? Dim : Text, 12, true);
        if (!live)
            Zone(maps, Action::ShowLevels, "Open levels and world settings    Ctrl+O");
        Rect run{x, 11, 92, 34};
        const auto runColor = live ? Red : Mint;
        c.Fill(run, runColor, 6);
        c.Mark(live ? Icon::Stop : Icon::Play, {x + 6, 11, 29, 34}, Deep);
        c.Text({x + 37, 10, 52, 35}, live ? "Stop" : "Play", Deep, 14, true);
        Zone(run, live ? Action::Stop : Action::Play, live ? "Stop the play copy    F5" : "Play unsaved edits    F5");
        x += 98;
        Tool(c, {x, 12, 32, 32}, Action::Simulate, Icon::Simulate, "Simulate with a free camera    F6", 0,
            document->State() == Mode::Simulate, !live);
        Tool(c, {x + 34, 12, 32, 32}, Action::Pause, Icon::Pause, "Pause or resume    F7", 0, document->Paused(), live);
        Tool(c, {x + 68, 12, 32, 32}, Action::Step, Icon::Next, "Single step    F8", 0, false, live && document->Paused());
        int next = x + 106;
        if (live)
        {
            const bool attached = bool(play->controlled);
            const Rect control{next, 13, 88, 30};
            const bool enabled = attached || document->Selected().size() == 1;
            Pill(c, control, attached ? "Eject" : "Possess", attached ? Active : Tile,
                !enabled ? Dim : attached ? Mint : Text);
            if (enabled)
                Zone(control, Action::Possess, attached ? "Release the actor and fly freely    F4"
                    : "Control the inspected actor with WASD, Q and E    F4");
            next += 94;
            if (project.use)
            {
                Rect use{next, 13, 108, 30};
                Pill(c, use, project.actionName, Active, Mint);
                Zone(use, Action::Use, project.actionName + "    Space");
                next += 114;
            }
        }
        else
        {
            const Rect popout{next, 13, 104, 30};
            Pill(c, popout, "Play window", popout.Has(cursor) ? Edge : Tile, Text);
            Zone(popout, Action::PlayWindow, "Play current edits in a separate window    Shift+F5");
            next += 110;
            if (project.standalone)
            {
                Tool(c, {next, 12, 32, 32}, Action::Launch, Icon::Launch, "Launch a standalone game from current edits");
                next += 38;
            }
        }
        const int end = width - 58;
        const int length = std::min(205, end - next);
        Rect search{end - length, 12, length, 32};
        c.Fill(search, Tile, 6);
        c.Mark(Icon::Search, {search.x + 4, 12, 28, 32}, Subtle);
        if (length >= 110)
            c.Text({search.x + 35, 12, length - 40, 32}, "Commands", Subtle, 13);
        if (length > 160)
            c.Text({end - 105, 12, 95, 32}, preferences.KeyName(Action::Search), Dim, 12, true, Align::Right);
        Zone(search, Action::Search, "Search commands    Ctrl+K");
        Tool(c, {width - 46, 11, 34, 34}, Action::Settings, Icon::Settings, "Editor preferences");
    }

    void Workspace::DrawView(Canvas& c)
    {
        const int x = center.x, y = center.y, w = center.w;
        auto& port = View();
        c.Fill(center, Top);
        const auto tab = [&](int leftX, int span, unsigned id, std::string name) {
            const bool active = !graphOpen && layout.tab == id;
            const Rect rect{leftX, y, span, 37};
            c.Fill(rect, active ? Tile : Top);
            c.Mark(id ? Icon::Grid : Icon::Camera, {leftX + 6, y, 26, 37}, active ? Mint : Dim);
            c.Text({leftX + 35, y, span - 42, 37}, name, active ? Text : Subtle, 13, true);
            if (active)
                c.Fill({leftX + 1, y + 35, span - 2, 2}, Mint);
            Zone(rect, Action::Camera, "Switch viewport    Tab", id);
        };
        tab(x, 164, 0, classes.active ? "Preview" : levels.active + (document->Dirty() ? "  *" : ""));
        tab(x + 164, 108, 1, "Plan");
        const Rect graphTab{x + 272, y, 123, 37};
        const bool available = document->Selected().size() == 1;
        c.Fill(graphTab, graphOpen ? Tile : Top);
        c.Mark(Icon::Link, {graphTab.x + 7, y, 26, 37}, graphOpen ? Mint : Dim);
        c.Text({graphTab.x + 37, y, 84, 37}, "AceGraph", graphOpen ? Text : available ? Subtle : Dim, 13, true);
        if (available)
            Zone(graphTab, Action::GraphTab, "Edit the selected prefab graph    Ctrl+G");
        if (graphOpen)
        {
            c.Fill({graphTab.x, y + 35, graphTab.w, 2}, Mint);
            DrawGraph(c);
            return;
        }
        const Rect split{x + w - 38, y + 4, 32, 29};
        if (split.Has(cursor) || layout.splitViews)
            c.Fill(split, layout.splitViews ? Active : Tile, 4);
        for (int i = 0; i < 2; ++i)
            c.Stroke({split.x + 6 + i * 11, y + 11, 8, 14}, layout.splitViews ? Mint : Text, 1);
        Zone(split, Action::SplitViews, "Toggle split view    Ctrl+Space");
        const Rect speed{x + w - 115, y + 4, 72, 29};
        const auto rate = Decimal(port.flySpeed, port.flySpeed == .25f ? 2 : port.flySpeed < 1.f ? 1 : 0);
        Pill(c, speed, rate + " m/s", speed.Has(cursor) ? Edge : Tile, Subtle);
        Zone(speed, Action::FlySpeed, "Fly speed    + / -    RMB + WASD to fly    Map speed scales with zoom    Shift x4");
        if (!layout.splitViews && w >= 638)
        {
            const Rect projection{x + w - 235, y + 4, 114, 29};
            Pill(c, projection, Lens(port.view), projection.Has(cursor) ? Edge : Tile, Subtle);
            Zone(projection, Action::Projection, "Cycle camera direction    1-5 or Shift+3/4/5", layout.tab);
        }
        if (layout.splitViews)
        {
            for (unsigned i = 0; i < views.size(); ++i)
            {
                const auto& area = viewAreas[i];
                const Rect header{area.x, area.y - 27, area.w, 27};
                const auto active = layout.tab == i;
                c.Fill(header, active ? Active : Top);
                c.Text({area.x + 10, header.y, 112, 26}, Lens(views[i].view), active ? Mint : Text, 12, true);
                c.Mark(Icon::Right, {area.x + 112, header.y, 20, 26}, active ? Mint : Subtle);
                Zone({area.x, header.y, 135, 27}, Action::Projection, "Cycle camera direction    1-5 or Shift+3/4/5", i);
                c.Text({area.x + 135, header.y, area.w - 147, 26}, i ? "View 2" : "View 1", Subtle, 11, false, Align::Right);
                Zone({area.x + 135, header.y, area.w - 135, 27}, Action::Camera, "Set active viewport    Tab", i);
            }
        }
        c.Fill({x, y + 37, w, 41}, Tile);
        const int bar = y + 42;
        if (play)
        {
            const auto label = play->controlled ? "Controlling " + document->Map().Name(play->controlled.actor)
                : play->freeCamera ? "Free camera" : play->window ? "Playing in separate window" : "Playing in viewport";
            c.Text({x + 13, bar, 265, 30}, label, Mint, 12, true);
        }
        else if (classes.active && !defaults)
            c.Text({x + 13, bar, 271, 30}, "Inherited component transforms", Subtle, 12, true);
        else
        {
            Tool(c, {x + 8, bar, 32, 30}, Action::Tool, Icon::Move, "Move    Tap W", 0, port.gizmo.tool == Render::Tool::Move);
            Tool(c, {x + 42, bar, 32, 30}, Action::Tool, Icon::Rotate, "Rotate    Tap E", 1, port.gizmo.tool == Render::Tool::Rotate);
            Tool(c, {x + 76, bar, 32, 30}, Action::Tool, Icon::Scale, "Scale    R", 2, port.gizmo.tool == Render::Tool::Scale);
            Separator(c, x + 117, bar + 5, 20);
            Rect local{x + 126, bar, 60, 30};
            Pill(c, local, port.gizmo.local ? "Local" : "World", Paper, Text);
            Zone(local, Action::Local, "Toggle local or world axes    L");
            Rect snap{x + 194, bar, 84, 30};
            c.Fill(snap, port.gizmo.snapping ? Active : Paper, 5);
            c.Mark(Icon::Snap, {snap.x, bar, 31, 30}, port.gizmo.snapping ? Mint : Dim);
            c.Text({snap.x + 31, bar, 51, 30}, port.gizmo.tool == Render::Tool::Move ? "0.25 m"
                : port.gizmo.tool == Render::Tool::Scale ? "10%" : "15 deg", port.gizmo.snapping ? Mint : Subtle, 12, true);
            Zone(snap, Action::Snap, "Toggle snapping    N");
        }
        Tool(c, {x + 285, bar, 32, 30}, Action::Focus, Icon::Focus, "Frame selection    F");
        if (!classes.active)
        {
            const Rect align{x + 321, bar, w >= 580 ? 88 : 32, 30};
            if (align.Has(cursor) || layout.surfaceSnap)
                c.Fill(align, layout.surfaceSnap ? Active : Edge, 4);
            const auto color = layout.surfaceSnap ? Mint : Text;
            c.Line({align.x + 6, bar + 23}, {align.x + 26, bar + 16}, color, 2);
            c.Mark(Icon::Down, {align.x + 3, bar, 21, 21}, color);
            if (align.w > 32)
                c.Text({align.x + 31, bar, 55, 30}, "Surface", color, 12, true);
            Zone(align, Action::SurfaceSnap, "Align dropped assets to mesh surfaces instead of the ground grid");
        }
        const int edge = x + w - 8;
        Tool(c, {edge - 146, bar, 32, 30}, Action::Grid, Icon::Grid, "Ground grid    G", 0, port.options.grid);
        Tool(c, {edge - 110, bar, 32, 30}, Action::Wire, Icon::Cube, "Wireframe    V", 0, port.options.wireframe);
        Rect lit{edge - 72, bar, 72, 30};
        Pill(c, lit, port.options.worldNormals ? "Normals" : port.options.unlit ? "Unlit" : "Lit", Paper, Text);
        Zone(lit, Action::Lighting, "Cycle lit, unlit and world normals    U toggles lighting");
        const int bottom = center.y + center.h - 24;
        c.Text({x + 10, bottom, 185, 24}, std::to_string(stats.visible) + " visible    " + std::to_string(stats.draws)
            + " draws", Subtle, 11);
        c.Text({x + w - 272, bottom, 260, 24}, "CPU " + Decimal(stats.cpuMs) + " ms    GPU " + Decimal(stats.gpuMs)
            + " ms    " + Decimal(double(stats.uploadedBytes) / 1024, 1) + " KiB", Dim, 11, false, Align::Right);
    }

    void Workspace::DrawActors(Canvas& c, Rect panel)
    {
        const int x = panel.x, y = panel.y, w = panel.w;
        const auto& map = document->Map();
        const auto& selection = document->Selected();
        const bool enabled = !Playing() && !selection.empty();
        const auto field = Editing(Action::FolderName) ? Action::FolderName
            : Editing(Action::GroupName) ? Action::GroupName : Action::ActorFilter;
        if (field == Action::ActorFilter)
        {
            InputBox(c, {x + 9, y + 50, w - 80, 29}, field, actorFilter.empty() ? "Filter" : actorFilter, 0, true);
            Tool(c, {x + w - 66, y + 50, 28, 29}, Action::FolderName, Icon::Folder,
                "Move selection to a folder    Enter a path such as Props/Lights", 0, false, enabled);
            Tool(c, {x + w - 36, y + 50, 28, 29}, Action::GroupName, Icon::Group,
                "Name a selection group    Clear the name to ungroup", 0, false, enabled);
        }
        else
        {
            c.Mark(field == Action::FolderName ? Icon::Folder : Icon::Group, {x + 6, y + 50, 28, 29}, Orange);
            InputBox(c, {x + 37, y + 50, w - 46, 29}, field, {});
        }

        int row = y + 83;
        const Rect level{x + 7, row, w - 15, 26};
        const bool dragging = pressed && pressed->action == Action::Select;
        if (level.Has(cursor))
            c.Fill(level, dragging ? Active : Tile, 4);
        c.Mark(Icon::Folder, {x + 10, row, 23, 26}, Orange);
        c.Text({x + 37, row, w - 90, 26}, levels.active, Text, 13, true);
        c.Text({x + w - 48, row, 32, 26}, std::to_string(map.level.placements.size()), Dim, 12, true, Align::Right);
        Zone(level, Action::SceneRoot, "Expand all    Drop actors here to return to the level root");
        row += 28;
        if (outlineDirty)
        {
            outlineRows = outliner.Rows(*document, actorFilter);
            outlineDirty = false;
        }
        const int rows = std::max(0, (panel.y + panel.h - row - 5) / 26);
        const int count = int(outlineRows.size());
        actorScroll = std::clamp(actorScroll, 0, std::max(0, count - rows));
        Scrollbar(c, {x, row, w, rows * 26}, actorScroll, rows, count);
        for (int i = actorScroll; i < std::min(count, actorScroll + rows); ++i, row += 26)
        {
            const auto& entry = outlineRows[std::size_t(i)];
            const auto actor = entry.actor;
            const auto& info = map.Info(actor);
            const Rect r{x + 5, row, w - 14, 25};
            const bool active = selection.contains(actor);
            const bool over = r.Has(cursor);
            if (active || over)
                c.Fill(r, active || (over && dragging) ? Active : Tile, 4);
            const int indent = std::min(entry.depth * 13, std::max(26, w - 167));
            const int a = r.x + indent;
            if (indent)
                c.Line({a - 3, row + 1}, {a - 3, row + 23}, Edge);
            if (entry.branch)
            {
                const Rect arrow{a, row, 17, 25};
                c.Mark(entry.expanded ? Icon::Down : Icon::Right, arrow, Subtle);
                if (actor)
                    Zone(arrow, Action::FoldActor, "Expand or collapse " + entry.name, actor);
            }
            if (!actor)
            {
                c.Mark(Icon::Folder, {a + 16, row, 21, 25}, Orange);
                c.Text({a + 39, row, r.w - indent - 42, 25}, entry.name, Subtle, 12, true);
                Zone(r, Action::FoldFolder, entry.folder + "    Drop actors here to move them into this folder", Id(i));
                continue;
            }

            const auto labelColor = active ? Mint : info.hidden || !entry.match ? Dim : Subtle;
            const auto icon = !info.group.empty() ? Icon::Group : map.At(actor).target ? Icon::Link : Icon::Boxes;
            c.Mark(icon, {a + 16, row, 21, 25}, active ? Mint : !info.group.empty() ? Orange : Dim);
            const int end = r.x + r.w - 44;
            c.Text({a + 39, row, end - a - 40, 25}, entry.name, labelColor, 12, active);
            if (Playing() && document->World().Alive(document->World().Find(actor)))
                Zone({a + 16, row, end - a - 16, 25}, Action::GraphInstance,
                    "Inspect the live instance of " + entry.name, actor);
            else if (!Playing() && info.Selectable())
            {
                const auto group = info.group.empty() ? "" : "    Group " + info.group;
                const int start = entry.branch ? a + 17 : r.x;
                Zone({start, row, end - start, 25}, Action::Select,
                    entry.name + group + "    Drag to parent    Ctrl toggles    Shift selects one", actor);
            }
            const Rect eye{end, row, 22, 25}, lock{end + 22, row, 22, 25};
            c.Mark(Icon::Eye, eye, eye.Has(cursor) ? Mint : info.hidden ? Orange : over ? Text : Dim);
            if (info.hidden)
                c.Line({end + 4, row + 20}, {end + 18, row + 5}, Orange, 2);
            c.Mark(info.locked ? Icon::Lock : Icon::Unlock, lock, lock.Has(cursor) ? Mint : info.locked ? Orange : over ? Text : Dim);
            if (!Playing())
            {
                Zone(eye, Action::ToggleHidden, info.hidden ? "Show in editor" : "Hide in editor", actor);
                Zone(lock, Action::ToggleLock, info.locked ? "Unlock selection" : "Lock selection", actor);
            }
        }
        if (!count)
            c.Text({x + 12, row, w - 24, 32}, "No matching actors", Dim);
    }


    const Thumbnail& Workspace::ModelImage(Id prefab, bool mesh, bool visualClass)
    {
        auto& cache = visualClass ? classes.images : mesh ? meshThumbnails : thumbnails;
        const auto [it, inserted] = cache.try_emplace(prefab);
        if (inserted)
        {
            const std::array singleMesh{Render::Item{1, prefab, {}, {}}};
            const auto objects = visualClass ? EditorItems(Document(classes.library.Preview(prefab)).Editor())
                : mesh ? gallery.Expand(singleMesh) : Preview(prefab);
            if (!objects.empty())
            {
                auto bounds = renderer.Extent(objects.front());
                for (const auto& model : objects)
                {
                    const auto box = renderer.Extent(model);
                    bounds.Include(box.low);
                    bounds.Include(box.high);
                }
                Render::View view(144, 96);
                view.Focus(bounds);
                Render::Options options;
                options.shadows = false;
                renderer.Draw(preview, view, objects, options);
                it->second = {144, 96, preview.ReadPixels(0, 0, 144, 96)};
            }
        }
        return it->second;
    }

    void Workspace::DrawCard(Canvas& c, Rect rect, Id prefab)
    {
        const bool mesh = inspector.meshes;
        const auto& image = ModelImage(prefab, mesh);
        const bool active = prefab == (mesh ? inspector.asset : selectedAsset);
        const bool hover = rect.Has(cursor);
        c.Fill(rect, active ? Active : Tile, 6);
        const int area = rect.h - 32;
        c.Fill({rect.x + 2, rect.y + 2, rect.w - 4, area}, 0x090f18, 4);
        const int size = std::min(rect.w - 4, area * 3 / 2);
        c.Picture({rect.x + (rect.w - size) / 2, rect.y + 2 + (area - size * 2 / 3) / 2, size, size * 2 / 3}, image);
        const auto label = mesh ? MeshName(prefab) : document->Map().prefabNames.at(prefab);
        c.Text({rect.x + 5, rect.y + rect.h - 29, rect.w - 10, 28}, label,
            active ? Mint : Text, 12, true, Align::Center);
        if (active || hover)
            c.Stroke(rect, active ? Mint : Subtle, 6);
        if (mesh)
            Zone(rect, Action::SelectMesh, label + "    Mesh asset #" + std::to_string(prefab), prefab);
        else if (!Playing())
            Zone(rect, Action::Inspect, "Drag into the viewport or click a selected asset to place it", prefab);
    }

    void Workspace::DrawPackage(Canvas& c, int top, int w, int h)
    {
        const bool busy = stage.process != nullptr;
        const int leftWidth = std::min(300, w / 3);
        const int rightWidth = std::min(188, w / 4);
        const int x = leftWidth + 26, end = w - rightWidth - 20;
        const int y = top + std::max(0, (h - 106) / 2);
        c.Mark(Icon::Cube, {18, y, 22, 24}, Mint);
        c.Text({48, y, leftWidth - 48, 24}, "Windows   /   x64", Text, 14, true);
        const int half = (leftWidth - 31) / 2;
        for (int i = 0; i < 2; ++i)
        {
            const Rect option{17 + (half + 4) * i, y + 35, half, 30};
            const bool active = stage.shipping == bool(i);
            Pill(c, option, i ? "Shipping" : "Development", active ? Active : Tile, active ? Mint : Subtle);
            if (!busy)
                Zone(option, Action::Profile, i ? "Optimize and split debug symbols" : "Keep full game debug information", Id(i));
        }
        c.Text({20, y + 72, leftWidth - 26, 22}, stage.shipping ? "Optimized  /  Separate symbols" :
            "Debug  /  Symbols included", Subtle, 12);
        Separator(c, leftWidth + 6, y + 4, std::min(88, h - 4));
        const int textWidth = end - x - 12;
        c.Text({x, y, textWidth, 24}, project.name + "   /   " + (project.ruleAsset ? project.ruleFile : levels.active),
            Text, 14, true);
        c.Text({x, y + 29, textWidth, 21}, project.ruleAsset ? "Cook the objective for the original Pass map" :
            "Cook this scene, scripts, meshes and shaders", Subtle, 12);
        c.Text({x, y + 50, textWidth, 21}, "Saved/Editor/Packages", Dim, 12);
        const auto statusText = stage.progress.empty() ? (Playing() ? "Stop play to package" : "Ready to build")
                                                       : stage.progress;
        c.Text({x, y + 74, textWidth, 21}, statusText, busy ? Orange : stage.ready ? Mint :
            stage.log.empty() ? Subtle : Red, 12, true);
        const Rect build{end, y + 4, rightWidth, 36};
        const bool enable = !busy && !Playing();
        Pill(c, build, busy ? "Building..." : "Package game", enable ? Mint : Tile, enable ? Deep : Dim);
        if (enable)
            Zone(build, Action::Package, "Build and verify a new package including the current edits");
        const int cell = (rightWidth - 6) / 2;
        const Rect reveal{end, y + 50, cell, 33}, launch{end + cell + 6, y + 50, cell, 33};
        Pill(c, reveal, "Folder", Tile, stage.directory.empty() ? Dim : Text);
        Pill(c, launch, "Run", Tile, stage.ready ? Mint : Dim);
        if (!stage.directory.empty())
            Zone(reveal, Action::ShowPackageFiles, "Show package and build logs");
        if (stage.ready)
            Zone(launch, Action::RunPackage, "Run the last verified game");
    }

    void Workspace::DrawPanelTab(Canvas& c, Rect area, Pane pane, bool active)
    {
        constexpr std::array names{"Outliner", "Details", "Content", "Output"};
        constexpr std::array icons{Icon::List, Icon::Settings, Icon::Folder, Icon::Terminal};
        constexpr std::array actions{Action::DockHead, Action::DockHead, Action::ShowContent, Action::ShowLog};
        const auto i = std::size_t(pane);
        if (active || area.Has(cursor))
            c.Fill(area, active ? Tile : Edge, 4);
        const bool compact = area.w < 83;
        const int offset = compact ? (area.w - 24) / 2 : 5;
        c.Mark(icons[i], {area.x + offset, area.y, 24, area.h}, active ? Mint : Dim);
        if (!compact)
            c.Text({area.x + 32, area.y, area.w - 32, area.h}, names[i], active ? Text : Subtle, 13, true);
        if (active)
            c.Fill({area.x + 4, area.y + area.h - 2, area.w - 8, 2}, Mint);
        Zone(area, actions[i], std::string(names[i]) + "    Drag to a tab strip to group or into open space to float",
            actions[i] == Action::DockHead ? Id(i) : 0);
        buttons.back().tab = pane;
    }

    void Workspace::DrawGrip(Canvas& c, Rect area, Pane pane)
    {
        const auto floating = Floating(layout.Where(pane));
        Tool(c, area, floating ? Action::DockPane : Action::FloatPane, floating ? Icon::Reset : Icon::Launch,
            floating ? "Return this tab to its original dock" : "Open in a floating window", Id(pane));
    }

    void Workspace::DrawGroup(Canvas& c, Dock dock, Rect area)
    {
        const auto active = layout.Active(dock);
        c.Fill(area, Paper);
        c.Fill({area.x, area.y, area.w, 42}, Top);
        const int tab = std::min(121, (area.w - 43) / layout.Count(dock));
        int x = area.x + 4;
        for (auto pane : Panes)
        {
            if (layout.Where(pane) != dock)
                continue;
            DrawPanelTab(c, {x, area.y + 3, tab - 1, 38}, pane, pane == active);
            x += tab;
        }
        DrawGrip(c, {area.x + area.w - 36, area.y + 6, 30, 30}, active);
        Rule(c, area.x, area.y + 42, area.w);
        DrawPanel(c, active, area, x);
    }

    void Workspace::DrawPanel(Canvas& c, Pane pane, Rect area, int start)
    {
        const int end = area.x + area.w - (layout.Where(pane) == Dock::Shelf ? 80 : 42);
        const int room = end - start;
        if (pane == Pane::Scene)
            DrawActors(c, area);
        else if (pane == Pane::Details)
            DrawDetails(c, area);
        else if (pane == Pane::Content)
        {
            const bool inlineTools = room >= 214;
            const int a = inlineTools ? start + 4 : area.x + 9;
            const int edge = inlineTools ? end : area.x + area.w - 8;
            const int y = area.y + (inlineTools ? 7 : 50);
            const bool meshes = inspector.meshes;
            const int addWidth = edge - a >= 300 ? 108 : 30;
            const int reset = edge - addWidth - 36;
            Tool(c, {a, y, 29, 28}, Action::ToggleMeshes, meshes ? Icon::Boxes : Icon::Cube,
                classes.active ? "Return to components" : meshes ? "Return to prefabs" : "Browse mesh assets", 0, meshes);
            InputBox(c, {a + 32, y, std::min(215, reset - a - 36), 28}, Action::AssetFilter,
                assetFilter.empty() ? (meshes ? "Find a mesh" : "Find a prefab") : assetFilter, 0, true);
            if (!classes.active)
                Tool(c, {reset, y, 31, 28}, Action::Reimport, Icon::Reset, "Reimport gallery and refresh thumbnails");
            Rect add{edge - addWidth, y, addWidth, 28};
            if (meshes)
            {
                const bool choosing = inspector.mesh && !Playing();
                const bool available = !choosing || knownMeshes.contains(inspector.asset);
                const auto label = choosing ? (addWidth > 30 ? "Use mesh" : "+") : (addWidth > 30 ? (classes.active ? "Back" : "Prefabs") : "<");
                Pill(c, add, label, available ? Active : Tile, available ? Mint : Dim);
                if (available)
                    Zone(add, choosing ? Action::AssignMesh : Action::ToggleMeshes,
                        choosing ? "Assign " + MeshName(inspector.asset) + " to the selection" : (classes.active ? "Return to components" : "Return to prefabs"));
            }
            else
            {
                Pill(c, add, addWidth > 30 ? "+   Place asset" : "+", Playing() ? Tile : Active, Playing() ? Dim : Mint);
                if (!Playing())
                    Zone(add, Action::Place, "Place the selected asset at the camera pivot on the ground");
            }
            const int offset = inlineTools ? 52 : 86;
            DrawContent(c, {area.x, area.y + offset, area.w, area.h - offset});
        }
        else if (pane == Pane::Output)
        {
            const bool inlineTools = room >= 78;
            const Rect clear{inlineTools ? end - 72 : area.x + 10, area.y + (inlineTools ? 7 : 50), 72, 28};
            Pill(c, clear, "Clear");
            Zone(clear, Action::Clear, "Clear output");
            const int offset = inlineTools ? 52 : 86;
            DrawOutput(c, {area.x, area.y + offset, area.w, area.h - offset});
        }
    }

    void Workspace::DrawContent(Canvas& c, Rect area)
    {
        std::vector<Id> assets;
        if (inspector.meshes)
        {
            for (auto id : knownMeshes)
                if (Match(MeshName(id) + " " + std::to_string(id), assetFilter))
                    assets.push_back(id);
        }
        else
        {
            for (const auto& [id, name] : document->Map().prefabNames)
                if (Match(name, assetFilter))
                    assets.push_back(id);
        }
        if (assets.empty())
        {
            c.Text({area.x + 17, area.y, area.w - 30, 35},
                inspector.meshes ? "No matching meshes" : "No matching prefabs", Subtle, 14);
            return;
        }
        const int columns = std::max(1, (area.w - 28) / 116);
        const int rows = std::max(1, (area.h - 10) / 128);
        const int dx = (area.w - 14) / columns, dy = std::min(176, (area.h - 10) / rows);
        const int visible = std::min(columns * rows, int(assets.size()));
        assetScroll = std::clamp(assetScroll, 0, int(assets.size()) - visible);
        for (int i = 0; i < visible; ++i)
            DrawCard(c, {area.x + 14 + (i % columns) * dx, area.y + (i / columns) * dy,
                dx - 12, dy - 7}, assets[std::size_t(assetScroll + i)]);
        const int rail = area.w - 30, x = area.x + 15, y = area.y + area.h - 8;
        const int length = rail * visible / int(assets.size());
        c.Fill({x, y, rail, 3}, Edge);
        c.Fill({x + rail * assetScroll / int(assets.size()), y, length, 3}, Dim, 1);
    }

    void Workspace::DrawOutput(Canvas& c, Rect area)
    {
        const auto rows = std::max(1, (area.h - 6) / 21);
        logScroll = std::clamp(logScroll, 0, std::max(0, int(output.size()) - rows));
        const int start = std::max(0, int(output.size()) - rows - logScroll);
        for (int i = start; i < std::min(start + rows, int(output.size())); ++i)
        {
            const int y = area.y + (i - start) * 21;
            c.Text({area.x + 12, y, 40, 20}, std::to_string(i + 1), Dim, 12, true);
            c.Text({area.x + 51, y, area.w - 62, 20}, output[std::size_t(i)], Subtle, 13);
        }
    }

    void Workspace::DrawDockGuide(Canvas& c)
    {
        if (!pressed || pressed->tab == Pane::None)
            return;
        for (auto area : {left, right, shelf})
        {
            if (!area.w)
            {
                const int x = area.x == 0 ? 0 : width - 32;
                area = {x, center.y, 32, 38};
            }
            const auto color = area.Has(cursor) && pointerHost == Dock::Main ? Mint : Dim;
            c.Stroke({area.x + 2, area.y + 2, area.w - 4, 38}, color, 5);
            if (area.w == 32)
                c.Mark(Icon::Plus, area, color);
        }
    }

    void Workspace::DrawShelf(Canvas& c)
    {
        const int y = shelf.y, w = shelf.w;
        c.Fill(shelf, Paper);
        const auto tab = [&](int x, int length, Action action, Shelf page, Icon icon, const std::string& name) {
            const auto active = layout.page == page && !layout.collapsed;
            const Rect rect{x, y + 3, length, 38};
            if (rect.Has(cursor))
                c.Fill(rect, Tile, 4);
            c.Mark(icon, {x + 4, y + 3, 25, 38}, active ? Mint : Dim);
            c.Text({x + 34, y + 3, length - 33, 38}, name, active ? Text : Subtle, 13, true);
            if (active)
                c.Fill({x + 6, y + 40, length - 14, 2}, Mint);
            Zone(rect, action, name);
        };
        int barEnd = 6;
        const auto activePane = layout.Active(Dock::Shelf);
        for (auto pane : Panes)
        {
            if (layout.Where(pane) != Dock::Shelf)
                continue;
            DrawPanelTab(c, {barEnd, y + 3, 96, 38}, pane, !layout.collapsed && pane == activePane);
            barEnd += 97;
        }
        if (w - barEnd >= 478 || (layout.page != Shelf::Preferences && layout.page != Shelf::Commands
            && layout.page != Shelf::Projects))
        {
            tab(barEnd, 89, Action::ShowAssets, Shelf::Browser, Icon::Folder, "Assets");
            barEnd += 89;
        }
        tab(barEnd, 100, Action::ShowProjects, Shelf::Projects, Icon::Boxes, "Projects");
        tab(barEnd + 100, 110, Action::ShowPackage, Shelf::Package, Icon::Launch, "Package");
        barEnd += 210;
        if (!project.panels.empty() && layout.page != Shelf::Commands && layout.page != Shelf::Preferences)
        {
            tab(barEnd, 86, Action::ShowTools, Shelf::Tools, Icon::Boxes, "Tools");
            barEnd += 86;
        }
        if (activePane != Pane::None && !layout.collapsed)
            DrawGrip(c, {w - 74, y + 6, 30, 30}, activePane);
        else if (layout.page == Shelf::Projects && !hub.empty())
        {
            const Rect open{w - 163, y + 7, 114, 28};
            Pill(c, open, "Open Ace Hub", Active, Mint);
            Zone(open, Action::OpenHub, "Create or open a project with Ace Hub");
        }
        else if (layout.page == Shelf::Commands)
            InputBox(c, {barEnd + 4, y + 8, w - barEnd - 53, 27}, Action::Search, query.empty() ? "Find command" : query, 0, true);
        else if (layout.page == Shelf::Preferences)
            tab(barEnd, 130, Action::Settings, Shelf::Preferences, Icon::Settings, "Preferences");
        Tool(c, {w - 38, y + 6, 30, 30}, Action::ShelfToggle, layout.collapsed ? Icon::Plus : Icon::Down,
            layout.collapsed ? "Show shelf" : "Collapse shelf");
        if (layout.collapsed)
            return;
        Rule(c, 0, y + 42, w);
        if (activePane != Pane::None)
        {
            DrawPanel(c, activePane, shelf, barEnd);
            return;
        }
        const int top = y + 53, h = shelf.h - 65;
        if (layout.page == Shelf::Levels)
        {
            DrawLevels(c, top, w, h);
            return;
        }
        if (layout.page == Shelf::Actors)
        {
            DrawActorChoices(c, top, w, h);
            return;
        }
        if (layout.page == Shelf::Browser)
        {
            DrawBrowser(c, top, w, h);
            return;
        }
        if (layout.page == Shelf::Tools)
        {
            const auto& panel = project.panels.at(activePanel);
            const int mid = top + h / 2;
            const int edge = w - 238;
            c.Mark(Icon::Boxes, {18, mid - 37, 30, 30}, Mint);
            c.Text({58, mid - 39, edge - 70, 32}, panel.name, Text, 16, true);
            c.Text({21, mid + 3, edge - 35, 29}, panel.summary(*document), Subtle, 13);
            const Rect apply{edge + 12, mid - 19, 170, 38};
            const bool enabled = !Playing() && !savedError;
            Pill(c, apply, panel.action, enabled ? Mint : Tile, enabled ? Deep : Dim);
            if (enabled)
                Zone(apply, Action::ApplyPanel, panel.action);
            if (project.panels.size() > 1)
                Tool(c, {w - 44, mid - 17, 32, 34}, Action::NextPanel, Icon::Right, "Next plugin panel");
            return;
        }
        if (layout.page == Shelf::Package)
        {
            DrawPackage(c, top, w, h);
            return;
        }
        if (layout.page == Shelf::Commands)
        {
            const auto results = FindCommands();
            const int rows = std::max(1, h / 27);
            commandScroll = std::clamp(commandScroll, 0, std::max(0, int(results.size()) - rows));
            for (int i = commandScroll; i < std::min(int(results.size()), commandScroll + rows); ++i)
            {
                const auto& [action, label] = results[std::size_t(i)];
                Rect row{13, top + (i - commandScroll) * 27, w - 28, 26};
                if (row.Has(cursor) || i == commandScroll)
                    c.Fill(row, row.Has(cursor) ? Active : Tile, 4);
                c.Text({26, row.y, w - 56, row.h}, label, Text, 13);
                Zone(row, action, "Run " + label);
            }
            if (results.empty())
                c.Text({20, top, w - 30, 34}, "No matching commands", Subtle);
            return;
        }
        if (layout.page == Shelf::Projects)
        {
            int x = 14;
            for (std::size_t i = 0; i < projects.size() && x + 224 < w; ++i, x += 238)
            {
                const bool current = projects[i] == project.name;
                Rect card{x, top, 226, std::min(94, h)};
                c.Fill(card, current ? Active : Tile, 6);
                c.Mark(Icon::Folder, {x + 12, top + 8, 24, 28}, current ? Mint : Orange);
                c.Text({x + 46, top + 7, 166, 29}, projects[i], Text, 15, true);
                c.Text({x + 15, top + 43, 206, 28}, current ? "Current project" : "Open in a new window", Subtle);
                Zone(card, Action::OpenProject, projects[i], i);
            }
            return;
        }
        DrawPreferences(c, top, w, h);
    }

    void Workspace::DrawLayouts(Canvas& c, int top, int w)
    {
        const int span = std::min(210, (w - 44) / 3);
        const auto setting = [&](int col, int row, Action action, const std::string& name, bool on = false) {
            Rect rect{14 + col * (span + 8), top + row * 36, span, 30};
            Pill(c, rect, name, on ? Active : Tile, on ? Mint : Text);
            Zone(rect, action, name);
        };
        setting(0, 0, Action::AutoSave, layout.autosave ? "Autosave on" : "Autosave off", layout.autosave);
        setting(1, 0, Action::SwitchDock, "Swap side panels");
        setting(2, 0, Action::ResetLayout, "Reset layout");
        setting(0, 1, Action::Validate, "Validate references");
        if (fs::exists(recoveryPath))
            setting(1, 1, Action::Recover, "Recover autosave", hasRecovery);
        setting(2, 1, Action::Shadows, View().options.shadows ? "Shadows on" : "Shadows off", View().options.shadows);
        const int row = top + 72;
        InputBox(c, {14, row, span, 30}, Action::LayoutName, layoutName.empty() ? "Layout name" : layoutName);
        for (int i = 0; i < 2; ++i)
        {
            const Rect button{22 + span + 36 * i, row, 31, 30};
            Pill(c, button, i ? ">" : "<", Tile, savedLayouts.empty() ? Dim : Text);
            Zone(button, Action::CycleLayout, i ? "Next saved layout" : "Previous saved layout", Id(i));
        }
        const bool saved = std::ranges::find(savedLayouts, layoutName) != savedLayouts.end();
        const Rect save{96 + span, row, span - 74, 30};
        Pill(c, save, saved ? "Update layout" : "Save layout", Active, Mint);
        Zone(save, Action::SaveLayout, "Save this panel layout and both cameras");
        setting(2, 2, Action::LoadLayout, "Load layout", saved);
    }

    void Workspace::DrawStatus(Canvas& c)
    {
        const int y = height - 26;
        c.Fill({0, y, width, 26}, Top);
        c.Dot({15, y + 13}, 3, Playing() ? Mint : document->Dirty() ? Orange : Dim);
        const auto state = Playing() ? (document->Paused() ? "Paused" : "Playing") : document->Dirty() ? "Unsaved" : "Edit";
        c.Text({26, y, 80, 26}, state, Playing() ? Mint : Text, 12, true);
        const auto hover = Hit(cursor);
        const auto line = pressed && pressed->tab != Pane::None ? "Drop on a tab strip to group, a side to dock, or open space to float    Esc cancels"
            : pressed && pressed->PlacesActor() ? (layout.surfaceSnap
                ? "Drop on a mesh to align with its surface    Esc cancels" : "Drop on the ground plane    Esc cancels")
            : pressed && pressed->action == Action::Select ? "Drop on Target ID to link, an actor to parent, a folder to move, or the level name to detach"
            : Editing(Action::FolderName) ? "Folder path    Use / for subfolders    Enter applies    Clear to move to the level root"
            : Editing(Action::GroupName) ? "Selection group    Enter applies    Clear to ungroup"
            : Editing(Action::ActorFilter) ? "Search by name, type:mesh, state:locked, folder:Props or group:Lights"
            : (classes.active || layout.page == Shelf::Browser || layout.page == Shelf::Levels) && Clock::now() < noticeUntil ? notice
            : !hover.hint.empty() ? hover.hint : Clock::now() < noticeUntil ? notice
            : graphOpen && !Playing() && !CanEditGraph() ? "Edit class to change the graph    Set instance values here    F9 breakpoint"
            : graphOpen ? "Drag pins to connect    Click a pin to detach    F9 breakpoint    F10 step    F11 run"
            : classes.active ? "Arrows move    RMB look    Alt + RMB orbit    MMB pan    F frame    Save to update linked actors"
            : Playing() ? "F7 pause    F8 step    Esc stop"
            : "Hold WASD or arrows to move    RMB look    Alt + RMB orbit    MMB pan    Q/E height    Shift faster    F frame    Tap W E R for tools";
        c.Text({104, y, width - 423, 26}, line, Subtle, 12);
        c.Text({width - 303, y, 287, 26}, status, Dim, 12, false, Align::Right);
    }
}
