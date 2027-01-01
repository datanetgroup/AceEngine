# Visual classes

[Editor workspace](EditorWorkspace.md) · [Content Browser](ContentBrowser.md) · [Creating a plugin](PluginAPI.md)

A visual class is an actor definition shared across a project. Its root owns the component hierarchy, default properties and optional AceGraph script. A child inherits those defaults and can override individual fields and the script. Each placed actor can override fields again.

## Start with a base class

In a 0.5 Blank 3D project or Workshop, open **Assets** with **Ctrl+B**. Right-click the destination folder, choose **Visual Class**, pick a base and enter a name. The class opens in its own AceGraph editor before you place anything. Each root class gets an **Activate → Set Highlighted** graph. Choose **Preview** to change components and defaults, then **AceGraph** to change behavior.

| Base | Initial components and behavior |
|---|---|
| Actor | A box mesh and actor events. |
| Pawn | A controllable actor with a camera, movement component and exposed `Move speed` variable. |
| Character | A Pawn with a block figure, eye-level camera and movement along the ground plane. |
| Camera actor | A camera and a visible marker. |
| Point light | A light component and a marker. Full lighting controls follow in E12.3. |
| Trigger volume | A query volume and a marker. Physics overlap events follow in E13. |

![The Courier class graph drives highlighting on activation and sets speed when play begins](Images/CharacterGraph.png)

Create `Courier` from **Character**, then **Save class** and **Back to level**. Right-click its card and choose **Create child class**. Name the child `Scout`. Change the default **Move speed** in Scout's graph, compile and save. This creates a graph override. The parent still has its original default. You can also leave the graph inherited and [apply a preset](ContentBrowser.md#apply-a-data-asset) to individual placements.

Place a Pawn or Character, select it and press **F5**. **F4** toggles possession. Move with **WASD**. A flying Pawn also accepts **Q/E** for height. In the Workshop and Blank standalone clients, press **Tab** to cycle between pawns. Ground movement constrains the vertical axis. Collision and skeletal animation are later milestones.

## Make a beacon

