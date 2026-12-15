# Ace Engine design

[Overview](../../README.md) · [Roadmap](Roadmap.md) · [Scale tests](ScaleTests.md)

## What working in Ace should feel like

Open a game project in Ace Editor. Import a Synty building into the Content Browser, drag it onto a map, adjust its footprint in Details and place two army spawn markers. Press Play, select a formation and order it around the building. Stop to return to the original map. Change a unit definition, play again, then cook and launch the same map outside the editor.

The familiar parts come from Unreal's [directory structure](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-directory-structure), [modules](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-modules), [gameplay framework](https://dev.epicgames.com/documentation/en-us/unreal-engine/gameplay-framework-quick-reference-in-unreal-engine) and [Play In Editor](https://dev.epicgames.com/documentation/en-us/unreal-engine/ineditor-testing-play-and-simulate-in-unreal-engine). For armies, the closer reference is [MassEntity](https://dev.epicgames.com/documentation/unreal-engine/overview-of-mass-entity-in-unreal-engine?lang=en-US), with data processed in batches. Ace will have its own implementation, file formats and CMake build.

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
│   │   │   ├── Application/         platform, input, window and event loop
│   │   │   ├── Assets/              asset IDs, registry, cooked data readers
│   │   │   ├── Engine/              project, world, levels, actors, components
│   │   │   ├── Simulation/          tick scheduling, entities, commands, snapshots
│   │   │   ├── RHI/                 graphics resources and command submission
│   │   │   ├── Renderer/            visibility, materials, lighting, draw batches
│   │   │   ├── Animation/           rigs, clips, pose sampling
│   │   │   ├── UI/                  game HUD primitives and input routing
│   │   │   └── Audio/               playback and voice budgets
│   │   ├── Editor/
│   │   │   ├── AceEditor/           host, menus, project selection, play sessions
│   │   │   ├── LevelEditor/         viewport, outliner, selection, undo, details
│   │   │   └── ContentBrowser/      search, thumbnails, import and reimport
│   │   ├── Developer/
│   │   │   ├── AssetTools/          import, validate, convert and cook
│   │   │   └── Profiling/           trace readers and reports
│   │   ├── Programs/                executable entry points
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

Use the [engineering standards](EngineeringStandards.md) for module declarations, testing and lifetime conventions. The current targets use [AceTargets.cmake](../Build/AceTargets.cmake). Each runtime module compiles its own tests as a separate consumer of its public interface. AceTests combines those objects with program-level integration checks.

Each C++ module has a `CMakeLists.txt`, a `Public/<ModuleName>/` include tree, `Private/` implementation files and optional `Tests/`. For example, `Simulation/Public/Simulation/World.h` is included as `<Simulation/World.h>`. Expose dependencies through CMake `PUBLIC` only when consumers need them. Keep third-party headers behind private implementations where practical.

Start with static targets such as `Ace::Core` and `Ace::Simulation`. A plugin initially means a set of opt-in modules linked at build time. Its descriptor records version, dependencies and runtime/editor roles. Validate missing dependencies and cycles at configure time. Dynamic loading and live code reload can wait.

| Consumer | Allowed dependencies and responsibility |
|---|---|
| Simulation → Core | Pure simulation time and state. No window, GPU, editor, game rules or wall clock inside systems. |
| RTSSim → Simulation | Reusable RTS behavior. Receives plain cooked map and unit data through a setup API. |
| SandboxRTS → RTSSim | Owns the match rules. Both the benchmark and client can run them. |
| Renderer → RHI, Assets, Core | Reads render data. Has no authority to move units or decide what players can see. |
| Engine → Core, Assets, Simulation | Coordinates worlds and level loading. Games register behavior at startup. |
| RTSPresentation → Engine, RTSSim, Application, Renderer | Translates input to orders and snapshots to visuals. The client adds its HUD here. |
| Editor → runtime modules, AssetTools, editor extensions | Uses the same world and renderer as the game. Runtime targets never link editor code. |
| AceBench / AceCook / AceLauncher | Compose only the modules needed for headless tests, offline content work or a playable client respectively. |

Build the selected game into the launcher and editor initially. Use a JSON `.aceproject` for name, schema version, engine compatibility, enabled plugins, game modules, content roots and startup map. Diagnose an unbuilt module with a rebuild instruction. Keep runtime setup data out of CMake. Resolve configuration in order from engine base to project defaults to local overrides to command line. Record all simulation-affecting values in the replay header.

Version source, descriptors, default configuration, maps, import recipes, asset metadata and shareable test content. Ignore generated paths, IDE state, user presets, private art and local reports. Preserve licensed source inputs and any private dependencies in a separate backed-up location available to authorized builds. A cache must always be rebuildable.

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
| Toolchain | C++20, CMake presets, Ninja, CTest, CLion MinGW on Windows | Clean Debug and Release builds inside and outside CLion. Add an MSVC build before relying on compiler-specific behavior. |
| Window and graphics | Evaluate SDL3 with its GPU API as a thin first RHI backend, starting with Direct3D 12 on Windows | Prove resize, shader compilation, instanced draws, buffer updates and GPU timing on the reference PC. Keep graphics types out of game headers. |
| Editor | Dear ImGui panels over the game viewport and explicit property descriptions | Prove edit, undo, serialization and play isolation before investing in reflection or a custom widget library. |
| Assets | glTF 2.0 / GLB interchange, a pinned offline converter where needed, versioned JSON metadata and cooked runtime blobs | Validate static props and one animated character from a chosen pack. Document tool versions and dependency licenses. |

These are proposals to test during the roadmap. Keep the scope of each abstraction limited to its first working use.
