# Windows benchmark reference PC

Hardware inventory for the [scale tests](../ScaleTests.md), recorded on 2026-12-13 during M0 and rechecked for the [M2 baseline](March-20261214.md), [M2.5 review](March-20261215.md) and [M3 navigation trials](Navigation-20261216.md). The CPU, installed RAM, Windows version, GPU drivers and power plan matched throughout.

| Component | Baseline |
|---|---|
| CPU | Intel Core i9-10900K, 10 physical cores, 20 logical processors |
| Installed memory | 32 GiB (2 × 16 GiB) |
| Target rendering GPU | NVIDIA GeForce RTX 3080, 10 GiB dedicated VRAM, NVIDIA driver 621.14 |
| Integrated GPU | Intel UHD Graphics 630, Windows driver 31.0.101.2140 |
| Operating system | Windows 10 Home 22H2, 64-bit, build 19045.6466 |
| Windows power plan | Balanced |

Windows reported a 1920 × 1080 display at 60 Hz on the Intel adapter during the inventory. For graphics runs, log the adapter that actually creates the rendering device. Compare RTX 3080 results separately from Intel results. The headless March workload needs neither GPU.

For each report, include the compiler version, build ID, worker count, power plan and any changes from this baseline. Recheck hardware with Windows CIM, the OS revision with Windows CurrentVersion, the power plan with `powercfg /GETACTIVESCHEME` and dedicated GPU memory with `nvidia-smi --query-gpu=name,driver_version,memory.total --format=csv`.
