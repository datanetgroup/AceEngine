# Ace Engine release plan after 0.4.0

**0.5.0 Beta release candidate · 1 January 2027** · [Implementation roadmap](Roadmap.md) · [Module rules](Projects.md#schema-1) · [0.4.0 results](Benchmarks/Release-0.4.0.md)

**Proposed next release · 0.5.0 Beta.** The local preview lets you create a Character, open its event graph, give it reusable data and assign a [State Tree](CharacterAI.md) to an instance in a level. The [material editor](AssetEditors.md) and [animation state editor](ContentBrowser.md#preview-an-animation-graph) reuse graph tools and supply their own connection rules.

Keep the published 0.4.0 Beta available in Hub. Reserve 0.4.1 for a confirmed installation, data loss, packaging or compatibility fix. Use Workshop and SandboxRTS as regression projects while [M5b–M10 remain paused](Roadmap.md#game-and-scale-milestones).

## Try the 0.5 preview

![The Content Browser showing a Data Asset, a Character, an Animation Graph and a child Character](Images/CreatedAssets.png)

1. In the Content Browser, right-click empty space or a folder and choose **Visual Class**. Pick a base type, or create a child from an existing class. Keep a visible creation button for keyboard and mouse users.
2. Name the asset `Courier`. Show that exact name and a **Character** type label on its card. Hide file extensions in asset names, tabs and rename fields. Keep source filenames available for import diagnostics. Store stable IDs independently of labels and folders.
3. Double-click **Courier** to edit components, defaults and its own event graph without placing an actor. Return to the level and create two instances. Changing the parent propagates to both while instance overrides and runtime state remain independent.
4. Create a **Data Asset** in the same folder and edit its typed values. Save, reopen and move assets. Verify references, detect duplicate names and prevent an unsafe delete. Opening a 0.4 project must preserve existing classes and scripts.
5. Place two Characters and select one. Create a [State Tree](CharacterAI.md), click **Assign to selection** and save the level. Press **F6** and inspect the active path in **Details**.

| Asset or base | What it provides in 0.5 |
|---|---|
| Actor | A placeable hierarchy with a class graph, construction and activation events. |
| Pawn → Actor | A controllable actor with a camera, possession and input behavior. |
| Character → Pawn | A pawn with a body, a camera and movement settings. Physics and skinned locomotion arrive with E13 and E14. |
| Camera, light and trigger actors | Usable component presets. Automatic overlap dispatch follows E13. |
| Child visual class | Inherited defaults and graph, explicit overrides and a way to restore inheritance. |
| Data Asset | A named, reusable typed record with its own property editor. The table editor in 0.7 builds on this. |
| Animation graph | A state and transition editor for a preview. E14 supplies skeletal poses, clips and gameplay playback. |
| Blackboard | Named, typed defaults with independent memory for each agent. |
| State Tree | A hierarchy of states with entry conditions, tasks, ordered transitions and a live inspector. |
| Environment Query | Filter and rank other actors by type and distance, then preview results for a selected character. |
| Material | Typed expressions and parameter overrides, initially bound to mesh slots. |

Use the [UE5 class creation workflow](https://dev.epicgames.com/documentation/unreal-engine/creating-blueprint-classes-in-unreal-engine) and [parent choices](https://dev.epicgames.com/documentation/unreal-engine/blueprint-class-assets-in-unreal-engine) as interaction references. Separate [data records](https://dev.epicgames.com/documentation/en-us/unreal-engine/data-assets-in-unreal-engine) from executable behavior. Take the separation between [graph documents](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UEdGraph) and [connection rules](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UEdGraphSchema) as the design reference for Ace's editors, including the later [animation editor](https://dev.epicgames.com/documentation/unreal-engine/animation-blueprint-editor-in-unreal-engine).

## Module boundaries in the preview

The [roadmap](Roadmap.md#e12--asset-editors-and-rendering) reaches E12.1 in 0.4.0. The new [MaterialEditor](../Source/Editor/MaterialEditor/Public/MaterialEditor/Document.h) adds visual authoring, validation, undo and preview to the [existing compiler and slot instances](../Source/Developer/AssetTools/Public/AssetTools/Materials.h). The same [cook and reimport tests](../Source/Developer/AssetTools/Tests/MaterialTests.cpp) and [renderer variants](../Source/Runtime/RHI/Private/Shaders.cpp) still apply.

[Visual classes](VisualClasses.md) keep their stable IDs, inheritance and overrides. The editor reads both the original class library and the new version with folders and base types. The [PlayerControl](../Source/Runtime/PlayerControl/Public/PlayerControl/Controller.h) runtime module shares possession, movement and camera behavior between the editor and supported games.

- [GraphCanvas](../Source/Editor/GraphCanvas/Public/GraphCanvas/Graph.h) provides pan, zoom, framing, typed pins and connection checks. [GraphEditor](../Source/Editor/GraphEditor/Public/GraphEditor/Board.h) owns gameplay editing and contextual node creation. Materials use expression graphs. Animation states allow transitions in both directions. The deterministic gameplay profile keeps its restrictions.
- [AssetEditor](../Source/Editor/AssetEditor/Public/AssetEditor/Inspectors.h) accepts project and plugin inspectors that describe controls using value snapshots. [EditorUI](../Source/Editor/EditorUI/EditorUI.acemodule) handles input, drawing, [tab history](../Source/Editor/EditorUI/Private/AssetTabs.cpp) and command routing. [Definitions](../Source/Editor/AssetEditor/Public/AssetEditor/Definitions.h) own validation and storage for data, animation and AI assets. The [AgentAI runtime](../Source/Runtime/AgentAI/Public/AgentAI/Session.h) evaluates cooked programs independently of the editor and renderer.
- [SDK packaging](../Source/Programs/AceBuild/Private/Distribution.cpp) still selects engine libraries through the bundled examples. The [distribution test](../Build/CheckDistribution.cmake) checks that the new modules and public headers ship. Move to explicit SDK module selection in 0.6.0 so an unused optional module can ship independently of the examples.

## 0.5.0 work order

All seven checkpoints have a local implementation. [Candidate checks](Benchmarks/Development-0.5.0.md) record the evidence and remaining release work. The character graph now reports each [manual compile](AceGraph.md#check-a-compile), including a second compile of an unchanged class. The [release notes](Releases/0.5.0.md) cover installation, migration and Beta limitations.

| Step | Work | Evidence to review |
|---|---|---|
| 1 · Content Browser | Unify browsing, add the creation menu and base picker, reuse the existing class library and add typed data assets. | Right-click in two folders, cancel, create, rename and reopen. Names have no file suffix. Existing actor links survive. |
| 2 · Class graphs | Open a class directly in its own editor. Add the common canvas and connection rules, contextual node creation, per-document editing and a second graph type for animation states. | Create and edit a Character without a level placement. Change a child, undo, compile, debug two instances and verify that an animation graph rejects an actor node. |
| 3 · Prove the extension API | Introduce a small editor-only inspector interface. Adapt the texture inspector. Add a read-only mesh slot inspector from a project plugin using the installed SDK. | Independent undo and tab switching still work. Enable and disable the plugin with a rebuild. No changes to EditorUI are needed for the plugin. |
| 4 · Build the material editor | Use the shared graph tools in an editor-only module. Open from a mesh slot. Expose color and scalar parameters and preview opaque, masked and translucent surfaces. | One master graph drives two slots. Changing an override leaves the other slot intact. Undo, redo, save, reopen and reimport preserve the result. |
| 5 · Protect edits and previews | Keep invalid edits in a draft. Highlight the failing node or output, preserve the last good preview and block publishing invalid data. Show shader failures with the affected variant. | Break a connection, create a cycle and remove a bound slot during reimport. Recover without losing the saved graph. Moving a node changes no cooked output. |
| 6 · Upgrade and ship | Update the [distribution](../Build/CheckDistribution.cmake) and [Hub](../Source/Programs/AceHub/Tests/Checks.cpp) tests that assume 0.4. Upgrade a real 0.4 project and plugin. Run all three walkthroughs from an installed SDK. | A failed upgrade leaves the original intact. The migrated project builds and ships. A copied game runs without the editor, shader compiler, source artwork or SDK. |
| 7 · Character AI | Add a Blackboard, a hierarchical State Tree and an Environment Query as reusable project assets. Use Unreal Engine 5.7 as an interaction reference. | Give one character a tree. Move into range, leave, return, possess the agent and run the same decisions in a packaged game. See the [AI plan](#character-ai-in-05). |

### Character AI in 0.5

Follow the [two-character walkthrough](CharacterAI.md). Assign the starter tree to Scout, let Courier approach, inspect the target and follow the active path. When Courier leaves range, Scout investigates the last observed position for a limited time and then returns home. Changing the Blackboard default affects the next run. Stopping play discards runtime memory.

Use the [Blackboard keys](https://dev.epicgames.com/documentation/en-us/unreal-engine/behavior-trees-in-unreal-engine?application_version=5.7), [StateTree selection and transitions](https://dev.epicgames.com/documentation/en-us/unreal-engine/overview-of-state-tree-in-unreal-engine?application_version=5.7) and [Environment Query generators and tests](https://dev.epicgames.com/documentation/en-us/unreal-engine/environment-query-system-overview-in-unreal-engine?application_version=5.7) in Epic's UE 5.7 documentation as design references. Ace uses a State Tree as its decision editor. Defer a separate Behavior Tree editor until a project demonstrates a need for both.

Keep decision code independent of rendering and editor UI. Cook the referenced settings into the standalone scene. This first controller moves directly in open space. Navigation and collision need dedicated integration. M8 still owns fair visibility, command validation, replay and the skirmish opponent. Require separate scale measurements before assigning a controller per RTS unit.

### The release demonstration

From Hub, create a Blank 3D project outside the checkout. Import the included `Medallion.obj` and `Arrow.tga`. Create an **Enamel** material, give **Inset** a teal finish and **Rim** a metallic gold finish, then place the model in a level. Break a pin, inspect the error and repair it. Restart, reimport the model and package from the editor. Verify both finishes in the copied game. Complete the whole sequence through the graphical tools.

Keep this first release to mesh-local graphs and the existing surface variants. Defer project-wide material libraries, arbitrary shader code, dynamic plugin loading and a renderer rewrite.

## What modularity means for these releases

| Owner | Responsibility | Test that protects the boundary |
|---|---|---|
| EditorUI | Windows input, docking, tab lifetime and routing commands to the active inspector | Register a new inspector from a project plugin using public headers. Reject duplicate registration and close a tab without leaving callbacks behind. |
| Inspector modules | Tool-specific controls, drafts, undo operations and preview requests | Test edits without opening a native window. A private implementation change recompiles the affected module and relinks the editor without rebuilding the runtime. |
| AssetTools and AceCook | Shared validation, compilation, dependency tracking and cooking | Compare editor and cook results. Reimport one texture and verify unrelated outputs and C++ objects stay unchanged. AceCook loads no editor UI. |
| Assets, Renderer and RHI | Cooked parameters, draw submission and shader execution | Both games ship with runtime modules only. The headless benchmark stays free of graphics, windows and editor modules. |

Keep [static plugin composition](Architecture.md#project-composition) and use the existing AceBuild dependency checks. Keep Win32 handles, Direct3D types and private workspace headers out of the inspector API. In 0.6.0, declare supported SDK module roots independently of which examples are copied. Prove it by building an external plugin against an SDK packaged without examples.

**0.4.0 baseline.** AceBuild lists 19 modules in the Workshop editor and 13 in its shipping game, 20 and 16 respectively for SandboxRTS, and 11 in the headless AceBench target. Review changes by module and purpose. A smaller count alone does not demonstrate independence.

**0.5.0 preview.** Workshop lists 24 editor modules and 15 client modules. SandboxRTS lists 25 editor modules and 16 shipping modules. Both editors use GraphCanvas, AssetEditor, MaterialEditor, PlayerControl and AgentAI. Workshop also links PlayerControl and AgentAI into its client. The headless benchmark remains at 11 modules.

## Release sequence

Treat 0.5.0–0.8.0 as the proposed editor plan. Reassess after each release. Splitting E12.4 puts a usable data editor in developers' hands before effects depend on it.

| Version | Roadmap and scope | Release demonstration |
|---|---|---|
| **0.5.0** | E11 extensions, E12.2 and character AI · Content Browser, shared graph tools, material editor, Blackboard, State Tree and Environment Query | Debug a Character, preview animation states, ship the two-finish medallion and run a second character that finds, follows and loses a target. |
| **0.6.0** | E12.3 · Editable lights, shadows, exposure and post-processing volumes. Explicit SDK module selection. | Light a Workshop room, compare fixed-camera editor and game captures, and record CPU and GPU cost per effect. Build a plugin without bundling the examples. |
| **0.7.0** | E12.4, part 1 · Typed data tables, import, stable row references and validation | Implement the table editor through the extension API. Drive two lamp colors from rows. Locate a broken reference before cooking. |
| **0.8.0** | E12.4, part 2 · Particle emitter graph, timeline preview and GPU limits | Drive a looping lamp effect from a row. Run the [two-map editor test](Roadmap.md#end-to-end-editor-test) through Hub, restart, play and standalone packaging. |

### Later direction

These are planning targets. Confirm the scope once the preceding workflow ships.

| Version | Scope | Demonstration |
|---|---|---|
| **0.9.0** | E13 · Optional physics and collision | Drop a body through a trigger, inspect one entry and exit, raycast and reset. Run the benchmark with physics disabled. |
| **0.10.0** | E14 · Skeletal animation and a first sequencer | Blend idle and walk on an original rig, fire one event, scrub and compare a packaged camera cut. |
| **0.11.0** | E15 · Terrain, foliage, splines and cell streaming | Undo an edit across a cell boundary and replay a camera route while tracking memory and hitches. |
| **0.12.0** | E16 · Widgets and action mapping | Navigate a settings screen by controller and retain a remapped action after restart. |
| **0.13.0** | E17 · Spatial audio and mixing | Trigger a lamp sound and repeat play and stop without accumulating voices. |
| **0.14.0** | E18 · Profiling, source control and safe editor rebuilds | Trace a slow frame and recover from a failed C++ build with unsaved edits intact. |
| **0.15.0** | E19 · Local networking experiment | Compare two clients under latency, loss and reconnect before choosing a networking model. |

## Release checks

- **Compatibility.** Projects and plugins target a major.minor series. [AceBuild](../Source/Programs/AceBuild/Private/Upgrade.cpp) already recognizes 0.4 → 0.5. Add and test each later migration before releasing its destination SDK. Keep the original, backups and a migration report. Test side-by-side installations.
- **Regression tests.** Run the [five build presets](Building.md), a build with tests disabled after dependency changes, Workshop without RTS, SandboxRTS replay and the external plugin tests. Record a performance budget before changing a measured path. Rerun the affected [50,000-unit headless tests](ScaleTests.md) for simulation changes. Keep 75,000 diagnostic and report rendering separately.
- **Distribution.** Build both Windows ZIPs from the exact commit to be tagged. Check the version and hashes before publishing. Use a numeric tag and GitHub's prerelease flag for Beta. Verify all three [release assets](Releases.md) and install through the public Hub after publication.
- **Stable release decision.** Keep the next release in Beta while the [clean Windows player and developer checks](Roadmap.md#clean-windows-checks) remain open. Revisit 1.0 once the full authoring workflow, SDK extension API and upgrade path have independent evidence.
