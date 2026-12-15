# ReplayLab · 100-unit simulation

[Overview](../../README.md) · [Building](Building.md) · [Roadmap](Roadmap.md) · [Scale tests](ScaleTests.md)

ReplayLab runs 400 ticks, equivalent to 20 seconds of game time. It runs headlessly as fast as the machine allows. The goal is to catch the first change in the match timeline, even when two runs eventually reach the same final positions.

## Try it

After a Release build, run these commands from the repository root in PowerShell. Use different paths for the recording and snapshot. Existing output files are overwritten.

```powershell
$bench = '.\Engine\Binaries\Windows\windows-release\AceBench.exe'
$replay = 'Engine/Saved/M1/demo.replay'
$save = 'Engine/Saved/M1/demo.save'
& $bench --scenario ReplayLab --seed 42 --record $replay --save $save
& $bench --replay $replay
& $bench --replay $replay --resume $save
```

The first command creates the timeline and a tick 200 snapshot. The second runs the recording from tick 1. The third checks the restored snapshot against the tick 200 hash, then uses the recording for the remaining inputs. Each replay checks every simulated tick and exits with an error on the first mismatch.

Use the same build for all three commands. The 0.3.1 build rejects recordings from 0.3.0 under the existing compatibility check. Preserve older recordings and use their original build for playback. In CLion, select **AceBench** with program arguments `--scenario ReplayLab --seed 42` for a run without files. The seed defaults to 42 and accepts an unsigned 64-bit integer.

The tool checks both output paths before replacing existing data. The writes are separate, so disk or process failures can still leave an incomplete pair. A failed path check can leave a newly created empty file. Store important recordings under unique names.

## Expected results

Verified on Windows with Ace Engine 0.2.0 and MinGW GCC 15.2.0. Debug and Release each passed all seven CTest cases. The following checkpoints matched across the direct and replayed timelines, and from tick 200 onward after restore.

| Tick | Live units | Seed 42 state hash | Event |
|---|---:|---|---|
| 100 | 100 | `0c04d73c6bb4bc81` | One unit stops while the others continue. |
| 200 | 99 | `a27367e050c666a8` | Slot 0 was freed at tick 180. A replacement order submitted at 195 is queued for 201. |
| 300 | 100 | `fc07d3d75f429d37` | The replacement has generation 2 and a new destination. |
| 400 | 100 | `6c168c608494ca7d` | The scenario finishes after another stop order. |

Run `ctest --preset windows-release -R ReplayLab --output-on-failure` for focused checks. They exercise short frames, irregular frames requiring multiple ticks, pause and restore, damaged files and mismatched versions. One test changes the X destination at tick 250 by one centimeter. Both full and restored playback must report the first divergence at tick 250.

## How it works

- [Simulation](../Source/Runtime/Simulation/Public/Simulation/Simulation.h) provides a manually advanced 20 Hz clock, independent random streams and a generation-checked entity pool. Removing an entity swaps the final dense row into the gap. A reused slot receives a new generation. Dense indices are temporary.
- [Units](../Plugins/Runtime/RTS/Source/RTSSim/Public/RTSSim/Units.h) owns matching arrays for positions, velocities, destinations, owners and health. Ground coordinates are integer centimeters. Spawn centers get an offset of up to 20 cm per axis from each player's own stream.
- [Match](../Plugins/Runtime/RTS/Source/RTSSim/Public/RTSSim/Match.h) orders commands by execution tick, player and sequence. One command targets a single unit. Submission rejects past ticks, duplicate keys and invalid fields. Execution rejects stale IDs and ownership violations without affecting the replacement unit. Accepted commands apply before movement, so a stop takes effect on its tick.
- [ReplayLab](../Source/Programs/AceBench/Private/ReplayLab.cpp) supplies the two 50-unit groups and scripted inputs. The recording stores when inputs arrived, including future orders. The snapshot contains all pending commands, allocator state, component rows, tick and both random stream states. Frame pacing stays outside the saved game state.

## File formats and limits

The [version 1 files](../Source/Programs/AceBench/Private/ReplayFiles.cpp) use text with canonical LF endings. The CLI accepts CRLF on input. Headers include the engine version, configuration, compiler, scenario and command versions, rules digest, settings and seed. The rules describe the scenario's entire static content for M1. Commands and per-tick state hashes are recorded separately.

An `AceReplay` tick line records delivery tick, expected state hash and command count. Each command line contains execution tick, player, sequence, action, slot, generation, X and Z. An `AceSave` file wraps the serialized `AceMatch` state. The CLI limits inputs to 4 MiB each and 100 delivered commands per tick for this fixture.

The 64-bit FNV-1a hashes detect regressions. They do not authenticate files. Build identifiers describe the configuration and version, so record the source revision when comparing builds. Cross-platform multiplayer determinism remains untested.

Movement currently clamps each axis to 25 cm per tick. Diagonal units therefore travel faster than units moving along one axis. There is no collision avoidance or pathfinding yet. Full text snapshots on each tick are a correctness tool for this small fixture. M2 needs a compact data path and separate measurements of simulation and snapshot costs.
