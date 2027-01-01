# Ace Engine implementation roadmap

[Overview](../../README.md) · [Release plan](ReleasePlan.md) · [Engine milestones](#engine-milestones) · [Editor roadmap](#editor-roadmap) · [Game and scale milestones](#game-and-scale-milestones) · [Architecture](Architecture.md)

**Active work · 0.5.0 Beta release candidate** · The published 0.4.0 Beta covers E10, E11 and E12.1. The [0.5 checkpoints](ReleasePlan.md#050-work-order) add [class creation](VisualClasses.md#start-with-a-base-class), Data Assets, animation states, shared graph tools, the E12.2 material editor and [character AI](CharacterAI.md). Keep Workshop, SandboxRTS, replays and headless benchmarks as regression projects while M5b–M10 remain on hold.

**Goal** · A developer opens Ace Hub, creates a blank project, imports a model, assembles a reusable actor, scripts an interaction, builds a level and ships it from the editor. After installing the SDK and supported compiler, they can complete that workflow without a terminal, handwritten descriptors or a source checkout. C++ and the command-line tools remain available for extensions, debugging and automation.

## How to follow the plan

E milestones prove reusable engine capabilities. M milestones record the game and scale work. Check a box after the implementation and its tests pass. For each exit, record the build, commands or editor actions, observed result and remaining limitations. Keep a failing scenario as a regression test.

**Available today** · [Ace Editor](Editor.md) already supports selection, transforms, docking, undo, autosave and isolated play. [AceGraph](AceGraph.md) can compile and debug a prefab interaction. [AceBuild](AceBuild.md) creates external projects and packages them against an [installed engine](InstalledEngine.md). Editors are built per project. The editor keeps multiple levels open with independent undo histories. The [Content Browser](ContentBrowser.md) shares assets across them. [Ace Hub](AceHub.md) starts project-specific editors from a desktop window. E11–E19 extend the authoring workflow.

| Order for one developer | What to demonstrate |
|---|---|
| Foundation · E0–E9 and M5a | Build, edit, script and package two independent projects. Repeat the [clean Windows checks](#clean-windows-checks) when a separate machine is available. |
| 1 · E10 | Open an installed engine, create a project and launch the right editor. |
| 2 · E11.1–E11.8 | Arrange a workspace, import assets, place actors and manage multiple levels. |
| 3 · E11.9–E11.11 | Author a visual class, reuse it across levels and debug live instances. |
| 4 · E12 | Inspect a mesh, author a material and light a scene. Run the [end-to-end editor test](#end-to-end-editor-test). |
| 5 · E13–E15 | Add collision, animation, cinematics and world-building tools. |
| 6 · E16–E17 | Author the interface, input and sound inside the editor. |
| 7 · E18–E19 | Profile and rebuild a project, then inspect two local clients in a small engine test. |

This order sets priorities. The [editor roadmap](#editor-roadmap) lists the dependencies. Keep [Debug and Release checks](Building.md), the existing Pass replay and the graphics-free build working. Rerun the relevant [scale tests](ScaleTests.md) when a change touches measured work.

### Game and scale milestones

**Paused after M5a.** The table preserves the original dependency order for a future return to game development. SandboxRTS remains a Windows test client for the 20 Hz simulation and the 50,000-unit workload. Keep project-specific rules outside generic engine modules.

| Milestone | Depends on | What we can demonstrate |
|---|---|---|
| M0 · Workspace | Starter | Build, test and launch a console program |
| M1 · Simulation | M0 | Replay a 100-unit exercise exactly |
| M2 · First scale proof | M1 | March 50,000 active units and measure 75,000 |
| M2.5 · Foundation review | M2 | Reproduce M2, catch regressions and establish module conventions |
| M3 · Movement | M2.5 | Navigate obstacles and changing routes |
| M4 · Interactive client | M1, integrate M3 | Select and command units on a visible map |
| M5a · Shared pipeline | M4, E2 | Import, reimport and cook original fixtures |
| M5b · Pack validation | M0 pack audit, M5a, E4, authorized sources | Load a cooked Synty scene |
| M6 · Army rendering | M2, E4, M5a to start, M5b to exit | Zoom from animated units to the whole army |
| M7 · RTS editor | E5, M5a to start, M5b to exit | Author, save and play an RTS map without editing code |
| M8 · Skirmish | M3, M6, M7, E7 | Play a complete single-player match against AI |
| M9 · Release proof | M8, E8 | Package, replay and profile a full-scale battle |
| M10 · Reuse | M9, E9 | Start a second strategy game without forking the engine |

Keep the 50,000-unit headless benchmark independent of graphics, editor code and commercial art. The completed M0–M4 milestones below document the foundation for [E0–E9](#engine-milestones).

## M0 — Establish a build that can grow

The starting tree has a CMake 4.3 requirement, a shared library and a single `hello()` function in `library.cpp` / `library.h`. There is no game entry point, test suite or Git repository at planning time. The inspected CLion toolchain has CMake 4.3.1, Ninja and MinGW GCC 15.2. The terminal resolves CMake 4.1.2.

Completed on 2026-12-13. See the [build guide and verification results](Building.md), [reference PC](Benchmarks/ReferencePC.md), [pack inventories](SyntyInventory.md) and [original test fixtures](../Content/Tests/README.md).

- [x] **M0.1** Initialize local version control, ignore generated files and private art, and preserve the starter and planning documents locally.
- [x] **M0.2** Test CMake 4.1 with C++20, compiler extensions disabled and shared Debug and Release Ninja presets. Document CLion and terminal setup.
- [x] **M0.3** Replace the placeholder shared library with static Core, AceBench and AceTests targets in separate modules. Test build identification and program startup.
- [x] **M0.4** Add a clean-build check for each preset. Keep intermediate files separate and exclude build output and local paths from source control.
- [x] **M0.5** Record reference hardware, inventory POLYGON Office and create independent cube and character fixtures. The local pack is Unreal-only. Verify the actual licence and obtain authorized source models and textures before M5 import.

**Exit** — From a clean source tree, run the commands below for Debug and Release. CLion opens the same targets, the tests pass and AceBench prints a build identifier and exits successfully. No graphics SDK or commercial asset is needed.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
```

Use `windows-release` for the optimized equivalent.

## M1 — Make one match reproducible

Completed on 2026-12-13. See [ReplayLab commands, checkpoint results and limitations](ReplayLab.md).

- [x] Implement a fixed-step simulation library with a tick number, manually advanceable clock and seeded random streams. Keep profiling time separate from gameplay.
- [x] Add generation-checked entity handles, dense position, velocity, ownership, order and health arrays. Test slot reuse, batch creation, destruction and stable iteration.
- [x] Define a versioned scenario and command format. Implement spawn, move and stop with ordered application, validation and explicit error reporting. Add minimal RTS code in `RTSSim`. Keep the generic simulation unaware of factions or victory rules.
- [x] Record scenario ID, content digest, build and schema versions, seed, settings and commands. Add headless record, replay, state hash and first-divergence diagnostics.
- [x] Save and restore a tick-boundary snapshot including allocator state, random streams, commands in flight and pending work. Test invalid data and reject incompatible versions clearly.

**Exit** — Pass ReplayLab. A changed order causes a detectable divergence at the expected tick. Replaying under different frame schedules yields identical same-build results.

## M2 — Prove the first 50,000-unit workload

Completed on 2026-12-14. See the [March workload](March.md) and [measured baseline](Benchmarks/March-20261214.md). The 50,000-unit runs passed on one thread. Keep that implementation as the reference for navigation work.

- [x] Generate the March lanes, unit groups and synchronized orders from a seed. Implement a uniform spatial grid and a compact snapshot writer. Prove grid queries against a brute-force reference on a small map.
- [x] Instrument commands, movement, spatial updates, deferred changes, snapshot generation, allocations and total tick work. Export machine-readable results with a human-readable summary.
- [x] Run the [scale matrix](ScaleTests.md) in Release. Compare 1,000, 10,000, 50,000 and 75,000. Investigate superlinear growth and per-tick allocation before adding threads.
- [x] Record a baseline. If needed, partition independent work into fixed ranges, merge in a stable order and compare hashes against the single-thread path.

**Exit** — March passes the 50,000 target on the recorded PC and the 75,000 report identifies headroom or the limiting stage. If 50,000 misses, optimize the measured bottleneck and repeat before expanding scope.

## M2.5 — Stabilize the foundation

Completed on 2026-12-15. See the [foundation review](FoundationReview.md), [engineering standards](EngineeringStandards.md) and [measured comparison](Benchmarks/March-20261215.md).

- [x] Audit runtime ownership, dense data, snapshot validity and failed command handling. Test the failure paths.
- [x] Review module boundaries and remove repeated CMake and test setup.
- [x] Establish conventions for diagnostics, assertions, naming, headers, memory, tests and documentation.
- [x] Measure spatial query alternatives against the original grid. Preserve all M2 outputs.
- [x] Add automated baseline comparison and rerun the Release matrix on the reference PC.

**Exit** — Pass Debug and Release tests, preserve the replay checkpoint hashes and verify the paced 50,000-unit target. Explain differences from M2 before proceeding to navigation.

## M3 — Make army orders usable

Completed on 2026-12-16. See [navigation commands and limitations](Navigation.md) and [Crossing and Blockade results](Benchmarks/Navigation-20261216.md). Both 50,000-unit scenarios passed. The 75,000-unit Blockade stress case exceeded 50 ms at p99.

- [x] Define walkable cells, obstacle footprints, team start zones and clearance for two unit sizes. Build a simple grid search and small fixtures for corners, narrow gaps and impossible goals.
- [x] Add selection groups, queued waypoints, formation orientation and slot assignment. Send one group through a shared route, then let individual units steer into their slots. Handle changing membership and deaths.
- [x] Add local separation, arrival tolerance and a stuck-unit diagnostic. Measure peak cell occupancy, candidates examined and accepted neighbors as suggested by the [M2 density results](Benchmarks/March-20261214.md). Test crossing crowds, opposing traffic and blocked destinations.
- [x] Queue path work with a deterministic node budget. Invalidate affected routes after a building appears or disappears. Compare sector paths or shared flow fields against the baseline if route work dominates.
- [x] Add a trace with desired velocity, current slot, route and reason for waiting. Display it in M4. Include route queues and invalidation state in replay checks.

**Exit** — Crossing and Blockade pass at the scales in the [test plan](ScaleTests.md). No route request remains silently pending, and an isolated group can recover after a new order.

## M4 — Put the player in control

Completed on 2026-12-16. See [SandboxRTS controls, commands and verification](SandboxRTS.md). The first tested backend uses Win32 and Direct3D 11 from the existing toolchain. SDL3 GPU and Direct3D 12 remain unevaluated.

- [x] Introduce the game descriptor, configuration layering and `SandboxRTS` modules. Load a versioned text map with a ground plane, camera bounds, blockers and spawn markers. Test broken references and invalid placements.
- [x] Prototype the [proposed graphics backend](Architecture.md). Open a resizable window, compile shaders, draw a depth-tested ground grid and instance colored shapes from simulation snapshots. Handle minimization and shutdown.
- [x] Add pan, rotate, zoom, edge scrolling, cursor-to-ground projection, point selection, drag selection, additive selection, control groups, move, stop and queued orders. Show destinations, team colors and formation previews.
- [x] Run the simulation independently of rendering. Display interpolation, tick debt, selected count, frame timings and path diagnostics. Exercise pause, step and restart.

**Exit** — Select 100 units and move them around a wall. Save the command log and reproduce the same result headlessly. Load the March workload, point the camera away and back and verify the simulation is unchanged.

## Engine milestones

E0 through E9 have working implementations. The [module and data contracts](Architecture.md#engine-tooling-contracts) describe how the pieces fit together. Packaging and installed project checks pass on the development PC. [Clean Windows checks](#clean-windows-checks) remain open. The [editor roadmap](#editor-roadmap) continues with E10–E19.

**Running example · Workshop** — Create a small 3D room with an adjustable light and a door. A C++ component exposes the door's opening angle. A designer makes a reusable door, places two instances with different angles, connects a switch to one door in a visual graph, pauses on the event and packages the room. A clean machine runs it without the editor, SandboxRTS or the RTS plugin. Keep this example small enough to exercise on every change.

| Milestone | Requires | Exit demonstration |
|---|---|---|
| E0 · Modules and projects | M4 | Disable RTS and still launch Workshop |
| E1 · AceBuild | E0 | Build from a project graph and explain incremental work |
| E2 · AceReflect | E1 | Generate metadata and migrate a saved property |
| E3 · Worlds and components | E2 | Instantiate, edit, save and clone a scene |
| E4 · 3D renderer and viewport | E3, M4 | Inspect and pick objects in perspective and orthographic views |
| E5 · Ace Editor | E4, M5a | Create, save and play a reusable object |
| E6 · AceGraph visual scripting | E5 | Wire, compile and debug the switch and door |
| E7 · Deterministic gameplay scripts | E6, M3 | Replay a scripted objective and resume it from a save |
| E8 · Build, cook and distribute | E1, E5, E6, M5a | Produce a standalone build using Ace's own build system |
| E9 · Engine distribution and reuse | E8 | Build Workshop against an installed engine and upgrade it |

### E0 — Make the engine usable without the first game

- [x] **E0.1 · Inventory.** Export the current targets, public and private edges, link inputs and program entry points. Identify every SandboxRTS, RTS and benchmark dependency in engine startup. Record the existing build and replay results before moving code.
- [x] **E0.2 · Project host.** Move common descriptor and configuration loading into a reusable project module. Let the selected game register its startup world, settings and game services. Keep Pass map rules, faction data and command-log policy in SandboxRTS.
- [x] **E0.3 · Modules and plugins.** Define versioned project, plugin, module and target descriptions. Declare runtime, editor, developer and program roles, dependencies, supported targets and startup order. Start with static linking. Start dependencies first, stop them last and unwind partial startup on failure.
- [x] **E0.4 · Dependency tests.** Add a minimal Workshop project using the M4 window and a primitive. Build Workshop, SandboxRTS and headless tools separately. Reject missing modules, cycles, incompatible versions, private-header leaks and runtime dependencies on editor code. Print the offending dependency chain.

**Exit** — From a clean checkout, build and launch Workshop with RTS disabled and verify its link inputs contain no RTS or SandboxRTS library. Build SandboxRTS with RTS enabled, replay Pass, then run AceBench with graphics disabled. No project switch requires editing engine source.

The [baseline](Benchmarks/E0-Baseline.md) records the original targets and hashes. [Projects and modules](Projects.md) covers the new descriptors, Workshop controls and the exit checks.

### E1 — Give Ace its own build system

- [x] Bootstrap a small host tool with the existing CMake preset. AceBuild reads E0 descriptors, resolves modules and produces an ordered graph of generation, compilation, link and test actions. Distinguish host tools from the game target so a generator never depends on its own output.
- [x] Support project creation, target listing, build, clean, test and an explanation of why an action ran. Select platform, configuration, target and plugins explicitly. Emit compilation databases and CLion-friendly project information from the same graph.
- [x] Track source and transitive header changes, generated inputs, compiler identity, flags and tool versions. Write generated files under Intermediate and binaries under Binaries. Run independent actions in parallel, cancel dependents on error and preserve useful diagnostics.
- [x] Use Ninja as the initial executor. During migration, compare AceBuild with the CMake path on the same fixtures. Establish one owner for each module's rules and generate compatibility inputs for migrated modules. E8 adds direct execution and packaged targets.

**Exit** — A clean build succeeds for both projects. A second identical build launches zero compile or link actions. Editing one private source rebuilds only its object and affected links. Changing a public header or compiler flag rebuilds all affected consumers. Removing a source leaves no stale object linked. A failed action names the command and module, and a retry recovers.

[AceBuild](AceBuild.md) records the native build commands, incremental checks, test parity and limitations.

### E2 — Generate reflection and versioned data from C++

- [x] Define opt-in annotations for classes, components, structs, enums, properties, functions and events. Start with a documented subset of C++20. Specify stable type and member IDs, display names, defaults, ranges, units, categories and separate edit, save and script permissions.
- [x] Have AceReflect generate registration code, typed accessors and checked call wrappers per module. Integrate generation into AceBuild. Diagnose unsupported signatures and duplicate IDs at source locations. Detect stale generated files.
- [x] Build a runtime type registry and a versioned property archive. Resolve object and asset references by stable IDs. Support defaults for added fields, aliases or migrations for renamed fields and explicit rejection of incompatible changes. Strip editor-only descriptions from shipping data.
- [x] Use the same metadata in a console inspector, serialization and later the Details panel and graph node palette. Keep dense RTS arrays, hot loops and their explicit replay formats independent of generic object reflection.

**Exit** — Expose a door angle in degrees and an allowed function from a plugin. Enumerate and change the angle without a door-specific inspector. Load a previous fixture after renaming the field, reject an incompatible type change without overwriting the original and confirm a private method cannot be called through reflection.

[AceReflect](AceReflect.md) documents the supported syntax and archive, current limitations and the Workshop inspector. Debug and Release passed the 11 Workshop checks through both build paths, including v1 migration, failed loads and a 22° versus 64° render comparison.

### E3 — Establish worlds, actors, components and reusable objects

- [x] Define engine, game instance, world and level lifetimes. Add actor IDs, generation-checked runtime handles, component ownership, construction, activation, tick groups, destruction and world-scoped services. Document reference invalidation and cleanup order.
- [x] Implement local and world transforms, parent attachment, cameras, lights and mesh components. Test rotation, non-uniform scale, reparenting, hierarchy cycles and deletion of a referenced actor.
- [x] Store reusable component hierarchies as prefab assets. Track instance overrides by stable IDs, allow reset to defaults and detect conflicts when the source changes. Keep editable levels, play copies and cooked scenes distinct.
- [x] Bridge level markers to bulk simulation creation. Map two army markers to 50,000 simulation entities. Keep authoring objects proportional to authored placements.

**Exit** — Place two doors from one prefab, override one angle and change the shared mesh. Both receive the mesh update and the override survives save and reopen. Clone the world, delete a door in the clone and destroy the clone without changing the source or leaving live references.

[Worlds and prefabs](Worlds.md) covers the level formats, ownership, play session, regression tests and 50,000-unit marker bridge.

### E4 — Turn the M4 range into a reusable 3D viewport

- [x] Move scene extraction, visibility, mesh and material submission into Renderer. Share the RHI device and renderer across game, level and asset-preview views. Support independent render targets, resizing, depth, resource lifetime and shader error reporting.
- [x] Add perspective, orthographic and axis views, orbit, fly, pan, focus selection, bookmarks, grid and world axes. Define camera matrices, screen rays, local and world coordinates, meters, handedness and conversion to simulation centimeters.
- [x] Render original indexed test meshes with transforms, normals, UVs, textures, material instances, a directional light and shadows. Add bounds, wireframe, unlit and selection outlines. Track CPU and GPU time, draw calls, visible instances and upload bytes per view.
- [x] Add nearest-visible picking, marquee selection and move, rotate and scale gizmos with local and world modes, snapping and cancel. Exercise occlusion, high DPI, very wide windows and viewport input focus. Use a test scene before the full asset pipeline is ready.

**Exit** — Inspect the same scene in two differently sized views, pick the nearer of two overlapping objects, transform it and verify both views update. Match projected and picked test points after camera motion and resize. Replay March while closing one view and changing the other. The simulation hashes stay unchanged.

[Viewport controls and verification](Viewport.md) covers the original Workshop fixtures, view lifetimes, camera conventions and the two-view March regression.

### E5 — Build the general-purpose Ace Editor

- [x] Add a project browser, dockable layout, viewport tabs, command search, keyboard shortcuts, output log, preferences and extension points for plugins. Restore the workspace after restart.
- [x] Connect World Outliner, Content Browser, prefab editor and reflection-driven Details to one selection model. Support drag placement, search, thumbnails, references, duplicate, multi-edit and reset to defaults.
- [x] Route edits through transactions shared by panels and gizmos. Add undo, redo, dirty state, versioned atomic saves, autosave recovery, missing-reference diagnostics and a level validation report.
- [x] Add Play in Editor, simulate, pause, single-step, stop and standalone launch. Clone unsaved changes into isolated play worlds, route input to the focused view and release play resources on stop. Register RTS-specific tools through the M7 extension.

**Exit** — Create the Workshop room with original fixtures, edit and undo a property, save and reopen, then play an unsaved change. Stop and verify the edit remains while gameplay changes disappear. Repeat ten times and inspect resource counts. Enable the RTS editor plugin only in the RTS project.

[The editor guide](Editor.md) covers the two project extensions, play and recovery tests, standalone Workshop launch and current limits on RTS authoring.

### E6 — Author and debug Blueprint-style visual scripts

- [x] Let designers create a visual class based on an approved native actor or component. Edit its component tree, defaults and exposed variables, then place multiple instances with independent state. Reuse E3 prefab data for the component tree and overrides.
- [x] Create AceGraph assets for behavior. Add a searchable node palette, typed data pins, execution pins, events, variables, functions, branches, bounded loops, comments, copy and paste, undo and reusable subgraphs.
- [x] Derive callable nodes from reflection permissions. Support C++ events entering graphs and graphs calling approved native functions. Resolve references by stable IDs. Show broken pins after an incompatible change and offer migration for compatible renames.
- [x] Separate graph editing, compilation and execution. Validate types, required inputs, cycles and missing references. Compile to versioned bytecode with a node-to-instruction map. Bound execution and call depth. Report failures with the asset, instance and node.
- [x] Add breakpoints, step, watches, call stack, execution highlighting and per-graph timing. Recompile safely between play sessions. Cook executable data without editor layout or compiler dependencies.

**Exit** — A designer wires a switch event to a door, reads the angle override and turns on a light without editing C++. Step through the graph, inspect the angle and replay it in a standalone build. A bad connection fails compilation at its node. A runaway graph stops with a diagnostic while the editor stays responsive.

[The AceGraph guide](AceGraph.md) shows how to wire the switch from the palette, step through a read and reproduce the standalone and runaway checks.

### E7 — Make scripted gameplay replayable

- [x] Separate presentation graphs from authoritative fixed-tick graphs. Restrict gameplay graphs to deterministic operations, seeded random streams, ordered events, tick timers and validated commands. Reject wall time, direct renderer access and unordered iteration in the gameplay profile.
- [x] Define instruction budgets, tie breaks, deferred work, cancellation and fault behavior. Store graph version, variables, pending events, timers, execution state and random state in compatible saves and hashes. Record external inputs once and regenerate internal events during replay.
- [x] Script one objective in SandboxRTS. Compare against a small native reference rule. Expose formation-level events and bulk queries. Measure script cost separately from native movement and keep per-unit steering in RTSSim.

**Exit** — Save while an objective timer is pending. Resume, replay headlessly and run at two render rates. Outcome and tick hashes agree. An incompatible graph revision fails clearly. A 50,000-unit run reports graph instances, instructions, deferred work and time under the existing simulation budget.

[Fixed-tick graphs](Gameplay.md) covers the capture beacon, the VM limits, save compatibility and the 50,000-unit replay results.

### E8 — Build, cook and package from one project description

- [x] Give AceBuild a native action executor that invokes the selected compiler, linker and host tools directly. Support parallel scheduling, dependency files, response files, incremental invalidation and local artifact caching. Verify cold, warm and clean builds against the E1 executor.
- [x] Integrate reflection, shaders, graph compilation, asset cooking, tests and staging. Produce separate editor, development game, shipping game and headless targets. Validate plugin resources, transitive runtime dependencies and editor-only exclusions.
- [x] Add an editor packaging panel backed by the same commands as CI. Produce a build manifest with tool versions and content hashes. Keep symbols and diagnostics available separately. Test paths containing spaces, interrupted builds and missing dependencies.

**Exit** — Starting with a bootstrapped AceBuild binary and a supported compiler, build and package Workshop without requiring CMake or Ninja on the game build path. Run it on a clean Windows machine without the source tree, compiler or editor. Changing one texture recooks its dependents and leaves unrelated C++ untouched. Keep the existing build path until parity is documented.

[AceBuild verification](AceBuild.md#verification) records the native and Ninja comparison. [Packaging](Packaging.md#verification) covers the editor, isolated game startup, texture rebuild and packaged replay. Both games ran with the fixture sources offline and only Windows system tools on PATH on the development PC. A separate clean Windows host remains unverified.

### E9 — Distribute the engine and prove project independence

- [x] Produce a versioned engine installation containing public headers, libraries, tools, default resources, templates, examples and API documentation. Add project association, module and plugin scaffolding, compatibility checks and upgrade diagnostics.
- [x] Generate a blank project outside the repository. Add a project-local plugin with a reflected component, editor panel, visual node and cooked resource. Disable it and surface unresolved references without damaging source assets.
- [x] Test upgrading a copy of Workshop across an engine version. Report migrations, preserve backups and test recovery from a failed upgrade. Publish a supported compiler and plugin compatibility matrix.

**Exit** — A fresh developer environment can install Ace, create a project, build the plugin, debug it in the editor and ship Workshop without modifying the engine checkout. SandboxRTS continues to build against the same installation.

[Installed engine verification](InstalledEngine.md#verification) records the external Windows projects, the [plugin API](PluginAPI.md), the [compatibility matrix](InstalledEngine.md#compatibility) and a migration from 0.4.0 to an isolated 0.5.0 test build. The installation passed its file inventory after both games built. No separate developer PC was available.

### Clean Windows checks

Use a separate Windows environment to close the two outstanding E8 and E9 checks. Record the machine, package version, commands and output. The isolated runs on the development PC remain useful regression evidence.

- [ ] **E8 · Player.** Before installing development tools, extract the standalone builds and run the [copied game checks](Packaging.md#check-a-copied-game-on-windows). Confirm the Workshop interaction and the recorded Pass replay with only runtime files present.
- [ ] **E9 · Developer.** Install a matching compiler and a copied SDK. Follow the [installed-engine guide](InstalledEngine.md#use-a-copied-installation) to build the blank project and Lantern. Debug the graph, ship the example and verify the installation inventory again.

## Editor roadmap

Use Unreal Editor as a workflow reference. A designer should be able to find an asset, open a dedicated editor, make a reversible change, test it in context and see the same result in a packaged build. Give each new tool a reference scene, a target machine and a measurable acceptance test. Record a performance budget before changing a measured path.

| Milestone | Requires | First result |
|---|---|---|
| [E10 · Ace Hub](#e10--ace-hub) | E8, E9 | Launch a project from a desktop application |
| [E11 · Workspace and visual classes](#e11--editor-workspace-and-visual-classes) | E3–E6, M5a, E10 for the complete workflow | Edit two levels and share one scripted class |
| [E12 · Asset editors and rendering](#e12--asset-editors-and-rendering) | E4, E6, E11.5 | Preview and ship a material and its variants |
| [E13 · Physics and collision](#e13--physics-and-collision) | E3, E4, E11.9 | Author a trigger and inspect a contact |
| [E14 · Animation and cinematics](#e14--animation-and-cinematics) | E4, E11.9, E12.1 | Animate an actor and scrub a camera shot |
| [E15 · World building](#e15--world-building) | E11.7, E12, E13 | Edit, save and stream neighboring cells |
| [E16 · UI and input](#e16--ui-and-input) | E6, E11.5 | Build and navigate a menu |
| [E17 · Audio](#e17--audio) | E6, E11.5, E16 for menu control | Preview and mix a spatial sound |
| [E18 · Development tools](#e18--development-tools) | E2, E8, E10, E11 | Trace a frame and recover from a failed rebuild |
| [E19 · Local networking](#e19--local-networking) | E7, E11.11, E18 | Compare two local clients under simulated network faults |

### E10 — Ace Hub

[Ace Hub](AceHub.md) works before a project has an editor executable. It uses [AceBuild](AceBuild.md) and its [compatibility checks](InstalledEngine.md#compatibility). Open `Bin/AceHub.exe` in an SDK that includes Hub or press **Ctrl+P → Open Ace Hub** from the [editor](Editor.md).

- [x] **E10.1 · Engines and projects.** List installed versions, verify an SDK and remember recent projects with thumbnails. Browse to an existing `.aceproject`, locate a moved project or forget a missing entry without deleting its files.
- [x] **E10.2 · Create.** Offer a blank 3D project and editable copies of the bundled examples. Show the selected engine, destination and toolchain. Validate names and occupied paths before creating anything. Keep the SDK read-only.
- [x] **E10.3 · Open Editor.** Build the selected project's editor when needed. Show the current operation, compiler output and a retry path. Start the matching executable only after success. An unchanged build should have zero compile and link actions.
- [x] **E10.4 · Manage.** Show enabled and available plugins. Enable or disable them with dependency diagnostics. Repair associations after moving an SDK. Preview version changes and upgrade into a separate copy with a report and backups.
- [x] **E10.5 · Install a published SDK.** Discover Windows x64 versions from GitHub Releases. Verify the download size, digest and installed file inventory before making the SDK available. Keep patch versions side by side and preserve existing project links.

**Exit** — From a copied SDK, use only the Hub to create a project in a path containing spaces, open its editor, close and reopen from Recents. Recover from a missing compiler and an unavailable plugin. Verify that a failed build never launches a stale executable and a failed upgrade leaves the source project intact.

**Verified on 2026-12-19** — The [Windows checks](Building.md#build-and-test-ace-hub) used a relocated SDK, a fresh external project and a hidden Hub window. Creating a project with a missing compiler left it available for retry. The editor launched offscreen after repair and reopening ran zero build actions. The test exercised plugin changes, preview loading, a stale link and a 0.3 to 0.4 upgrade with a failed first attempt. The SDK inventory still matched. Testing on a separate PC remains open.

**Release checks on 2026-12-30** — The standalone Hub downloaded from the [0.4.0 prerelease](https://github.com/datanetgroup/AceEngine/releases/tag/0.4.0) listed **Ace 0.4.0** as **Beta**. The [live install check](Releases.md#discovery-and-troubleshooting) used the Install button in an isolated library, matched the public ZIP digest and reopened the library with the SDK selected. The installed Hub built a blank project, opened its editor and reopened it from Recents with zero build actions. AceBuild verified all 271 installed files before and after the editor test.

The offline checks covered mixed stable and Beta releases, cancellation, failed refresh, invalid ZIPs, inventory failures and side-by-side 0.4.0 and 0.4.1 installations.

### E11 — Editor workspace and visual classes

Build on [EditorUI and the project extensions](Editor.md#project-extensions). Use one selection model, one undo history per document and stable references across panels. Keep shared project assets under versioned content roots. Keep layout, recovery files and caches local.

#### Phase 1 · Level editing

- [x] **E11.1 · Workspace.** Support tab groups, freely docked and floating panels, multiple monitors and named layouts. Reopen a layout on a single display at a different DPI and recover every panel on screen.
- [x] **E11.2 · Viewport.** Extend the [camera and gizmo controls](Viewport.md) with configurable fly speed, simultaneous perspective and axis views, visualization modes and surface snapping. Place an object on a raised, tilted surface and undo the placement from another view.
- [x] **E11.3 · World Outliner.** Show parent relationships, folders, groups, visibility and selection locks. Filter by type, name and state. Reparent a group while preserving world transforms, reject a cycle and undo the change.
- [x] **E11.4 · Details.** Add categorized search, color pickers, asset selectors and component controls to the reflected inspector. Edit a mixed selection, reset an override and follow a referenced asset back to its editor.
- [x] **E11.5 · Content Browser.** Create folders and assets, import supported files by dropping them, preview thumbnails and save searches and collections. Show dependencies in both directions. Move, rename and reimport a used texture without losing references. Explain which assets would break before deletion.
- [x] **E11.6 · Place Actors.** Search registered meshes, cameras, lights, triggers, volumes and project actors. Preview alignment before dropping, cancel without creating an actor and undo a multi-placement in one step. Let plugins register additional types as they become available.
- [x] **E11.7 · Levels.** Create, open, duplicate and save named maps. Support Save As, dirty tabs, world settings and a startup map. Open existing `.acescene` work safely. Switch maps with unsaved edits, cancel, then save and reopen the correct map after restart.
- [x] **E11.8 · Preferences.** Edit shortcuts, themes, viewport behavior and recovery intervals. Separate personal preferences from project settings. Detect shortcut collisions and reset one preference without discarding the layout.

**Verified on 2026-12-19** — Both Debug editor sessions exercised [docking and saved layouts](Editor.md#workspace). The tests typed in a hidden tool window, restored a tab group from offscreen coordinates and checked display scaling with simulated work areas. Physical monitor hot-plug remains untested. The [split view checks](Editor.md#split-view-and-placement) previewed and cancelled a cube, aligned it to a raised, tilted mesh and undid the placement from the other camera.

**Outliner verification** — The document tests moved a group under a rotated, nonuniformly scaled parent, rejected a cycle, undid the move and reopened the saved hierarchy. The editor session exercised grouping, folders, mixed filters and visibility. Renderer checks covered locked actors and a cancelled group transform. Standalone snapshots omit the editor metadata.

**Details verification** — The Debug sessions searched categories, cancelled a color preview, applied one RGB edit to two instances, undid it, reset an override, assigned a mesh and located the reference in Content. Document tests also rejected invalid clip distances and verified that native fields survive a save and cook.

**Content Browser verification** — The Debug sessions delivered a Windows file drop to a hidden editor window, browsed model and texture previews, followed references, rejected unsafe deletion and reopened a placed model after moving and reimporting its texture. Import tests also covered a stale index, corrupt images and unused assets excluded from the runtime package.

**Place Actors verification** — The Workshop test previewed and cancelled three box triggers, placed them 2.75 meters apart and undid the row in one action. It also checked the camera, light and volume helpers. A fresh installed project placed the Lantern actor from the plugin registry and undid it. Volumes support point queries. Automatic overlap events belong to E13.

**Levels and preferences verification** — The editor session switched between dirty tabs, cancelled, saved and reopened the selected startup level. It moved a shared model, reopened both levels, rejected a stale Save all and recovered a change without replacing the saved lighting. It also checked a shortcut conflict, a new binding, a single reset and personal preferences after restart. See the [workspace guide](EditorWorkspace.md).

**Installed engine verification on 2026-12-20** — `Engine/Build/CheckDistribution.cmake` built a new Blank 3D project. The editor imported the original Signal fixture, created Observatory and Gallery, moved the model, saved Annex as the startup level and reopened both shared uses. The package built without a scene override matched the editor’s expected Annex snapshot byte for byte, including its world settings. The standalone client ran the packaged scene. The recovery test restored a later edit and undid it without overwriting the saved file.

**Exit** — In a blank project, create two maps, import an original mesh and place it in both. Move the asset to another folder, restart and verify both maps. Change the startup map in the editor and launch it standalone. Recover an unsaved change without overwriting the last good save.

#### Phase 2 · Visual classes and play

- [x] **E11.9 · Visual Class Editor.** Create a reusable actor class in the Content Browser. Give it a component hierarchy, class defaults, a preview viewport and a graph. Support child classes, inherited defaults and instance overrides. Update the parent mesh across two levels while preserving a child's color and a placed actor's angle.
- [x] **E11.10 · AceGraph.** Extend the [graph editor](AceGraph.md) with construction, input, timers, custom events, parameterized functions, reusable macros and interfaces. Rebuild a preview twice without duplicating components or triggering play events. Diagnose a broken call at its node. Keep the [fixed-tick profile](Gameplay.md) deterministic. Collision events follow the physics work in E13.
- [x] **E11.11 · Play and inspect.** Play in a selected viewport or separate window. Possess an actor, eject, pause, step and inspect live properties. Pick the graph instance, trace its execution and inspect watches and call stacks. Stop without leaking play state into the edited world.

**Visual class verification on 2026-12-20** — `LevelEditor.VisualClasses` changed a parent mesh across two levels and kept a child’s tint and an instance’s angle. `AceEditor.Session` cancelled and undid class placement, edited the component tree and reopened both levels. The [installed project test](../Build/CheckDistribution.cmake) edited a Lantern graph, paused on one instance while the other kept its value and repeated play and stop ten times. Cooking rejected a missing class. The relocated package toggled both instances and restored the original frame without the class library. See [Visual classes](VisualClasses.md).

**AceGraph verification on 2026-12-20** — A new Blank 3D project can create a [switchable class](VisualClasses.md#add-behavior) with **+ Interaction**. The actor event and installed project checks covered repeated construction, Begin play, activation and a per-instance timer. They also checked a broken typed call, a custom event, a macro copied across classes, and a named message sent through an Outliner target. The packaged interaction toggled both instances and restored the original frame without a plugin or editable classes. The deterministic replay hashes stayed unchanged.

**Play verification on 2026-12-20** — The [play checks](../Source/Editor/EditorUI/Private/PlayChecks.cpp) moved a possessed actor in an isolated viewport and a separate window, tested loss of focus, ejection, pause, single-step, resize and close, then checked the editor camera, selection and unsaved edit. The [class checks](../Source/Editor/EditorUI/Private/ClassChecks.cpp) located a caller at a breakpoint and inspected a second instance without redirecting the first actor’s input. The windows ran hidden with the software renderer and on a GeForce RTX 3080.

**Exit** — Build a switchable lamp from components, create a child class and place two instances. Break on one instance, inspect its live state and confirm the other instance keeps its own values. Repeat play and stop ten times. Package the saved scene and verify the same interaction.

### E12 — Asset editors and rendering

#### Phase 3 · Specialized editors

Double-click an asset to open a tab with a preview, property editing, undo, validation and save. Use the same asset identity and dependency tracking in every editor. Let plugins register asset types.

- [x] **E12.1 · Static meshes and textures.** Inspect dimensions, pivots, UVs, material slots, LODs and collision proxies. Preview texture channels, mip levels, compression, filtering and color space. Reimport a changed source while preserving its assignments.
- [x] **E12.2 · Materials.** Author a typed material graph, preview it on a mesh, compile shader variants and expose parameters on instances. Support physically based surface shading, masked and transparent surfaces. Report a shader error at the responsible node and retain the last working preview.
- [ ] **E12.3 · Lighting.** Place and adjust lights, shadows, exposure and post-processing volumes. Compare an editor view with a fixed-camera capture from the packaged scene and record the cost of each effect.
- [ ] **E12.4 · Effects and data.** Give particle emitters a visual graph, timeline preview and GPU particle budget. Add a typed data table editor with import, validation and references. Change an effect parameter through a table and diagnose an invalid row before cooking.

**E12.1 verification** — `AssetTools.StaticSources` and `AceEditor.Session` use the [original arrow](AssetEditors.md#try-a-masked-arrow). The editor triangulated its concave OBJ into five triangles, measured 2 × 1 m and masked the TGA at 128. It reopened the saved bindings and comparison meshes. Tests checked native double-clicks, [asset tabs](AssetEditors.md#work-across-tabs), independent undo and redo, source replacement, validation and save. They also checked a 1 × 1 mip, BC1 cutout and the rejection of a lost bound slot. Comparison meshes and texture experiments stay in the editor. Runtime rendering uses the full mesh and original RGBA8 level. Collision simulation belongs to E13.

**0.5 authoring checks** — `AceEditor.Creation` creates a Character in a folder, overrides a child graph, applies a typed preset to one instance, previews an Idle → Walk → Run transition and reopens the project. Its [material exercise](AssetEditors.md#make-a-two-slot-material) shares Enamel across Inset and Rim, disconnects an output, checks the last valid preview and tests undo, save, reimport and restart. `MaterialEditor.Authoring` covers type errors and cycles. The [character AI exercise](CharacterAI.md) checks assignment, transitions, possession and restart. The installed SDK check packages all three levels, inspects the cooked slot values and runs the relocated games without their source assets.

**E12.2 verification** — The [shader failure test](Building.md#check-a-shader-failure) exercises a missing masked entry point. The editor marks the Surface output, retains the previous frame, blocks saving through an isolated sibling and recovers after undo. The [Hub check](Benchmarks/Development-0.5.0.md#installation-and-compatibility) packages the two-slot material from a new project and inspects both cooked finishes.

**Exit** — Ship two material instances on one mesh, a looping effect and a data table. Reimport a texture and verify that only dependent outputs change. Check the lit, shadowed and transparent surfaces in the editor and standalone build.

#### End-to-end editor test

Use an original model and texture in a new project outside the checkout. This test spans E10–E12. Run it from a copied SDK with the supported compiler installed.

1. Open Ace Hub, create a blank project and launch the editor.
2. Create two maps. Import the model and texture, author a material and apply it to the model.
3. Build a reusable lamp actor with an exposed color. Give it an AceGraph switch and place two instances with different colors.
4. Save, move the texture, restart and reopen the project. Verify both instances and the material. Change the startup map.
5. Play an unsaved edit, break on the switch, inspect the selected instance and stop. Confirm that the edit survives and runtime changes disappear.
6. Save and package from the editor. Run the copied game with the SDK and source files unavailable. Verify the startup map, both colors and the switch. Check the SDK inventory again.

**Pass** — Complete every step using the graphical tools. No handwritten descriptors, C++ edits, command-line builds or repairs to generated files are needed. Keep the automated equivalent for regression testing.

### Character AI — 0.5

- [x] Create Blackboard, State Tree and Environment Query assets in the Content Browser. Keep references stable across renames. Give each actor its own working memory.
- [x] Select from the root using entry conditions. Run tasks and evaluate transitions from leaf to root. Filter targets, rank by distance and use stable actor IDs to resolve ties.
- [x] Preview the query, assign a tree to a level actor, inspect its live state and test the same behavior in a packaged game. Verify pause, possession, losing a target, expiry, independent instances and restart.

[Play the two-character example](CharacterAI.md) · [Scope and design references](ReleasePlan.md#character-ai-in-05) · [Verification](Benchmarks/Development-0.5.0.md#editor-and-gameplay). M8 retains the skirmish AI and large-scale replay work.

### E13 — Physics and collision

- [ ] Author simple and compound shapes, collision filters, rigid bodies, ray queries and triggers. Connect mesh collision previews and AceGraph overlap events to the same runtime geometry.
- [ ] Visualize contacts, query hits and sleeping bodies. Step simulation in the editor and profile the physics scene separately from bulk movement.

**Exit** — Drop a body through a trigger onto a sloped surface. Inspect one entry and one exit, verify the ray hit and reset the play world. Keep physics optional for a graphics-free simulation.

### E14 — Animation and cinematics

- [ ] Establish a skeletal interchange workflow with an original rig. Verify versions, axis and unit conversion, joint names, skin weights and bind poses. Compare alternate character exports explicitly. Record any offline FBX conversion settings and check animation availability separately.
- [ ] Inspect a skeleton and bind pose, retarget a clip, blend movement in a state machine and preview animation events. Make root motion an explicit choice.
- [ ] Add a sequencer with tracks, keyframes, camera cuts and scrubbing. Reuse the actor, material and audio bindings as those editors become available.

**Exit** — Play an idle-to-walk transition on an original rig, fire one event and cut between two cameras. Scrub backwards without advancing gameplay. Compare the packaged shot with the editor preview.

### E15 — World building

#### Phase 4 · Large scenes

- [ ] Sculpt terrain, paint layers and instanced foliage, then draw roads, fences and rivers with editable splines. Support brush previews and undo across tile boundaries.
- [ ] Show navigation, collision and lighting overlays. Bake changed regions and explain blocked or disconnected surfaces.
- [ ] Partition a world into cells, track cross-cell references and stream along a recorded camera route. Measure peak memory and frame hitches against the selected budget.

**Exit** — Paint across two cells, undo and redo, save, reopen and travel across the seam in the packaged scene. Verify object identity, collision and the baked route after unloading and reloading.

### E16 — UI and input

- [ ] Build a widget designer with drag placement, anchors, layout constraints, styles, reusable controls, bindings and previews at multiple sizes.
- [ ] Map actions to keyboard, mouse and controller. Expose focus navigation, rebinding and input routing between UI and viewport.

**Exit** — Author a settings menu, operate it with a controller, rebind an action and restore the binding after restart. Check focus and clipping at two resolutions and display scales.

### E17 — Audio

- [ ] Preview sound assets, wire sound graphs, place spatial emitters and edit attenuation and mixer groups. Expose playback events to AceGraph and Sequencer.
- [ ] Display active voices and enforce per-group limits. Release preview sounds when closing a tab or stopping play.

**Exit** — Trigger a sound from the lamp switch, walk past it and adjust its mix from the menu. Compare editor and packaged playback. Repeat play and stop without accumulating voices.

### E18 — Development tools

#### Phase 5 · Play, debugging and productivity

- [ ] Trace one frame across CPU, GPU and scripts. Inspect allocations, asset size, dependencies and build differences. Jump from an expensive event to its graph or component.
- [ ] Integrate source control status, diffs and conflict reporting. Reimport a live asset and show affected documents before applying a change.
- [ ] Manage plugins and compile C++ through AceBuild inside the editor. Preserve unsaved work on a failed build. Restart safely when native code or reflected layouts change.

**Exit** — Profile a repeatable scene, identify an expensive asset, change it and compare traces. Introduce a compiler error, recover through the editor and reopen the same documents after a successful rebuild.

### E19 — Local networking

- [ ] Launch two isolated local play clients with separate inputs, logs and debug targets. Inspect replication, ownership and per-client state using a small shared actor.
- [ ] Compare an authoritative server with deterministic lockstep under controlled latency, loss, reordering and reconnect. Record input delay, divergence, snapshot size and recovery cost.

**Exit** — Change the actor on one client, disconnect and rejoin the second, and check agreement after recovery. Reject incompatible versions clearly. Record the trade-offs before choosing a networking model for any game.

### Further engine goals

A second platform or rendering backend remains an independent experiment. Use the same scene, shader cook, input recording and saved data on both targets. Compare compatibility, image quality and performance before adding a supported platform.

## M5 — Establish the shared content pipeline

### M5a — Import and cook original fixtures

- [x] Implement a shared AssetTools library used by AceCook and the editor. Store stable asset IDs, source-relative paths, import settings, submesh mappings, dependencies and versions. Preserve references across moves and reimports. Report missing textures and incompatible changes with filenames.
- [x] Import the [original glTF fixtures](../Content/Tests/README.md). Check dimensions, pivots, normals, winding, hierarchy, instancing and material assignments. Add an original textured cutout to cover UVs, color space and alpha.
- [x] Cook only referenced runtime data. Key the derived cache by source and dependency hashes, converter version, recipe, schema and platform. Keep gameplay footprints explicit so a changed visual mesh cannot silently change navigation.

**Exit** — On a second checkout, cook and load the fixtures without access to the source files at runtime. Rename a mesh and edit a texture. Check stable IDs, unchanged placements and exactly which assets were rebuilt. A missing dependency names the source and referring asset.

[Asset pipeline commands and results](AssetPipeline.md) cover the importer, cache, source-free gallery run, supported formats and limitations.

### M5b — Validate a real Synty pack

**On hold · M5b–M10.** Retain these checks for the next game development pass. Use original, shareable fixtures for engine work.

Check the chosen pack first. [Synty's FAQ](https://syntystore.com/en-gb/community/faq) points to each pack's technical information for source availability. For example, [POLYGON Knights](https://syntystore.com/en-gb/products/polygon-knights-pack) lists FBX source files and characters without included animations. Treat animation availability as a separate check.

- [ ] Select a prop, a building, a cutout plant and a character where available. Preserve originals privately. If only packaged Unreal or Unity content is available, look for authorized source downloads or an export workflow allowed for those assets. Continue with the shareable fixtures until the real pack is validated.
- [ ] Convert one example offline to GLB with a recorded preset if needed. Verify a one-meter reference cube, pivots, orientation, winding, normals, UVs, palette colors, texture color space, alpha cutoff and material slots. Compare against a reference image of the source.
- [ ] Build a test street or camp from repeated props. Add simple sun lighting, shadows and team-color variations without creating a material per unit. Test a texture edit, rename, clean cache rebuild and missing source.

**Exit** — A real pack scene loads from cooked files with source folders unavailable. Reimporting one texture updates its dependents while preserving placements.

## M6 — Render armies at multiple distances

- [ ] Validate one skeleton, bind pose and compatible idle and walk clips. Test scale, bone orientation and transitions. Keep movement simulation-driven and disable gameplay displacement from animation.
- [ ] Implement region and instance culling, mesh/material batching, LOD thresholds with hysteresis and an instanced selection overlay. Profile CPU extraction, GPU upload, draw calls, shadows and animation separately.
- [ ] Compare full nearby poses, shared sampled poses, simplified distant meshes and strategic icons. Introduce distance-based shadow and animation update budgets. Keep silhouettes, team identity and selected status readable across transitions.
- [ ] Replay Flyover first with primitives, then Synty assets. Save camera positions and screenshots with timing reports for each visibility tier.

**Exit** — Pass the Flyover targets with real content. Zooming and selection do not alter simulation hashes. Report the heaviest camera view and the actual number of meshes, animations and icons.

## M7 — Extend Ace Editor for RTS map authoring

- [ ] Register RTSEditor as an optional extension to E5. Open a copy of the M4 Pass map, migrate its placements to stable level IDs and compare spawns, walkability and replay results against the original.
- [ ] Use the shared viewport, Content Browser, Outliner and reflected Details panel. Let designers place and edit formation markers with transactions, snapping and undo. Preview counts without spawning the full army in edit mode.
- [ ] Add RTS tools for spawn regions, ownership, formation counts, walkability, building footprints and resources. Validate overlapping starts and unreachable starting locations.
- [ ] Start play from an unsaved RTS level, pause and inspect selection, routes, waiting reasons and tick debt. Compare a standalone run from the same saved level. Test recovery from invalid placements and malformed versions.

**Exit** — Create a map from scratch, place Synty props and two armies, undo a change, save, reopen and play. Destroy a building in play mode and verify it remains in the editable level. Repeat ten times and inspect memory.

## M8 — Finish one single-player skirmish

The following is a proposed test game to exercise engine features. Keep its balance and rules in `Games/SandboxRTS`.

- [ ] Define two sides, one resource, a worker, two combat unit types, a headquarters and a production building. Load costs, movement, health, timings and visual references from validated data.
- [ ] Implement gathering, drop-off, construction, placement checks, production queues, rally points, cancellation and ownership. Verify resource accounting with scripted orders.
- [ ] Add attack-move, target acquisition, damage, death and victory on headquarters loss. Use local queries and stagger expensive decisions across ticks. Test simultaneous losses and a draw.
- [ ] Implement per-team unexplored, explored and currently visible areas. Filter world views, minimap and targeting consistently. Ensure AI follows the same visibility and command rules.
- [ ] Add a simple opponent that gathers, produces, attacks and rebuilds. Build resource, selection, queue, minimap and results UI. Add basic audio with limits for simultaneous events.
- [ ] Use the E7 objective graph in a match. Support save, load, restart, replay and return to menu. Add a scripted match to the regression suite. Compare uninterrupted results with a mid-match restore.

**Exit** — Finish a match against AI from a fresh launch, replay it to the same outcome, and change unit cost or spawn count without rebuilding C++. Start with a small map before scaling up.

## M9 — Ship a local test build and verify full scale

- [ ] Use the E8 packaging path to stage the executable, required libraries, shaders, graph bytecode, defaults and cooked dependencies into an empty output directory. Exclude editor code, source assets, local settings, caches and credentials. Review dependencies and asset terms before distribution.
- [ ] Run on a clean Windows environment without CLion, the source tree or conversion tools. Verify startup, save paths, missing-data errors, input, display settings and shutdown.
- [ ] Run Battle, Flyover and the soak test in the packaged build. Compare headless and client hashes. Include player commands during peak load, mass selection, path invalidation and a camera sweep.
- [ ] Publish a local performance report with tested limits, known failures, reference hardware and quality settings. Preserve a small automated suite on every change and rerun full benchmarks for performance-sensitive work.

**Exit** — The packaged game completes a skirmish and the controlled 50,000-active-unit Battle meets the stated budgets. Record the 75,000 stress result separately. Avoid claiming capacity beyond the tested workloads.

## M10 — Prove reuse and choose the next investment

- [ ] Use the E9 project generator to create a second strategy game with different definitions, victory rules and content. Extract an `RTSBlank` template and check that reusable RTS modules have no dependencies on SandboxRTS.
- [ ] Prototype a second desktop platform if needed. Validate case-sensitive paths, input, renderer, shader cooking and saved data outside Windows.
- [ ] Before multiplayer, replay identical commands across machines, compilers and worker counts. Compare deterministic lockstep with an authoritative server using measured input latency, divergence, snapshot size and recovery cost. Prototype two clients and simulated latency before committing.
- [ ] Choose advanced terrain, streaming, mod support, additional movement classes or richer editor tools based on the next game's measured needs.

**Exit** — Both games build and run against one engine without copying engine source. Document the first feature that needs a new module and the evidence for it.

## Scope boundaries for the first game

When game work resumes, keep the first game focused on a single-player match. SandboxRTS owns the game rules. The [editor roadmap](#editor-roadmap) can advance independently. Marketplaces, online services, seamless native code reload, full rigid-body physics per unit and multiple graphics backends remain outside the first game's release criteria.
