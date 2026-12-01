# Research notes and benchmark method

## Prior work

- [shadPS4 address-space implementation](https://github.com/shadps4-emu/shadPS4/blob/main/src/core/address_space.cpp) and [guest memory manager](https://github.com/shadps4-emu/shadPS4/blob/main/src/core/memory.cpp) reserve address regions and maintain guest mapping metadata. HVM can use the same general separation of guest range management and graphics backing across a different graphics API.
- [Xenia D3D12 command processor](https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/d3d12/d3d12_command_processor.cc) and [Xenia Canary D3D12 shared memory](https://github.com/xenia-canary/xenia-canary/blob/canary_experimental/src/xenia/gpu/d3d12/d3d12_shared_memory.cc) illustrate explicit D3D12 guest shared-memory binding and tile allocation. HVM should measure sparse backing and dirty-range updates with its own implementation.
- [NVIDIA UVM migration implementation](https://github.com/NVIDIA/open-gpu-kernel-modules/blob/main/kernel-open/nvidia-uvm/uvm_migrate.c) and [Linux HMM](https://docs.kernel.org/mm/hmm.html) show how privileged drivers and OS memory managers coordinate device mappings and migration. Those mechanisms motivate explicit ownership and transfer state in HVM.
- [UVMBench](https://arxiv.org/abs/2007.09822) motivates adding diverse access patterns and measuring oversubscription. This baseline measures sequential, full-buffer reads and varies how many dispatches reuse a single upload.

## D3D12 capabilities and hypotheses

The probe queries Tiled Resources Tier, GPU VA width per resource, UMA, GPU upload heap availability, and node-zero DXGI budgets. Capacity estimates and adapter properties do not establish which allocation sizes will succeed. OPTIONS16 is the API gate for GPU upload heaps. A negative result does not diagnose firmware, OS, or driver settings. See [Microsoft's GPU upload heap guidance](https://devblogs.microsoft.com/directx/preview-agility-sdk-1-710-0/) and [resource-state promotion and decay](https://learn.microsoft.com/en-us/windows/win32/direct3d12/using-resource-barriers-to-synchronize-resource-states-in-direct3d-12).

Test whether avoiding the explicit copy improves write-to-fence latency for one-pass workloads. Compare how placement affects CPU writes and GPU dispatches independently. Results depend on GPU, topology, driver, budget pressure, and cache behavior. Repeat with 1, 4, and 16 dispatches per write to measure when reusing local data can amortize the staged copy. Compare like-for-like runs with the same dispatch count and size.

## Reproduction

Run Release on an idle system. Record the probe output, OS and driver versions, Windows SDK, adapter index, and known Resizable BAR configuration. For each configuration, run at sizes such as 1, 16, 64, and 256 MiB with at least 21 measured iterations. Save stdout CSV, stderr, and the exit code. Compare medians and tail latencies across repeated process runs. The benchmark uses a fixed path order and three warm-ups per path, so thermal and cache effects can still bias comparisons. The optional GPU upload path is skipped when the capability is unavailable or false.

Each path uses the same compute kernel, which reads the full input and writes it to a local UAV. GPU dispatch time is the total for all dispatches in an iteration and includes output stores, barriers between UAV writes, and GPU scheduling effects. Staged GPU copy time includes the copy-to-shader barrier. CPU write time measures memcpy. Write-to-fence time includes memcpy, unmapping, submission, timestamp resolution, and the fence wait. Allocation, command recording before memcpy, and final output verification are outside that metric. The final dispatch output is read back and checked byte for byte, including input markers updated each iteration. Treat a failed run and its partial CSV as invalid.
