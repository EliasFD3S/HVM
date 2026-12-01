#include "hvm/device.h"

#include <exception>
#include <iostream>

int main() try {
    for (const auto& adapter : hvm::enumerate_adapters()) {
        const auto& description = adapter.description;
        std::wcout << L"[" << adapter.index << L"] " << description.Description
                   << L" vendor=0x" << std::hex << description.VendorId
                   << L" device=0x" << description.DeviceId << std::dec
                   << L" dedicated_bytes=" << description.DedicatedVideoMemory
                   << L" shared_bytes=" << description.SharedSystemMemory << L'\n';
        if (!adapter.device) {
            std::wcout << L"  D3D12 device unavailable, HRESULT=0x" << std::hex
                       << static_cast<unsigned long>(adapter.device_status) << std::dec << L'\n';
            continue;
        }
        std::wcout << L"  nodes=" << adapter.device->GetNodeCount()
                   << L" discrete=" << adapter.discrete();
        if (SUCCEEDED(adapter.architecture_status)) {
            std::wcout << L" UMA=" << adapter.architecture.UMA
                       << L" cache_coherent_UMA=" << adapter.architecture.CacheCoherentUMA;
        } else {
            std::wcout << L" UMA=unknown";
        }
        if (SUCCEEDED(adapter.options_status)) {
            std::wcout << L" tiled_resources_tier=" << adapter.options.TiledResourcesTier;
        } else {
            std::wcout << L" tiled_resources_tier=unknown";
        }
        if (SUCCEEDED(adapter.gpu_va_status)) {
            std::wcout << L" gpu_va_bits_per_resource=" << adapter.gpu_va.MaxGPUVirtualAddressBitsPerResource
                       << L" gpu_va_bits_per_process=" << adapter.gpu_va.MaxGPUVirtualAddressBitsPerProcess;
        } else {
            std::wcout << L" gpu_va_bits=unknown";
        }
        const wchar_t* gpu_upload = FAILED(adapter.options16_status)
            ? L"unavailable" : (adapter.gpu_upload() ? L"yes" : L"no");
        std::wcout << L" GPU_upload=" << gpu_upload << L'\n';

        hvm::ComPtr<IDXGIAdapter3> budget_adapter;
        if (SUCCEEDED(adapter.dxgi.As(&budget_adapter))) {
            for (const auto segment : {DXGI_MEMORY_SEGMENT_GROUP_LOCAL,
                                       DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL}) {
                DXGI_QUERY_VIDEO_MEMORY_INFO info{};
                std::wcout << (segment == DXGI_MEMORY_SEGMENT_GROUP_LOCAL
                                  ? L"  local" : L"  nonlocal");
                if (SUCCEEDED(budget_adapter->QueryVideoMemoryInfo(0, segment, &info))) {
                    std::wcout << L" budget_bytes=" << info.Budget
                               << L" usage_bytes=" << info.CurrentUsage << L'\n';
                } else {
                    std::wcout << L" budget=unavailable\n";
                }
            }
        }
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
