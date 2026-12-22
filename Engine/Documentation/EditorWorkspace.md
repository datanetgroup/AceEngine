# Ace Editor workspace

[Ace Hub](AceHub.md) · [Content Browser](ContentBrowser.md) · [Visual classes](VisualClasses.md) · [Levels](#levels) · [Preferences](#preferences)

Start in [Ace Hub](AceHub.md#first-project) with **Blank 3D → Create and open**. Choose **Workshop** instead to explore a furnished room with working doors. The following shortcuts are the defaults. Press **Ctrl+K** to find a command by name.

## Place actors

1. Press **Ctrl+N**, type `Observatory` and press **Enter** to save an empty level.
2. Open **Place actors** with **Ctrl+Shift+A**. Drag a box into the viewport. The preview follows the pointer. Release to place it or press **Esc** to cancel. **Place** centers the selection at the camera pivot on the ground.
3. Pick the box in **Outliner**. Click its viewport tab and tap **W**, **E** or **R** to select the move, rotate or scale tool. Press **F** to frame the selection. Change its tint in **Details**. **Ctrl+Z** undoes an edit and **Ctrl+Y** redoes it.
4. Turn on **Surface** to align new objects with a surface under the pointer. Set **Row** to 3 and adjust **Spacing (m)**. Drop the row on the box. One undo removes the entire row.
5. Press **Ctrl+B** to open [Assets](ContentBrowser.md). Drop a supported static glTF or OBJ model and its images into the editor or use **Import**. Choose [Inspect](AssetEditors.md) to check scale, UVs and textures. Drag the model from Assets to the viewport. Press **Ctrl+S** to save.

![Three box triggers selected together in the Workshop editor](Images/PlaceActors.png)

Place Actors also lists level prefabs, cameras, lights, volumes and registered project or plugin actors. The camera, light and volume outlines are editor helpers. Code can test whether a point is inside a volume with `World::Contains`. A trigger is a marked volume. Automatic physics events and dynamic point lighting are still planned.

## Reuse an actor across levels

In **Assets → Classes**, select **+ Class** or choose a single actor in the level and click **From actor**. Use the [visual class editor](VisualClasses.md) to assemble components, edit shared defaults and set up an AceGraph script. Place the class in several levels. Child classes and individual placements keep their own overrides when you save new parent defaults.

## Navigate and organize

- Hold **WASD** or the **arrow keys** to move across the map without a mouse button. After using a panel, finish any text entry and point back at the viewport before pressing a movement key. Your selection stays intact. In perspective, **Q/E** lower and raise the camera. In an orthographic view, **W/S** pan up and down the screen. A quick tap of **W** or **E** still selects a transform tool.
- Right-drag to look around from the camera's current position. Hold the right mouse button with **WASD** and **Q/E** to fly along the camera axes in perspective. Hold **Shift** for four times the speed. Click the speed in the header or press **+** and **−** to adjust it. Flight uses meters per second. Map movement also scales with zoom.
- Middle-drag to pan and scroll to zoom. To inspect an actor from several sides, select it, press **F** to frame it, then hold **Alt** and right-drag to orbit the framing point.
- Press **Ctrl+Space** for two simultaneous views. **Tab** changes the active view. Pick a projection in its header, or press **3**, **4** or **5** for front, right or top. Use **Shift** for the opposite side. The views share selection and undo.
- Press **Ctrl+F** to filter the Outliner. Use the eye to hide an actor and the lock to keep it out of selections. Organize actors with folders and groups. Drag onto a parent to change the hierarchy while keeping the world pose.
- Search **Details** by field or category. Edit an instance to override it, or select **Prefab** to change the shared defaults in this level. Use the reset arrow to remove an override. The magnifier locates a referenced mesh.
- Select a sender and drag a receiver from the Outliner onto **Target ID** in Details. The field shows the linked actor’s number and name. Click the link to select it, or enter `0` to disconnect it. Use this link to [send a graph message](VisualClasses.md#send-a-message-to-another-actor).

## Play and inspect

Select one actor, then try these controls. Play uses a copy of the active level, including unsaved edits. You can inspect runtime values in **Details** and [follow the graph](VisualClasses.md#build-and-debug-a-graph) while the scene runs.

| Control | Effect |
|---|---|
| **Play** · F5 | Start in the active viewport. In split view the active camera follows the controlled actor. |
| **Play window** · Shift+F5 | Open a second window using the active camera. Leave AceGraph open in the editor and give the play window focus for input. The windows share one running world. |
| **Simulate** · F6 | Start with free camera navigation. |
| **Possess** · F4 | Follow the inspected actor. In the play view use **WASD** to move horizontally relative to the camera and **Q/E** to move down or up. Speed comes from the viewport’s m/s setting. |
| **Eject** · F4 | Release control and return to a free camera. Pick another actor in the Outliner and press F4 again to control it. |
| **Space** | Send the project’s interaction to the controlled actor, or to the current selection when no actor is possessed. |
| **F7** and **F8** | Pause or resume the world. While paused, advance one 50 ms step with F8. Graph breakpoints use **F10** and **F11** for instruction step and resume. |
| **Stop** · F5 or Esc | Discard runtime changes and restore the original cameras and selection. Closing the play window also stops the session. |

Possession is an editor movement tool. It moves the actor’s transform in the play copy and does not apply collision constraints. Changing the live selection in the Outliner or using **Next instance** in the graph leaves control with the possessed actor. **Launch standalone** runs the project executable in its own process.

## Levels

Open **Levels** with **Ctrl+O**. Select a row to open the map. A tab appears for each open level when more than one is open. An orange dot marks unsaved work. Scroll the tab strip to reach more tabs.

![Levels showing the open Observatory and Annex tabs with Annex selected as startup](Images/Levels.png)

| Action | Result |
|---|---|
| **New level** · Ctrl+N | Save a new empty map. Use up to 48 letters, digits, spaces, hyphens or underscores. |
| **Duplicate** | Save a copy of the active level including the current edits. Keep the original open. |
| **Save As** · Ctrl+Shift+S | Continue editing under a new name. The old file stays in place. |
| **Import scene** | Choose an existing `.acescene` to copy into the project. Its mesh IDs and component types must be available in the destination. |
| **Save all** | Check all dirty tabs for changes on disk and invalid references before writing. Each file is saved separately. |
| **Set as startup** | Save the selection in `Config/StartupLevel.ini`. Save edits to the level first. |
| **Launch startup** | In standalone scene projects, run the last saved startup map in the game executable. |

Try **Duplicate** and name the copy `Annex`. Open it, change **Sun intensity** or rotate the direction by 45 degrees in **World settings**, then save. Set Annex as startup. Move the imported model to another folder in [Assets](ContentBrowser.md), reopen the project and check both maps. The model keeps its ID. World lighting belongs to each level. The Blank 3D template uses those settings in the editor and game. Existing custom renderers need to read the map's settings to reproduce them.

When switching away from unsaved edits, choose **Save and switch**, **Keep open** or **Cancel**. Each tab keeps its own undo history while open. Save a tab to reveal its close button. If another program changed the file, use **Save As** to keep both versions.

### What gets launched

- On restart the editor opens the chosen startup level. Without a project selection it remembers the last level you closed.
- **F5** plays the active edit in an isolated world. Press it again to stop. **Package game** takes a snapshot of the active edit when you click the button.
- For scene projects, command-line packaging uses the configured startup level unless you pass `--scene`. With neither selection it uses the project's original definition. A game built from a scene contains the selected map. Other open tabs stay in the editor.

### Saves and recovery

Named levels live in `Content/Levels`. Share them with `Content/Assets`, `Content/Classes`, the startup selection and required plugins. The original project level still saves to `Saved/Editor/<Level>.acescene`. Use **Save As** to put a copy in shared content.

With recovery enabled the editor writes `Saved/Editor/<Level>.autosave.acescene` after the configured delay and when leaving a dirty level. A newer copy enables **Recover** in Levels. Inspect the result, undo to return to the saved level or save to accept it. Closing the editor with unsaved tabs prompts you to save. With recovery disabled, closing without saving loses those changes.

**Compatibility.** This editor reads AceScene 1 and 2. Outliner metadata, native field overrides, volumes or custom world lighting can require AceScene 3. Linked visual classes use AceScene 4. Prefabs with volumes use AcePrefab 2. Keep a backup before saving for use with an earlier editor that cannot read the new formats.

## Preferences

Click the sliders at the upper right. Use the reset arrow next to one preference to restore that value.

![Personal preferences showing the Ember theme and viewport controls](Images/Preferences.png)

- **Workspace** manages layouts for this project. Drag Outliner, Details, Content or Output by its tab onto another tab strip to group panels. Drop into open space to float one. Close a floating window to dock it. Type a layout name, press **Enter** and choose **Save layout**. Select a saved layout with the arrows and choose **Load layout**.
- **Personal** changes the theme, look sensitivity, vertical look, wheel direction and recovery. Look sensitivity and inversion apply to both free look and orbit. The autosave delay defaults to two seconds and accepts 1–3600 seconds.
- **Shortcuts** lets you select a binding and press **Ctrl** with a letter, digit or Space. **Shift** is optional. **Esc** cancels. Conflicts identify the other command and leave the old binding in effect.

Personal settings and shortcuts live in `%LOCALAPPDATA%\Ace\Editor\Preferences.ini`. Layouts stay under the project's `Saved/Editor` folder. Changing a theme or shortcut leaves the level and its world settings intact.
