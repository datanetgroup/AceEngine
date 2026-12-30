# Ace Engine 0.4.0 · installed SDK scale tests

[Scale targets](../ScaleTests.md) · [March runs](March-20261230.csv) · [Navigation runs](Navigation-20261230.csv) · [Reference PC](ReferencePC.md)

**All nine 50,000-unit runs passed their headless budgets.** March, Crossing and Blockade each ran three times at 20 Hz. In 21,600 measured ticks, three missed a deadline. The simulation caught up on the next tick in every case. The tests cover movement, queries and snapshot preparation, plus route changes in the navigation trials. Combat, rendering and a packaged battle remain unmeasured.

## 50,000 active units

| Scenario | p95 by run (ms) | Worst p95 (ms) | Worst p99 (ms) | Missed deadlines by run | End debt by run (ms) |
| --- | --- | ---: | ---: | --- | --- |
| March | 6.175 / 6.240 / 6.256 | 6.256 | 7.498 | 0 / 0 / 0 | 0 / 0 / 0 |
| Crossing | 16.628 / 15.659 / 16.192 | 16.628 | 19.669 | 1 / 0 / 0 | 0 / 0 / 0 |
| Blockade | 25.732 / 25.272 / 25.711 | 25.732 | 29.307 | 1 / 1 / 0 | 0 / 0 / 0 |

March has a p95 budget of 25 ms. Crossing and Blockade have 40 ms. Each run must keep p99 below 50 ms and finish without tick debt. Percentiles use complete tick work, excluding deliberate waiting. Wall time in the CSV files includes waiting. March records the 120-second measurement window. Navigation includes its 10-second warm-up.

- **March** processed every unit on each tick with zero measured C++ allocations. The three paced runs ended at hash `9efa14a65503d3e3`. The median p95 was 6.240 ms, below the [M2 baseline](March-20261214.md) of 10.225 ms and above the [M2.5 measurement](March-20261215.md) of 2.260 ms. No case tripped the M2 comparison thresholds. The sessions ran on different days, so the timings alone cannot isolate a code change.
- **Crossing** moved 25,000 units through the opening from each side. The longest gap while a side queued was 21 ticks. All 50,000 arrived by tick 1,951. Tick 53 of the first run finished 20.837 ms late.
- **Blockade** resumed all 49,999 reachable units. The last search drained nine ticks after the detour reopened. One permanently isolated target remained unreachable. By tick 2,400, 14,827 had passed the wall. The 468 m course takes longer than the measured window at 3 m/s, so none had reached the destination. Tick 1,701 of the first run and tick 555 of the second finished 5.827 and 0.549 ms late.

## Headroom at 75,000 units

The 75,000-unit workload is diagnostic. The results support keeping the headless timing target at 50,000.

| Scenario | p95 by run (ms) | p99 by run (ms) | Missed deadlines by run | End debt by run (ms) |
| --- | --- | --- | --- | --- |
| March | 6.972 / 6.774 / 6.857 | 9.729 / 9.544 / 9.525 | 0 / 0 / 0 | 0 / 0 / 0 |
| Crossing | 35.700 / 26.412 / 28.999 | 56.733 / 37.132 / 41.323 | 97 / 18 / 28 | 0 / 0 / 0 |
| Blockade | 37.310 / 34.291 / 36.397 | 54.998 / 44.171 / 52.181 | 117 / 77 / 123 | 0 / 0 / 4.845 |

Crossing exceeded a 50 ms p99 in the first run. Blockade exceeded it in the first and third runs. All 75,000 Crossing units arrived by tick 2,355. Blockade resumed 74,999 movers and drained its final search in 13 ticks.

In the third Blockade run, lateness peaked at 200.780 ms on tick 2,122. The route queue was empty. The simulation caught up by tick 2,134. A separate miss at the final tick left 4.845 ms of debt. That tick used 40.829 ms of work, so work duration alone would have hidden the miss.

## Check the simulation results

The 36 March runs and 54 navigation runs produced 216,000 measured ticks. Every state hash matched its counterpart in the [15 December March runs](March-20261215.md) or the [16 December navigation runs](Navigation-20261216.md). The navigation matrix includes six 100-unit fixture runs. The comparisons cover both paced and unpaced cases.

Recomputing p95, p99, missed deadlines, allocation counts and final tick debt from each trace reproduced the run summaries. Hashes check simulation state. Timings vary with machine load.

## Reproduce the measurements

On 30 December 2026 the [reference PC](ReferencePC.md) ran Windows 10 Home 22H2 build 19045.6466 on the Balanced plan. Its i9-10900K has ten physical cores and 20 logical processors with 32 GiB RAM. The RTX 3080 has 10 GiB VRAM and driver 621.14. The integrated UHD 630 driver was 31.0.101.2140. The workloads used one simulation thread and no GPU.

The benchmark used the SDK built from [commit 17ca128](https://github.com/datanetgroup/AceEngine/commit/17ca1280ea3b28e5ece22e6b0d1b46b30be59081), tagged `0.4.0`. Its ZIP had SHA-256 `51872191c95c64794c11be72c342a457fdc3dff46fb65395f7f5767e32b13d21`. The [0.4.0 Beta](https://github.com/datanetgroup/AceEngine/releases/tag/0.4.0) SDK ZIP came from commit `555a3e4` and has SHA-256 `23d520eafe6ef7ff5d4967c1e30e4a038e3649195ae8d5fde765a543226496c2`. Comparing the extracted files found changes only in Ace Hub, its guide and the installation inventory. All 68 prebuilt libraries were byte-identical.

A separate copy of the CLion 2026.2.1 MinGW toolchain linked the [SandboxRTS example](../InstalledEngine.md#ship-workshop-and-build-sandboxrts) outside the source checkout. The build identified itself as `Ace Engine 0.4.0 | Release | GNU 15.2.0` for Windows x64. The measured AceBench SHA-256 was `8b4a94fe28d2be12c02b6d79fc67c635f6aba1ac7f248c25d07be9b0056a24db`.

Run the [March v1 matrix](../March.md#reproduce-the-full-matrix) and [navigation v1 matrix](../Navigation.md#matrix) sequentially. Both accept the installed executable as `"-DBENCH=$bench"`. March used seed 42. Navigation used the fixed maps and orders, with a 40,000-expansion limit per tick. The matrices use 200 warm-up ticks followed by 2,400 measured ticks per repetition. The 100-unit navigation fixtures repeat twice. Larger cases repeat three times.

Local traces are under `Engine/Saved/Benchmarks/Release040-March-20261230` and `Engine/Saved/Benchmarks/Release040-Navigation-20261230`. A session interruption stopped the first 75,000-unit Crossing attempt before any complete repetition. The matrix resumed at that case with `-DRESUME=ON`, using the same executable and rechecking the completed cases. The CSV files contain only complete runs.

All paced trials ran without concurrent builds. The unpaced navigation crowd cases overlapped the Hub build and test suite. Use their counts and hashes for density comparisons. Their timings include that background load.
