# Roadmap

1. **Capability and transfer baseline.** Build on Windows x64, run the probe, compare all available heap paths, and publish validated measurements for discrete NVIDIA, AMD, and Intel adapters. The implementation is present. Windows and GPU validation are pending.
2. **Configurable guest range.** CPU reservation, sparse commit and decommit, and bounds tests are implemented. GPU windows, reserved buffers, and physical tile mappings remain to be implemented.
3. **Explicit synchronization.** Add dirty range tracking, per-queue fences, staged transfers, readback, and tests for overlapping CPU/GPU use and remapping with work in flight.
4. **Residency experiments.** Compare explicit promotion, eviction, batching, and prefetch policies under controlled budgets. Extend the benchmark to random and strided access, and overlapping copy and compute. Repeated reads per upload are available in the benchmark.
