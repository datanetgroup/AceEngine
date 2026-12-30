# March · headless army benchmark

[Overview](../../README.md) · [Building](Building.md) · [Performance targets](ScaleTests.md) · [M2 results](Benchmarks/March-20261214.md)

March measures the cost of updating a moving army and answering one proximity query per unit on every tick. Use it to compare changes to movement, the spatial index or snapshot extraction before adding other match systems.

## Run it

Build the Release preset, close the debugger and run from the project root. For a quick functional check, use a small unpaced run.

```powershell
$bench = '.\Engine\Binaries\Windows\windows-release\AceBench.exe'
& $bench --scenario March --units 100 --warmup-ticks 0 --ticks 805 --runs 2 --pace fast
```

For the M2 acceptance workload, run the following command. The defaults for March are the same except for the report format. Reserve about six and a half minutes for this single case.

```powershell
& $bench --scenario March --units 50000 --seed 42 --hz 20 --warmup-ticks 200 --ticks 2400 --runs 3 --pace realtime --layout lanes --report json
```

The program creates a fresh directory under `Engine/Saved/Benchmarks/` relative to the working directory. Supply `--output DIR` to choose a new directory. It writes one CSV per run and a `summary.json` for the whole case. With `--report json`, redirect stdout for machine-readable results. Progress goes to stderr. With `--report text` the console shows the summary directly.

## Reproduce the full matrix

Run the [matrix script](../Build/MarchMatrix.cmake) after building Release. Record the machine and power settings alongside your results using the [reference PC](Benchmarks/ReferencePC.md) as a checklist. Pass `-DREFERENCE_PC=<path-to-machine-notes>` before `-P` to include a copy with each case.

```powershell
cmake -P Engine/Build/MarchMatrix.cmake
```

To test the Release benchmark built against an [installed SDK](InstalledEngine.md#ship-workshop-and-build-sandboxrts), pass its path explicitly. Use the same `-DBENCH` option for the [navigation matrix](Navigation.md). Both scripts check that the executable stays the same throughout the run.

```powershell
$bench = Join-Path $pass 'Binaries/Windows/Release/Headless/NoTests/AceBench.exe'
cmake "-DBENCH=$bench" -P Engine/Build/MarchMatrix.cmake
```

The script runs the 50,000, 75,000, 10,000 and 1,000 unit cases sequentially at real-time pace. Allow 26 minutes plus the unpaced comparison runs. The latter repeat all four sizes at both spacings with waiting disabled. They isolate density costs from pacing effects. Use the same power plan and avoid concurrent builds or other benchmarks.

To recheck an existing matrix, supply the directory printed at the start of the script.

```powershell
cmake -DVERIFY_ONLY=ON -DRESULTS=Engine/Saved/Benchmarks/M2-20261214 -P Engine/Build/MarchMatrix.cmake
```

AceBench checks workload invariants and repeatability. The matrix script checks that the binary checksums agree and checks the 50,000-unit paced lane runs against p95 ≤ 25 ms and p99 < 50 ms. It flags end-of-run debt. Inspect missed deadlines even when the percentiles pass. A single run reports `hashes_match: null` because repeatability requires at least two runs.

### Compare with an earlier release

On the reference PC, add the following argument to the matrix command to check against the M2 baseline. Use another baseline on different hardware. For an existing set of results, use the verification mode shown here.

```powershell
cmake -DVERIFY_ONLY=ON -DRESULTS=Engine/Saved/Benchmarks/M25-20261215 "-DBASELINE=Engine/Documentation/Benchmarks/March-20261214.csv" -P Engine/Build/MarchMatrix.cmake
```

[CompareMarch.cmake](../Build/CompareMarch.cmake) reads three rows from the compact CSV for each matching unit count, layout and pace. Each final state hash must match and every measured run must have zero C++ allocations. For relative timing it compares the median of the three run p95 values, rounded to microseconds. The check fails if the increase exceeds both 20% and 0.1 ms. The two thresholds are initial noise tolerances chosen for this PC. A single outlier still counts toward the independent worst-run budget. Recheck the raw trace before attributing a timing change to code.

## Workload

The [scenario](../Source/Programs/AceBench/Private/March.cpp) builds a fixed population on flat ground within a 4 km square. A seeded stream chooses the first direction and the starting offset. Teams alternate by group. The first 50,000 units form 50 groups of 1,000. Smaller final groups are allowed.

| Layout | Placement | What changes as units are added |
|---|---|---|
| `lanes` | 40 columns at 150 cm spacing in both directions. Each full group occupies 25 rows. | The starting footprint grows at constant spacing. |
| `crowd` | Up to 300 × 300 m. The number of columns is the square root of population rounded up. Spacing rounds down to whole centimeters. | More units occupy approximately the same footprint, increasing the number of nearby candidates. |

1. At tick 1 and every 400 ticks thereafter, expand each queued group order into individual `Units::Move` calls. Each target is 300 m to one side of the starting point. The order source is scripted and trusted. Cost excludes network input, individual player-command parsing and M1's sorted command queue.
2. Advance the same dense unit arrays used by ReplayLab. Units translate 25 cm per tick along X. Each leg covers 100 m before the next reversal.
3. Rebuild a [uniform grid](../Plugins/Runtime/RTS/Source/RTSSim/Public/RTSSim/SpatialGrid.h) with preallocated heads, links and an owned copy of the positions. Single-row queries visit the local 2 m cell and its eight neighbors. The batch query visits the remainder of the current list and only four adjacent cells. Each pair gets one squared-distance check, and both endpoints get a count for hits within 2 m, including the boundary. The total still counts a nearby pair twice.
4. At the end of a leg, queue the next group orders for the next tick. No reinforcements, removals or other structural changes occur during March.
5. Write one 24-byte snapshot row per unit into reusable storage. Each row has an ID and generation, position, velocity, owner and health. This is a read-only view of a completed tick. Full saved games still use M1 serialization.
6. Check every ID, owner, position, velocity, health value, destination and neighboring count. An independent lattice calculation predicts neighbor counts. The automated test also compares the index to a brute-force scan of irregular point clouds. Hash the explicit state fields, tick, pending orders and neighbor counts. Compare hashes at every measured tick with the first repetition.

## Reading the numbers

- **Work time** includes order expansion, movement, spatial indexing, all queries, deferred order preparation, snapshot extraction and validation with hashing. The CSV breaks down each stage in milliseconds. Percentiles use nearest ranks. The maximum order tick catches rare spikes that p99 might miss.
- **Wall time** includes waiting. In real-time mode tick releases use absolute 50 ms intervals. A late start does not reset the schedule or skip work. `late_ms` measures delay after release. `overdue_ms` counts only time past the completion deadline. In fast mode those timing fields are zero by convention and carry no evidence of real-time performance.
- **Memory** counts successful calls to the executable's C++ allocation operators and requested bytes. Setup includes construction of the army and working buffers. Timed counts exclude the preallocated results array, sleeping, reporting, direct C allocation and external libraries. Requested bytes are cumulative, not peak resident memory.
- **Limits** apply to a translating formation with fixed membership. Units do not steer around neighbors. This test cannot establish capacity for pathfinding, combat, AI, visibility, animation or rendering.
