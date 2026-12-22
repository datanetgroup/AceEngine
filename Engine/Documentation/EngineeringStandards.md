# Ace engineering standards

[Architecture](Architecture.md) · [Building](Building.md) · [Scale checks](March.md)

Use these conventions for new code. Keep nearby code consistent when editing existing modules. Limit unrelated formatting changes to separate commits.

## Code and file names

| Item | Convention | Example |
|---|---|---|
| C++ namespace | `Ace` and a short domain | `Ace::Sim`, `Ace::RTS` |
| Type, enum value, constant | PascalCase | `SpatialGrid`, `Action::Stop`, `MapLimit` |
| Function | PascalCase, verb first for operations | `CountAllNearby`, `WriteSnapshot` |
| Variable, member, parameter | lowerCamelCase | `spawnSpread`, `firstTick` |
| Macro | Uppercase with an Ace prefix | `ACE_ASSERT` |
| C++ file | Match the primary type or purpose | `SpatialGrid.h`, `SpatialGrid.cpp` |
| CMake target | Build as `Ace<Name>`, consume as `Ace::<Name>` | `AceSimulation`, `Ace::Simulation` |

Use C++20 with extensions disabled, four spaces, braces on their own lines and one statement per line. Use the project's [.editorconfig](../../.editorconfig). Document ownership, invariants, units and rounding where a caller could otherwise guess wrong. Put measurement units in names when they are not obvious from the type.

## Adding a module

1. Pick a location from the [dependency table](Architecture.md). Place reusable mechanics in runtime or a runtime plugin, scenario generation in AceBench and game-specific rules in the game. Keep timing, presentation and editor code outside simulation.
2. Give the module its own directory, a `<Name>.acemodule`, `Public/<ModuleName>/`, `Private/` and optional `Tests/`. Use the [project and module schema](Projects.md). Declare every source once. Both [AceBuild](AceBuild.md) and the CMake compatibility path use these rules.

```json
{
    "schema": 1,
    "name": "Navigation",
    "role": "Runtime",
    "targets": ["Client", "Headless"],
    "public": ["Simulation"],
    "private": ["Core"],
    "system": [],
    "sources": ["Public/Navigation/Grid.h", "Private/Grid.cpp"],
    "tests": ["Tests/GridTests.cpp"],
    "suites": ["Navigation.Grid=RunGridTests"]
}
```

3. Use `public` only for dependencies visible through headers. Prefer `private` for implementation details. Include public headers as `<Navigation/Grid.h>`, private headers with quotes and each required standard header directly. Use `#pragma once`. Avoid global using directives in headers.
4. Test sources compile as separate consumers of the exported API. Each suite names a global `void` entry with no arguments. The runner and CTest receive the generated list. Keep benchmark allocation overrides private to AceBench. Use `Tests/Checks.cmake` under a game or program for process checks.

## State and memory

- Give storage one owner. Prefer values and containers with automatic lifetime. Use a reference for a required borrowed object and a span for a borrowed range. Document when each view expires. Use owning snapshots for data that must outlive a simulation step.
- Store entity IDs with generations. Look up a fresh dense index after structural changes. Spawn, removal or replacement can invalidate spans, and swap removal can change a survivor's row. Never persist an address or dense index as identity.
- Allocate and size reusable buffers before timed work. Keep fields touched together in consecutive rows. Measure setup bytes and tick allocations separately. Add an allocation or a copy to a hot path only with an explicit reason and a comparison.
- Advance gameplay in integer ticks. Use integer centimeters on the XZ plane and checked intermediate arithmetic. Keep order keys and iteration order deterministic. Random streams belong to the system or player that consumes them. Their state, pending orders and allocation order belong in saves.
- Bind new navigation work to a deterministic item budget. Use explicit ID tie breaks. Keep route versions and pending work in canonical state if they can affect the next tick. Do not use elapsed CPU time to decide simulation outcomes.

## Failures and diagnostics

- Reject bad requests before changing state. Keep valid but stale or unauthorized orders as per-command rejections. For malformed files and incompatible settings, throw a descriptive exception that includes the failing field or path. Return a nonzero process status on failure.
- A partially applied tick cannot be replayed safely. Discard its match and restore the last completed snapshot. Release any borrowed views before starting the next tick.
- Use `ACE_ASSERT` from `<Core/Diagnostics.h>` for internal invariants. It prints the expression and source location and aborts in Debug. Release omits evaluation. Keep side effects and input validation outside assertions.
- Log once at the handling boundary with `Ace::Log(level, category, message)`. Use a stable category, such as a tool or suite name. Keep machine-readable stdout clean. Aggregate counters in loops and write diagnostics after measurement.

## Verification and documentation

Use `<TestSupport/Checks.h>` for always-on checks and typed exception expectations. For a bug fix, include a case that would have failed before the change. Check edge conditions, stale handles, malformed input, repeatability and restoration when relevant. Compare optimized routines against a straightforward reference on small inputs.

Run [Debug and Release checks](Building.md) and build with `BUILD_TESTING=OFF` after changing dependencies. For measured paths, use [March](March.md) on the same hardware, compiler and power plan. Keep the original baseline. Explain changes to expected state hashes before updating fixtures. Separate diagnosis from claims about gameplay capacity.

Update the roadmap after the exit checks pass. Document new commands, file versions, compatibility and known limitations with the feature. Version small reports and shareable fixtures. Keep per-tick logs, generated files, private assets and user toolchain paths out of Git.
