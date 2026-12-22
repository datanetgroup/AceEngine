# Fixed-tick graphs and the capture beacon

[AceGraph](AceGraph.md) · [SandboxRTS controls](SandboxRTS.md) · [Editor](Editor.md) · [Roadmap](Roadmap.md#engine-milestones)

## Play the objective

Build the Windows client with the [Windows toolchain](Building.md). Select **Capture beacon** in the Armies editor, open **AceGraph** and click **Export rule**. The first open reads [Hold.acegraph](../../Games/SandboxRTS/Content/Graphs/Hold.acegraph). A previous Armies save keeps its authored contents. The switches and command-line checks below work from the checkout root.

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --parallel 6
$bin = '.\Engine\Binaries\Windows\windows-debug'
& "$bin\AceEditor.exe"
& "$bin\AceLauncher.exe" --hold Games/SandboxRTS/Saved/Editor/Hold.acecode
```

Select all friendlies with Ctrl+A and right-click inside the gold square across the wall. Keep at least ten live friendly units inside with no enemies for two seconds. Leaving the zone or losing control cancels the timer. The graph requests a seeded reward. The game checks control and the deadline and can grant points only once.

![Pass with two groups approaching the active capture beacon and the remaining hold time in the HUD](Images/Beacon.png)

**F5** saves player orders. Replay a scripted log with `--hold FILE.acecode --replay LOG.aceorders`. This uses the same fixed-step game session without a window. The version 2 log records the graph signature. Original version 1 logs work in the regular mode without `--hold`. Pass uses a fixed position of (90, 42) meters, a 16-meter square and seed 42. The editor exports **behavior**. Moving the preview marker does not move the zone on Pass.

## Edit and compile

![The two control and deadline handlers of the RTS objective](Images/BeaconGraph.png)

Change the integer literal feeding **Start hold timer**. For a three-second hold enter 60. The game advances at 20 Hz. Export the rule again and restart the game with the new file. Export checks the allowed member list, integer and boolean pins, timer handlers and script bindings. The game runs the compiled file without loading the graph compiler. A timer delay outside 1–1,200 ticks faults when requested.

The sample's first event stores the control flag and a bulk count. One path arms the deadline and the other cancels it. The second event checks the stored flag and submits a request for 1–10 points. The clock, timer queue, random streams and command validation belong to the simulation host. The game exposes neither a per-unit graph instance nor arbitrary native calls.

## Reproduce the headless test

Build `headless-release` for the standalone benchmark. It can compile the checked-in graph, run the reference trial and write a game-ready file. Use new paths for outputs.

```powershell
cmake --preset headless-release
cmake --build --preset headless-release --parallel 6
$bench = '.\Engine\Binaries\Windows\headless-release\AceBench.exe'
$dir = "Engine/Saved/Hold-$([guid]::NewGuid())"
$source = 'Games/SandboxRTS/Content/Graphs/Hold.acegraph'
& $bench --scenario Hold --graph $source --units 50000 --seed 42 --render-hz 30 --cook "$dir/Hold.acecode" --record "$dir/Hold.acereplay" --save "$dir/Hold.acesave"
& $bench --scenario Hold --graph "$dir/Hold.acecode" --render-hz 144 --replay "$dir/Hold.acereplay"
& $bench --scenario Hold --graph "$dir/Hold.acecode" --render-hz 60 --replay "$dir/Hold.acereplay" --resume "$dir/Hold.acesave"
ctest --preset headless-release -R 'Gameplay|Hold' --output-on-failure
```

The benchmark intentionally compares the supplied two-second rule to a small independent native implementation. It rejects a variant that changes the expected behavior. Use the editor to export custom variants. Each benchmark order moves the full friendly formation. The log contains four external orders, the signature, seed, population and expected hash for every tick. The game regenerates zone changes and timer firings. The save at tick 100 includes the army, destination and velocity columns, graph variables, query samples, random stream and a timer due at 132. Full RTS navigation and match saves remain separate milestones.

The headless `--render-hz` option varies the schedule of frame boundaries using integer arithmetic. The Windows `AceLauncher --hold FILE.acecode --check-rates` check actually renders Pass into Direct3D offscreen targets at 30 and 60 frames per simulated second. Neither command waits in real time.

## Scheduling and fault contract

[Gameplay](../Source/Runtime/Gameplay) owns one private play world and reuses the [graph interpreter](../Source/Runtime/GraphRuntime). A policy declares one allowed component type and its event, sample, seeded random, timer and command channels. Scripts may use boolean and integer data, branches and bounded functions and loops. Direct mutation, arbitrary native callbacks, cross-actor references, rendering and wall-clock time are unavailable. The fixed host skips the interpreter's presentation timer.

- Each event has an earliest tick, a source class, actor ID and unique increasing sequence. Compare in that order. Ordinary events precede timers on the same tick. The actor ID breaks ties before insertion order. A timer can be cancelled on its deadline. Arming replaces that actor's existing timer for the same channel.
- Defaults allow 512 instructions per event, 16 nested calls or loops, 128 repeat iterations, 32 dispatches per tick and 1,024 queued events. A full dispatch budget defers intact events, keeping their original order. A malformed input is rejected before enqueue. A fault during dispatch invalidates the partial tick. Restore a completed save to continue.
- Saving is possible only between ticks. There is no suspended instruction or call frame at a save boundary. The canonical `AceTimeline 1` stream includes tick, sequence, typed instance state, random streams, last native samples and all pending events. The compatibility signature includes the seed, 20 Hz clock rate, policy revision, bindings, budgets, bytecode and initial scene. A different program or policy cannot resume the save.
- Each actor draws from its own seeded SplitMix64 stream. The host resolves bulk samples once per tick in native code. VM execution, scheduling and state checks do not depend on frame time. Timing measurements remain outside the authoritative hash.

## Verification on the reference PC

On 2026-12-18, the 64-bit MinGW GCC 15.2 Release headless trial ran 160 ticks with 50,000 units. The first hold was cancelled at tick 61. The second awarded one point at 132. The 30 Hz recording, 144 Hz replay and resumed 60 Hz replay all ended at hash `15540128700276955658`. One instance ran 25 instructions across four events with zero deferred work. The recording measured 0.204 ms mean movement and snapshot extraction, 0.041 ms mean survey, 0.00064 ms mean graph time and 0.650 ms p99 for those three stages combined. These short fast-run figures exclude hashing, disk I/O, rendering and the native reference check. They cover this isolated scenario. The [full benchmark plan](ScaleTests.md) still measures the broader 50 ms simulation budget separately.

On Pass, the same orders captured at tick 611 and reached tick 800 with hash `7697632739966731958` after 1,200 and 2,400 rendered frames. The original unscripted exercise still ended at tick 746 with hash `15022356682950843289`. `Hold.Replay` also changes an order, changes the graph and corrupts a save to check diagnostics. `Gameplay.FixedTick` covers tie breaking, cancellation on expiry, deferral across a save, seed mismatch, forbidden operations and the fault boundary.
