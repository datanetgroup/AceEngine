# Ace Engine design

[Overview](../../README.md) · [Roadmap](Roadmap.md) · [Scale tests](ScaleTests.md)

## What working in Ace should feel like

Create a project from a template and enable the plugins it needs. Add a C++ component, expose a property and a function, and build. Open the project in Ace Editor, place an object in a 3D viewport, adjust it in Details and connect its events in a visual graph. Press Play, inspect a breakpoint, stop and return to the original scene. Package the project from the editor or the command line.

For SandboxRTS, enable the RTS plugin, import a Synty building, adjust its footprint and place two army spawn markers. Play the map, order a formation around the building and replay its orders headlessly. For Workshop, leave RTS disabled and build an interactive room with the same tools.

The familiar parts come from Unreal's [directory structure](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-directory-structure), [modules](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-modules), [gameplay framework](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-framework-quick-reference-in-unreal-engine) and [Play In Editor](https://dev.epicgames.com/documentation/en-us/unreal-engine/ineditor-testing-play-and-simulate-in-unreal-engine). For armies, the closer reference is [MassEntity](https://dev.epicgames.com/documentation/unreal-engine/overview-of-mass-entity-in-unreal-engine?lang=en-US), with data processed in batches. Ace defines its own formats and APIs. CMake bootstraps [AceBuild](AceBuild.md). AceBuild resolves module rules and composition into one action graph. Its native executor runs the compiler and tools directly for [packaging](Packaging.md). The Ninja executor and CMake presets remain available for development.

## Target directory structure

This is the destination. Create a directory when it gains its first real file. Names for the sample game and descriptors are working names.

```text
AceEngine/
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
├── Engine/
│   ├── Build/                       CMake helpers, packaging scripts, CI inputs
│   ├── Config/                      BaseEngine.ini, BaseInput.ini
│   ├── Content/                     fallback materials, primitives, editor icons
│   ├── Documentation/               plans, build guide, benchmark reports
│   ├── Shaders/                     shared shader sources
│   ├── Source/
│   │   ├── Runtime/
│   │   │   ├── Core/                IDs, diagnostics, time, common utilities
│   │   │   ├── Projects/            project descriptors, config and module selection
│   │   │   ├── Reflection/          type registry, property access, call wrappers
│   │   │   ├── GraphRuntime/        verified bytecode, instances and execution
│   │   │   ├── Application/         platform, input, window and event loop
│   │   │   ├── Assets/              asset IDs, registry, cooked data readers
│   │   │   ├── Engine/              world, levels, actors, components
│   │   │   ├── Simulation/          tick scheduling, entities, commands, snapshots
│   │   │   ├── RHI/                 graphics resources and command submission
│   │   │   ├── Renderer/            visibility, materials, lighting, draw batches
│   │   │   ├── Viewport/            input routing, selection and transform controls
│   │   │   ├── Animation/           rigs, clips, pose sampling
│   │   │   ├── UI/                  game HUD primitives and input routing
│   │   │   └── Audio/               playback and voice budgets
│   │   ├── Editor/
│   │   │   ├── EditorUI/            native panels, level tabs, docking, preferences and input
│   │   │   ├── LevelEditor/         transactions, visual classes, selection, play sessions
│   │   │   ├── GraphEditor/         graph authoring, validation and debugging UI
│   │   │   └── ContentBrowser/      search, thumbnails, import and reimport
│   │   ├── Developer/
│   │   │   ├── AssetTools/          import, validate, convert and cook
│   │   │   ├── GraphCompiler/       type checking, bytecode and debug symbols
│   │   │   └── Profiling/           trace readers and reports
│   │   ├── Programs/                executable entry points
│   │   │   ├── AceBuild/            target resolution, action graph and execution
│   │   │   ├── AceHub/              Windows desktop project and SDK manager
│   │   │   ├── AceReflect/          host-side metadata generator
│   │   │   ├── AceEditor/           project-specific editor entry point
│   │   │   ├── AceLauncher/
│   │   │   ├── AceCook/
│   │   │   ├── AceBench/
│   │   │   └── AceTests/
│   │   └── ThirdParty/              pinned dependency definitions and notices
│   ├── Plugins/
│   │   ├── Runtime/RTS/             reusable strategy systems
│   │   │   ├── RTS.aceplugin
│   │   │   └── Source/
│   │   │       ├── RTSSim/          orders, formations, navigation, visibility
│   │   │       ├── RTSPresentation/  camera, selection, unit visualization
│   │   │       └── RTSEditor/       spawn regions, footprint and path overlays
│   │   └── Editor/SyntyTools/       optional import presets and validation
│   ├── Binaries/                    generated executables and shared libraries
│   ├── DerivedDataCache/            disposable converted data
│   ├── Intermediate/                generated build trees and code
│   └── Saved/                       logs, traces and local settings
├── Games/
│   ├── Workshop/                    small 3D project without RTS
│   └── SandboxRTS/
│       ├── SandboxRTS.aceproject     project descriptor
│       ├── Build/                   packaging resources
│       ├── Config/                  DefaultEngine.ini, DefaultGame.ini, DefaultInput.ini
│       ├── Content/
│       │   ├── Art/                 meshes, materials, rigs and clips
│       │   ├── Audio/
│       │   ├── Data/                units, buildings, factions and costs
│       │   ├── Maps/                test range, skirmish and scale scenarios
│       │   └── UI/
│       ├── SourceArt/               private source inputs and conversion recipes
│       ├── Source/
│       │   ├── SandboxRTS/          match rules, economy, AI, victory conditions
│       │   ├── SandboxRTSClient/    HUD and game-specific visual feedback
│       │   └── SandboxRTSEditor/    custom authoring tools, only if needed
│       ├── Plugins/                 game-specific extensions
│       └── Binaries/, Intermediate/, Saved/   generated per game
└── Templates/
    └── RTSBlank/                    extracted after a second project can use it
```

