# Projects and modules

[Roadmap](Roadmap.md#engine-milestones) · [Building](Building.md) · [Architecture](Architecture.md) · [Before E0](Benchmarks/E0-Baseline.md)

## Run Workshop

Workshop is a small interactive room built with the same window and Direct3D 11 backend as SandboxRTS. Open [Ace Editor](Editor.md) for placement, prefab changes, saving and playing the level. Use [the 3D viewport](Viewport.md) for free navigation, selection and transform handles. Its [project](../../Games/Workshop/Workshop.aceproject) enables the local Mechanisms plugin for [reflected door properties](AceReflect.md) and leaves RTS disabled. All scene geometry, colors, interactions and file formats are original to this checkout. No asset pack or third-party game installation is required.

```powershell
cmake --preset workshop-debug
cmake --build --preset workshop-debug
ctest --preset workshop-debug
$workshop = '.\Engine\Binaries\Windows\workshop-debug\AceLauncher.exe'
& $workshop --describe
& $workshop
```

![Workshop, rendered with Ace's mesh renderer and the two doors open](Images/Workshop.png)

| Key | Action |
|---|---|
| A / D | Orbit the open sides of the room |
| W / S | Tilt the camera |
| Wheel | Zoom |
| Space | Swing the two door panels and change the signal |
| 1 / 2 | Open one of the [two prefab instances](Worlds.md) |
| L | Toggle the lamp and work surface colors |
| R | Restore the scene and camera |
| Esc | Exit |

```powershell
& $workshop --check-scene
& $workshop --check-viewport
& $workshop --set DoorOpen=1 --set LampOn=0 --capture Engine/Saved/Workshop-open.bmp
```

The first check draws four frames using software rendering, counts changes from the door and lamp, and requires an exact return to the initial pixels. The second uses a hidden window and repeats the checks after resizing. A capture requires a new file. [Studio.acemap](../../Games/Workshop/Content/Maps/Studio.acemap) sets the initial yaw, tilt and wall color. Door colors and positions come from the prefab and level. The game camera is orthographic. Light switches change surface colors. Directional lighting and shadows use the common renderer. The [level and prefab guide](Worlds.md) describes the two actors and the editable and play worlds.

## Select a project

Use `windows-debug` or `windows-release` for [SandboxRTS](SandboxRTS.md), `workshop-debug` or `workshop-release` for Workshop. `headless-release` builds the RTS benchmark and non-graphics suites. Keep a separate tree per selection to avoid stale binaries from a previous project. Outside the presets, pass `-DACE_PROJECT=Workshop` or `-DACE_PROJECT=Games/Workshop/Workshop.aceproject`. `-DACE_BUILD_CLIENT=OFF` excludes the client. `-DBUILD_TESTING=OFF` drops test executables and objects.

In an [external project](InstalledEngine.md), a development executable reads the project and engine paths from its adjacent `Ace.workspace`. A staged executable uses the package directory. In a source checkout, `AceLauncher` searches upward from the executable and working directory for `Engine/Config/BaseEngine.ini`. It starts the statically linked modules, loads the project, validates its settings and calls the registered game entry. `--project FILE` accepts a copy with the same name, engine series, modules and plugin set. Changing any of those requires another build. `--describe` prints the startup order and selected scene. `--help` lists the current game's commands.

Settings are integers with game-defined ranges. `Map` is a relative path under a declared content root. Later layers win in the order engine base, `Config/DefaultEngine.ini` in the game, optional `Saved/Config/Engine.ini`, then repeated `--set Key=Value` arguments. Unknown fields, duplicates in one layer, missing required values and paths containing parent traversal are rejected. The game parses its own map and owns replay policy.

## Schema 1

Use UTF-8 flat JSON objects with a numeric `"schema": 1`, nonempty plain strings without escapes and arrays of unique strings. Use forward slashes. Identifiers start with an ASCII letter and contain letters, digits or underscores. Descriptors are trusted build inputs. The reader rejects unknown fields, duplicates, malformed values and unsupported versions.

| File | Meaning |
|---|---|
| [`.aceproject`](../../Games/SandboxRTS/SandboxRTS.aceproject) | `name`, compatible `engine` major.minor, `plugins`, `modules` in the game's `Source` directory, ordered `contentRoots` and `startupMap`. Optional `editorModules` and `developmentModules` add target-specific roots. [Packaging](Packaging.md) uses optional `cook` and `catalog` fields. The engine version lives in [Version.txt](../Build/Version.txt). |
| [`.aceplugin`](../Plugins/Runtime/RTS/RTS.aceplugin) | `name`, `version`, `engine`, plugin `dependencies` by name or `Name@major.minor`, available `modules`, contributed `programs` and optional runtime `resources`. Optional `clientModules` and `editorModules` select runtime and editor roots from the declared modules. Search the game's `Plugins` and the engine's `Plugins/Runtime`, `Developer` and `Editor` directories. Ambiguous names fail. |
| [`.acemodule`](../Plugins/Runtime/RTS/Source/RTSSim/RTSSim.acemodule) | `name`, `role`, allowed `targets`, `public` and `private` dependencies, `system` libraries, explicit `sources`, optional `tests` and `suites` with `Label=Function` entries. `startup` and `scene` may be `automatic`. The optional `reflect` list selects public headers for [AceReflect](AceReflect.md). |
| [`.acetarget`](../Source/Programs/AceLauncher/AceLauncher.acetarget) | `name`, `role` of `Program`, `kind`, supported `platforms` and `configurations`, `roots`, `local` module rules beside the program and `sources` with the entry point. The Client adds the project's game modules. The Editor adds its editor modules. |

A Runtime module may depend only on Runtime. Developer code can use Runtime and Developer modules. Editor modules are restricted to editor targets. Every module in a closure must support that target kind. SandboxRTSClient is Runtime. SandboxRTSDiagnostics registers the March demo only in development builds. A shipping link accepts only Runtime modules. A headless selection never traverses client modules.

Exported files belong under `Public/<Module>/`, implementation under `Private/` and test sources under `Tests/`. A dependency visible in an exported header goes in `public`. The build tool checks explicit includes for private paths, parent traversal and exposure of a private dependency. Compiler include paths enforce the declared visibility. This check is a source convention, with no attempt to sandbox C++ macros or evaluate conditional branches.

`startup: automatic` binds `Ace::Projects::Start<Name>(Services&)` and `Stop<Name>() noexcept`. See [Workshop.cpp](../../Games/Workshop/Source/Workshop/Private/Workshop.cpp). Register one game entry per client. The generated table visits dependencies first and shuts down in reverse order. A start that throws releases its own partial work. The host unwinds all earlier successful starts. Unit tests cover duplicate modules, missing dependencies, a failed third start and two complete start/stop cycles.

A Runtime module with `"scene": "automatic"` and a ScenePlugins dependency supplies `Ace::Scene::Bind<Name>Scene(Bindings&)`. The generated table registers it in the editor and client when the module is linked. [Lantern](PluginAPI.md) uses these callbacks to deliver input to its visual graph and color the rendered mesh. Project editor bindings run first, followed by enabled plugin editor bindings in dependency order.

## E0 verification

On 2026-12-16, the Windows x64 builds used GNU 15.2.0, CMake 4.1.2 and Ninja, with compiler warnings treated as errors. Release passed 25 SandboxRTS tests, 6 Workshop tests and 19 headless tests at the E0 handoff. A separate Release build with tests disabled ran both SandboxRTS and AceBench.

- `ninja -C Engine/Intermediate/Build/workshop-release -t commands AceLauncher` showed only Core, Projects, Workshop, Application and RHI as engine and game libraries. A SandboxRTS descriptor passed to that executable was rejected.
- `--check-viewport` passed on the RTX 3080 for both games. Workshop changed 12,332 pixels when the door opened at 800×450 and 22,052 at 960×600.
- `--exercise` sent all 100 units across Pass by tick 746. A new process verified `15022356682950843289` with `--replay`. `AceBench --scenario ReplayLab --seed 42` reproduced `6c168c608494ca7d` at tick 400. `objdump -p` showed no graphics or window imports on the headless AceBench binary.
- `AceBuild.Dependencies` constructs invalid graphs in an isolated fixture directory and checks the dependency chain for each failure. `Projects.Host` covers rollback, settings and compatibility.

E2 added Reflection and the local Mechanisms plugin to Workshop. The door now rotates around hinges. The current [reflection guide](AceReflect.md) shows a saved angle and inspector output.

For the original target inventory and hash checkpoints, see the [E0 baseline](Benchmarks/E0-Baseline.md).
