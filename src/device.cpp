#include "hvm/device.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace hvm {
void check(HRESULT result, const char* operation) {
    if (SUCCEEDED(result)) {
        return;
    }
    std::ostringstream message;
    message << operation << " failed (HRESULT 0x" << std::hex
            << static_cast<unsigned long>(result) << ')';
    throw std::runtime_error(message.str());
}

bool Adapter::discrete() const {
    return device && SUCCEEDED(architecture_status) && !architecture.UMA &&
           !(description.Flags & (DXGI_ADAPTER_FLAG_SOFTWARE | DXGI_ADAPTER_FLAG_REMOTE));
}

bool Adapter::gpu_upload() const {
    return device && SUCCEEDED(options16_status) && options16.GPUUploadHeapSupported;
}

std::vector<Adapter> enumerate_adapters() {
    ComPtr<IDXGIFactory4> factory;
    check(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)), "CreateDXGIFactory2");

    std::vector<Adapter> adapters;
    for (UINT index = 0;; ++index) {
        Adapter adapter{};
        adapter.index = index;
        const HRESULT result = factory->EnumAdapters1(index, &adapter.dxgi);
        if (result == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        check(result, "EnumAdapters1");
        check(adapter.dxgi->GetDesc1(&adapter.description), "GetDesc1");
        adapter.device_status = D3D12CreateDevice(adapter.dxgi.Get(), D3D_FEATURE_LEVEL_11_0,
                                                  IID_PPV_ARGS(&adapter.device));
        if (adapter.device) {
            adapter.architecture_status = adapter.device->CheckFeatureSupport(
                D3D12_FEATURE_ARCHITECTURE1, &adapter.architecture, sizeof(adapter.architecture));
            adapter.options_status = adapter.device->CheckFeatureSupport(
                D3D12_FEATURE_D3D12_OPTIONS, &adapter.options, sizeof(adapter.options));
            adapter.gpu_va_status = adapter.device->CheckFeatureSupport(
                D3D12_FEATURE_GPU_VIRTUAL_ADDRESS_SUPPORT, &adapter.gpu_va, sizeof(adapter.gpu_va));
            adapter.options16_status = adapter.device->CheckFeatureSupport(
                D3D12_FEATURE_D3D12_OPTIONS16, &adapter.options16, sizeof(adapter.options16));
        }
        adapters.push_back(std::move(adapter));
    }
    return adapters;
}
}
