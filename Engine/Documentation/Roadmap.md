# Ace Engine implementation roadmap

[Overview](../../README.md) · [Architecture and folder layout](Architecture.md) · [50,000-unit test plan](ScaleTests.md)

**Agreed direction** · Windows PC first, room for other platforms, 50,000+ individually active units, single-player first, replayable orders for future multiplayer. Build a reusable engine and one test game together. Use an Unreal-style authoring workflow. Keep C++20 and CMake from the starter project.

**Working assumptions** · One developer, a 3D ground-based RTS on initially flat terrain, a 20 Hz simulation, a 60 FPS client and a small two-faction test game. These are starting choices for validation. No setting or particular Synty pack is required.

## How to follow the plan

Work in milestone order unless a dependency below allows earlier work. Check a box after the implementation and its tests pass. For each exit, record the build, commands, observed result and remaining limitations. Keep a failing scenario as a regression test. Update this plan when a measured result changes a decision.

| Milestone | Depends on | What we can demonstrate |
|---|---|---|
| M0 · Workspace | Starter | Build, test and launch a console program |
| M1 · Simulation | M0 | Replay a 100-unit exercise exactly |
| M2 · First scale proof | M1 | March 50,000 active units and measure 75,000 |
| M2.5 · Foundation review | M2 | Reproduce M2, catch regressions and establish module conventions |
| M3 · Movement | M2.5 | Navigate obstacles and changing routes |
| M4 · Interactive client | M1, integrate M3 | Select and command units on a visible map |
| M5 · Content | M4, pack audit from M0 | Import, reimport and cook a Synty scene |
| M6 · Army rendering | M2, M5 | Zoom from animated units to the whole army |
| M7 · Editor | M4, M5 | Author, save and play a map without editing code |
| M8 · Skirmish | M3, M6, M7 | Play a complete single-player match against AI |
| M9 · Release proof | M8 | Package, replay and profile a full-scale battle |
| M10 · Reuse | M9 | Start a second game without forking the engine |

M0–M2 are the first development cycle. A basic M4 viewport can move forward after M1 if it helps debug navigation. Keep the 50,000-unit headless benchmark independent of graphics and art. M6 and M7 can proceed in either order.

## M0 — Establish a build that can grow

The starting tree has a CMake 4.3 requirement, a shared library and a single `hello()` function in `library.cpp` / `library.h`. There is no game entry point, test suite or Git repository at planning time. The inspected CLion toolchain has CMake 4.3.1, Ninja and MinGW GCC 15.2. The terminal resolves CMake 4.1.2.

Completed on 2026-12-13. See the [build guide and verification results](Building.md), [reference PC](Benchmarks/ReferencePC.md), [POLYGON Office inventory](SyntyInventory.md) and [original test fixtures](../Content/Tests/README.md).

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

- [ ] Define walkable cells, obstacle footprints, team start zones and clearance for two unit sizes. Build a simple grid search and small fixtures for corners, narrow gaps and impossible goals.
- [ ] Add selection groups, queued waypoints, formation orientation and slot assignment. Send one group through a shared route, then let individual units steer into their slots. Handle changing membership and deaths.
- [ ] Add local separation, arrival tolerance and a stuck-unit diagnostic. Measure peak cell occupancy, candidates examined and accepted neighbors as suggested by the [M2 density results](Benchmarks/March-20261214.md). Test crossing crowds, opposing traffic and blocked destinations.
- [ ] Queue path work with a deterministic node budget. Invalidate affected routes after a building appears or disappears. Compare sector paths or shared flow fields against the baseline if route work dominates.
- [ ] Add a trace with desired velocity, current slot, route and reason for waiting. Display it in M4. Include route queues and invalidation state in replay checks.

**Exit** — Crossing and Blockade pass at the scales in the [test plan](ScaleTests.md). No route request remains silently pending, and an isolated group can recover after a new order.

## M4 — Put the player in control