### Build and dependency rules

Use the [engineering standards](EngineeringStandards.md) for module declarations, testing and lifetime conventions. The CMake compatibility path uses [AceTargets.cmake](../Build/AceTargets.cmake). Each runtime module compiles its own tests as a separate consumer of its public interface. AceTests combines those objects with program-level integration checks.

Each C++ module has a [`.acemodule` rule file](Projects.md), a `Public/<ModuleName>/` include tree, `Private/` implementation files and optional `Tests/`. Include `Simulation/Public/Simulation/Simulation.h` as `<Simulation/Simulation.h>`. Export dependencies only when consumers need them. Keep third-party headers behind private implementations where practical.

Start with static targets such as `Ace::Core` and `Ace::Simulation`. A plugin initially means a set of opt-in modules linked at build time. Its descriptor records version, dependencies and runtime/editor roles. Validate missing dependencies and cycles at configure time. Dynamic loading and live code reload can wait.

| Consumer | Allowed dependencies and responsibility |
|---|---|
| Simulation → Core | Pure simulation time and state. No window, GPU, editor, game rules or wall clock inside systems. |
| Projects → Core | Read descriptors and layered settings. Select registered factories without importing game headers. |
| Reflection → Core | Own stable type metadata and typed access. Generated registrations belong to the module defining the type. |
| GraphRuntime → Reflection, Core | Execute cooked instructions. The host supplies approved calls, events and budgets. |
| GraphCompiler → GraphRuntime, Reflection | Validate graph sources and emit the runtime format. Shared by editor and cook tools. |
| RTSSim → Simulation | Reusable RTS behavior. Receives plain cooked map and unit data through a setup API. |
| SandboxRTS → RTSSim | Owns the match rules. Both the benchmark and client can run them. |
| Renderer → RHI, World, Assets | Extracts instances, culls, batches and picks meshes. Has no authority to move units or decide what players can see. |
| ScenePlugins → Renderer, GraphRuntime | Bind plugin presentation and activation functions into each selected editor and client. Each scene owns its component data. |
| Viewport → Application, Renderer | Owns one camera and input state. Borrows a scene for interaction and rendering. |
| Engine → Core, Assets, Simulation, Reflection | Coordinates worlds and level loading. Games and optional plugins register behavior at startup. |
| RTSPresentation → Engine, RTSSim, Application, Renderer | Translates input to orders and snapshots to visuals. The client adds its HUD here. |
| Editor → runtime modules, AssetTools, editor extensions | Uses the same world and renderer as the game. Runtime targets never link editor code. |
| AceBench / AceCook / AceLauncher | Compose only the modules needed for headless tests, offline content work or a playable client respectively. |

