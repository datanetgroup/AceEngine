# M3 · navigation trials, 16 December 2026

[Protocol and commands](../Navigation.md) · [Measured runs](Navigation-20261216.csv) · [Reference PC](ReferencePC.md) · [Interactive exercise](../SandboxRTS.md)

**Both 50,000-unit scenarios passed.** The worst p95 was 31.54 ms and the worst p99 was 44.78 ms. Each 50,000-unit trial ended with zero outstanding tick debt. Some ticks missed their deadlines. The tests cover movement, local queries, route changes, snapshot extraction and validation on one simulation thread. They exclude combat, rendering and game content.

## Paced trials

Ace Engine 0.4.0, GNU 15.2.0, Release, Windows x64, navigation v1. The i9-10900K, 32 GiB, Windows 10 build 19045.6466, Balanced plan and graphics drivers matched the reference inventory. One repetition is 200 idle warm-up ticks followed by 2,400 measured ticks at 20 Hz. Wall time includes both. Use the per-run CSV to distinguish individual missed deadlines from accumulated debt.

| Scenario | Units | p95 by run (ms) | Worst p99 (ms) | Missed deadlines by run |
|---|---:|---|---:|---|
| Crossing | 1,000 | 0.44 / 0.46 / 0.45 | 0.87 | 0 / 0 / 0 |
| Blockade | 1,000 | 0.53 / 0.65 / 0.64 | 1.90 | 0 / 0 / 0 |
| Crossing | 10,000 | 4.48 / 4.55 / 4.38 | 7.26 | 0 / 0 / 0 |
| Blockade | 10,000 | 7.81 / 7.98 / 7.97 | 16.26 | 0 / 0 / 0 |
| Crossing | 50,000 | 19.46 / 19.74 / 22.18 | 32.76 | 12 / 6 / 3 |
| Blockade | 50,000 | 28.72 / 24.69 / 31.54 | 44.78 | 54 / 30 / 47 |
| Crossing | 75,000 | 27.54 / 28.06 / 27.79 | 40.50 | 26 / 26 / 29 |
| Blockade | 75,000 | 34.26 / 36.88 / 35.15 | 51.63 | 84 / 110 / 85 |

At 50,000, Crossing sent 25,000 units through in each direction. The longest interval with a queued side and no passage was 21 ticks (1.05 seconds). Median arrival was tick 1,659, p95 was 1,790 and the last arrival was tick 1,951. Peak occupancy reached 73 units in one cell. There were 909,876,923 directed proximity candidates and 96,201,720 neighbors across 2,400 ticks.

Blockade resumed all 49,999 reachable units. The last search drained nine ticks after the detour reopened. One permanently isolated unit returned an explicit failure. By tick 2,400, 14,827 had passed the wall. The 468 m course needs more than 120 seconds at 3 m/s even before detouring. No unit had reached its destination at the cutoff. The 100-unit case checks final arrivals. Peak occupancy reached 20 with 2,056,352,387 candidates and 625,542,188 accepted neighbors.

The 50,000-unit first movement p95 was tick 9 on the obstructed maps. The independent open-ground test started all 50,000 on tick 1 while the field was still pending. Maximum stationary intervals excluding arrivals and the isolated unit were eight ticks in Crossing and 68 in Blockade, including the 60-tick closure. Search work totaled 375,214 and 1,270,811 expansions respectively. Measured ticks allocated 3,004,588 bytes in 10 C++ allocations for Crossing and 23,256,876 bytes in 22 for Blockade, including new distance fields. The 50,000-unit worst outstanding debt was 20.92 ms in Crossing and 22.05 ms in Blockade.

**75,000 is a stress case.** All Crossing units arrived by tick 2,355. Blockade resumed 74,999 movers, drained its last search in 13 ticks and sent 3,867 through the detour. Its second and third p99 exceeded the 50 ms tick interval. The last trial ended 0.5067 ms late. The 50,000-unit timing claim does not extend to 75,000.

## Small fixtures and movement decision

The 100-unit, 60 m crossing finished by tick 417 (20.85 seconds) with a 10 m opening and tick 405 (20.25 seconds) with a 20 m opening. Both beat the 60-second threshold. In Blockade all 99 reachable units arrived by tick 530. Repeating the runs gave identical tick hashes.

An early unpaced Blockade diagnostic at 50,000 funneled units to the first free cell on the field. Peak occupancy reached 164, 7,492 crossed and p99 was 49.21 ms. Spreading columns over the connected opening reduced the peak to 20, increased passages to 14,697 and gave a p99 of 21.96 ms in the next diagnostic. These single runs motivated a multi-lane regression test. The final paced counts include later changes to open-ground steering and validation.

Generated obstacle courses exposed two additional failures. A two-cell unit oscillated at a lane that led into a pocket, and a neighbor could repeatedly push a member off a clear final approach. The steering code now checks that a lane descends through the shared field and preserves clearance to the slot during separation. Both failures are covered in the formation suite. The table uses the corrected build.

## Fixed-area diagnostics

The unpaced crowd variant holds the starting rectangle and map envelope constant as population changes. These counts are per run. Each row gave identical counts and simulation hashes across three runs. The 75,000-unit Blockade evaluated more than twice as many candidates as the 50,000-unit case and accepted more than twice as many neighbors. Dense local queries merit profiling before adding further per-neighbor gameplay.

| Scenario | Units | Peak per cell | Candidates | Accepted neighbors | Crossed, both directions combined |
|---|---:|---:|---:|---:|---:|
| Crossing | 1,000 | 3 | 1,196,718 | 160,903 | 1,000 |
| Crossing | 10,000 | 6 | 74,789,821 | 15,749,719 | 10,000 |
| Crossing | 50,000 | 11 | 1,417,983,685 | 350,303,820 | 50,000 |
| Crossing | 75,000 | 29 | 2,133,173,909 | 509,527,171 | 75,000 |
| Blockade | 1,000 | 3 | 1,212,676 | 185,728 | 135 |
| Blockade | 10,000 | 7 | 81,653,702 | 15,831,108 | 996 |
| Blockade | 50,000 | 24 | 1,847,061,587 | 563,740,156 | 3,047 |
| Blockade | 75,000 | 25 | 3,818,840,800 | 1,333,090,110 | 3,382 |

## Reproduction notes

The final local directory is `Engine/Saved/Benchmarks/Navigation-Final-20261216`. Follow [Navigation](../Navigation.md) for matrix commands. Paced cases ran sequentially with no concurrent builds. The unpaced density diagnostics overlapped some development and preliminary small runs. Use their counts for density comparisons. The earlier `M3-20261216` directory contains preliminary trials before the corner fixes.

One 75,000-unit Blockade trial was interrupted between ticks. At tick 2,002 the recorded debt jumped to roughly 1,906 seconds despite 47 ms of measured work. All three original runs for that case are preserved locally under `Blockade-75000-interrupted`. The table and CSV use a fresh set of three uninterrupted runs with the same executable and command schedule.

All reported navigation runs used AceBench SHA-256 `d18dd6710312486dddd1cd510ded975cecf9a122dd35be417bcefd0dcee7b8d5`. The shared March implementation also matched all 57,600 measured tick hashes in the previous unpaced matrix (two layouts, four populations, three runs). Measured March ticks recorded zero allocations.
