# Ace Editor

[Build](Building.md) · [Project selection](Projects.md) · [Viewport controls](Viewport.md) · [Worlds and prefabs](Worlds.md)

Use [Ace Hub](AceHub.md) to create a blank project, copy an SDK example or build a project before opening it. In the editor, press **Ctrl+P** and choose **Open Ace Hub** when Hub is available. A manual scene save also updates the project's local `Saved/Editor/Thumbnail.bmp` from the active camera. Thumbnail errors leave the saved document intact.

## Open the Workshop

Use the Debug preset for friendly field names and units. Run these commands in the repository root with the [Windows toolchain](Building.md#powershell) on PATH.

```powershell
cmake --preset workshop-debug
cmake --build --preset workshop-debug --parallel 6
& .\Engine\Binaries\Windows\workshop-debug\AceEditor.exe
```

![Ace Editor with the left door selected and its opening angle overridden](Images/Editor.png)

1. Select **Door left** in the Outliner. In Details change **Opening angle** from 64 to 38, press Enter, undo with Ctrl+Z and redo with Ctrl+Y. The dot marks an override. The reset arrow restores the current prefab value. **Prefab** edits shared defaults. **Instance** changes only the selection.
2. Select both doors with Ctrl+click to edit their common fields together. Select a single actor to rename it or follow **Target ID**. Enter zero to unlink. **Create prefab** turns the instance and its current values into a reusable variant.
3. Drag **Block figure** from Content onto the floor. The drop projects onto Y = 0. Use the handles to move, rotate or scale it. Esc cancels an active drag. Each finished gesture adds one undo step. Clicking a selected card again places a copy at the camera pivot on the ground.
4. Save, close and reopen. Move one door without saving. Press F5, then Space to toggle the selected door. Stop with F5. The door returns to its edit state and the unsaved position remains. **Launch standalone** starts the matching Workshop game with a snapshot of the current edits.
5. Drag the Outliner title to the Details dock to swap sides. Drag splitters to change panel sizes. Change cameras and close the editor. Reopening restores the docks, shelf, active camera, camera poses and view preferences.

## Workspace

See the [workspace guide](EditorWorkspace.md) for a first project, [named levels](EditorWorkspace.md#levels), startup maps and [personal preferences](EditorWorkspace.md#preferences).

Drag **Outliner**, **Details**, **Content** or **Output** onto another panel's tab strip to group them. Drop a single side panel on the body of the other side to swap them. Drag to the bottom shelf or an empty outer edge to dock there. Drag into open space or click the arrow at the right of a tab strip to float the panel. Drag the native title bar to another display. Drag its tab back, click the return arrow or close the floating window to dock it. **Esc** cancels a tab drag.

Open **Preferences** with the sliders at the upper right. Enter a layout name, press **Enter** and choose **Save layout**. Use **<** and **>** to choose a saved layout, then **Load layout**. **Reset layout** brings the panels home and preserves the autosave preference. The project keeps named snapshots under `Saved/Editor/Layouts`. Windows that would open off screen move back into an available monitor's work area at its current scale.

## Split view and placement

![Workshop with simultaneous perspective and top cameras](Images/SplitViews.png)

Press **Ctrl+Space** or click the split icon. Each camera keeps its own projection, fly speed and display settings. Click its header, navigate in it or press **Tab** to change the active view. Click its direction to cycle views. Use **1 / 2** for perspective or orthographic, **3 / 4 / 5** for front, right or top, and **Shift** with those digits for the opposite side. Click **Lit** to cycle through unlit and world normals. **V** toggles wireframe. **B** toggles bounds.

Hold **WASD** or the **arrow keys** to cross the map in the active viewport. Travel scales with zoom so you can move between distant armies or make small adjustments next to a prop. Right-drag to look around in place. In perspective, hold the right mouse button with **WASD** to fly in the direction you are looking. Click the speed in m/s or press **+ / −** to adjust it. Hold **Shift** to move four times faster.

Drag a prefab from **Content** into either view. Its preview appears in both cameras. By default the editor uses the ground plane and the grid setting. Toggle **Surface** to align the prefab's local up direction with a visible mesh triangle and put its lowest point on the contact plane. A miss leaves the scene unchanged. **Esc** cancels the preview. Release to place, then press **Ctrl+Z** in either view to undo. The **Place asset** button still uses the active camera's ground pivot.

## World Outliner

- Expand actors with the chevron. Drag a row onto another actor to parent it. Dropping on a folder or on the level name detaches the selected roots and preserves their world transforms. Dragging a selection moves its branches together. **Ctrl+Z** undoes the entire change.
- Select actors and click the folder icon beside the filter. Enter a path such as `Props/Lamps`. Use the overlapping squares to name a selection group. Click a group member to select the group. **Ctrl+click** toggles, **Shift+click** picks one member, and an empty group name removes the selected members. The transform gizmo uses the mean of the selected pivots.
- The eye hides one actor in the edit view. A lock keeps it visible and prevents picking, including through a group. Use **Ctrl+K → Show all hidden actors** or **Unlock all actors** to recover. These states leave play, simulation and exported scenes unchanged.
- Press **Ctrl+F** to filter. Combine terms such as `name:door type:mesh state:visible`, `folder:props group:lamps`, `state:locked` or `state:selected`. Terms match together. Matching descendants keep their parent rows visible. Clear the filter to restore collapsed branches.

Scenes with Outliner metadata or native component overrides use `AceScene 3`. This editor also reads versions 1 and 2. Earlier editors cannot open version 3. Other scenes keep the existing version 1 or 2 format. Standalone exports omit organization records and retain native overrides.

## Place Actors

Choose **+ Place actors** on the toolbar or press **Ctrl+Shift+A**. Search by name or type. Drag a result to the viewport to preview it. **Esc** cancels the gesture. Use the row controls to place 1–16 copies at a chosen spacing in meters. The row follows the surface tangent when surface snapping is active. The **Place** button centers the row on the camera pivot at ground height. All copies share a prefab. One undo removes the row and any prototype created with it.

![A row of three trigger volumes and their shared bounds in Details](Images/PlaceActors.png)

The list includes basic shapes, imported meshes, level prefabs, cameras, lights, box volumes, triggers and registered components and plugin actors. Light and camera shapes and box outlines appear only in the editor. Edit the numeric bounds in Details or resize a box with the gizmo. Code can query a point with `World::Contains`. The trigger flag identifies a trigger volume. Automatic physics events and dynamic point lighting are later roadmap items.

## Content Browser

Press **Ctrl+B** or choose **Assets**. Drop a static glTF or OBJ mesh, PNG or TGA into the editor. Choose [Inspect](AssetEditors.md) to preview the asset and assign textures to OBJ slots. Drag a mesh thumbnail into the viewport. Select a thumbnail to see its references, move or reimport it, or add it to a collection. The [Content Browser guide](ContentBrowser.md) explains the import limits, folder paths, saved searches and files to keep with a project.

## Details

Select an actor. Search by component, field or category and collapse unrelated sections. Select several actors to see compatible fields, with **Mixed** for different values. **Instance** changes only those actors. **Prefab** edits shared defaults. The dot marks an override. The reset arrow restores the current prefab value on an instance.

- Choose **Tint** on a mesh or **Color** on a light. Drag the RGB channels, choose a swatch or type a six-digit hex value and press **Enter**. **Apply** commits one undoable edit. **Cancel** discards it.
- Select a **Mesh** value to browse available meshes in Content. Choose a thumbnail and **Use mesh**. The magnifier locates the current mesh. Use the cube button beside the filter to switch between meshes and placeable prefabs.
- The boxes beside **Search details** open the shared component hierarchy. Select an earlier component as a parent when adding an available scriptable type. Select a child and use the link icon to attach it to an earlier component. Detach or remove eligible non-root components. The project supplies the list of registered types.
- Native fields also include light intensity, camera field of view and near and far clipping distances. Individual projects control which components affect their renderer.

## Visual classes

Open **Assets → Classes** to create an actor definition shared across levels. Edit the [component tree and preview](VisualClasses.md), save a child with a different tint or select **Edit class** on a linked placement. A level-local prefab can be copied into a class via **From actor**. Use **Create prefab** on a linked actor to make a local variant. With the new Blank 3D template, choose [**+ Interaction**](VisualClasses.md#add-behavior) for a switch you can edit and debug without adding a plugin.

## Visual scripting

With one door selected, open **AceGraph** to see its native switch event, branch, lamp and angle watch. Follow the [visual scripting guide](AceGraph.md) to wire a new behavior and step through it in play mode. The game expects a compiled standalone snapshot when scripts are present.

## Controls

| Input | Effect |
|---|---|
| Ctrl+O / Ctrl+N | Open Levels or create a level. |
| Ctrl+Shift+S | Save As and continue under a new name. Use **Levels → Save all** to save changes across tabs. |
| Ctrl+Shift+A | Open Place Actors. |
| Ctrl+B | Open project assets. |
| Ctrl+K | Search commands. Try **Validate references**, **Reimport gallery** or **Reset layout**. Enter runs the first visible result. |
| Ctrl+P / Ctrl+L | Show built projects or the output log. Selecting another project opens its own editor executable. |
| Tab / F | Switch between the two cameras or frame the selection. |
| Right drag / middle drag / wheel | Look around in place, pan or zoom in the viewport. The wheel scrolls lists over panels. |
| Alt + right drag | Orbit the current pivot. Press F first to center it on a selection. |
| Hold WASD or arrows | Move across the ground in perspective or pan the orthographic view. |
| Hold Q / E | Lower or raise the camera in perspective. |
| Tap W / E / R, L, N | Select move, rotate or scale, change between local and world axes, toggle snapping. |
| Ctrl+D / Delete | Duplicate or delete a selection. Internal references between duplicates point to their copies. |
| Ctrl+S / Ctrl+Z / Ctrl+Y | Save the scene, undo or redo. Up to 100 revisions are kept in memory. |
| Enter / Esc / Ctrl+A | Apply a field, cancel field editing or replace its contents with the next text. Clicking away commits a property. Text entry currently accepts printable ASCII. |
| F5 / F6 | Play or simulate from the current edit world. Simulation keeps free camera movement. |
| Shift+F5 | [Play in a separate window](EditorWorkspace.md#play-and-inspect) with the editor debugger attached. |
| F4 | Possess the inspected actor or eject. Use WASD and Q/E to move the actor in the play copy. |
| F7 / F8 | Pause or resume, advance one paused world step of 50 ms. |
| Space / Esc | Use the project action with the viewport focused, or stop play. |

Each open level keeps its own selection and undo history. Choose **Keep open** to switch tabs without saving, or **Cancel** to stay. **Reimport gallery** reloads [catalog assets](AssetPipeline.md) and project content from disk. The project browser discovers descriptors with editor extensions and reports a missing build if needed.

## Saved work and recovery

New levels go in `Content/Levels` relative to the project. The project startup choice lives in `Config/StartupLevel.ini`. Recovery copies, the previous level selection and the original editable level stay in `Saved/Editor/`. The Studio and Armies samples are assembled from source fixtures on first open. Their editable copies are `Studio.acescene` and `Armies.acescene`. The original source fixtures remain unchanged. Back up or share the saved scene explicitly since Git ignores this directory.

- `.acescene` stores a versioned level, prefab library, stable IDs, overrides and names. Scripted scenes also contain the editable source and instance variables. Writes publish a complete temporary file atomically. Failed loads preserve the previous file and disable normal saving. Validation reports missing mesh IDs by actor. The viewport uses pink checkered placeholders.
- The editor reads AceScene 1–4. Class links use AceScene 4. Outliner metadata, native field overrides, volumes or custom world lighting can require AceScene 3. Prefabs with volumes use AcePrefab 2. Preserve a copy for older editors.
- With autosave enabled, the editor writes `<Level>.autosave.acescene` after the delay in **Preferences → Personal** (two seconds by default) and when leaving a dirty level. If that file is newer, open **Levels → Recover**. Recovery is an undoable edit. Save explicitly to replace the main scene.
- `Layout.ini` stores the workspace on close. It also reads the original side-by-side layout format. `Cache/` and `Gallery.acepack` hold derived content. The editor tries the last good package if importing fails. Open **Output** for the diagnostic.
- `Standalone.acescene` is an export for the adjacent game executable. Keep `Gallery.acepack` beside it when using gallery assets.

Use the [Package panel](Packaging.md) to build the current scene in the background. The build takes a snapshot when you click **Package game**. Further edits and undo stay in the editor. After verification, use **Run** or **Folder** to try the game or inspect the result.

## Project extensions

The optional `editorModules` array in a project descriptor supplies the editor roots. AceBuild generates `BindProject` for the Editor target. Each extension binds a level factory, reflection types, scene extraction, camera and project actions through [Project.h](../Source/Editor/LevelEditor/Public/LevelEditor/Project.h). [WorkshopTools](../../Games/Workshop/Source/WorkshopTools) binds Studio. [RTSEditor](../Plugins/Runtime/RTS/Source/RTSEditor) comes from the enabled RTS plugin. The game and benchmark exclude editor modules.

[Project-local plugins](PluginAPI.md) can add panels to **Tools**. The Lantern example adds a switchable beacon and an undoable placement action. When opening a level saved before the plugin was installed, the first placement imports the prefab and script in the same edit. A missing component type opens the **Output** panel. Save, autosave and packaging stay blocked until you restore the missing plugin, rebuild and reopen the project.

![Lantern controls in a blank project built from the installed engine](Images/Lantern.png)

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --parallel 6
& .\Engine\Binaries\Windows\windows-debug\AceEditor.exe
```

![Two army markers in Ace Editor with the RTS module enabled](Images/RTSEditor.png)

Armies exposes the reflected marker settings and renders representative formation tiles. The two markers account for 50,000 troops. The third actor is a capture beacon. Select it to edit and export the [objective graph](Gameplay.md) for Pass. Full match editing, navigation overlays and standalone launch for edited RTS maps are future RTS work. Run `AceLauncher --check-armies` in the RTS build to verify the bulk creation path separately.

## Verification

Use `--check-editor NEW_DIRECTORY --scene FILE.acescene` to exercise a copy of an existing editor scene. Use `--check-unresolved FILE.acescene` after disabling a required plugin. This second check expects a failed load and tests the write protections on an isolated copy.

```powershell
ctest --preset workshop-debug -R 'LevelEditor|AceEditor' --output-on-failure
ctest --preset windows-debug -R 'LevelEditor|AceEditor' --output-on-failure
$bin = '.\Engine\Binaries\Windows\workshop-debug'
$test = "Engine/Saved/Editor/Run-$([guid]::NewGuid())"
& "$bin\AceEditor.exe" --check-editor $test
& "$bin\AceLauncher.exe" --scene "$test/Standalone.acescene" --check
& "$bin\AceEditor.exe" --check-window
```

`LevelEditor.Transactions` tests the document independently. `AceEditor.Session` runs the bound project, saves, reopens and repeats ten play cycles. Each stop leaves zero live play actors. The test drives the UI offscreen, including field changes, a cancelled and a committed handle drag, placement, docking, high DPI and recovery. The standalone check compares rendered pixels before and after interaction. `--check-window` uses a hidden hardware window, presents at 1440 × 900 and resizes to 1152 × 720. `--capture NEW.bmp` or `--split --capture NEW.bmp` renders a fresh sample with the Windows software driver. These commands use separate scratch directories and leave normal editing sessions alone.
