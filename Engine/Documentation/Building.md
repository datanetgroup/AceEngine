# Building Ace Engine on Windows

[Overview](../../README.md) · [Roadmap](Roadmap.md) · [Module layout](Architecture.md) · [Engineering standards](EngineeringStandards.md)

For a game outside this checkout, follow the [installed engine guide](InstalledEngine.md). The installation supplies the build tools, headers, libraries and example sources. Project builds use the matching MinGW toolchain directly.

To build from source, use CMake 4.1 or later with its matching CTest, Ninja and a C++20 compiler. The tested toolchain is 64-bit MinGW GCC 15.2.0 bundled with CLion. There are no third-party downloads, graphics SDKs or commercial assets required for M0.

The Windows presets also build [AceLauncher and the SandboxRTS client](SandboxRTS.md). The default client links Win32, DXGI, Direct3D 11 and D3DCompiler 47. Automated graphics tests use the Windows software renderer. Run `AceLauncher --check-viewport` separately to test an actual swap chain. For a build without these dependencies, use a separate headless build tree.

```powershell
cmake -S . -B Engine/Intermediate/Build/headless -G Ninja -DCMAKE_BUILD_TYPE=Release -DACE_BUILD_CLIENT=OFF
cmake --build Engine/Intermediate/Build/headless
ctest --test-dir Engine/Intermediate/Build/headless --output-on-failure
```

## Build and test Ace Hub

For publishable binaries, follow [Publish Windows SDKs for Ace Hub](Releases.md). The Windows Hub uses WinHTTP, BCrypt and the static zlib bundled with the tested MinGW toolchain. The Hub shares SDK inventory checks with AceBuild. These dependencies stay in the host tools.

The Windows client presets also build [Ace Hub](AceHub.md). To bootstrap just the host tools, configure `windows-debug` and run `cmake --build --preset windows-debug --target AceHub`. Open `Engine/Binaries/Windows/windows-debug/AceHub.exe`. The Hub runs the selected engine's AceBuild and waits for a successful editor build before launching it. Headless presets skip Hub.

Run `ctest --preset windows-debug -R AceHub --output-on-failure` for the hidden-window and release tests. `AceHub.Releases` uses local fixtures for listing, installing and selecting two patch versions, cancellation, offline retry, invalid archives and failed inventory checks. It runs without contacting GitHub. To check the public feed separately, run `AceHub.exe --check-releases`.

Run `cmake -P Engine/Build/CheckHub.cmake` for the external project test. It creates a new SDK and test projects under `TEMP`, moves the SDK and launches Hub with only Windows system tools on PATH. The test drives project creation, compiler recovery, an offscreen editor launch, plugin changes, preview loading, engine association repair and an upgrade into a separate copy. It prints the temporary output folder for inspection.

