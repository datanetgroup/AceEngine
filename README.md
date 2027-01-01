# Ace Engine

A modular C++20 3D engine in development for Windows PC. The [engine roadmap](Engine/Documentation/Roadmap.md#engine-milestones) targets an Unreal-style editor, an engine-owned build system, generated reflection and visual scripting. SandboxRTS is the first game and tests large armies, recorded orders and replay.

**Status** · [Ace Editor](Engine/Documentation/Editor.md) opens a project-specific 3D workspace with reusable prefabs, undo and isolated play sessions. [AceBuild](Engine/Documentation/AceBuild.md) builds two independently linked games. [Workshop](Engine/Documentation/Projects.md) opens an interactive 3D room without the RTS plugin. [SandboxRTS](Engine/Documentation/SandboxRTS.md) opens a 3D test range with 100 controllable units, two teams and a wall. Save orders and replay them headlessly. [Crossing and Blockade](Engine/Documentation/Navigation.md) measure navigation separately from the [March baseline](Engine/Documentation/March.md). [ReplayLab](Engine/Documentation/ReplayLab.md) checks recorded orders and save restoration.

**0.5 in development** · The [release plan](Engine/Documentation/ReleasePlan.md) covers the next milestones and their acceptance checks. In a source build, press **Ctrl+B**, right-click a folder and choose **Visual Class → Character**. [Edit its graph](Engine/Documentation/VisualClasses.md#start-with-a-base-class), [apply a Data Asset or preview animation states](Engine/Documentation/ContentBrowser.md#create-a-project-asset), [give a second character a State Tree](Engine/Documentation/CharacterAI.md) and [edit a mesh material](Engine/Documentation/AssetEditors.md#make-a-two-slot-material). The published 0.4.0 Beta remains available below.

## Open Ace Hub

Download [Ace Hub for Windows x64](https://github.com/datanetgroup/AceEngine/releases/download/0.4.0/AceHub-0.4.0-Windows-x64.zip) from the [0.4.0 Beta release](https://github.com/datanetgroup/AceEngine/releases/tag/0.4.0). Extract the entire folder and open **AceHub.exe**. Choose **Engines → Available engines** and click **Install** beside **Ace 0.4.0**. The **Beta** badge marks prereleases. Each SDK has its own folder, so you can keep several versions.

Project builds require the matching MinGW GCC 15.2.0 toolchain from CLion 2026.2.1. Select it under **Engines → Installed → Choose bin**. See the [release notes](Engine/Documentation/Releases/0.4.0.md) and [getting started with Ace Hub](Engine/Documentation/AceHub.md).

You can also open **Bin/AceHub.exe** in an installed SDK, or **Engine/Binaries/Windows/windows-debug/AceHub.exe** in a built checkout. Choose **Blank 3D** to start a new project or select an existing one and click **Open editor**. Hub builds the project and shows compiler output in the same window.

In the [editor workspace](Engine/Documentation/EditorWorkspace.md), press **Ctrl+Shift+A** to place actors, **Ctrl+B** for assets or **Ctrl+O** for levels. Choose **Assets → Classes** to create a [reusable actor](Engine/Documentation/VisualClasses.md). Save with **Ctrl+S** and press **F5** to play.

For a fresh checkout with CMake, Ninja and MinGW on PATH, bootstrap the desktop tools once.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target AceHub
& .\Engine\Binaries\Windows\windows-debug\AceHub.exe
```

See the [editor roadmap](Engine/Documentation/Roadmap.md#editor-roadmap) for the active engine work and the [release guide](Engine/Documentation/Releases.md) for SDK packaging. New game milestones are on hold.

## Build and test

With CMake 4.1+, Ninja and MinGW on your PATH, run the following from the project root.

```powershell
cmake -P Engine/Build/CheckBuild.cmake
& .\Engine\Binaries\Windows\windows-release\AceBench.exe --scenario ReplayLab --seed 42
& .\Engine\Binaries\Windows\windows-release\AceBench.exe --scenario Crossing --units 100 --runs 2 --pace fast
& .\Engine\Binaries\Windows\windows-release\AceLauncher.exe
```

Press **Ctrl+A** to select all friendlies, then right-click across the wall. Use **Shift + right-click** for a waypoint and **F5** to save. See the [client controls and replay commands](Engine/Documentation/SandboxRTS.md).

The [Windows build guide](Engine/Documentation/Building.md) covers CLion, using its bundled compiler from PowerShell, incremental builds and output locations.

## Edit the Workshop scene

```powershell
cmake --preset workshop-debug
cmake --build --preset workshop-debug
& .\Engine\Binaries\Windows\workshop-debug\AceEditor.exe
```

Change **Opening angle** in Details. Press **F5**, then **Space** to try it. Stop with **F5** to keep editing. Use **F** in the viewport to frame a selection and **Tab** to switch cameras. Use **W**, **E** and **R** to move, rotate and scale. The [viewport guide](Engine/Documentation/Viewport.md) covers picking, snapping, the isolated part view and capture commands.

![Ace Editor showing the Workshop level](Engine/Documentation/Images/Editor.png)

Select **Door left**, open **AceGraph** and set a breakpoint on **Get Opening angle**. Press **F5**, **Space** and **F10** to see the override. Follow the [visual scripting guide](Engine/Documentation/AceGraph.md) to wire the switch from scratch.

![AceGraph reading the left door angle](Engine/Documentation/Images/AceGraph.png)

[Cook the original glTF gallery](Engine/Documentation/AssetPipeline.md) to check asset reimport, shared meshes and alpha cutouts.
Use the [mesh and texture editors](Engine/Documentation/AssetEditors.md) to inspect OBJ and glTF meshes, assign a PNG or TGA to a surface and compare detail levels.

## Package a game

Open **Package** in the editor to build the current scene, including unsaved edits. To build the project defaults from PowerShell, use a fresh destination.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target AceBuild
$ace = '.\Engine\Binaries\Windows\windows-debug\AceBuild.exe'
$out = "Engine/Saved/Packages/Workshop-$([guid]::NewGuid())"
& $ace package --project Workshop --output $out
& $ace verify --output $out
& "$out\Game\AceLauncher.exe" --check-graph
```

Copy the **Game** folder to run the result. Keep **Symbols** and **Diagnostics** for debugging. See [Packaging](Engine/Documentation/Packaging.md) for the editor workflow, native compiler requirements and SandboxRTS replay.

## Build outside the checkout

An [installed engine](Engine/Documentation/InstalledEngine.md) includes prebuilt libraries, public C++ headers, templates, tools and editable copies of both games. After bootstrapping AceBuild, choose a new directory for the installation and one for the project.

```powershell
$sdk = Join-Path $env:LOCALAPPDATA 'Ace/Engines/0.4.0'
& .\Engine\Binaries\Windows\windows-debug\AceBuild.exe install --output $sdk --jobs 6
$ace = Join-Path $sdk 'Bin/AceBuild.exe'
& $ace verify-install
$game = Join-Path $HOME 'Games/Foundry'
$file = Join-Path $game 'Foundry.aceproject'
& $ace new --project Foundry --output $game
& $ace add-plugin --project $file --name Lantern
& $ace build --project $file --profile editor
& "$game\Binaries\Windows\Debug\Editor\AceEditor.exe"
```

Open **Tools** to place a beacon. Select it, press **F5**, then **Space**. The [plugin guide](Engine/Documentation/PluginAPI.md) shows how the reflected component, AceGraph nodes, editor panel and cooked mesh work together.

## Start here

1. Follow the [implementation roadmap](Engine/Documentation/Roadmap.md). E8 packaging and E9 external builds pass local isolation checks. Testing on a separate clean Windows PC remains open. [Play the capture objective](Engine/Documentation/Gameplay.md) to try a fixed-tick graph in SandboxRTS. [Worlds and prefabs](Engine/Documentation/Worlds.md) preserve edits across play sessions. [AceReflect](Engine/Documentation/AceReflect.md) exposes the Workshop door angle and switch through C++ metadata.
2. Use the [engine layout and design](Engine/Documentation/Architecture.md) when deciding where a feature belongs, which modules it can use and how game projects plug in.
3. Use the [50,000-unit test plan](Engine/Documentation/ScaleTests.md) to measure simulation, movement, rendering and full matches separately.
4. Follow the [engineering standards](Engine/Documentation/EngineeringStandards.md) when adding modules, changing state ownership or extending the tests. The [foundation review](Engine/Documentation/FoundationReview.md) records decisions for M3.

The first playable game will be a small skirmish that exercises the workflow from importing a model to packaging a match. M9 will retest scale with gameplay and rendering enabled.
