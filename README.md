# Ace Engine

A C++20 engine planned for large 3D real-time strategy games built with Synty Studios assets. Windows PC comes first. The first game will be single-player, with recorded orders and replays to keep future multiplayer options open.

**Status** · Planning. The project is currently configured as a starter shared library. All engine features and performance figures below are proposed work or targets.

## Start here

1. Follow the [implementation roadmap](Engine/Documentation/Roadmap.md). Start with **M0**, then work down the checklists. Each milestone ends with a demonstration or a test.
2. Use the [engine layout and design](Engine/Documentation/Architecture.md) when deciding where a feature belongs, which modules it can use and how game projects plug in.
3. Use the [50,000-unit test plan](Engine/Documentation/ScaleTests.md) to measure simulation, movement, rendering and full matches separately.

The first major proof is a repeatable, headless run with 50,000 active units. The first playable game is a small skirmish that exercises the entire workflow from importing a model to packaging a match. Both are required before calling the engine ready for large battles.
