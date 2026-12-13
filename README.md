# Ace Engine

A C++20 engine planned for large 3D real-time strategy games built with Synty Studios assets. Windows PC comes first. The first game will be single-player, with recorded orders and replays to keep future multiplayer options open.

**Status** · M0 complete. AceCore, AceBench and AceTests build on Windows. AceBench currently identifies the build. Simulation starts in M1, and the first scale measurements follow in M2.

## Build and test

With CMake 4.1+, Ninja and MinGW on your PATH, run the following from the project root.

```powershell
cmake -P Engine/Build/CheckBuild.cmake
```

The [Windows build guide](Engine/Documentation/Building.md) covers CLion, using its bundled compiler from PowerShell, incremental builds and output locations.

## Start here

1. Follow the [implementation roadmap](Engine/Documentation/Roadmap.md). Next up is **M1 — Make one match reproducible**.
2. Use the [engine layout and design](Engine/Documentation/Architecture.md) when deciding where a feature belongs, which modules it can use and how game projects plug in.
3. Use the [50,000-unit test plan](Engine/Documentation/ScaleTests.md) to measure simulation, movement, rendering and full matches separately.

The first major proof is a repeatable, headless run with 50,000 active units. The first playable game is a small skirmish that exercises the entire workflow from importing a model to packaging a match. Both are required before calling the engine ready for large battles.
