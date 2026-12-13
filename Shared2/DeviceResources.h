#pragma once
#include "DeviceResources.g.h"
#include "DeviceResourcesInterop.h"
#include <dxgi1_6.h>

namespace winrt::Shared2::implementation {

struct DeviceResources : DeviceResourcesT<DeviceResources, ::Shared2::Interop::IDeviceResourcesNative> {
    using PixelFormat = Windows::Graphics::DirectX::DirectXPixelFormat;
    using Size = Windows::Graphics::SizeInt32;
    using DeviceEvent =
        Windows::Foundation::TypedEventHandler<Shared2::DeviceResources, Windows::Foundation::IInspectable>;

    DeviceResources();
    DeviceResources(PixelFormat backBufferFormat, PixelFormat depthBufferFormat, uint32_t backBufferCount,
                    bool allowTearing);
    ~DeviceResources() noexcept;
    void Resize(Size const& size);
    Size OutputSize() const;
    bool Prepare();
    bool Present();
    void WaitForGpu();
    void RecreateDevice();

    event_token DeviceLost(DeviceEvent const& handler);
    void DeviceLost(event_token const& token) noexcept;
    event_token DeviceRestored(DeviceEvent const& handler);
    void DeviceRestored(event_token const& token) noexcept;

    HRESULT STDMETHODCALLTYPE GetDevice(ID3D12Device** device) noexcept override;
    HRESULT STDMETHODCALLTYPE GetCommandQueue(ID3D12CommandQueue** queue) noexcept override;
    HRESULT STDMETHODCALLTYPE GetSwapChain(IDXGISwapChain3** swapChain) noexcept override;
    HRESULT STDMETHODCALLTYPE GetFrame(ID3D12GraphicsCommandList** commandList,
                                       D3D12_CPU_DESCRIPTOR_HANDLE* renderTargetView) noexcept override;

  private:
    void CreateDeviceResources();
    void CreateWindowSizeDependentResources(Size const& size);
    void WaitForGpuCore();
    void CheckReady() const;
    bool RecoverDevice(hresult_error const& error);

    static constexpr UINT MAX_BACK_BUFFER_COUNT = 3;
    DXGI_FORMAT m_backBufferFormat;
    DXGI_FORMAT m_depthBufferFormat;
    UINT m_backBufferCount;
    bool m_allowTearing;
    bool m_tearingSupported{};
    Size m_outputSize{};
    com_ptr<IDXGIFactory4> m_dxgiFactory;
    com_ptr<ID3D12Device> m_d3dDevice;
    com_ptr<ID3D12CommandQueue> m_commandQueue;
    com_ptr<ID3D12GraphicsCommandList> m_commandList;
    com_ptr<ID3D12CommandAllocator> m_commandAllocators[MAX_BACK_BUFFER_COUNT];
    com_ptr<IDXGISwapChain3> m_swapChain;
    com_ptr<ID3D12Resource> m_renderTargets[MAX_BACK_BUFFER_COUNT];
    com_ptr<ID3D12Resource> m_depthStencil;
    com_ptr<ID3D12DescriptorHeap> m_rtvDescriptorHeap;
    com_ptr<ID3D12DescriptorHeap> m_dsvDescriptorHeap;
    UINT m_rtvDescriptorSize{};
    UINT m_backBufferIndex{};
    com_ptr<ID3D12Fence> m_fence;
    UINT64 m_fenceValues[MAX_BACK_BUFFER_COUNT]{};
    UINT64 m_nextFenceValue{1};
    bool m_ready{};
    bool m_frameOpen{};
    bool m_recovering{};
    event<DeviceEvent> m_deviceLost;
    event<DeviceEvent> m_deviceRestored;
};

} // namespace winrt::Shared2::implementation

namespace winrt::Shared2::factory_implementation {
struct DeviceResources : DeviceResourcesT<DeviceResources, implementation::DeviceResources> {};
} // namespace winrt::Shared2::factory_implementation
