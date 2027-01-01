# AceGraph visual scripting

[Ace Editor](Editor.md) · [Native reflection](AceReflect.md) · [Worlds and prefabs](Worlds.md) · [Roadmap](Roadmap.md#engine-milestones)

In a 0.5 Blank 3D project, right-click in **Assets** and choose **Visual Class → Actor** for an editable activation graph. You can also choose **Assets → Classes → + Class** and then **+ Interaction**. The [visual class walkthrough](VisualClasses.md#add-behavior) covers the activation graph, construction preview, timers and live inspection. The Workshop example below uses project-defined events.

## Try the Workshop switch

```powershell
cmake --preset workshop-debug
cmake --build --preset workshop-debug --parallel 6
$bin = '.\Engine\Binaries\Windows\workshop-debug'
& "$bin\AceEditor.exe"
```

Select **Door left** and open **AceGraph** or press Ctrl+G. A fresh Studio loads [Switch.acegraph](../../Games/Workshop/Content/Graphs/Switch.acegraph) into the Pivot door prefab. A saved Studio retains its own graph. The original source fixture stays unchanged.

![The Workshop switch executing in AceGraph. The first door reads 64 degrees.](Images/AceGraph.png)

1. Click the small circle on **Get Opening angle**. A red circle marks a breakpoint. Press F5 and Space. The switch event chooses Open or Close and sends the switch value to **Set Illuminated** on the task lamp. Execution pauses before the angle read.
2. Press F10 to read the override. The watch shows **64**. Press F11 to set **Last angle**. The execution strip shows the actor, instruction count, stack, values and elapsed time. Switch to **Studio** to see the door and lamp. Space again drives the other branch. Continue past the breakpoint and stop with F5.
3. Select **Door right** and repeat. Its angle is **80**. Both doors run one shared program and each owns its own variables.
4. To try a change, stop and edit the left angle in Details. Play the unsaved value or use **Launch standalone**. Space in the standalone window toggles both doors. Standalone uses compiled graph data embedded in `Standalone.acescene`. Keep the adjacent cooked gallery when the level contains gallery models.

The lamp uses the most recent switch value. A locked door can decline an Open call while the switch and lamp still turn on. The visible lamp changes its surface tint. The directional scene light remains independent.

## Check a compile

Choose **Compile** to run a fresh check even if the graph is already saved. The toolbar briefly shows **Passed** or **Failed** with an attempt number. **Execution** keeps the result for this revision, including the class name, variable count on success and whether edits still need saving. Repeated clicks increment the number. Editing invalidates that result and triggers the automatic check again.

![A successful second compile of Courier after adding the IsFalling Bool](Images/CompileResult.png)

An error tied to a node focuses that node. Read the message in **Execution** and click **Find node** to return to it. Fix the issue and compile again. **Ctrl+S** saves the graph. A new Bool such as `IsFalling` holds its default until graph logic writes a value. Its name alone does not connect it to character movement.

![Failed compile with the missing Bool input highlighted and a Find node button](Images/CompileProblem.png)

## Add nodes from the canvas

Double-click a [visual class](VisualClasses.md#start-with-a-base-class) to edit its graph. Right-click empty canvas to search its node palette. Drag a pin onto empty canvas to see compatible nodes. Select one to insert and connect it in one undoable edit. **Esc** cancels the menu. Right-click a node for actions on the selection. A placed class instance keeps its graph in the class. Open the class to edit it.

AceGraph, [animation states](ContentBrowser.md#preview-an-animation-graph) and [material expressions](AssetEditors.md#make-a-two-slot-material) use the same canvas coordinates, zoom and pin checks. Each tool supplies its own node palette and rules. Animation transitions can return to an earlier state. Material expressions reject cycles. Gameplay graphs retain their execution, data and fixed-tick restrictions.

## Wire a behavior

Choose **Create prefab** on a placed door to give that instance a level-local variant. The variant inherits the component tree, current properties and the source graph. The same content card can be placed again. Use **Instance** and **Prefab** in Details for native overrides and shared defaults.

To share a [visual class](VisualClasses.md) across levels, use **Assets → Classes → From actor** on a selection with a self-contained graph. The Studio switch references another actor in the room. Keep that reference in the level or replace the external binding with a Self component before conversion. On a linked placement, choose **Edit class** in the graph toolbar to change its shared behavior.

Open the graph on the variant. Ctrl+A and Delete remove the sample nodes from that variant. The following steps recreate the behavior with the existing **Last angle** float variable.

1. Search for **Switch changed** in the palette. Drag the event onto the grid. Add **Branch**. Connect their square execution pins and then their pink boolean pins.
2. Connect True to **Open** and False to **Close**. Use the nodes under **Self**. The other actor groups bind to a specific level placement.
3. Add **Set Illuminated** from **Task lamp**. Connect both calls to its execution input, then drag the switch's boolean output to its value input.
4. Add **Set Last angle** and **Get Opening angle**. Connect the lamp's execution output to the variable setter and connect the two green float pins. Click **Compile**.
5. Break the branch's boolean connection with a click. Compile reports the branch ID. Dragging a float to the boolean input also gives a diagnostic. Restore the switch's boolean connection to run the graph again. Undo restores changes to the node layout and connections.

| Interaction | Effect |
|---|---|
| Ctrl+G, Tab | Open or leave the graph, return to a camera |
| Ctrl+F | Search by node title, group or category |
| Drag background, wheel, F | Pan, zoom around the pointer, fit all nodes |
| Click a palette result or drag it to the grid | Add a node at the center or under the pointer |
| Drag between pins, click a pin | Connect or disconnect. A value output can drive several inputs. |
| Ctrl+click, Ctrl+A, drag a selected card | Toggle selection, select all, move selected nodes |
| Ctrl+C, Ctrl+V, Ctrl+D, Delete | Copy, paste or duplicate a selection inside this graph, remove nodes |
| Ctrl+Z, Ctrl+Y, Ctrl+S | Undo, redo, save the scene with its graph source |
| F9, F10, F11 | Toggle a breakpoint, step one instruction, continue |
| Next instance | During play, cycle through live actors sharing the current graph. The debugger keeps the most recent trace for up to 64 previously visited instances. |
| F5, Space | Start or stop the play copy, send the project interaction while the view has focus |

Name a **Function** or **Custom event** in Graph details. The palette adds a **Run** or **Emit** node that keeps its binding across renames. A function shares instance variables and finishes at **Return** or the end of its path. A custom event runs on the same actor after the current handler returns. Both support one optional scalar argument. See [Reuse behavior](VisualClasses.md#reuse-behavior) for a worked example.

Use **Send to target** and **Receive** to [pass a named message](VisualClasses.md#send-a-message-to-another-actor) through a level placement’s **Target ID**. Use **Save selection as macro** to [add a reusable block to the project palette](VisualClasses.md#project-macros). Inserting the block creates new nodes and variable declarations in one undoable edit.

**Repeat** takes an integer, enters Body that many times and continues at Done. An unconnected execution output ends its path. Every branch and loop needs both outputs connected.

Add bool, int, float or text variables in Graph details. Set the default and use the eye to expose or hide an instance override. Enter `true` or `false` for booleans. Reset removes the placement's override. Hiding or removing a variable clears its overrides in the same undoable edit. Its ID stays independent of its name.

Under Components, select an existing part before adding a scriptable component to attach it there. Select the child and use a parent's link icon to change its attachment. Detach moves it to the root. The root and visible geometry stay protected. Component IDs survive hierarchy edits. Removing a dependency can leave a node unresolved. Repair the connection, undo the edit or use **Migrate pins** for a compatible field with a declared previous ID.

## Ownership and limitations

- [GraphEditor](../Source/Editor/GraphEditor) edits a prefab through [LevelEditor](../Source/Editor/LevelEditor) transactions. Edits can be saved before all wires are complete. Play and standalone export require successful compilation. Stop play to edit or recompile. Breakpoints and the clipboard live in the current editor process.
- [GraphCompiler](../Source/Developer/GraphCompiler) creates the palette from script-enabled properties, calls and events. It resolves stable IDs to instruction addresses and validates pin types, required connections, reference availability, cycles and event payload scope. The source holds node positions, notes and variable labels.
- [GraphRuntime](../Source/Runtime/GraphRuntime) checks the versioned little-endian `AceCode` stream and native permissions again. It holds generation-checked world handles and fresh instance state per play session. Node IDs map instructions back to the source. Pure values are evaluated at each use, including debugger steps.
- `AceScene 1` remains readable. Scenes with graphs use at least `AceScene 2`, with a length-delimited script per prefab and typed instance arguments resolved against its declarations. Linked classes use `AceScene 4`. Export replaces source with bytecode. Typed functions, custom events and interfaces select `AceGraph 2` and `AceCode 2`. Graphs that only use earlier operations retain version 1. The launcher runs cooked graphs without the compiler, UI or macro files.
- The presentation VM accepts up to 1,024 nodes and 128 variables per asset. Its default limits are 4,096 instructions per event, 32 nested calls or loops, 1,024 iterations per Repeat and 1,024 queued events. An additional budget of 1,024 emissions bounds chains of custom events and messages even when the queue drains between sends. A fault stops the current dispatch and clears pending events. Completed native calls stay applied to the play copy. Stopping play discards that world.
- Scalar pins cover bool, int, float and text. Native calls accept zero or one scalar argument. Object targets use stable component and placement IDs. Level-local graphs can bind a specific actor. Reusable classes use Self bindings and named interfaces. The clipboard and function calls stay local to a graph. The Workshop binding drives switch events from Space. The [capture beacon](Gameplay.md) runs its objective under the fixed-tick policy.

## Regression checks

```powershell
ctest --preset workshop-debug -R 'Graph|AceEditor' --output-on-failure
$dir = "Engine/Saved/Editor/Graph-$([guid]::NewGuid())"
& "$bin\AceEditor.exe" --check-editor $dir
& "$bin\AceLauncher.exe" --scene "$dir/Standalone.acescene" --check-graph
& "$bin\AceEditor.exe" --graph --capture "$dir/Graph.bmp"
```

The editor check changes the left angle to 53°, detaches the branch, rejects the wrong pin type, rewires, steps to the watch and checks the value. A nested 100 × 100 repeat exhausts its budget at node 11 on actor 101. Stop and Undo remain usable. Standalone runs both switch directions, reads the 53° override from the compiled copy and checks the actual lamp and door. Other tests cover the call stack, private fields, compatible renames, independent state, stale handles, malformed programs and failed recompilation.
