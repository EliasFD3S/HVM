# HVM — Heterogeneous Virtual Memory

HVM is an experimental C++20 and Direct3D 12 memory runtime for Windows x64 discrete GPUs. The long-term goal is a configurable guest memory range, initially 16 GiB, with explicit CPU and GPU backing and synchronization.

## Build and run

Use an x64 Visual Studio developer shell with MSVC, CMake 3.24 or newer, and Windows SDK 10.0.26100.0 or newer. Use Windows 11 24H2 or newer and a current GPU driver to exercise GPU upload heaps. The baseline uses the system D3D12 runtime.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\hvm_probe.exe
.\build\Release\hvm_bench.exe 16 21 0
```

The benchmark takes size in MiB, measured iterations, and the DXGI adapter index reported by the probe. An optional fourth argument sets dispatches per write (1–64). It compares a staged upload to a default buffer, compute reads from a system-memory upload buffer, and compute reads from a GPU upload buffer where supported. See [the methodology](docs/research.md) for timings and validation.

CPU mappings, guest offsets, and GPU virtual addresses belong to distinct address domains. The runtime includes a sparse CPU guest range through `hvm::GuestMemory`. The benchmark sources its data from that range and uses separate committed GPU buffers. See [architecture](docs/architecture.md) and [roadmap](docs/roadmap.md) for the planned guest memory model.

The Windows x64 GitHub Actions job builds Release and runs the guest memory and shader compilation checks without creating a GPU device. Run the benchmark separately on a supported discrete GPU.
