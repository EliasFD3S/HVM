# Architecture

The first milestone is a small D3D12 adapter library, a probe, and a synchronous benchmark using committed buffers. The benchmark binds each input and output through GPU virtual addresses. CPU writes use a pointer returned by Map. The CPU waits for a queue fence before reusing command storage or writing the input again. Heap-specific rules govern resource states. The staged path inserts a copy-destination to shader-resource transition before the GPU consumes the copied bytes.

## Planned guest memory model

A guest physical address is a 64-bit byte offset into a configurable range with a 16 GiB initial target. CPU backing can reserve a separate Windows virtual range and commit system pages as needed. On supported adapters, investigate reserving GPU buffer VA and mapping physical tiles explicitly. Test the maximum usable reserved buffer and shader addressing limits independently. A raw shader buffer uses 32-bit byte offsets, so the 16 GiB target needs windows or multiple bindings. Bind a window at dispatch or command boundaries when the guest workload can identify the range in advance.

Track committed CPU ranges, GPU tile mappings, and current data ownership separately. A CPU write marks the corresponding range dirty. A GPU write records its producing queue and fence. An explicit transfer publishes the new backing or ownership only after the required copy and mapping operations complete. Unmapping, eviction, and resource reuse wait for every consuming queue. Validate ranges with checked arithmetic before submitting work.

Track local and nonlocal DXGI budgets and treat them as dynamic snapshots. Candidate policies include keeping sequential one-pass ranges in host-visible memory and staging repeatedly read ranges in local memory. Queue render/compute/copy dependencies and GPU mapping updates must be explicit. GPU upload buffers are an optional CPU-write/GPU-read path and use finite local budget on supported discrete adapters.

There is no public D3D12 contract for HVM to intercept arbitrary GPU faults and resume guest instructions after migration. Stable guest offsets, explicit mappings, and ordered transfers are the intended application contract. CPU and GPU pointers may have different values and neither is serialized.
