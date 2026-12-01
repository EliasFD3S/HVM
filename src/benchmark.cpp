#include "hvm/device.h"
#include "hvm/guest_memory.h"
#include "scan_source.h"

#include <d3dcompiler.h>
#include <charconv>
#include <chrono>
#include <climits>
#include <cstddef>
#include <span>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using hvm::check;
using hvm::ComPtr;
using Clock = std::chrono::steady_clock;

struct Event {
    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    Event() {
        if (!handle) {
            check(HRESULT_FROM_WIN32(GetLastError()), "CreateEventW");
        }
    }
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;
    ~Event() { CloseHandle(handle); }
};

ComPtr<ID3D12Resource> buffer(ID3D12Device& device, UINT64 bytes, D3D12_HEAP_TYPE type,
                             D3D12_RESOURCE_STATES state,
                             D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = type;
    heap.CreationNodeMask = 1;
    heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Flags = flags;
    ComPtr<ID3D12Resource> result;
    check(device.CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                                         IID_PPV_ARGS(&result)), "CreateCommittedResource");
    return result;
}

void transition(ID3D12GraphicsCommandList& commands, ID3D12Resource& resource,
                D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {&resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    commands.ResourceBarrier(1, &barrier);
}

ComPtr<ID3DBlob> compile_shader() {
    ComPtr<ID3DBlob> shader;
    ComPtr<ID3DBlob> diagnostics;
    const HRESULT compile = D3DCompile(scan_source, sizeof(scan_source) - 1, "scan.hlsl",
                                       nullptr, nullptr, "main", "cs_5_1",
                                       D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                       &shader, &diagnostics);
    if (FAILED(compile) && diagnostics) {
        std::cerr.write(static_cast<const char*>(diagnostics->GetBufferPointer()),
                        static_cast<std::streamsize>(diagnostics->GetBufferSize()));
    }
    check(compile, "Compile scan shader");
    return shader;
}

struct Runner {
    ID3D12Device& device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> commands;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<ID3D12QueryHeap> timestamps;
    ComPtr<ID3D12Resource> timestamp_data;
    Event event;
    UINT64 fence_value{};
    UINT64 frequency{};

    explicit Runner(ID3D12Device& selected) : device(selected) {
        D3D12_COMMAND_QUEUE_DESC queue_desc{};
        queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(device.CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&queue)), "CreateCommandQueue");
        check(queue->GetTimestampFrequency(&frequency), "GetTimestampFrequency");
        if (frequency == 0) {
            throw std::runtime_error("The command queue reported a zero timestamp frequency.");
        }
        check(device.CreateCommandAllocator(queue_desc.Type, IID_PPV_ARGS(&allocator)),
              "CreateCommandAllocator");
        check(device.CreateCommandList(0, queue_desc.Type, allocator.Get(), nullptr,
                                       IID_PPV_ARGS(&commands)), "CreateCommandList");
        check(commands->Close(), "Close initial command list");
        check(device.CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "CreateFence");

        D3D12_ROOT_PARAMETER parameters[2]{};
        parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
        D3D12_ROOT_SIGNATURE_DESC root_desc{};
        root_desc.NumParameters = 2;
        root_desc.pParameters = parameters;
        ComPtr<ID3DBlob> serialized;
        check(D3D12SerializeRootSignature(&root_desc, D3D_ROOT_SIGNATURE_VERSION_1,
                                          &serialized, nullptr), "Serialize root signature");
        check(device.CreateRootSignature(0, serialized->GetBufferPointer(),
                                         serialized->GetBufferSize(), IID_PPV_ARGS(&root)),
              "CreateRootSignature");

        auto shader = compile_shader();
        D3D12_COMPUTE_PIPELINE_STATE_DESC pipeline_desc{};
        pipeline_desc.pRootSignature = root.Get();
        pipeline_desc.CS = {shader->GetBufferPointer(), shader->GetBufferSize()};
        check(device.CreateComputePipelineState(&pipeline_desc, IID_PPV_ARGS(&pipeline)),
              "CreateComputePipelineState");

        D3D12_QUERY_HEAP_DESC query_desc{};
        query_desc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        query_desc.Count = 3;
        check(device.CreateQueryHeap(&query_desc, IID_PPV_ARGS(&timestamps)), "CreateQueryHeap");
        timestamp_data = buffer(device, 3 * sizeof(UINT64), D3D12_HEAP_TYPE_READBACK,
                                D3D12_RESOURCE_STATE_COMMON);
    }

    void reset() {
        check(allocator->Reset(), "Reset command allocator");
        check(commands->Reset(allocator.Get(), pipeline.Get()), "Reset command list");
    }

    void submit_and_wait() {
        check(commands->Close(), "Close command list");
        ID3D12CommandList* lists[] = {commands.Get()};
        queue->ExecuteCommandLists(1, lists);
        check(queue->Signal(fence.Get(), ++fence_value), "Signal fence");
        check(fence->SetEventOnCompletion(fence_value, event.handle), "SetEventOnCompletion");
        const auto result = WaitForSingleObject(event.handle, INFINITE);
        if (result != WAIT_OBJECT_0) {
            throw std::runtime_error("Waiting for the benchmark fence failed.");
        }
        check(device.GetDeviceRemovedReason(), "D3D12 device status");
    }

    void timestamp(UINT index) {
        commands->EndQuery(timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, index);
    }

    double gpu_us(UINT64 ticks) const {
        return static_cast<double>(ticks) * 1e6 / static_cast<double>(frequency);
    }
};

