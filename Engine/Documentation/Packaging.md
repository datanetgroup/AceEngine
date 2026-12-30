# Package a Windows game

[AceBuild](AceBuild.md) · [Editor](Editor.md) · [Projects](Projects.md) · [Roadmap](Roadmap.md#engine-milestones)

## From the editor

Open **Package** below the viewport, choose **Shipping** or **Development**, then **Package game**. The editor snapshots the current scene, including unsaved edits. You can continue working. **Folder** opens the result or its log directory. **Run** starts the last verified game.

![Workshop ready to package from the editor](Images/Packaging.png)

Each build gets a fresh name under `Games/<project>/Saved/Editor/Packages/`. The adjacent `.acescene` and `.log` record the input and the command output. Closing the editor leaves the build process running. Use the log and manifest to check it after restart.

## From a terminal

Bootstrap [AceBuild](AceBuild.md) once. A native build or package then needs the host binaries and the supported Windows x64 MinGW compiler suite, including `objcopy` and `objdump`. These commands start in the checkout root. Use a **new output directory** on each package run.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target AceBuild
$ace = '.\Engine\Binaries\Windows\windows-debug\AceBuild.exe'
$out = 'Engine/Saved/Packages/Workshop first'
& $ace package --project Workshop --jobs 6 --output $out
& $ace verify --output $out
& "$out\Game\AceLauncher.exe" --check-graph
& "$out\Game\AceLauncher.exe"
```

For scene projects the terminal uses the saved [startup level](EditorWorkspace.md#what-gets-launched) in `Config/StartupLevel.ini`. Without that selection it uses the project's initial scene. To override either choice, pass `--scene Games/Workshop/Saved/Editor/Studio.acescene` after saving it. The editor uses the same command with its own immutable snapshot. The shipping game opens the baked Studio level. Press **Space** to operate the doors and lamp, **A** or **D** to orbit, and use the wheel to zoom.

```powershell
& $ace package --project SandboxRTS --output 'Engine/Saved/Packages/Pass first'
& '.\Engine\Saved\Packages\Pass first\Game\AceLauncher.exe' --exercise 'Engine/Saved/Packages/Capture.aceorders'
```

The RTS project cooks the **beacon rule** onto the original Pass map. Changes to formation placements in Armies still await the map authoring work in M7. The development build also enables March diagnostics. The shipping link excludes those fixtures.

## Build profiles

| Command after `AceBuild build --project <name>` | What it produces |
|---|---|
| `--profile editor` | Project-bound editor, adjacent standalone launcher, native build and reflection tools |
| `--profile development` | Debug game with development extensions. Use `--config Release` for an optimized development executable. |
| `--profile shipping` | Optimized game with the shipping defines and precompiled shader loader. Run `package` to supply its cooked files. |
| `--profile headless --config Release` | Headless programs contributed by the project, including AceBench for SandboxRTS |

`package` defaults to shipping. Choose `--profile development` to keep game debug information and development commands. Both profiles use the built-in executor. `test --executor native` builds the suite directly and uses the existing CMake/CTest registration harness for integration tests. Native game builds and packaging run without CMake or Ninja after bootstrap.

## What to copy

- Copy **Game** as a unit. It contains `AceLauncher.exe`, the transitive MinGW runtime DLLs, `Ace.manifest`, base and project settings, cooked content, plugin resources and ten D3D11 shader binaries. The packager also copies available MinGW runtime notices to `Licenses/MinGW`. `verify --output` accepts the package or its Game directory. Run it on a fresh copy. Unlisted files, including later saves under the game folder, fail the strict inventory check.
- Keep **Symbols** and **Diagnostics** with the corresponding build. They include separate game debug data, the compilation database, linker response file, import reports, cook output and a software-rendered preview for scene and rule projects. Diagnostics contain local paths. The manifest records engine, compiler, host tool and plugin identities, runtime modules and SHA-256 file hashes. Verification checks required metadata, the descriptor's engine series, game and plugin roots, the startup map and every runtime file's size and digest. It does not authenticate the publisher.
- Packaging never overwrites an existing destination. Build and verify take place in a unique sibling directory. A failed stage leaves `.partial-<id>` with available diagnostics and leaves completed builds intact. Retry with the original output name. After fixing a missing resource or failed compilation, reuse the native intermediate tree. Publication retries Windows sharing and access errors for about two seconds. If the lock persists, close the process holding the output and retry. A competing destination is always preserved.

## Check a copied game on Windows

Extract each game into its own empty directory. Open PowerShell in the folder containing `AceLauncher.exe`. Run the matching commands with the game folder as the working directory. They use the Windows software renderer. No engine installation, build tool or editor is required.

For Workshop, expect two working graph instances, 22 actors and 135 visible parts in the default level.

```powershell
& .\AceLauncher.exe --describe
& .\AceLauncher.exe --check-graph
```

For SandboxRTS, expect the beacon at tick 611 and a replay ending at tick 746 with hash `6386607678691497489`. Store the generated orders outside the game.

```powershell
$orders = Join-Path $env:TEMP "Beacon-$([guid]::NewGuid()).aceorders"
& .\AceLauncher.exe --exercise $orders
& .\AceLauncher.exe --replay $orders
```

## Content and code boundaries

`cook` on the project selects `Map` (default), `Scene` or `Rule`. Maps copy the startup map. Scene and rule projects provide an editor binding, invoke `AceEditor --cook` without opening a window, and export an `.acescene` with compiled graphs or a sibling `.acecode` for the game. A `catalog` under `Engine/` or the project's `Content/` is cooked to `Gallery.acepack` beside the startup level. Unreferenced textures, the import recipes, editable graphs and local settings stay outside the runtime folder.

AceBuild keeps the asset cache in `Intermediate/AceCache/Cook` under the external project or under `Engine` for a checkout build. Plugin and game catalogs can reuse the same content across packages. The shorter path leaves room for the full cache key and temporary file name on Windows. The first package after switching from a build with a per-target cache recooks its assets.

A scene can also reference [project assets](ContentBrowser.md) in `Content/Assets`. The scene cook includes referenced models and their texture dependencies in `Gallery.acepack`. The cook also resolves [visual class links](VisualClasses.md) with the latest saved parent defaults before collecting referenced assets. A missing class blocks the cook. Editable class files stay in the project. Only the selected scene ships. A missing referenced asset prevents publication.

A plugin can list `resources` under its own `Resources/` directory. Allowed runtime files are `.ini`, `.txt`, `.acecode` and `.acepack`. A plugin may also supply a `.acecatalog`. AceCook converts it to a pack with the same stem, leaving import recipes, textures and models in the project. The editor merges the packs for preview and standalone snapshots. The [runtime plugin](PluginAPI.md) receives the separate shipped packs through `Projects::Project::packs`. For example, [Mechanisms](../../Games/Workshop/Plugins/Mechanisms/Mechanisms.aceplugin) contributes a controls guide. Shipping links accept only Runtime modules. `developmentModules` on a project adds optional Developer roots to development clients. Each one can register a service on startup and withdraw it during shutdown. The client owns the interface. An editor or developer module cannot become a dependency of a Runtime module.

## Verification

```powershell
cmake -DNATIVE=ON -P Engine/Build/CheckAceBuild.cmake
cmake -P Engine/Build/CheckPackaging.cmake
cmake --build Engine/Intermediate/Build/windows-debug/Host --target CheckPublication
& $ace build --project Workshop --profile editor --jobs 6
& '.\Engine\Binaries\Windows\AceBuild\Workshop\Debug\Native\Editor\AceEditor.exe' --check-package 'Engine/Saved/Package UI check'
```

On 2026-12-18 the packaging fixture built in a private path containing spaces, compared identical warm manifests, swapped Signal.png and saw only assets 504 and 503 rebuild. The game executable and level hashes were unchanged. It checked the missing plugin resource, failed scene cook, damaged scene, missing shader, editor exclusions and refusal to overwrite. After taking the fixture sources offline, Workshop ran with only the Windows system directory on PATH. The editor test undid an edit during a build and compared the cooked level to the earlier snapshot.

On 2026-12-19 the Windows publication check held a staged directory open and verified that packaging recovered after the handle closed. It also checked that a competing build could keep its destination and that a locked descriptor retained both the original file and the pending edit until a retry succeeded.

A separate copy of the original Workshop game in the machine's temporary directory rendered 135 visible parts and toggled two graphs with a 64 degree left-door override. The SandboxRTS package captured at tick 611 and completed the same exercise at tick 746 with hash `6386607678691497489`. These checks used one development PC and WARP. A separate clean Windows host, code signing and external distribution review remain open. The [engine installation](InstalledEngine.md) is a separate developer distribution.