1. Open a project from [Ace Hub](AceHub.md). Choose **Assets → Classes** or search **visual classes** with **Ctrl+K**.
2. Click **+ Class**, enter `Beacon` and press **Enter**. A box opens in an isolated preview. To start from an existing actor, select it in the level and choose **From actor**. This copies its resolved components and prefab graph. The original actor stays in its level.
3. Select **Mesh #1** in **Components**. Choose **+ Spindle** on the bottom shelf. Set the new component’s **Y** offset to `0.9`. Use the **Tint** field for mesh #2 to pick a color. Press **F** to frame the selected component or scroll to zoom.
4. Choose **Save class** and **Back to level**. Select the Beacon card and choose **Create child class**. Name it `Brass beacon`. Change mesh #1’s tint to `#FFBB60` and save.
5. Return to the level and drag the **Brass beacon** card into the viewport. For placement at the view pivot, click **+ Place**. You can also find the class in **Place actors** and drag a row into the viewport. Save the level, duplicate it in [Levels](EditorWorkspace.md#levels) and open the copy.
6. In **Assets → Classes** select the parent and choose **Edit class**. Click its **Mesh** value, select a different mesh and choose **Use mesh**. Save. Both levels now use the new geometry while the child keeps its tint.

![Editing the components and defaults of a Beacon class](Images/VisualClass.png)

To use your own static geometry, return to **Assets** and [import and inspect a mesh](AssetEditors.md). Assign the texture to an OBJ slot before choosing the mesh in the class. The class stores the mesh ID. Reimporting the asset updates all uses of that ID while preserving class tints and placement transforms.

## Edit a class or a placement

Select a component in the tree or click its geometry in the root preview. Point at the preview and tap **W**, **E** or **R** to select the move, rotate or scale tool. Hold the arrow keys to move the camera. The gizmo works in world or local space. The numeric offset is relative to the parent. **Esc** cancels a drag. **Ctrl+Z** undoes a completed drag including the movement of attached children.

Select a component before adding one to attach the new part below it. Use the link on an earlier component to reparent the selected part. **Detach** keeps its world pose. **Remove** is available for childless parts other than the first component. Edit inherited structure in the parent class. The button above a child preview opens its parent once the child is saved.

Select a placed actor and edit **Instance** in Details to change only that placement. Use the reset arrow on an overridden field to inherit the current class value. **Edit class** opens the shared definition. **Create prefab** makes a separate level-local variant.

![A child placement in the North level with inherited mesh and overridden tint](Images/ClassBrowser.png)

## Add behavior

In a project created with the updated **Blank 3D** template, you can make a switch without a plugin.

1. Open a root class that has no graph. On the lower shelf click **+ Interaction**. This adds an **Actor events** component and connects **Activate** to **Set Highlighted**. Both the execution pins and the boolean pins are connected. One undo removes the change.
2. Choose **Preview**. In Details change **Highlight color**. Save and return to the level. Drag two instances into view and select one.
3. Press **F5**, then **Space**. The selected actor switches color. Press **Space** again to restore the original appearance. Use the Outliner to inspect another actor and the **Activate** toolbar button to send it input. Press **F5** to stop.

![A starter activation graph in the class editor](Images/Interaction.png)

### Build and debug a graph

The node palette for **Actor events** has four events. Drag an event and an action into the graph. Connect their square pins to define execution order. Each event needs a connected action. Click **Compile** to find incomplete connections.

Each manual compile shows **Passed** or **Failed** in the toolbar and a numbered result in **Execution**. A diagnostic can take you back to the affected node. A new variable stores the default you assign. To make a Bool such as `IsFalling` change during play, add logic that writes it.

![Compile feedback for a saved Courier class with two variables](Images/CompileResult.png)

You can also assign a [State Tree](CharacterAI.md) to a placed Pawn or Character. Each instance keeps its own target and memory.

| Event | When it runs |
|---|---|
| Construction | On a fresh copy when the class preview rebuilds, and before play starts. Connect it to **Toggle highlight** and click **Rebuild preview** twice. The result should be identical. |
| Begin play | Once per instance after construction. Editing the class does not send this event. |
| Activate | On Space or the activation command. Its boolean output is the opposite of the current highlight. **Input enabled** can be changed per actor. |
| Timer elapsed | While playing, at the **Timer interval** in milliseconds. Set it to `500` and connect **Toggle highlight** for a blinking actor. Zero disables the timer. |

Construction can read and write Self properties. It can call the built-in highlight toggle. Project callbacks are unavailable during construction. The preview does not rewrite defaults or add components. A timer pauses at a breakpoint or when you pause the world. Missed intervals after a stall count as one event.

Projects can also supply scriptable components through a [plugin](PluginAPI.md). In a blank project with the Lantern plugin enabled, select the supplied signal and choose **From actor**. The resulting class includes the signal’s component tree and graph. Open **AceGraph** or press **Ctrl+G**. Keep script targets on **Self**. A link to a particular level actor prevents the class from saving.

A child uses its parent’s graph until you save a different graph in the child. To restore inheritance, click **Preview → Use parent graph** in the child. **Ctrl+Z** restores the override. Save the class to publish the change.

Place two instances in a level. Select one, press **Ctrl+G** and click a breakpoint on a node. Press **F5**, then **Space** in a project with an activation action. Use **F10** to step and **F11** to continue. Stop with **F5**. **Edit class** on the graph toolbar opens the shared definition. Set instance variables on the placement in the level.

![Construction, Begin play, activation and timer events on one actor](Images/LiveGraph.png)

During play, **Next instance** in AceGraph switches between actors using the same graph. Each instance has its own watches. A breakpoint pauses execution on the selected instance. The Outliner changes the read-only Details view without changing your editor selection. Stop returns to the original selection.

Use **Shift+F5** for a [separate play window](EditorWorkspace.md#play-and-inspect). Press **F4** to possess a switch. Leave the graph open on the other screen or beside the play window. You can inspect a different instance while the possessed switch still receives input. Press **F4** again to eject.

![Inspecting a live switch and its highlight in the editor](Images/LiveDetails.png)

Older projects keep their existing startup code and input bindings. To add the built-in events, follow the updated Blank template. Register `Graph::RegisterActorEvents` with the editor and client registries, send `Session::BeginPlay`, `Activate` and `Timers`, and run the queued events. Use `Graph::Highlight` when extracting the actor’s render items.

## Reuse behavior

Open the switch class and choose **AceGraph**. Click the two wires between **Activate** and **Set Highlighted** at the input pins to disconnect them. Keep both nodes. The left half of this example replaces the direct connection with a function and a custom event.

1. Add **Function (bool)**. In **Graph details**, set **Name** to `Update switch`. Add **Custom event (bool)** and name it `Change light`.
2. Search the palette for **Run Update switch**. Connect **Activate** to it. Connect both the square execution pins and the round value pins.
3. Add **Emit Change light**. Connect **Update switch** to it using both wires. Connect **Change light** to **Set Highlighted** the same way. Compile and save the class.
4. Open a placement’s graph. Put a breakpoint on **Emit Change light**, press **F5** and activate the switch. The call stack shows the **Run** node. **F11** resumes the function and delivers the event.

![A typed function calling a custom event in the Amber switch class](Images/GraphCalls.png)

**Run** executes the function immediately. It returns control at **Return** or the end of the function path. **Emit** queues a new event on the same actor after the current handler finishes. Each entry can take one bool, int, float or text value, or no argument. Use an instance variable to keep a result. Renaming an entry preserves its calls. Deleting it marks the broken call when you compile.

While paused, click a caller under **Call stack** or a value under **Watches** to locate its node. The yellow outline stays on the current instruction. Press **F** to see the whole graph again.

![A call stack and boolean watches at the Emit Change light breakpoint](Images/PlayStack.png)

## Send a message to another actor

Use the **Interfaces** group to connect a switch and a lamp without storing level-specific actor numbers in a class.

1. Create a `Lamp` class with **+ Interaction**. Delete **Activate**, add **Receive (bool)** and set **Name** to `Power`. Connect both outputs to **Set Highlighted**. Save and return to the level.
2. Create a `Wall switch` with **+ Interaction**. Keep the starter wiring. Add **Send to target (bool)** and set **Name** to `Power`. Connect the square output of **Set Highlighted** to the send node. Connect the round output of **Activate** to its boolean input as a second wire. Save and return.
3. Place a lamp and a switch. Select the switch. Filter **Details** by `Target ID` and drag the lamp’s Outliner row onto the field. The switch stays selected. Give a second switch its own lamp by repeating this step.
4. Press **F5** and activate a switch twice. Only that switch and its linked lamp should change color. Stop with **F5**. Enter `0` in **Target ID** to clear the link.

An unlinked sender skips delivery. A linked receiver must match the name exactly and accept the same pin type. A mismatch prevents play and cooking and identifies the sender and node. Construction cannot queue events or send messages.

## Project macros

**Ctrl+click** to select a group of nodes. In **Graph details**, click **Save selection as macro**, name it and press **Enter**. In another graph, search for the name and drag the **Project macro** onto the canvas. **Ctrl+Z** removes the entire insertion.

- Each insertion is an independent editable copy. Later changes to one copy leave the others alone. Only wires between selected nodes are copied. Reconnect any exposed pins after insertion.
- Include the function or custom event for each **Run** or **Emit** you select. Use Self components and interfaces for reusable blocks. The editor matches a component by its original ID and type or by a unique matching type. Missing or ambiguous bindings cancel the insertion.
- Referenced variables get fresh IDs and keep their defaults. If a name is taken, the copy gets a numbered suffix. The macro stays in `Content/Graphs/Macros/<Name>.acemacro`. Choose a new name to save a revision.
- These tools apply to presentation graphs. The deterministic fixed-tick profile keeps its existing node set.

## Saving and sharing

- Version 2 of the class library stores the base and folder. Version 1 entries load as Actors in the root. Keep a separate copy for older editors before saving with 0.5.
- Share `Content/Classes/Library.aceclasses` with `Content/Levels`, project assets, the startup selection and required plugins. Class IDs stay independent of the local prefab IDs in each level.
- A class save validates the parent, children, saved levels and open undo histories. An incompatible override or a library changed by another editor prevents the write. Fix the conflict before retrying. Class changes do not mark the linked levels dirty.
- **Back to level** offers save, discard and cancel for an edited class. With recovery enabled, drafts are stored in `Saved/Editor/ClassRecovery` by class and revision. **Recover draft** restores a draft as an undoable edit.
- Linked levels use AceScene 4. Earlier editors cannot open that format. Keep backups before sharing files with older installations. Opening and cooking resolve class links against the project library. A missing class stops the operation.
- Typed functions, custom events and interfaces use AceGraph 2 and compile to AceCode 2. Older graphs keep their original format until they use these features. Share `Content/Graphs/Macros` if other authors need the same palette entries.
- Cooking exports the resolved component trees, instance overrides and compiled graphs. The standalone game does not need the class library or editable graph files.
