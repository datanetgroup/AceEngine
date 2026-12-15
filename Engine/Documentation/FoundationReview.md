# M2.5 · Foundation review

[Engineering standards](EngineeringStandards.md) · [Measured comparison](Benchmarks/March-20261215.md) · [Roadmap](Roadmap.md)

The review covers the C++ targets, module boundaries, simulation and replay failure paths, tests and benchmark scripts present at M2. The starting revision was `3abf317`. The update keeps the existing game rules and deterministic state formats.

## What changed

| Area | Finding | Change and evidence |
|---|---|---|
| Ownership | The spatial index retained a view into caller memory. Removing, moving or destroying units could invalidate the index or give positions from a different tick. | The grid now copies positions during rebuild. Tests mutate and release the source, then copy and move the grid and exercise a failed rebuild. |
| Query work | Two adjacent units each calculated the distance to the other. | The full-grid pass checks each candidate pair once. The existing single-row query remains available. Both paths are checked against brute force, including map edges, identical positions and the exact boundary. |
| Entity lifetime | Temporary pools and matches could return references that immediately expired. Generation exhaustion could interrupt the command loop. | Borrowing rows or an army from a temporary is rejected at compile time. Removing an exhausted slot returns a deterministic rejection. Tests verify later orders still execute. |
| Interrupted ticks | A failure after advancing the clock could leave commands at the front of the queue for a tick that had passed. | A match marks the tick incomplete until all commands and movement finish. Calls that expose or advance a partial match fail. Recovery requires restoring the last completed state. |
| Serialization | Restoration grew multiple arrays repeatedly and a failed stream could yield a partial snapshot. Extreme frame durations could overflow conversion to nanoseconds. | Reserve validated counts, throw on snapshot stream failure and check frame ranges before conversion. ReplayLab checks damaged state, timing and original checkpoint hashes. |
| File handling | An invalid second destination could truncate an existing replay. | The CLI checks paths, write access and aliasing before replacing data. A process-level test compares the recording's SHA-256 before and after failing calls. This does not provide an atomic transaction across two files. |
| Diagnostics | Error prefixes, test checks and exception expectations varied by suite. | Core reports categorized errors on stderr. Debug invariants include source locations. Shared test checks remain active in optimized builds. |
| Build | Tests reached into other modules using relative source paths. Repeated target settings made it easy for settings to drift. | Modules own their test source lists. Test objects use the public include paths. The target helpers apply C++20 and warnings without leaking warning policy to external code. |
| Measurements | One repetition was reported as consistent. Matrix validation did not check that every case came from the same binary or compare with a saved baseline. | Single runs report no comparison. The matrix checks executable identities and can test hashes, allocations and relative timing against the [M2 CSV](Benchmarks/March-20261214.csv). CTest exercises normal and deliberately regressed inputs. |

## Decisions for M3

Keep the current fixed clock, dense arrays, stable handles and single simulation thread. Movement, perception and AI can share one immutable grid state during a tick. The batch count API fits symmetric radius checks. Navigation will also need actual candidate IDs, clearance rules and deterministic ordering for decisions. Add those when the first obstacle fixture needs them.

The March benchmark expands trusted, fixed-membership orders directly over `Units`. The M1 match uses a sorted command set and can allocate per order. March's memory and timing results apply to the first path only. Measure formation membership changes, queue pressure and path invalidation explicitly during M3.

Keep the allocation probes in AceBench. Use [the matrix](March.md) before considering workers or specialized allocators. The review does not establish multiplayer determinism, thread safety, collision behavior or full-match capacity.