To check a trusted release candidate, set `ACE_MINGW_BIN` to the matching compiler directory. Pass `-DARCHIVE=PATH_TO_ENGINE_ZIP` before `-P` with either `CheckHub.cmake` or `CheckDistribution.cmake`. For `CheckHub.cmake`, add `-DHUB_ARCHIVE=PATH_TO_HUB_ZIP` to install through the standalone Hub and compare its executable and runtime DLLs against the SDK. [Release verification](Releases.md#prepare-a-version) runs both checks on the same pair of archives.

Add `-DCHECK_AUTHORING=ON` to `CheckHub.cmake` for the 0.5 editor walkthrough. It uses the new Studio project and its project-specific editor. The test drives the Content Browser and asset editors in three isolated workspaces, copies each saved set of assets into Studio, then opens the named level and builds a Shipping game with the Package panel. The test moves the game, removes the copied assets from Studio, verifies the runtime inventory and checks the graph, material slots or AI decisions. See `Authoring.log` in the printed test directory.

Use `ctest --preset workshop-debug -R AceEditor.Session --output-on-failure` to exercise the [editor workspace](EditorWorkspace.md) on the software renderer. This includes level tabs, stale saves, recovery, world settings, component and asset edits, [visual class](VisualClasses.md) previews, layout restoration and shortcut conflicts. Run `ctest --preset workshop-debug -R LevelEditor.VisualClasses --output-on-failure` to check inheritance, cross-level updates, overrides and undo history. `cmake -P Engine/Build/CheckDistribution.cmake` tests a new external project and compares its packaged startup scene with the editor snapshot. `cmake -P Engine/Build/CheckPackaging.cmake` exercises native packaging, dependency failures and a relocated executable.

## Build the other project

```powershell
cmake --preset workshop-debug
cmake --build --preset workshop-debug
ctest --preset workshop-debug
& .\Engine\Binaries\Windows\workshop-debug\AceLauncher.exe
```

Run `AceEditor.exe` from the same directory to open [Ace Editor](Editor.md). Both Windows projects build their own editor and `AceCook` when client targets are enabled. See [Workshop and project selection](Projects.md) for controls, project rules and lifecycle tests. For the engine-owned build path, bootstrap [AceBuild](AceBuild.md) with `cmake --build --preset windows-debug --target AceBuild` after configuring. It can create a game, list dependencies, compile directly or through Ninja and run the same CTest suites. [Native packaging](Packaging.md) builds a standalone game from the editor or terminal using MinGW after bootstrap. The `headless-release` preset builds the benchmark and its tests without the client.

## CLion

1. Open the repository root containing `CMakeLists.txt`. Select the bundled MinGW toolchain with Ninja.
2. In **Settings → Build, Execution, Deployment → CMake**, enable the `windows-debug` and `windows-release` preset profiles. Reload the CMake project. An existing IDE Debug profile also works and uses its own build directory.
3. Build and run **AceBench**. Expect the engine version, configuration, compiler and usage. Add `--scenario ReplayLab --seed 42` to its program arguments for the [M1 exercise](ReplayLab.md). Run **All CTest** for the complete suite, including tests that launch separate processes.
4. For interactive movement, run **AceLauncher**. Use **Ctrl+A** to select the friendly formation and right-click on the far side of the wall. Pass `--march` for the camera over the 50,000-unit benchmark.

Keep custom paths in local toolchain settings, the shell environment or an ignored `CMakeUserPresets.json`. If switching compilers, reconfigure with a fresh cache.

## PowerShell

Run from the root of the checkout. If CMake and Ninja are already on PATH and only the compiler is missing, pass the location of the directory containing `g++.exe` to the clean check. Replace the example CLion location with your installation.

```powershell
cmake "-DMINGW_BIN=C:/path/to/CLion/bin/mingw/bin" -P Engine/Build/CheckBuild.cmake
```

For regular development, put the tools on PATH in the current PowerShell session. Skip the first two lines if they are already available.

```powershell
$clion = 'C:\path\to\CLion'
$env:Path = "$clion\bin\mingw\bin;$clion\bin\cmake\win\x64\bin;$clion\bin\ninja\win\x64;$env:Path"
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
& .\Engine\Binaries\Windows\windows-debug\AceBench.exe
```

Substitute `windows-release` for `windows-debug` throughout for an optimized build. Presets keep object files and CMake caches under `Engine/Intermediate/Build/<preset>/` and executables under `Engine/Binaries/Windows/<preset>/`. The build copies MinGW runtime DLLs alongside the programs. Keep them together when running outside the IDE.

## Check both configurations

```powershell
cmake -P Engine/Build/CheckBuild.cmake
```

The [check script](../Build/CheckBuild.cmake) refreshes both preset caches, cleans the build targets before rebuilding, runs CTest with missing tests treated as an error and launches AceBench directly. It stops on the first failed command. Close running copies of these executables before rebuilding.

## Check asset creation and graph editing

After building a Windows editor, run the focused module tests and the editor walkthrough. Use a fresh output directory for each capture.

```powershell
ctest --preset windows-debug -R 'GraphCanvas|GraphEditor|MaterialEditor|AssetEditor|AgentAI|PlayerControl|LevelEditor.VisualClasses|AceEditor.Creation' --output-on-failure --no-tests=error
$run = Join-Path $PWD ('Engine/Saved/Creation-' + [guid]::NewGuid().ToString('N'))
& .\Engine\Binaries\Windows\windows-debug\AceEditor.exe --check-creation $run --capture
```

The walkthrough drives the [creation menu](ContentBrowser.md#create-a-project-asset), checks saved and broken compiles, edits a child class, applies a data preset and previews transitions. It edits a [two-slot material](AssetEditors.md#make-a-two-slot-material), introduces a bad link, repairs it, reimports the mesh and checks the cooked result. A third workspace creates a [State Tree](CharacterAI.md), edits its linked assets, saves the level, reopens it and exercises movement, memory, pause and possession. All three workspaces reopen from disk. Screenshots are under `$run/Saved/Editor`, `$run/Materials/Saved/Editor` and `$run/Agents/Saved/Editor`. Omit `--capture` to skip writing screenshots.

Use `AceEditor.exe --check-window` on a Windows machine with a compatible graphics driver to exercise hardware presentation and resizing. On a level with an initial selection it also checks possession and ejection in the viewport and a hidden play window. The automated asset walkthrough runs the play checks on a Character with a camera and an overridden speed.

### Check a shader failure

Build the `workshop-release` preset with testing enabled. Run `ctest --preset workshop-release -R AceEditor.ShaderFailure --output-on-failure --no-tests=error`. A separate test executable omits the masked pixel shader entry point. The test expects the Direct3D compiler to report `X3501` on selecting Masked. It checks the identified slot and Surface output, the last good pixels, blocked saves with and without isolation, undo and a successful save of the recovered material. A startup crash or an ordinary graph validation error fails the check. The regular editor, SDK and games keep all shader entries.

## Review a module change

The [target helpers](../Build/AceTargets.cmake) set warnings locally for engine code. Pass `-DCMAKE_COMPILE_WARNING_AS_ERROR=ON` at configure time to make warnings fail that build. Check the standalone programs in a separate build directory after changing test dependencies.

```powershell
cmake -S . -B Engine/Intermediate/Build/no-tests -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build Engine/Intermediate/Build/no-tests
```

The [March comparison](March.md) and [navigation matrix](Navigation.md) take longer than the ordinary test suite. CTest exercises the comparison logic with synthetic regressions and short workloads. Run the full matrix separately for performance-sensitive changes.

## M0 verification

On the [reference PC](Benchmarks/ReferencePC.md), the terminal check used CMake 4.1.2 and Ninja. Both configurations passed `Core.BuildIdentifier` and `AceBench.Startup`. AceBench and AceTests also exited successfully from the CLion Debug profile with CMake 4.3.1. Both preset builds passed CTest with the MinGW compiler directory absent from PATH.

```text
AceBench | Ace Engine 0.1.0 | Debug | GNU 15.2.0
AceBench | Ace Engine 0.1.0 | Release | GNU 15.2.0
```

This identifier describes a configuration. Record the source revision separately when comparing benchmarks. For current performance checks, use [March](March.md).
