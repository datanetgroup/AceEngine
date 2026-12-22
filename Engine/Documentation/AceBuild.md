# AceBuild

[Engine overview](../../README.md) · [Project format](Projects.md) · [Build guide](Building.md) · [Roadmap](Roadmap.md#engine-milestones)

## Bootstrap and build

Use the Windows MinGW toolchain from the [build guide](Building.md). From a clean checkout, bootstrap the host with CMake and select a project.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target AceBuild
$ace = '.\Engine\Binaries\Windows\windows-debug\AceBuild.exe'
& $ace list --project Workshop
& $ace test --project Workshop --jobs 6
& $ace build --project Workshop --explain
& .\Engine\Binaries\Windows\AceBuild\Workshop\Debug\AceLauncher.exe
```

`test` builds the project and runs its tests. The following commands build the first game and the headless tools independently.

```powershell
& $ace test --project SandboxRTS --config Release --plugins RTS
& $ace test --project SandboxRTS --config Release --headless
& $ace build --project SandboxRTS --target AceBench --config Release
& $ace clean --project SandboxRTS --target AceBench --config Release
```

For the built-in executor, pass `--executor native` or choose a [build profile](Packaging.md#build-profiles). After bootstrap the game build and packaging path only needs the host tools and the MinGW compiler suite. The checkout test harness also uses CMake, Ninja and CTest.

```powershell
& $ace test --project Workshop --executor native --jobs 6
& $ace build --project Workshop --profile editor --jobs 6
& .\Engine\Binaries\Windows\AceBuild\Workshop\Debug\Native\Editor\AceEditor.exe
& $ace package --project Workshop --output 'Engine/Saved/Packages/Studio first'
& $ace verify --output 'Engine/Saved/Packages/Studio first'
```

## Start a project

```powershell
& $ace new --project Foundry
& $ace list --project Foundry --plugins none
& $ace build --project Foundry
& .\Engine\Binaries\Windows\AceBuild\Foundry\Debug\AceLauncher.exe --check-scene
```

`new` without an output directory writes a game under `Games/<name>` from the [basic template](../Build/Templates/Basic). It refuses to overwrite an existing folder. Edit the map to change the box color. Add a public or private dependency in the module's `.acemodule` when using APIs from an engine module or plugin. Enabling a plugin makes its modules available for dependencies and contributes its programs. Only reachable modules enter a program's link.

To create a game in a separate directory, see [using an installed engine](InstalledEngine.md). External projects use native compilation, with intermediates, the object cache and binaries under the project directory. When using a source host, pass an absolute descriptor path to select an external game.

## Command reference

| Command or option | Effect |
|---|---|
| `new`, `list` | Create a starter or show selected plugins, targets and ordered dependencies. |
| `install --output DIR`, `verify-install` | Build an installation from engine sources or verify its inventory. The installed host detects its root. |
| `new --output DIR`, `example --output DIR` | Create an external starter with `--template blank` or `--template basic`, or copy a bundled example selected by `--project NAME`. |
| `associate --project FILE` | Validate a project and point its local association at the current engine. |
| `add-module`, `add-plugin` | Generate a runtime module or the [signal plugin](PluginAPI.md) using `--project FILE --name NAME`. |
| `enable-plugin`, `disable-plugin` | Validate and update the plugin list using `--project FILE --name NAME`. Rebuild before reopening the project. |
| `upgrade --project FILE --output DIR` | Migrate a copy into a new directory, retaining original descriptors and an upgrade report. |
| `generate` | Resolve rules and emit the generated tables, CMake bridge and compilation database. The Ninja executor also writes a Ninja plan. |
| `build`, `test`, `clean` | Execute the plan, build and run CTest, or clean the current selection. Generated inputs and logs remain under Intermediate. |
| `--executor native`, `--executor ninja` | Schedule directly in AceBuild or use Ninja. Ninja is the checkout default for ordinary builds. |
| `--profile NAME` | Select a native editor, development, shipping or headless build. |
| `package --output DIR`, `verify --output DIR` | [Build and stage a game](Packaging.md) into a fresh directory or verify the runtime inventory. |
| `--no-cache` | Skip native object cache reads and writes. Existing outputs still participate in incremental checks. |
| `resolve --output DIR` | Emit compatibility inputs for the CMake bootstrap. |
| `--root DIR`, `--project NAME` | Use an engine checkout and game. Defaults to the current directory. Existing projects also accept a checkout-relative descriptor path. |
| `--platform Windows`, `--config Debug` | Choose platform and configuration. The first executor supports Windows with GNU MinGW, Debug or Release. |
| `--plugins NAME,NAME` | Set the plugin list for `new`. On existing projects, require this exact enabled set to prevent a mismatch with the launch descriptor. Use `none` for an empty list. Omit to use the descriptor as written. |
| `--target NAME` | Limit the graph to one program such as `AceLauncher` or `AceBench`. Selecting `AceTests` includes its program fixtures. |
| `--headless`, `--no-tests` | Exclude the Windows client or the test runner. Test a headless target by enabling a plugin that contributes a headless program. |
| `--jobs N`, `--explain`, `--verbose` | Limit parallel actions, print why work ran, or show commands. Native builds default to at most eight jobs. |
| `--flag -Werror` | Repeat for individual GCC warning, define, optimization, debug or feature flags. Use simple arguments without spaces. |

## How a build works

1. CMake bootstraps the checked-in host in `Engine/Intermediate/Build/<preset>/Host`. The host includes the same descriptor reader as Projects. Its compiler path, identity, linker, CMake, CTest and Ninja paths come from that bootstrap. Reconfigure the host after changing toolchains.
2. [AceBuild](../Source/Programs/AceBuild/Private/Graph.cpp) resolves the selected project, versioned plugins, target roots and module rules. It rejects invalid edges before compilation. One module file owns sources and public and private edges for both paths.
3. [Generation](../Source/Programs/AceBuild/Private/Generate.cpp) writes a startup table for the client and a suite list for the runner. Unchanged files keep their timestamps. The CMake path consumes `Graph.cmake` and builds static libraries. [AceBuild's Ninja plan](../Source/Programs/AceBuild/Private/Ninja.cpp) directly schedules compilation and links selected object files. Removing a source removes its object from the link line.
4. Both executors run independent actions in parallel. Ninja imports compiler dependency files and checks command changes. The [native executor](../Source/Programs/AceBuild/Private/Native.cpp) writes response files and hashes the toolchain, command, source, transitive headers and output. It runs reflection before compilation, then links and stages runtime files. Build locks protect each output tree. Failed actions leave the last published output in place.
5. A native clean keeps dependency lists and stamps so a rebuild can restore verified objects from `Engine/Intermediate/AceCache/Objects`. The cache is local to the same build path. A damaged object or torn dependency list triggers recovery. Native build keys include the GCC C++ frontend when present at the supported MinGW path. Use `clean` followed by `build --no-cache` for a fresh compile.
6. The `test` action uses a CMake project with no compiler enabled to register already-built programs with CTest. Both paths use [Checks.cmake](../Build/Checks.cmake), module suites and project-specific checks.

Checkout outputs live under `Engine/Intermediate/AceBuild/Windows/<project>/<config>` and `Engine/Binaries/Windows/AceBuild/<project>/<config>`. Direct builds add `Native`. Further suffixes distinguish profiles and target selections. Use the same selection when cleaning. Open `compile_commands.json` in CLion for the chosen graph, or use the existing CMake profiles. Keep local compiler paths and build outputs out of version control.

## Verification

Run the incremental check after bootstrapping.

```powershell
cmake -P Engine/Build/CheckAceBuild.cmake
cmake -DNATIVE=ON -P Engine/Build/CheckAceBuild.cmake
cmake --build Engine/Intermediate/Build/windows-debug/Host --target CheckPublication
cmake -P Engine/Build/CheckPackaging.cmake
cmake -P Engine/Build/CheckDistribution.cmake
```

`CheckAceBuild.cmake` creates an isolated checkout with spaces in its path under `Engine/Intermediate/Verification`. The fixture creates a project and enables a small plugin. It checks refusal to overwrite a game, mismatched plugins, the actual composition order, offscreen rendering, database contents, compile counts, dependency explanations, failure diagnostics and clean/retry behavior.

| Change | Compilations | Links |
|---|---:|---:|
| Clean starter with fixture plugin | 14 | 1 |
| Identical build | 0 | 0 |
| Private source | 1 | 1 |
| Public header included through another header | 2 | 1 |
| Compiler flag | 14 | 1 |
| Remove source from rules | 0 | 1 |
| Undo intentional compiler error, Ninja | 1 | 1 |
| Undo intentional compiler error, native | 0 | 0 |
| Native clean with valid cache | 0 | 1 |
| Clean and rebuild without cache | 13 | 1 |

On 2026-12-19, Windows x64 and GCC 15.2.0, native execution, Ninja and the CMake presets each passed 25 Workshop Debug, 44 SandboxRTS Release and 29 headless Release tests. The native clean restored 13 verified objects. A damaged cache entry and a torn dependency list each required one compile. See [packaging verification](Packaging.md#verification) for isolated game checks and [installation verification](InstalledEngine.md#verification) for external projects, plugin recovery and migration.
