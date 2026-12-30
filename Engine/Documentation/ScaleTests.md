# Proving 50,000+ active units

[Overview](../../README.md) · [Roadmap](Roadmap.md) · [Architecture](Architecture.md)

**The [Ace 0.4.0 installed SDK](Benchmarks/Release-0.4.0.md) met the 50,000-unit headless budgets** in March, Crossing and Blockade. Each scenario ran three times. All three late ticks recovered on the following tick. The 75,000-unit navigation trials exposed timing limits. Gameplay and packaged rendering remain separate targets.

See the [original March baseline](Benchmarks/March-20261214.md), [M2.5 comparison](Benchmarks/March-20261215.md) and [navigation protocol](Navigation.md). The [interactive range](SandboxRTS.md) also checks camera independence. The final acceptance test repeats the workload in a playable, packaged game. Report the two results separately.

## What counts

- **Active** means an individual with a stable ID, team, position, order state and health. Each moving unit integrates movement and participates in spatial queries every tick. Group paths can be shared. A group counter, static instance or sleeping placeholder does not count.
- **Visible** means the renderer actually submits a representation after camera and player visibility tests. Report meshes, impostors and icons separately. Report animated units and distinct poses separately too.
- **Sustained** means simulation time keeps pace with real time for the measured window. Record tick duration and lateness. A fast average with an ever-growing path queue or skipped ticks fails.

## Reproducible runs

1. Select the Windows reference PC in M0. Record CPU, physical cores, RAM, GPU, VRAM, driver, OS, compiler, build ID, worker count and power profile with each result. Keep the same machine and settings for comparisons.
2. Use optimized Release builds without a debugger. Use a fixed scenario version, map, seed, order stream and camera track. Run 200 warm-up ticks followed by 2,400 measured ticks at 20 Hz. Run three times. Report each run and the worst p95. Measure full tick work including snapshot preparation, excluding deliberate waiting. Include waiting and missed deadlines in the wall-clock report.
3. Use a smaller 100-unit fixture for automated checks, then 1,000 and 10,000 for diagnosis. Run **50,000** for acceptance and **75,000** for headroom. Keep density comparable by expanding the starting area. Also run a fixed-area crowd test to isolate density costs.
4. Save the input, configuration, per-stage timings, state hashes and summary under `Saved/Benchmarks/<run-id>/`. Commit compact reports with hardware and scenario versions under `Engine/Documentation/Benchmarks/`. Review regressions against the same workload. Keep traces local unless needed for a specific investigation.

Run the [March benchmark](March.md) from the Release binary directory, or use its full path from the project root.

```powershell
AceBench.exe --scenario March --units 50000 --seed 42 --hz 20 --warmup-ticks 200 --ticks 2400 --runs 3 --report json
```

## Scenarios and correctness checks

| Scenario | Workload | Evidence required |
|---|---|---|
| ReplayLab · M1 | 100 units. Spawn, move, remove, reuse IDs, pause, save halfway and resume. | Same-build hashes match every 100 ticks and at the end for direct, replayed and restored runs. Stale IDs never affect a replacement. |
| March · M2 | 50 groups of 1,000 on a flat 4 km square. Parallel lanes, legal spacing, long destinations, synchronized direction changes every 400 ticks. | All 50,000 process orders, movement and grid updates each measured tick. Check progress against expected lane positions, finite bounds and exact active count. No pathfinding or combat claims yet. |
| Crossing · M3 | Opposing formations meet at a bottleneck. A second route is available. Repeat with a wider opening and a smaller group. | Report throughput, time to first movement, stationary intervals and arrival percentiles. For 100 units at 3 m/s on a 60 m course with a 10 m opening, require all to arrive within 60 s. In the large run require each side to cross at least one unit per 10 s while queued at an open crossing. |
| Blockade · M3 | Issue one army-wide move, close the main crossing, then close and reopen the detour. Include a permanently isolated target. | No movement through blockers. Route version changes invalidate stale paths. Each request ends in a valid route, explicit failure or cancellation. Drain the route queue within 200 ticks of the final change and verify reachable groups resume movement. |
| Flyover · M5–M6 | Replay March with a fixed route from close camera to army overview, drag-select and pan back. Repeat with real art. | Record the distribution of visible meshes, rigged units, icons, draw calls, uploaded bytes and CPU/GPU timings. Identical simulation hashes with the camera stationary and moving. |
| Battle · M8–M9 | Two equal armies, AI orders, local target queries, combat, economy, fog and reinforcements. Use a controlled replacement schedule to maintain 50,000 at tick boundaries. | Account for every spawn and loss. Verify resources, ownership, fog and replay. Report actual units moving, fighting, waiting and gathering. Run a separate natural match to victory without replenishment. |

## Initial budgets

Apply large-run budgets at 50,000 units. The 75,000 run is diagnostic. Repeat the same inputs three times and require matching hashes within the same build. Check all three runs against the time budgets. Report a miss even if the median run passes.

| Measurement | First target on the reference PC |
|---|---|
| March at 50,000 | 20 ticks/s. p95 ≤ 25 ms and p99 < 50 ms for complete simulation work. Leave room for rules, navigation and visibility. |
| Crossing, Blockade and Battle at 50,000 | 20 ticks/s. p95 ≤ 40 ms and p99 < 50 ms. No accumulating tick debt. Account for all scheduled work. |
| Unobstructed group order | First movement within four ticks for 95% of ordered units. Measure click-to-feedback separately. Show the order marker on the next rendered frame. |
| Packaged Flyover and Battle | 1920 × 1080, fixed quality preset, VSync off for measurement. Aim for 60 FPS with p95 frame time ≤ 16.7 ms and p99 ≤ 33.3 ms. Measure under simultaneous simulation load. |
| Visibility tiers | Include a shot with 5,000 visible unit meshes, a close shot with 500 animated characters and an overview representing all 50,000 friendlies or revealed units. Log each tier separately. |
| Stability | 30-minute packaged soak, repeated map reloads and play/stop cycles. No crashes, stale references or steadily growing live allocations after warm-up. Record peak RAM and VRAM. |

One 20 Hz tick allows 50 ms. A 25 ms March budget averages **0.5 microseconds per unit** including shared work on one thread. Use that figure to flag expensive loops. Simulation and frame budgets assume parallel scheduling in the integrated build. If work shares a thread, inspect the combined frame timeline.

## When a test misses

| Symptom | First investigation | Candidate change to compare |
|---|---|---|
| Doubling units nearly quadruples time | Count pairs tested and inspect crowded cells | Partition spatial queries, subdivide dense cells, remove whole-army scans |
| Mass orders freeze the match | Count route requests, cache misses and pending nodes | Share goals, budget node expansions per tick, prioritize waiting groups fairly |
| Units jam or oscillate | Visualize slots, clearance, desired velocity and route versions | Widen approach lanes, reassign slots, add deterministic yielding |
| Overview stalls | Compare simulation-only time with extraction, upload, draw submission and GPU time | Cull chunks, compact instance data, share poses, reduce distant shadow work |
| Replay diverges | Locate first mismatching tick, then compare per-system hashes and order logs | Fix unstable iteration, random stream ownership, rounding or task merge order |

Cap work by a deterministic item count when the result affects game state. A wall-clock cutoff could make replays vary with machine load. Record a before/after run for every optimization and keep the simpler version when the gain is negligible.