Build the selected game into the launcher and editor initially. Use a JSON `.aceproject` for name, schema version, engine compatibility, enabled plugins, game modules, content roots and startup map. Diagnose an unbuilt module with a rebuild instruction. Keep runtime setup data out of CMake. Resolve configuration in order from engine base to project defaults to local overrides to command line. Record all simulation-affecting values in the replay header.

Version source, descriptors, default configuration, maps, import recipes, asset metadata and shareable test content. Ignore generated paths, IDE state, user presets, private art and local reports. Preserve licensed source inputs and any private dependencies in a separate backed-up location available to authorized builds. A cache must always be rebuildable.

## Engine tooling contracts

The [engine milestones](Roadmap.md#engine-milestones) track each contract. [AceBuild](AceBuild.md), [AceReflect](AceReflect.md), [Ace Editor](Editor.md) and [AceGraph](AceGraph.md) implement the current Workshop workflow. The [build instructions](Building.md) cover both supported projects.

The [installed engine](InstalledEngine.md) keeps the module rules and public headers. AceBuild compiles the union of engine dependencies selected by Workshop and SandboxRTS into separate Debug, Release and Shipping archives. At project build time the host compiles local sources, reflection and composition against the selected archives. The project owns its build directories, asset cache and editor saves. A development sidecar locates the physical engine and game directories. A packaged game resolves its own files from the executable directory.

### Project composition

| Input | Owns | Example |
|---|---|---|
| Project descriptor | Engine compatibility, game modules, enabled plugins, content roots and startup scene | SandboxRTS enables RTS. Workshop opens a room without it. |
| Plugin descriptor | Version, dependencies, contributed modules, content and supported hosts | RTS contributes simulation, presentation and editor extensions. |
| Module rules | Sources, public and private dependencies, exported headers, generated inputs and target restrictions | RTSSim depends on Simulation and has no window dependency. |
| Target rules | Entry point, role, platform, configuration and root modules | A headless replay target can include game rules while excluding RHI and UI. |

Resolve dependencies before compilation. Reject cycles, missing versions and forbidden role edges, including transitive ones. Generate a registration table per executable. Each host initializes modules in dependency order and stores the registration handles needed to undo startup. A module removes callbacks, cancels work and releases owned resources before its dependencies stop. Test two start/stop cycles in one process. Static composition is sufficient for the first plugin system.

| Target | Includes | Must exclude |
|---|---|---|
| Headless tests or replay | Selected simulation, game rules and optional gameplay graph runtime | Window, renderer, editor, graph authoring UI |
| Standalone game | Selected game, runtime plugins, presentation and cooked data | Editor, importers, graph compiler and build tools |
| Editor | Selected runtime, editing tools, importers, graph compiler and editor plugins | Unselected games and plugins |
| Cook tool | Asset readers, validators, converters and graph compiler | Interactive editor and running game session |

### From C++ to a playable object

1. **Resolve.** AceBuild selects the project and target, checks module roles and schedules host tools before their consumers. Bootstrap tools depend on a small, non-generated subset of Core. During migration, each module has one authoritative rule source. Preserve existing presets and CLion integration while comparing outputs.
2. **Generate.** AceReflect reads annotated declarations with the same include paths and definitions as their target. It emits per-module registration, accessors, call wrappers and a versioned schema. Record dependencies on included declarations. Leave unchanged output files untouched to avoid rebuild cascades.
3. **Author.** A door component exposes an editable opening angle and a script-callable Open function. Details validates changes through the reflected setter and keeps an undoable scene snapshot. The prefab stores defaults. A placed door stores its overrides.
4. **Compile and cook.** The visual editor connects the switch event to Open through typed pins. The compiler resolves allowed member IDs, validates types and emits instructions plus a source map. The cooker follows references to prefab, mesh, material and graph assets. It rejects missing required plugins or incompatible schemas before staging.
5. **Run.** Create the play world from a level snapshot. Bind each graph instance to a world-scoped object handle. Check handle lifetime and call permissions at runtime. Stopping play discards graph state, subscriptions and spawned objects. The editor retains its transaction history and unsaved authoring state.

Keep stable asset, type, member, placed-object and graph-node IDs separate from transient runtime handles. A display-name change preserves identity. An incompatible schema change needs an explicit conversion or an actionable load failure. Save data must survive refactors without depending on memory offsets, object addresses or array positions.

### Scripting and simulation boundary

Presentation scripts can use frame time and local input for effects, UI and camera behavior. They can submit validated player requests. Gameplay scripts run in the fixed-tick host with ordered events, explicit state and a restricted native API. Only the host commits simulation changes. Record the graph content version, instruction budget and deferred state wherever they can affect the next tick.

For example, one reflected objective can watch the number of friendly units inside a region. A native spatial system supplies a count once per scheduled check. A graph starts a tick timer and emits an objective event. Changing the camera or closing an editor panel must leave that event sequence unchanged. Use bulk systems for movement, proximity and rendering of large armies.

## Runtime model

| Concept | Lifetime and purpose |
|---|---|
| Engine and GameInstance | Engine owns process services. GameInstance survives map changes and holds session preferences. |
| World and Level | A World owns one running or editable scene. A Level stores placements, terrain, navigation inputs, markers and asset references. Each play session gets its own World. |
| Actor and Component | Use stable authoring IDs for cameras, lights, map objectives, spawn markers and special interactive objects. Components supply focused behavior. Register ticks only where necessary. |
| GameMode, GameState and PlayerState | The sample's rules decide allowed orders, spawning and victory. Readable state exposes match progress, resources, teams and ownership. |
| PlayerController and HUD | Camera, drag selection, control groups, minimap and order previews are per-player presentation. The controller submits requests to the simulation. |
| Simulation world | Owns individual entities, spatial grids, orders, health and resources. A placed barracks creates a simulation building. Its runtime health has one owner. |
| World subsystems | Per-world services such as navigation and visibility have explicit creation, reset and teardown. No global current world. |

**Example** — A designer places two formation markers, each referencing a unit definition and a count of 25,000. The map stores two records. When the match starts, the simulation allocates 50,000 individual entity handles and component rows. The outliner still shows two markers. A debug inspector can select one live unit by ID without creating 50,000 editor objects.

### One order, end to end

1. The controller projects the cursor onto the ground and queries the latest snapshot for friendly units. It draws a destination preview locally.
2. On confirmation, submit a command containing target tick, player ID, per-player sequence, order kind, stable selection and quantized destination. Large groups can use a versioned membership record. A replay must reproduce the exact selected set.
3. At the tick boundary, order by tick, player and sequence. Validate ownership, generation, target and cost. Define behavior for dead members, duplicates and late orders. AI uses the same path. Record canonical external input once.
4. Apply orders, assign formation slots, service bounded path requests, compute movement from previous positions, update spatial membership, resolve interactions, economy and visibility, then commit queued spawns and removals. Fix tie breaks by ID. Document the order in tests.
5. Publish a compact, immutable view of IDs, positions, heading, visual type, team, animation state and visibility. Render between completed states. A delayed frame can skip a visual snapshot without losing an order or a simulation tick.
6. During replay, run from a known initial state and seed. Regenerate deterministic AI decisions or play back recorded AI decisions with AI disabled. Choose one mode per recording. Hash canonical state, including deferred work, independent of pointer values and memory layout.

### Prototype boundaries

The Windows range uses `Application` for the resizable window and events, `RHI` for instanced boxes, `RTSPresentation` for the camera, selection and interpolation, and `SandboxRTSClient` for the HUD and snapshot exchange. `Projects` loads the selected project's descriptor and settings. `SandboxRTS` reads the Pass map, owns the session and verifies command logs without opening a window. The independent [Workshop](Projects.md) game and its [inspection views](Viewport.md) share the indexed renderer and use no RTS plugin. The March test also draws a second camera through Renderer while retaining the original lightweight box and HUD path for the main range.

The `ScaleScenarios` developer target supplies the same March workload to AceBench and the camera test. Timers, allocation overrides and report writers stay out of RTSSim. The headless benchmark has no graphics or game dependency.

### Scaling decisions

- Start with dense per-component arrays, generation-checked IDs and explicit system loops. Separate frequently touched movement fields from names, models and UI data. Benchmark before building a general ECS or scheduler.
- Start with a fixed 20 Hz simulation and an independently paced renderer. Prove correctness on one thread. Use a dedicated simulation thread and bounded snapshot buffers for the integrated scale test. Add workers to measured bottlenecks with ordered merges and repeat the replay checks.
- Use a ground grid for the first maps. Bake traversability and clearance from terrain and building footprints. Share routes between units with the same goal and movement class. Use local spatial queries for avoidance and targeting. Split routes into sectors and cache goal fields when measured. Invalidate affected sectors on construction.
- Represent simulation coordinates in integer centimeters with wide intermediates and specified rounding. Use meters in authoring, Y up, right-handed axes, forward along negative Z, and camera-relative floats for rendering. Test conversions and coordinate bounds. Same-build replay is the initial promise. Cross-machine lockstep needs separate evidence.
- Batch repeated visible meshes by material and LOD. Cull map regions first, then instances. Reserve unique poses and detailed shadows for nearby units. Share sampled poses at medium range, and use simplified meshes or icons at strategic zoom. Camera distance never disables gameplay.
- Keep the first map resident. Separate terrain tiles, navigation sectors and render chunks so they can be streamed later. Measure memory and camera hitches before building a world streaming system.

## Proposed first technology choices

| Area | Starting point | Decision test |
|---|---|---|
| Toolchain | C++20, CMake presets, Ninja, CTest, CLion MinGW on Windows. AceBuild supports direct execution and Ninja. | Compare clean, incremental and no-op builds, generated files, test results and IDE integration. Add an MSVC build before relying on compiler-specific behavior. |
| Window and graphics | [M4 prototype](SandboxRTS.md) uses Win32 and Direct3D 11. SDL3 GPU with Direct3D 12 remains a candidate for a future portability evaluation. | Verify resize, shader compilation, instanced draws, buffer updates and GPU timing on the reference PC. Keep graphics types out of game headers. |
| Editor | Use EditorUI for [docked and floating panels](EditorWorkspace.md), simultaneous camera views and open levels with independent undo histories. Use LevelEditor to resolve [visual classes](VisualClasses.md) into level-local prototypes before editing and cooking. Drive Details and visual nodes from AceReflect metadata. | Add a component in a project plugin, edit it, undo, serialize and debug a graph without changing the core editor. |
| Assets | glTF 2.0 / GLB interchange, a pinned offline converter where needed, versioned JSON metadata and cooked runtime blobs | Validate static props and one animated character from a chosen pack. Document tool versions and dependency licenses. |

These are proposals to test during the roadmap. Keep the scope of each abstraction limited to its first working use.
