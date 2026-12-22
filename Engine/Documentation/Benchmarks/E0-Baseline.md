# E0 inventory before project separation

Captured 2026-12-16 on Windows, CMake 4.1.2, Ninja, GNU 15.2.0, Ace 0.4.0. The input was the working tree after M4 including the uncommitted navigation and client work. Both Windows presets configured and built. Each passed 22/22 CTest cases.

| Original target | Public edges | Private edges or program inputs |
|---|---|---|
| Core | none | generated build identity |
| Simulation | none | Core |
| RTSSim | Simulation | none |
| RTSPresentation | RTSSim, RHI | none |
| Application | none | Core, user32 |
| RHI | none | Core, d3d11, dxgi, d3dcompiler_47 |
| SandboxRTS | RTSSim | Core |
| SandboxRTSClient | SandboxRTS | Application, RTSPresentation, RHI, ScaleScenarios, Core |
| ScaleScenarios | RTSSim (interface) | none |
| BenchScenarios | RTSSim | Core |
| AceLauncher | none | Core, SandboxRTSClient |
| AceBench | none | Core, BenchScenarios, ScaleScenarios |
| AceTests | none | Core, TestSupport, SimulationTests, RTSSimTests, BenchScenarios and client-only RHITests, SandboxRTSTests and RTSPresentationTests |

The three entry points are `Engine/Source/Programs/<target>/Private/Main.cpp`. AceTests also builds AceBench for process tests. Each module test object consumes the module and TestSupport. The launcher directly included the Sandbox client API, selected the game's descriptor, parsed its command-line modes and replayed its session. SandboxRTS parsed project settings alongside its map. The client depended on the header-only March benchmark for the camera exercise. Disabling the client still built RTSSim, ScaleScenarios and the benchmark. There was no independent game choice.

The launcher linked Core, SandboxRTSClient, SandboxRTS, Application, RTSPresentation, RHI, RTSSim and Simulation, plus the Windows libraries listed above. AceBench linked Core, BenchScenarios, RTSSim and Simulation. AceTests linked the test objects, Core, BenchScenarios, SandboxRTS, RTSPresentation, RTSSim, Simulation and RHI. Local Ninja link lines and verbose test logs are under `Engine/Saved/E0/before`.

Run `cmake --preset windows-debug`, `cmake --build --preset windows-debug`, `ctest --preset windows-debug -V` and repeat for Release. Inspect `ninja -C Engine/Intermediate/Build/windows-debug -t commands`. Both Pass exercises arrived at tick 746 and verified hash `15022356682950843289` in a new process. Both `AceBench --scenario ReplayLab --seed 42` runs matched `0c04d73c6bb4bc81`, `a27367e050c666a8`, `fc07d3d75f429d37` and `6c168c608494ca7d` at ticks 100 to 400.
