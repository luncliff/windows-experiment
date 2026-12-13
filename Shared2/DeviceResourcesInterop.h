#pragma once
#include <d3d12.h>
#include <dxgi1_4.h>

namespace Shared2::Interop {

// Native-only access on the MIDL-activated object; callers receive owning COM references.
MIDL_INTERFACE("298AA0B6-5B4D-47A1-8C5D-C7D3E22CD52B")
IDeviceResourcesNative : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetDevice(ID3D12Device * *device) noexcept = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCommandQueue(ID3D12CommandQueue * *queue) noexcept = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSwapChain(IDXGISwapChain3 * *swapChain) noexcept = 0;
    virtual HRESULT STDMETHODCALLTYPE GetFrame(ID3D12GraphicsCommandList * *commandList,
                                               D3D12_CPU_DESCRIPTOR_HANDLE * renderTargetView) noexcept = 0;
};

} // namespace Shared2::Interop