void run_path(Runner& runner, const char* name, D3D12_HEAP_TYPE heap, bool staged,
              UINT mib, UINT iterations, UINT dispatches, std::span<std::byte> data) {
    const SIZE_T bytes = data.size_bytes();
    auto upload = buffer(runner.device, bytes, heap, D3D12_RESOURCE_STATE_GENERIC_READ);
    ComPtr<ID3D12Resource> local;
    if (staged) {
        local = buffer(runner.device, bytes, D3D12_HEAP_TYPE_DEFAULT,
                       D3D12_RESOURCE_STATE_COPY_DEST);
    }
    auto output = buffer(runner.device, bytes, D3D12_HEAP_TYPE_DEFAULT,
                         D3D12_RESOURCE_STATE_COMMON,
                         D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    auto readback = buffer(runner.device, bytes, D3D12_HEAP_TYPE_READBACK,
                           D3D12_RESOURCE_STATE_COPY_DEST);

    const D3D12_RANGE no_reads{0, 0};
    auto& commands = *runner.commands.Get();
    const auto input_address = staged ? local->GetGPUVirtualAddress() : upload->GetGPUVirtualAddress();

    constexpr UINT warmups = 3;
    for (UINT n = 0; n < iterations + warmups; ++n) {
        runner.reset();
        runner.timestamp(0);
        if (staged) {
            // Default buffers decay to COMMON between executions. The copy promotes its destination.
            commands.CopyBufferRegion(local.Get(), 0, upload.Get(), 0, bytes);
            transition(commands, *local.Get(), D3D12_RESOURCE_STATE_COPY_DEST,
                       D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        }
        runner.timestamp(1);
        commands.SetComputeRootSignature(runner.root.Get());
        commands.SetComputeRootShaderResourceView(0, input_address);
        commands.SetComputeRootUnorderedAccessView(1, output->GetGPUVirtualAddress());
        D3D12_RESOURCE_BARRIER order_writes{};
        order_writes.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        order_writes.UAV.pResource = output.Get();
        for (UINT dispatch = 0; dispatch < dispatches; ++dispatch) {
            if (dispatch > 0) {
                commands.ResourceBarrier(1, &order_writes);
            }
            commands.Dispatch(1024, mib, 1);
        }
        runner.timestamp(2);
        commands.ResolveQueryData(runner.timestamps.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 3,
                                  runner.timestamp_data.Get(), 0);

        data.front() = static_cast<std::byte>(n & 0xffu);
        data.back() = static_cast<std::byte>((n >> 8) & 0xffu);
        void* mapped{};
        check(upload->Map(0, &no_reads, &mapped), "Map upload buffer");
        const auto start = Clock::now();
        std::memcpy(mapped, data.data(), bytes);
        const auto written = Clock::now();
        const D3D12_RANGE writes{0, bytes};
        upload->Unmap(0, &writes);
        runner.submit_and_wait();
        const auto finished = Clock::now();

        if (n >= warmups) {
            const D3D12_RANGE query_range{0, 3 * sizeof(UINT64)};
            check(runner.timestamp_data->Map(0, &query_range, &mapped), "Map timestamp results");
            UINT64 ticks[3]{};
            std::memcpy(ticks, mapped, sizeof(ticks));
            runner.timestamp_data->Unmap(0, &no_reads);
            using Microseconds = std::chrono::duration<double, std::micro>;
            const auto write_us = Microseconds(written - start).count();
            const auto total_us = Microseconds(finished - start).count();
            std::cout << name << ',' << mib << ',' << n - warmups + 1 << ',' << write_us << ',';
            if (staged) {
                std::cout << runner.gpu_us(ticks[1] - ticks[0]);
            }
            std::cout << ',' << runner.gpu_us(ticks[2] - ticks[1]) << ',' << total_us << ',' << dispatches << '\n';
        }
    }

    runner.reset();
    commands.CopyBufferRegion(readback.Get(), 0, output.Get(), 0, bytes);
    runner.submit_and_wait();
    const D3D12_RANGE reads{0, bytes};
    void* mapped{};
    check(readback->Map(0, &reads, &mapped), "Map validation readback");
    const bool match = std::memcmp(data.data(), mapped, bytes) == 0;
    readback->Unmap(0, &no_reads);
    if (!match) {
        throw std::runtime_error(std::string(name) + ": GPU output did not match CPU input.");
    }
    std::cerr << name << ": final output validated\n";
}

UINT parse(std::string_view input, UINT low, UINT high) {
    UINT value{};
    const auto [end, error] = std::from_chars(input.data(), input.data() + input.size(), value);
    if (error != std::errc{} || end != input.data() + input.size() || value < low || value > high) {
        throw std::invalid_argument("Usage: hvm_bench [size MiB: 1-256] [iterations: 1-1000] [adapter index] [dispatches per write: 1-64]");
    }
    return value;
}
}

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--check-shader") {
        compile_shader();
        return 0;
    }
    if (argc > 5) {
        throw std::invalid_argument("Usage: hvm_bench [size MiB] [iterations] [adapter index] [dispatches per write]");
    }
    const UINT mib = argc > 1 ? parse(argv[1], 1, 256) : 16;
    const UINT iterations = argc > 2 ? parse(argv[2], 1, 1000) : 21;
    const UINT index = argc > 3 ? parse(argv[3], 0, UINT_MAX) : UINT_MAX;
    const UINT dispatches = argc > 4 ? parse(argv[4], 1, 64) : 1;
    const auto adapters = hvm::enumerate_adapters();
    for (const auto& adapter : adapters) {
        if (!adapter.discrete() || (argc > 3 && adapter.index != index)) {
            continue;
        }
        std::cerr << "DXGI adapter index: " << adapter.index << '\n';
        Runner runner(*adapter.device.Get());
        hvm::GuestMemory guest;
        auto data = guest.commit(0, static_cast<SIZE_T>(mib) * 1024 * 1024);
        UINT32 state = 0x92d68ca2u;
        for (std::size_t offset = 0; offset < data.size(); offset += sizeof(state)) {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            std::memcpy(data.data() + offset, &state, sizeof(state));
        }
        std::cout << "path,mib,iteration,cpu_write_us,gpu_copy_and_barrier_us,gpu_dispatch_us,write_to_fence_us,dispatches_per_write\n";
        run_path(runner, "staged", D3D12_HEAP_TYPE_UPLOAD, true, mib, iterations, dispatches, data);
        run_path(runner, "direct_system", D3D12_HEAP_TYPE_UPLOAD, false, mib, iterations, dispatches, data);
        if (adapter.gpu_upload()) {
            run_path(runner, "direct_gpu_upload", D3D12_HEAP_TYPE_GPU_UPLOAD, false,
                     mib, iterations, dispatches, data);
        } else {
            std::cerr << "direct_gpu_upload: skipped (capability "
                      << (FAILED(adapter.options16_status) ? "query unavailable" : "reported false")
                      << ")\n";
        }
        return 0;
    }
    throw std::runtime_error("No eligible discrete adapter was found. Run hvm_probe.");
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
