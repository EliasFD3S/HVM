#pragma once

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <vector>

#if !defined(_M_X64)
#error HVM requires an x64 Windows target.
#endif

namespace hvm {
using Microsoft::WRL::ComPtr;

void check(HRESULT result, const char* operation);

struct Adapter {
    UINT index{};
    DXGI_ADAPTER_DESC1 description{};
    ComPtr<IDXGIAdapter1> dxgi;
    ComPtr<ID3D12Device> device;
    HRESULT device_status{};
    D3D12_FEATURE_DATA_ARCHITECTURE1 architecture{};
    HRESULT architecture_status{};
    D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
    HRESULT options_status{};
    D3D12_FEATURE_DATA_GPU_VIRTUAL_ADDRESS_SUPPORT gpu_va{};
    HRESULT gpu_va_status{};
    D3D12_FEATURE_DATA_D3D12_OPTIONS16 options16{};
    HRESULT options16_status{};

    bool discrete() const;
    bool gpu_upload() const;
};

std::vector<Adapter> enumerate_adapters();
}