- [ ] Introduce the game descriptor, configuration layering and `SandboxRTS` modules. Load a versioned text map with a ground plane, camera bounds, blockers and spawn markers. Test broken references and invalid placements.
- [ ] Prototype the [proposed graphics backend](Architecture.md). Open a resizable window, compile shaders, draw a depth-tested ground grid and instance colored shapes from simulation snapshots. Handle minimization and shutdown.
- [ ] Add pan, rotate, zoom, edge scrolling, cursor-to-ground projection, point selection, drag selection, additive selection, control groups, move, stop and queued orders. Show destinations, team colors and formation previews.
- [ ] Run the simulation independently of rendering. Display interpolation, tick debt, selected count, frame timings and path diagnostics. Exercise pause, step and restart.

**Exit** — Select 100 units and move them around a wall. Save the command log and reproduce the same result headlessly. Load the March workload, point the camera away and back and verify the simulation is unchanged.

## M5 — Establish the Synty content pipeline

Check the chosen pack first. [Synty's FAQ](https://syntystore.com/en-gb/community/faq) points to each pack's technical information for source availability. For example, [POLYGON Knights](https://syntystore.com/en-gb/products/polygon-knights-pack) lists FBX source files and characters without included animations. Treat animation availability as a separate check.

- [ ] Select a prop, a building, a cutout plant and a character where available. Preserve originals privately. If only packaged Unreal or Unity content is available, look for authorized source downloads or an export workflow allowed for those assets. Continue with the shareable fixtures until the real pack is validated.
- [ ] Convert one example offline to GLB with a recorded preset if needed. Verify a one-meter reference cube, pivots, orientation, winding, normals, UVs, palette colors, texture color space, alpha cutoff and material slots. Compare against a reference image of the source.
- [ ] Implement a shared AssetTools library used by AceCook and the editor. Store stable asset IDs, source-relative paths, import settings, submesh mappings, dependencies and versions. Preserve references across moves and reimports. Report missing textures and incompatible changes with filenames.
- [ ] Cook only referenced runtime data. Key the derived cache by source and dependency hashes, converter version, recipe, schema and platform. Keep gameplay footprints explicit so a changed visual mesh cannot silently change navigation.
- [ ] Build a test street or camp from repeated props. Add simple sun lighting, shadows and team-color variations without creating a material per unit. Test a texture edit, rename, clean cache rebuild and missing source.

**Exit** — A real pack scene loads from cooked files with source folders unavailable. Reimporting one texture updates its dependents while preserving placements. A clean cook of the shareable test scene works on a second checkout.

## M6 — Render armies at multiple distances

- [ ] Validate one skeleton, bind pose and compatible idle and walk clips. Test scale, bone orientation and transitions. Keep movement simulation-driven and disable gameplay displacement from animation.
- [ ] Implement region and instance culling, mesh/material batching, LOD thresholds with hysteresis and an instanced selection overlay. Profile CPU extraction, GPU upload, draw calls, shadows and animation separately.
- [ ] Compare full nearby poses, shared sampled poses, simplified distant meshes and strategic icons. Introduce distance-based shadow and animation update budgets. Keep silhouettes, team identity and selected status readable across transitions.
- [ ] Replay Flyover first with primitives, then Synty assets. Save camera positions and screenshots with timing reports for each visibility tier.

**Exit** — Pass the Flyover targets with real content. Zooming and selection do not alter simulation hashes. Report the heaviest camera view and the actual number of meshes, animations and icons.

## M7 — Build the smallest useful Ace Editor

- [ ] Open a project and level. Reuse the client renderer for a viewport with grid snapping, move, rotate, scale, multi-select and camera bookmarks.
- [ ] Add a Content Browser with asset search, import, reimport and drag placement. Add a World Outliner and a Details panel driven by a small explicit property schema.
- [ ] Support undo and redo for placement, deletion and property changes. Save maps atomically with stable IDs and version checks. Warn on unsaved changes and test recovery from malformed files.
- [ ] Add RTS tools for spawn regions, ownership, formation counts, walkability, building footprints and resources. Validate overlapping starts and unreachable starting locations.
- [ ] Add Play, Pause, Step and Stop. Start play from a copy of the current level including unsaved edits. Release all session state on stop. Offer a standalone launch using the same game module.

**Exit** — Create a map from scratch, place Synty props and two armies, undo a change, save, reopen and play. Destroy a building in play mode and verify it remains in the editable level. Repeat ten times and inspect memory.

## M8 — Finish one single-player skirmish

The following is a proposed test game to exercise engine features. Keep its balance and rules in `Games/SandboxRTS`.

- [ ] Define two sides, one resource, a worker, two combat unit types, a headquarters and a production building. Load costs, movement, health, timings and visual references from validated data.
- [ ] Implement gathering, drop-off, construction, placement checks, production queues, rally points, cancellation and ownership. Verify resource accounting with scripted orders.
- [ ] Add attack-move, target acquisition, damage, death and victory on headquarters loss. Use local queries and stagger expensive decisions across ticks. Test simultaneous losses and a draw.
- [ ] Implement per-team unexplored, explored and currently visible areas. Filter world views, minimap and targeting consistently. Ensure AI follows the same visibility and command rules.
- [ ] Add a simple opponent that gathers, produces, attacks and rebuilds. Build resource, selection, queue, minimap and results UI. Add basic audio with limits for simultaneous events.
- [ ] Support save, load, restart, replay and return to menu. Add a scripted match to the regression suite. Compare uninterrupted results with a mid-match restore.

**Exit** — Finish a match against AI from a fresh launch, replay it to the same outcome, and change unit cost or spawn count without rebuilding C++. Start with a small map before scaling up.

## M9 — Ship a local test build and verify full scale

- [ ] Stage the executable, required libraries, shaders, defaults and cooked dependencies into an empty output directory. Exclude editor code, source assets, local settings, caches and credentials. Review dependencies and asset terms before distribution.
- [ ] Run on a clean Windows environment without CLion, the source tree or conversion tools. Verify startup, save paths, missing-data errors, input, display settings and shutdown.
- [ ] Run Battle, Flyover and the soak test in the packaged build. Compare headless and client hashes. Include player commands during peak load, mass selection, path invalidation and a camera sweep.
- [ ] Publish a local performance report with tested limits, known failures, reference hardware and quality settings. Preserve a small automated suite on every change and rerun full benchmarks for performance-sensitive work.

**Exit** — The packaged game completes a skirmish and the controlled 50,000-active-unit Battle meets the stated budgets. Record the 75,000 stress result separately. Avoid claiming capacity beyond the tested workloads.

## M10 — Prove reuse and choose the next investment

- [ ] Create a second project with different definitions, victory rules and content. Remove any hard-coded SandboxRTS dependencies from engine modules. Extract a minimal `RTSBlank` template and project generator.
- [ ] Prototype a second desktop platform if needed. Validate case-sensitive paths, input, renderer, shader cooking and saved data outside Windows.
- [ ] Before multiplayer, replay identical commands across machines, compilers and worker counts. Compare deterministic lockstep with an authoritative server using measured input latency, divergence, snapshot size and recovery cost. Prototype two clients and simulated latency before committing.
- [ ] Choose advanced terrain, streaming, mod support, additional movement classes, visual scripting or richer editor tools based on the next game's measured needs.

**Exit** — Both games build and run against one engine without copying engine source. Document the first feature that needs a new module and the evidence for it.

## Scope boundaries for the first game

Defer a custom build tool, general reflection generator, Blueprint-style graph editor, live C++ reload, marketplace, cinematic tools, full rigid-body physics per unit, multiple graphics backends and online services. Revisit each when a specific game requirement or measurement justifies the work.
