# Build games against an installed Ace Engine

[Ace Hub](AceHub.md) · [Editor workspace](EditorWorkspace.md) · [Visual classes](VisualClasses.md) · [Plugin API](PluginAPI.md) · [Game packaging](#ship-workshop-and-build-sandboxrts) · [Compatibility](#compatibility)

**Start here** · Open **Bin/AceHub.exe** in a Windows SDK that includes [Ace Hub](AceHub.md). For a downloaded SDK, use **Engines → Installed → Choose bin** to select the matching MinGW compiler. Choose **Projects → Blank 3D**, enter a project name and select **Create and open**. In the editor use **Ctrl+Shift+A** to place actors, **Ctrl+B** for assets and **Ctrl+O** for levels. The PowerShell commands below also work with earlier SDKs that contain only the command-line tools.

An installation is a versioned directory you can move or copy. It contains the host tools, public headers, module rules, static libraries, engine defaults, original test assets, templates, two example projects and this guide. Keep projects and package outputs outside that directory. The host checks the compiler before building against a binary engine. The MinGW runtime notices supplied with the tested compiler are in `Licenses/MinGW`.

## Create an installation

To download a published SDK, follow [Install an engine](AceHub.md#install-an-engine). A standalone Hub can install several versions on the same machine. For a public SDK, select the matching compiler before starting a project build.

From a source checkout with CMake, Ninja and MinGW on PATH, run the following in PowerShell. Choose fresh output directories for installation, project creation, upgrades and packaging.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target AceBuild
$sdk = Join-Path $env:LOCALAPPDATA 'Ace/Engines/0.5.0'
& .\Engine\Binaries\Windows\windows-debug\AceBuild.exe install --output $sdk --jobs 6
$ace = Join-Path $sdk 'Bin/AceBuild.exe'
& $ace verify-install
```

The installer builds the union of engine dependencies selected by the examples in `Engine/Build/Distribution.json`. Debug, Release and Shipping each have their own archives. Program entry points and modules are separate, so Workshop excludes the RTS libraries. Use `example` to copy the editable game and plugin C++ files out of `Examples`. The engine includes public headers and prebuilt implementations. `Ace.install` records SHA-256 digests for every installed file. Verification checks integrity and rejects extra files. It does not authenticate the publisher.

## Use a copied installation

If you received a ZIP archive, extract it to a new directory. Set `$sdk` to the directory containing `Ace.install`. Set `ACE_MINGW_BIN` to the **bin** directory in the matching MinGW distribution. Only locally built SDKs can fall back to their original compiler path. External game builds, editor builds and packaging use the native executor. They require neither the source checkout nor CMake or Ninja.

```powershell
$env:ACE_MINGW_BIN = 'D:\path to CLion\bin\mingw\bin'
$ace = Join-Path $sdk 'Bin/AceBuild.exe'
& $ace verify-install
$game = Join-Path $HOME 'Games/First Studio'
$file = Join-Path $game 'Studio.aceproject'
& $ace new --project Studio --output $game
& $ace add-module --project $file --name Instruments
& $ace add-plugin --project $file --name Lantern
& $ace build --project $file --profile editor
& "$game\Binaries\Windows\Debug\Editor\AceEditor.exe"
```

The external default template is **blank**. It starts with a platform, editable world, viewport and standalone game. Choose `--template basic` for the smaller box demo without an editor. The [signal plugin](PluginAPI.md) adds a textured beacon. Select it, open **AceGraph**, set a breakpoint on **Get Brightness** and press **F5**, **Space** and **F10**. Use **Tools** to add another beacon and **Ctrl+Z** to undo.

To clean the editor build, close the project executables and run `& $ace clean --project $file --profile editor`. Keep the same `ACE_MINGW_BIN` setting. AceBuild uses the toolchain to identify the outputs for that profile, including the staged runtime DLLs. A subsequent build can restore cached objects. Add `--no-cache` to the build command for a fresh compile.

To verify that the plugin ships, choose a fresh package directory. The result should report one graph instance, five instructions and one plugin pack.

```powershell
$out = Join-Path $game 'Saved/Packages/Beacon'
& $ace package --project $file --output $out
& $ace verify --output $out
& "$out\Game\AceLauncher.exe" --check-graph
```

Open `Intermediate/AceBuild/Windows/Debug/Editor/compile_commands.json` in your C++ IDE. Set breakpoints in project or plugin sources and launch the Debug editor. A generated `Ace.workspace` beside each development executable locates its engine and descriptor. Rebuild after moving a project. When moving the installation, run `& $ace associate --project $file` using the new host, then rebuild. The local association lives in `Saved/AceBuild/Engine.txt`. A stale association fails with a diagnostic. Generated objects, tools, editor saves and caches belong to the project.

## Ship Workshop and build SandboxRTS

```powershell
$room = Join-Path $HOME 'Games/My Workshop'
& $ace example --project Workshop --output $room
$project = Join-Path $room 'Workshop.aceproject'
$out = Join-Path $room 'Saved/Packages/First build'
& $ace package --project $project --output $out
& $ace verify --output $out
& "$out\Game\AceLauncher.exe" --check-graph

$pass = Join-Path $HOME 'Games/My Sandbox'
& $ace example --project SandboxRTS --output $pass
& $ace build --project "$pass\SandboxRTS.aceproject" --profile headless --config Release
& "$pass\Binaries\Windows\Release\Headless\NoTests\AceBench.exe" --scenario ReplayLab --seed 42
```

The **Game** folder is self-contained. Keep **Symbols** and **Diagnostics** separate. The editor **Package** panel invokes the same host with a snapshot of unsaved changes. An ordinary terminal package uses the source default unless you pass `--scene FILE.acescene`. Run program checks directly in an installed project. The full CTest suites remain in the checkout.

## Upgrade without changing the original

Use the new engine's host. For a project targeting the same major.minor series, use `associate`. For an adjacent supported series, choose a **new sibling directory**.

```powershell
$copy = Join-Path $HOME 'Games/Workshop upgraded'
& $ace upgrade --project $project --output $copy
Get-Content "$copy\Saved\Upgrade\Report.txt"
& $ace build --project "$copy\Workshop.aceproject" --profile editor
```

Upgrade copies authored files and editor scenes, rewrites only the engine field on project and local plugin descriptors, resolves both game configurations and preserves the previous descriptors in `Saved/Upgrade/Original`. It leaves generated builds and old associations behind. The original directory remains the recovery copy. If validation fails, read the reported missing module, plugin or incompatible version. Correct a copy of the input, then retry with the same unused destination. The incomplete work stays in a separate `.partial-*` directory. Upgrade does not convert arbitrary C++ APIs, binary plugins, recordings or asset schemas. Rebuild and test scenes before adopting the new copy.

For a 0.4 project, keep the old SDK and open the upgraded project with 0.5. Class libraries and material graphs may use newer storage versions on save. The upgrade copies source modules and adjusts schema-1 engine fields. For custom C++ bindings, see [gameplay registration and possession](PluginAPI.md#upgrade-a-projects-gameplay-binding).

## Compatibility

| Component | Supported combination |
|---|---|
| Engine and project | Windows x64, matching major.minor, schema 1. Local association pins the full version and directory. |
| C++ toolchain | MinGW GCC 15.2.0, x86_64-w64-mingw32, C++20. The compiler driver, C++ frontend, assembler, linker and MinGW runtime DLLs must match the installed fingerprint. Keep the complete compiler suite, including objcopy and objdump. |
| Build profiles | Debug and Release development, Release shipping, editor and plugin-provided headless programs. Installed projects use direct execution. |
| Plugins | Source modules compiled with the game. Descriptors must match the engine series. Dependencies may pin an exact plugin major.minor. Shipping selects only Runtime modules. |
| Upgrade | Schema 1 metadata from 0.3 to 0.4 or 0.4 to 0.5 when using that destination engine. Other series require a separate migration. |

A compiler mismatch calls for the matching MinGW distribution or a new engine installation built with the intended compiler. MSVC, other MinGW variants, binary-only third-party plugins and other platforms are outside this compatibility matrix.

## Verification

From a source checkout after building AceBuild, run the distribution test in PowerShell.

```powershell
cmake -P Engine/Build/CheckDistribution.cmake
```

The test creates a unique folder under `TEMP` outside the checkout and prints its transcript path. It installs and moves the engine, repairs a stale association, rejects a damaged header and an incompatible compiler identity, then launches the installed tools with only Windows system tools on PATH. It builds an external project, runs the class, material and [character AI](CharacterAI.md) walkthroughs, packages the games, checks plugin isolation and tests upgrade recovery.

Pass `"-DARCHIVE=path/to/Ace-0.5.0-Windows-x64.zip"` before `-P` to test an existing trusted SDK archive from the same revision. Set `ACE_MINGW_BIN` to the matching compiler directory first.

Pass `"-DPREVIOUS_ARCHIVE=path/to/Ace-0.4.0-Windows-x64.zip"` for release verification. The test checks the published digest, extracts a separate 0.4.0 SDK, creates Workshop with its Mechanisms plugin and saves a scene with the old editor. It exercises a failed upgrade, retries, compares the original files and descriptor backups, rebuilds the project and runs the migrated game. Omitting this argument exercises a local schema-1 descriptor fixture.

The 0.5.0 candidate check on 1 January 2027 used a Hub-created Blank project. Its editor created a Character and child class, applied a Data Asset, previewed animation states, authored two finishes on one mesh and assigned a State Tree. The Package panel produced three games that ran after relocation. The Lantern example supplied an inspector through the installed headers. A separate migration check used the [published 0.4.0 Beta SDK](https://github.com/datanetgroup/AceEngine/releases/tag/0.4.0). It preserved the original Workshop and Mechanisms files, recovered from a missing resource and packaged the upgraded project. Use the actual published archive for migration checks because earlier builds also reported version 0.4.0.

### Earlier baseline

On 2026-12-19 the Windows x64 check passed with MinGW GCC 15.2.0 and WARP on the development PC.

| Exercise | Observed result |
|---|---|
| Blank project and Lantern | Placed the plugin prefab in a previously saved level and undid the edit. The graph debugger watched brightness 53. The packaged game toggled one graph with five instructions and one plugin pack. |
| Disable and restore | A required module prevented an invalid descriptor edit. With that dependency removed, disabling Lantern exposed the unknown type. The editor blocked save, autosave and packaging. Re-enabling restored the scene. The original scene and plugin files were byte-identical. |
| Shared installation | Workshop rendered 22 actors and 135 parts with two graph instances. SandboxRTS reproduced `6c168c608494ca7d` at tick 400 and replayed the packaged match through tick 746 with hash `6386607678691497489`. The installation inventory still matched. |
| Upgrade and recovery | Built a 0.5.0 test installation from a private copy of the 0.4.0 sources. A missing plugin resource prevented publication. Restoring it allowed a retry. The report and backups matched the original Workshop and Mechanisms descriptors. The upgraded game shipped with its saved scene. Adding Lantern to that copy produced 23 actors and three graph instances. |

The test version exercises schema-1 metadata changes and a complete relink. It does not represent a released 0.5 SDK. A separate test with a relocated copy of MinGW also built and shipped the basic template. Testing on a second Windows machine remains open.
