# Navigation · moving formations around obstacles

[Roadmap](Roadmap.md) · [Measured results](Benchmarks/Navigation-20261216.md) · [Scale tests](ScaleTests.md) · [Interactive client](SandboxRTS.md)

Use the Release preset from [Building](Building.md). AceBench needs no window or GPU. Both workloads are deterministic, with a fixed map generator, initial placement and command schedule. There is no random seed.

## Short checks

From the checkout root in PowerShell, each command below runs twice and checks the state hash after every tick, including warm-up. The 100-unit exercises also run under CTest.

```powershell
$bench = '.\Engine\Binaries\Windows\windows-release\AceBench.exe'
& $bench --scenario Crossing --units 100 --runs 2 --pace fast
& $bench --scenario Crossing --units 100 --opening wide --runs 2 --pace fast
& $bench --scenario Blockade --units 100 --runs 2 --pace fast
```

For a single acceptance workload, omit the optional switches. Defaults are 50,000 units, three real-time runs, normal opening and scaled layout. Each trial lasts 130 seconds. Use `--output DIR` to choose an empty directory. Otherwise look under `Engine/Saved/Benchmarks` relative to the working directory.

## Matrix

Run [NavigationMatrix.cmake](../Build/NavigationMatrix.cmake) without a debugger. The full matrix takes 52 minutes for the paced trials plus the time needed for the unpaced checks. Record the [machine and power settings](Benchmarks/ReferencePC.md) alongside the results. Use a fresh results directory.

```powershell
cmake -DRESULTS=Engine/Saved/Benchmarks/Navigation-local -P Engine/Build/NavigationMatrix.cmake
cmake -DRESULTS=Engine/Saved/Benchmarks/Navigation-local -DVERIFY_ONLY=ON -P Engine/Build/NavigationMatrix.cmake
```

After an interruption, supply `-DRESUME=ON` with the same results directory and binary. The script rechecks completed cases and runs missing ones. A partially written case has no checksum file. Preserve it outside the matrix directory before retrying. Pass `"-DBENCH=<path to AceBench.exe>"` to select another executable. The combined report requires a single executable SHA-256 across its cases.

Use `-DSTAGE=fixtures`, `-DSTAGE=paced` or `-DSTAGE=crowd` before `-P` to run a subset. The script runs cases serially and writes a compact CSV. Verification checks the expected input, tick count and order, search budget, queue completion, scenario results and cross-run hashes. The 50,000-unit paced tests require p95 at most 40 ms, p99 below 50 ms and no debt at the end. Missed deadlines remain visible. Inspect their timing and the debt trace even when the thresholds pass.

## Navigation v1

The clock runs at 20 Hz. A unit moves up to 15 cm per tick before integer rounding. The first 200 ticks prepare the idle army and its snapshot. The move is issued on measured tick 1. The next 2,400 measured samples include command processing, search, local steering, integration, snapshot extraction, validation and hashing. Waiting and file output are outside the tick timer. Wall time includes warm-up and pacing.

- **Crossing** sends two opposing formations across a wall with a main opening and a second route. With 100 units the course is 60 m and the opening is 10 m. The wide variant doubles the opening. The last arrival must be within 1,200 ticks. At scale, count a passage once per unit, when it reaches the far side of the wall. A side is queued when it has uncrossed members within two cells of the barrier. A run fails at 200 consecutive queued ticks without a passage on either affected side.
- **Blockade** sends all but one unit east, closes the main opening on tick 60, closes the detour on 120 and reopens only the detour on 180. All reachable units must resume. A separate unit is assigned a permanently isolated goal. The checker verifies that it stays put and reports failure, that the closed wall halts the army after the search drains and that every traversed cell rectangle stays walkable. The route queue must empty within 200 ticks of reopening. Large courses can take longer than the observation window to finish.
- **Scaled** uses one-meter spacing and grows the formation and course. Columns are the larger of ten and the ceiling of the square root of the total population. Half the course length is the larger of 30 m and the number of ranks plus 10 m. Large openings use four fifths of the columns, rounded down.
- **Crowd** uses `--layout crowd` with 1,000 through 75,000 units. The map and target formation width use the 75,000-unit envelope. Starting positions fill a fixed 224 m wide rectangle of depth 112 m per side in Crossing or 224 m in Blockade. Initial spacing changes with population. Use these unpaced cases for diagnosis.

### Interpreting the files

`summary.txt` contains settings, elapsed time, nearest-rank percentiles and counters per run. `ticks-N.csv` records each measured tick. All durations ending in `_ms` use milliseconds. First movement, stationary intervals, queue gaps, drain delay and arrivals use ticks. Arrival percentiles cover arrived units only. A zero arrival count means the percentiles have no samples. `crossed` is eastbound/westbound. `resumed` counts distinct movers from tick 180 onward. The drain delay and resumed count are intended for Blockade. The first movement budget of four ticks applies to an open order, covered separately by `RTSSim.Formations`.

Peak occupancy is measured before integration. Candidates count directed non-self tests across the nine adjacent one-meter buckets including the center. Neighbors are the accepted subset inside 90 cm. Allocation counters measure successful C++ allocations and requested bytes during measured ticks. They include route creation and invalidation. The hash covers positions and formation state, including queued waypoints, route handles, grid version, obstacle digest, search discovery order, frontier offsets and scheduling order. This supplements the separate [ReplayLab](ReplayLab.md) snapshot exercise.

## Movement contract and limitations

[NavGrid](../Plugins/Runtime/RTS/Source/RTSSim/Public/RTSSim/Navigation.h) uses four cardinal neighbors and one- or two-cell square clearance anchored at the minimum X and Z cell. A reverse breadth-first field is shared by requests with identical goals and sizes. Each expansion costs one node. The benchmark distributes 40,000 nodes per tick round-robin. Known distances can be used before the queue completes. Obstacle edits retire the entire route generation because openings can shorten distant paths. The node budget excludes allocation, rebuilding the rectangle lookup table and following known parent chains.

[Formations](../Plugins/Runtime/RTS/Source/RTSSim/Public/RTSSim/Formation.h) owns the orders and borrows the grid and units. Its step advances the army once. Input order assigns slots. Surviving members close ranks after a death or reassignment. An open rectangle permits immediate straight movement. Otherwise units follow the field, spreading across an opening in front of the formation when possible. A rear slot behind another obstacle can follow the shared field in reverse from the destination. Arrival tolerance is 3 cm per axis in the assigned cell. Forty steering ticks without moving three nominal steps from a checkpoint flags a stuck member. Search waits and unreachable goals have separate reasons.

Separation is soft. Units can overlap, especially in opposing traffic. Clearance against terrain is discrete and is independent of the separation radius. The pathfinder has no terrain costs or diagonal edges. Do not place new blockers under live units. Queue edits are checked by deterministic replay from the beginning. There is no mid-route save format in this prototype.
