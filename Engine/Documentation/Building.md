# Building Ace Engine on Windows

[Overview](../../README.md) · [Roadmap](Roadmap.md) · [Module layout](Architecture.md) · [Engineering standards](EngineeringStandards.md)

Use CMake 4.1 or later with its matching CTest, Ninja and a C++20 compiler. The tested toolchain is 64-bit MinGW GCC 15.2.0 bundled with CLion. There are no third-party downloads, graphics SDKs or commercial assets required for M0.

## CLion

1. Open the repository root containing `CMakeLists.txt`. Select the bundled MinGW toolchain with Ninja.
2. In **Settings → Build, Execution, Deployment → CMake**, enable the `windows-debug` and `windows-release` preset profiles. Reload the CMake project. An existing IDE Debug profile also works and uses its own build directory.
3. Build and run **AceBench**. Expect the engine version, configuration, compiler and usage. Add `--scenario ReplayLab --seed 42` to its program arguments for the [M1 exercise](ReplayLab.md). Run **All CTest** for the complete suite, including tests that launch separate processes.

Keep custom paths in local toolchain settings, the shell environment or an ignored `CMakeUserPresets.json`. If switching compilers, reconfigure with a fresh cache.

## PowerShell

Run from the root of the checkout. If CMake and Ninja are already on PATH and only the compiler is missing, pass the location of the directory containing `g++.exe` to the clean check. Replace the example CLion location with your installation.

```powershell
cmake "-DMINGW_BIN=C:/path/to/CLion/bin/mingw/bin" -P Engine/Build/CheckBuild.cmake
```

For regular development, put the tools on PATH in the current PowerShell session. Skip the first two lines if they are already available.

```powershell
$clion = 'C:\path\to\CLion'
$env:Path = "$clion\bin\mingw\bin;$clion\bin\cmake\win\x64\bin;$clion\bin\ninja\win\x64;$env:Path"
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
& .\Engine\Binaries\Windows\windows-debug\AceBench.exe
```

Substitute `windows-release` for `windows-debug` throughout for an optimized build. Presets keep object files and CMake caches under `Engine/Intermediate/Build/<preset>/` and executables under `Engine/Binaries/Windows/<preset>/`. The build copies MinGW runtime DLLs alongside the programs. Keep them together when running outside the IDE.

## Check both configurations

```powershell
cmake -P Engine/Build/CheckBuild.cmake
```

The [check script](../Build/CheckBuild.cmake) refreshes both preset caches, cleans the build targets before rebuilding, runs CTest with missing tests treated as an error and launches AceBench directly. It stops on the first failed command. Close running copies of these executables before rebuilding.

## Review a module change

The [target helpers](../Build/AceTargets.cmake) set warnings locally for engine code. Pass `-DCMAKE_COMPILE_WARNING_AS_ERROR=ON` at configure time to make warnings fail that build. Check the standalone programs in a separate build directory after changing test dependencies.

```powershell
cmake -S . -B Engine/Intermediate/Build/no-tests -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build Engine/Intermediate/Build/no-tests
```

The [March comparison](March.md) takes longer than the ordinary test suite. CTest exercises the comparison logic with synthetic regressions and short workloads. Run the full matrix separately for performance-sensitive changes.

## M0 verification

On the [reference PC](Benchmarks/ReferencePC.md), the terminal check used CMake 4.1.2 and Ninja. Both configurations passed `Core.BuildIdentifier` and `AceBench.Startup`. AceBench and AceTests also exited successfully from the CLion Debug profile with CMake 4.3.1. Both preset builds passed CTest with the MinGW compiler directory absent from PATH.

```text
AceBench | Ace Engine 0.1.0 | Debug | GNU 15.2.0
AceBench | Ace Engine 0.1.0 | Release | GNU 15.2.0
```

This identifier describes a configuration. Record the source revision separately when comparing benchmarks. For current performance checks, use [March](March.md).
