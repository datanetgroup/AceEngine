# Ace Engine

A C++20 engine planned for large 3D real-time strategy games built with Synty Studios assets. Windows PC comes first. The first game will be single-player, with recorded orders and replays to keep future multiplayer options open.

**Status** · M2.5 foundation review. [March](Engine/Documentation/March.md) sustained 50,000 moving units at 20 Hz on one simulation thread. The [measured comparison](Engine/Documentation/Benchmarks/March-20261215.md) covers straight-line movement, proximity queries and snapshot extraction. [ReplayLab](Engine/Documentation/ReplayLab.md) checks recorded orders and save restoration.

## Build and test

With CMake 4.1+, Ninja and MinGW on your PATH, run the following from the project root.

```powershell
cmake -P Engine/Build/CheckBuild.cmake
& .\Engine\Binaries\Windows\windows-release\AceBench.exe --scenario ReplayLab --seed 42
& .\Engine\Binaries\Windows\windows-release\AceBench.exe --scenario March --units 100 --ticks 805 --runs 2 --pace fast
```

The [Windows build guide](Engine/Documentation/Building.md) covers CLion, using its bundled compiler from PowerShell, incremental builds and output locations.

## Start here

1. Follow the [implementation roadmap](Engine/Documentation/Roadmap.md). Next up is **M3 — Make army orders usable**.
2. Use the [engine layout and design](Engine/Documentation/Architecture.md) when deciding where a feature belongs, which modules it can use and how game projects plug in.
3. Use the [50,000-unit test plan](Engine/Documentation/ScaleTests.md) to measure simulation, movement, rendering and full matches separately.
4. Follow the [engineering standards](Engine/Documentation/EngineeringStandards.md) when adding modules, changing state ownership or extending the tests. The [foundation review](Engine/Documentation/FoundationReview.md) records decisions for M3.

The first playable game will be a small skirmish that exercises the workflow from importing a model to packaging a match. M9 will retest scale with gameplay and rendering enabled.
