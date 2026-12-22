# SandboxRTS · interactive navigation range

[Roadmap](Roadmap.md) · [Building](Building.md) · [Movement](Navigation.md) · [Project](../../Games/SandboxRTS/SandboxRTS.aceproject) · [Map](../../Games/SandboxRTS/Content/Maps/Pass.acemap)

For a timed objective, [export the capture beacon](Gameplay.md) from the Armies editor. In a checkout, the original Pass exercises still run without the optional graph. A [packaged game](Packaging.md) requires its cooked beacon beside the map. The packaged client saves F5 replays under `%LOCALAPPDATA%\Ace\SandboxRTS\Saved\Replays` so the game directory can remain read-only.

## Launch

Run from the checkout root in PowerShell. Use the same toolchain as [AceBench](Building.md). The Windows client uses the Direct3D libraries and headers in the tested CLion MinGW toolchain. No commercial content, shader build step or external package manager is required.

```powershell
cmake --preset windows-release
cmake --build --preset windows-release
$launcher = '.\Engine\Binaries\Windows\windows-release\AceLauncher.exe'
& $launcher
```

In CLion select **AceLauncher** and a Windows preset. Start with **Ctrl+A**, then right-click the open ground across the wall. Blue units are yours. Coral units belong to team two. The mint preview follows the pointer. Red slots indicate blocked or off-map placements. Gold dots identify the current destination. The inspector follows the first selected unit and shows the shared route handle, movement or wait reason, assigned slot in centimeters and desired displacement in centimeters per tick.

| Control | Action |
|---|---|
| WASD or move to a window edge | Pan relative to camera orientation |
| Q / E, mouse wheel | Rotate, zoom |
| Left click or drag | Select one unit or a rectangle of friendlies |
| Shift + click or drag, Ctrl+A | Add to selection, select all friendlies |
| Ctrl + digit, digit | Store or recall a control group |
| Right click, Shift + right click | Move or append a waypoint for the current formation |
| X | Stop the selection and cancel its waypoints |
| Space, N, R | Toggle pause, pause and advance one tick, restart the current scenario |
| F5 | Save the committed command log under `Games/SandboxRTS/Saved/Replays/` |
| Esc | Exit |

Orders received while paused apply on the next step. Save after stepping to include them. The console shows the saved path. Restart creates a new session and clears unsaved orders. A new combination of members makes a new formation. Append to an existing formation by keeping or recalling its exact selection.

## Replay and verification

```powershell
$log = "Games/SandboxRTS/Saved/Replays/Pass-$([guid]::NewGuid()).aceorders"
& $launcher --exercise $log
& $launcher --replay $log
& $launcher --check-viewport
& $launcher --check-march
& $launcher --march
```

- **Exercise** drags a screen rectangle around 100 units on Pass, projects the move target to the far side of the wall, waits for all 100 to arrive, writes a new log and checks it. **Replay** verifies every recorded tick in another process. Both paths run without creating a graphics device. An existing output file is rejected.
- **Check viewport** opens a hidden Win32 window on a machine with a desktop. It verifies paused and live HUD pixels, control groups, an order, a single step, suspended presentation, a resized swap chain, worker progress and session restart. It prints the adapter and last available GPU interval. CTest separately uses the offscreen WARP software device to check depth, color, camera projection, resize and buffer growth through 50,000 instances.
- **Check March** compares the simulation worker with an independent, stationary-camera reference. The view moves 1,100 m away and returns. Pixel readback verifies that units disappear and reappear. The checker compares the simulation hashes and published rows. **March** starts the interactive camera over the 50,000-unit [benchmark workload](March.md), seed 42. Selection and camera controls remain live. March owns its orders, so manual orders and F5 are disabled.
- Use `--capture Engine/Saved/Pass.bmp` with a fresh file name for an offscreen 1280 × 720 frame at tick 245. The paused capture has no live timing samples.

The window thread consumes two immutable snapshots. A separate 20 Hz worker advances the simulation even while the window is minimized. The HUD shows selected count, pending route fields, frame interval, GPU time for the world pass, time to advance and publish a tick, outstanding time past the next tick deadline and interpolation fraction. A delayed frame can skip a visual snapshot. Commands are drained in input order at tick boundaries. The GPU timer is asynchronous and initially reads zero.

## Files and compatibility

The default descriptor is `Games/SandboxRTS/SandboxRTS.aceproject`. Override it with `--project FILE`. Schema 1 accepts a flat JSON object, one integer version, plain strings without escapes and arrays of strings. It checks the compiled engine series, game, modules, plugin and content root. The `windows-debug` and `windows-release` launchers link SandboxRTS. [Workshop](Projects.md) has its own presets and launchers. It searches upward from the working directory and executable location for the checkout.

Settings apply in this order.

1. [Engine base](../Config/BaseEngine.ini)
2. [Project defaults](../../Games/SandboxRTS/Config/DefaultEngine.ini)
3. Optional `Games/SandboxRTS/Saved/Config/Engine.ini`
4. One or more `--set Key=Value` arguments, for example `--set EdgeScroll=0 --set ViewSpan=100`

Use one assignment per line with no surrounding whitespace. Full lines beginning with `#` are comments. Duplicate keys in one layer and unknown keys fail. Speed is 1–25 cm per tick, NodeBudget is 1–1,000,000 expansions per tick, ViewSpan is 8–4,096 m and EdgeScroll is 0 or 1. Map is a relative `.acemap` path below the project's Content directory.

AceMap 1 uses one-meter cells. Start with `AceMap 1`, `ground width height` and `camera x z width height`. Then use `blocker x z width height` or `spawn team x z width height` records. Finish with `end`. The plane is flat. X increases east and Z increases south. Spawn cells create one unit each in stable rank order. The loader rejects invalid extents, overlapping placements, unsupported teams, missing player starts and malformed records.

AceOrders 1 stores the build identifier, map digest, speed, search budget, tick count, accepted commands and a hash per tick. The local player is always team one. Line order defines sequence for commands on the same tick. The selection includes stable slots and generations. Replay uses recorded simulation settings and the matching map. It rejects incompatible builds and reports the first divergent tick. Replay starts from the initial map. These files are distinct from [ReplayLab saves](ReplayLab.md).

## Verification on 16 December 2026

Ace Engine 0.4.0, GNU 15.2.0, Windows x64. The 100-unit exercise finished at tick 746 (37.3 s) in both Debug and Release. A separate launcher process verified the recorded ticks and final hash `15022356682950843289`. The two configurations require separate log files. The session tests include an altered order, changed map digest, blocked destination, enemy selection, queued order and stop.

The March check single-stepped the worker through 13 ticks with seed 42. The camera looked at the formation on tick 1, moved away on tick 6 and returned on tick 12. The reference and worker produced identical hashes on every tick. The tick 12 hash was `3276246007119894167`. WARP readback verified unit colors in the first and third images only. The hidden-window test on the RTX 3080 also replayed an F5 log against the paused frame. These are automated input, rendering and replay checks. Subjective control feel and sustained 60 FPS still need a separate playtest.

## Scope

The prototype uses Win32 and Direct3D 11 behind Application and RHI. It compiles HLSL on startup, submits instanced boxes with depth testing and draws a screen-space overlay. This follows the in-progress RHI scaffold and uses the installed toolchain. SDL3 GPU and Direct3D 12 remain unevaluated alternatives. The test game currently uses east-facing square formations. RTSSim also supports other cardinal facings. Movement is [softly separated](Navigation.md). There is no combat, imported art, multiplayer or packaged frame-rate claim.
