// Adapted from Microsoft's DeviceResources sample, Copyright (c) Microsoft Corporation. MIT License.
#include "pch.h"

#include "DeviceResources.h"
#include "DeviceResources.g.cpp"

#include <d3dx12/d3dx12.h>
#include <format>
#include <pix3.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

namespace winrt::Shared2::implementation {

DeviceResources::DeviceResources()
    : DeviceResources(PixelFormat::B8G8R8A8UIntNormalized, PixelFormat::D24UIntNormalizedS8UInt, 2, false) {
}

DeviceResources::DeviceResources(PixelFormat backBufferFormat, PixelFormat depthBufferFormat, uint32_t backBufferCount,
                                 bool allowTearing)
    : m_backBufferFormat(static_cast<DXGI_FORMAT>(backBufferFormat)),
      m_depthBufferFormat(static_cast<DXGI_FORMAT>(depthBufferFormat)), m_backBufferCount(backBufferCount),
      m_allowTearing(allowTearing) {
    if (backBufferCount < 2 || backBufferCount > MAX_BACK_BUFFER_COUNT)
        throw hresult_invalid_argument(L"Expected two or three flip-model buffers.");
    switch (m_backBufferFormat) {
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        break;
    default:
        throw hresult_invalid_argument(L"Unsupported flip-model back buffer format.");
    }
    switch (m_depthBufferFormat) {
    case DXGI_FORMAT_UNKNOWN:
    case DXGI_FORMAT_D16_UNORM:
    case DXGI_FORMAT_D24_UNORM_S8_UINT:
    case DXGI_FORMAT_D32_FLOAT:
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
        break;
    default:
        throw hresult_invalid_argument(L"Expected a depth/stencil format or Unknown.");
    }
    CreateDeviceResources();
    m_ready = true;
}

DeviceResources::~DeviceResources() noexcept {
    if (!m_fence)
        return;
    try {
        WaitForGpuCore();
    } catch (hresult_error const& error) {
        OutputDebugStringW(error.message().c_str());
    }
}

void DeviceResources::CreateDeviceResources() {
#ifdef _DEBUG
    // Enabling the debug layer after the process has created a device invalidates that device.
    static const bool debugEnabled = [] {
        com_ptr<ID3D12Debug> debug;
        if (FAILED(D3D12GetDebugInterface(IID_PPV_ARGS(debug.put()))))
            return false;
        debug->EnableDebugLayer();
        if (auto validation = debug.try_as<ID3D12Debug1>()) {
            validation->SetEnableGPUBasedValidation(true);
            validation->SetEnableSynchronizedCommandQueueValidation(true);
        }
        return true;
    }();
#endif
    check_hresult(CreateDXGIFactory2(0, IID_PPV_ARGS(m_dxgiFactory.put())));
    auto factory = m_dxgiFactory.as<IDXGIFactory6>();
    BOOL tearing{};
    m_tearingSupported =
        m_allowTearing &&
        SUCCEEDED(factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof(tearing))) &&
        tearing;

    for (UINT index = 0;; ++index) {
        com_ptr<IDXGIAdapter1> adapter;
        const HRESULT hr = factory->EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                               IID_PPV_ARGS(adapter.put()));
        if (hr == DXGI_ERROR_NOT_FOUND)
            break;
        check_hresult(hr);
        DXGI_ADAPTER_DESC1 desc{};
        check_hresult(adapter->GetDesc1(&desc));
        if (!(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
            SUCCEEDED(D3D12CreateDevice(adapter.get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(m_d3dDevice.put()))))
            break;
    }
    if (!m_d3dDevice) {
#ifdef _DEBUG
        com_ptr<IDXGIAdapter1> warp;
        check_hresult(factory->EnumWarpAdapter(IID_PPV_ARGS(warp.put())));
        check_hresult(D3D12CreateDevice(warp.get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(m_d3dDevice.put())));
#else
        throw hresult_error(DXGI_ERROR_UNSUPPORTED, L"No Direct3D 12 adapter supports feature level 12.0.");
#endif
    }
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    check_hresult(m_d3dDevice->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(m_commandQueue.put())));

    D3D12_DESCRIPTOR_HEAP_DESC heap{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, m_backBufferCount};
    check_hresult(m_d3dDevice->CreateDescriptorHeap(&heap, IID_PPV_ARGS(m_rtvDescriptorHeap.put())));
    m_rtvDescriptorSize = m_d3dDevice->GetDescriptorHandleIncrementSize(heap.Type);
    if (m_depthBufferFormat != DXGI_FORMAT_UNKNOWN) {
        heap = {D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1};
        check_hresult(m_d3dDevice->CreateDescriptorHeap(&heap, IID_PPV_ARGS(m_dsvDescriptorHeap.put())));
    }
    for (UINT n = 0; n < m_backBufferCount; ++n)
        check_hresult(m_d3dDevice->CreateCommandAllocator(queueDesc.Type, IID_PPV_ARGS(m_commandAllocators[n].put())));
    check_hresult(m_d3dDevice->CreateCommandList(0, queueDesc.Type, m_commandAllocators[0].get(), nullptr,
                                                 IID_PPV_ARGS(m_commandList.put())));
    check_hresult(m_commandList->Close());
    check_hresult(m_d3dDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(m_fence.put())));
}

void DeviceResources::CheckReady() const {
    if (!m_ready || m_recovering)
        throw hresult_error(E_NOT_VALID_STATE, L"The graphics device is not ready.");
}

void DeviceResources::WaitForGpu() {
    CheckReady();
    if (m_frameOpen)
        throw hresult_error(E_NOT_VALID_STATE, L"Present the prepared frame before waiting for the GPU.");
    WaitForGpuCore();
}

void DeviceResources::WaitForGpuCore() {
    const auto value = m_nextFenceValue++;
    check_hresult(m_commandQueue->Signal(m_fence.get(), value));
    // A null event makes SetEventOnCompletion wait synchronously.
    check_hresult(m_fence->SetEventOnCompletion(value, nullptr));
}

DeviceResources::Size DeviceResources::OutputSize() const {
    CheckReady();
    if (!m_outputSize.Width)
        throw hresult_error(E_NOT_VALID_STATE, L"Resize must complete before using the swap chain.");
    return m_outputSize;
}

void DeviceResources::Resize(Size const& size) {
    CheckReady();
    if (size.Width <= 0 || size.Height <= 0)
        throw hresult_invalid_argument(L"Swap chain dimensions must be positive.");
    if (size.Width > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION || size.Height > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        throw hresult_invalid_argument(L"Swap chain dimensions exceed the D3D12 texture limit.");
    if (m_frameOpen)
        throw hresult_error(E_NOT_VALID_STATE, L"Cannot resize while a frame is being recorded.");
    if (size == m_outputSize)
        return;
    PIXScopedEvent(PIX_COLOR_INDEX(3), L"Shared2 resize %d x %d", size.Width, size.Height);
    m_outputSize = {};
    try {
        CreateWindowSizeDependentResources(size);
    } catch (hresult_error const& e) {
        // Recovery must reconstruct the requested size, not the previous window size.
        if (e.code() == DXGI_ERROR_DEVICE_REMOVED || e.code() == DXGI_ERROR_DEVICE_RESET)
            m_outputSize = size;
        if (!RecoverDevice(e))
            throw;
    }
}

void DeviceResources::CreateWindowSizeDependentResources(Size const& size) {
    const UINT width = size.Width, height = size.Height;
    DXGI_FORMAT format = m_backBufferFormat;
    if (format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)
        format = DXGI_FORMAT_R8G8B8A8_UNORM;
    else if (format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)
        format = DXGI_FORMAT_B8G8R8A8_UNORM;
    const UINT flags = m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    if (m_swapChain) {
        WaitForGpuCore();
        check_hresult(m_commandAllocators[m_backBufferIndex]->Reset());
        check_hresult(m_commandList->Reset(m_commandAllocators[m_backBufferIndex].get(), nullptr));
        check_hresult(m_commandList->Close());
        for (auto& target : m_renderTargets)
            target = nullptr;
        for (auto& value : m_fenceValues)
            value = 0;
        m_depthStencil = nullptr;
        check_hresult(m_swapChain->ResizeBuffers(m_backBufferCount, width, height, format, flags));
    } else {
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = width;
        desc.Height = height;
        desc.Format = format;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = m_backBufferCount;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        desc.Flags = flags;
        com_ptr<IDXGISwapChain1> chain;
        check_hresult(m_dxgiFactory->CreateSwapChainForComposition(m_commandQueue.get(), &desc, nullptr, chain.put()));
        m_swapChain = chain.as<IDXGISwapChain3>();
    }

    CD3DX12_CPU_DESCRIPTOR_HANDLE rtv(m_rtvDescriptorHeap->GetCPUDescriptorHandleForHeapStart());
    D3D12_RENDER_TARGET_VIEW_DESC view{};
    view.Format = m_backBufferFormat;
    view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    for (UINT n = 0; n < m_backBufferCount; ++n) {
        check_hresult(m_swapChain->GetBuffer(n, IID_PPV_ARGS(m_renderTargets[n].put())));
        m_d3dDevice->CreateRenderTargetView(m_renderTargets[n].get(), &view, rtv);
        rtv.Offset(1, m_rtvDescriptorSize);
    }
    m_backBufferIndex = m_swapChain->GetCurrentBackBufferIndex();
    if (m_depthBufferFormat != DXGI_FORMAT_UNKNOWN) {
        CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_DEFAULT);
        auto desc = CD3DX12_RESOURCE_DESC::Tex2D(m_depthBufferFormat, width, height, 1, 1, 1, 0,
                                                 D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        D3D12_CLEAR_VALUE clear{};
        clear.Format = m_depthBufferFormat;
        clear.DepthStencil.Depth = 1.0f;
        check_hresult(m_d3dDevice->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                           D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear,
                                                           IID_PPV_ARGS(m_depthStencil.put())));
        m_d3dDevice->CreateDepthStencilView(m_depthStencil.get(), nullptr,
                                            m_dsvDescriptorHeap->GetCPUDescriptorHandleForHeapStart());
    }
    m_outputSize = size;
}

bool DeviceResources::Prepare() {
    std::ignore = OutputSize();
    if (m_frameOpen)
        throw hresult_error(E_NOT_VALID_STATE, L"A frame is already being recorded.");
    try {
        check_hresult(m_d3dDevice->GetDeviceRemovedReason());
        if (m_fence->GetCompletedValue() < m_fenceValues[m_backBufferIndex])
            check_hresult(m_fence->SetEventOnCompletion(m_fenceValues[m_backBufferIndex], nullptr));
        auto allocator = m_commandAllocators[m_backBufferIndex].get();
        check_hresult(allocator->Reset());
        check_hresult(m_commandList->Reset(allocator, nullptr));
        PIXBeginEvent(m_commandList.get(), PIX_COLOR_INDEX(1), L"Shared2 frame (buffer %u)", m_backBufferIndex);
        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_renderTargets[m_backBufferIndex].get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        m_commandList->ResourceBarrier(1, &barrier);
        m_frameOpen = true;
        return true;
    } catch (hresult_error const& e) {
        if (!RecoverDevice(e))
            throw;
        return false;
    }
}

bool DeviceResources::Present() {
    CheckReady();
    if (!m_frameOpen)
        throw hresult_error(E_NOT_VALID_STATE, L"Prepare a frame before presenting.");
    try {
        check_hresult(m_d3dDevice->GetDeviceRemovedReason());
        PIXScopedEvent(m_commandQueue.get(), PIX_COLOR_INDEX(2), L"Shared2 present");
        D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_renderTargets[m_backBufferIndex].get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        m_commandList->ResourceBarrier(1, &barrier);
        PIXEndEvent(m_commandList.get());
        check_hresult(m_commandList->Close());
        m_frameOpen = false;
        ID3D12CommandList* lists[]{m_commandList.get()};
        m_commandQueue->ExecuteCommandLists(1, lists);
        const auto value = m_nextFenceValue++;
        check_hresult(m_commandQueue->Signal(m_fence.get(), value));
        m_fenceValues[m_backBufferIndex] = value;
        check_hresult(
            m_swapChain->Present(m_tearingSupported ? 0 : 1, m_tearingSupported ? DXGI_PRESENT_ALLOW_TEARING : 0));
        m_backBufferIndex = m_swapChain->GetCurrentBackBufferIndex();
        return true;
    } catch (hresult_error const& e) {
        m_frameOpen = false;
        if (!RecoverDevice(e))
            throw;
        return false;
    }
}

bool DeviceResources::RecoverDevice(hresult_error const& error) {
    if (error.code() != DXGI_ERROR_DEVICE_REMOVED && error.code() != DXGI_ERROR_DEVICE_RESET)
        return false;
    PIXSetMarker(PIX_COLOR(255, 0, 0), L"Shared2 device lost 0x%08X", static_cast<uint32_t>(error.code()));
    OutputDebugStringW(std::format(L"DeviceResources: device lost HRESULT 0x{:08X}, removed reason 0x{:08X}\n",
                                   static_cast<uint32_t>(error.code()),
                                   static_cast<uint32_t>(m_d3dDevice->GetDeviceRemovedReason()))
                           .c_str());
    RecreateDevice();
    return true;
}

void DeviceResources::RecreateDevice() {
    if (m_recovering)
        throw hresult_error(E_NOT_VALID_STATE, L"Device recovery is already in progress.");
    if (m_frameOpen)
        throw hresult_error(E_NOT_VALID_STATE, L"Cannot recreate the device while a frame is being recorded.");
    PIXScopedEvent(PIX_COLOR_INDEX(4), L"Shared2 recreate device");
    if (m_d3dDevice && m_commandQueue && m_fence && SUCCEEDED(m_d3dDevice->GetDeviceRemovedReason()))
        WaitForGpuCore();
    const auto size = m_outputSize;
    m_ready = false;
    m_frameOpen = false;
    m_outputSize = {};
    m_recovering = true;
    try {
        m_deviceLost(*this, nullptr);
        for (UINT n = 0; n < m_backBufferCount; ++n) {
            m_renderTargets[n] = nullptr;
            m_commandAllocators[n] = nullptr;
            m_fenceValues[n] = 0;
        }
        m_depthStencil = nullptr;
        m_swapChain = nullptr;
        m_commandList = nullptr;
        m_commandQueue = nullptr;
        m_rtvDescriptorHeap = nullptr;
        m_dsvDescriptorHeap = nullptr;
        m_fence = nullptr;
        m_d3dDevice = nullptr;
        m_dxgiFactory = nullptr;
        m_backBufferIndex = 0;
        m_nextFenceValue = 1;
        CreateDeviceResources();
        if (size.Width > 0 && size.Height > 0)
            CreateWindowSizeDependentResources(size);
        m_ready = true;
        m_deviceRestored(*this, nullptr);
        m_recovering = false;
    } catch (...) {
        m_ready = false;
        m_frameOpen = false;
        m_recovering = false;
        throw;
    }
}

event_token DeviceResources::DeviceLost(DeviceEvent const& handler) {
    return m_deviceLost.add(handler);
}
void DeviceResources::DeviceLost(event_token const& token) noexcept {
    m_deviceLost.remove(token);
}
event_token DeviceResources::DeviceRestored(DeviceEvent const& handler) {
    return m_deviceRestored.add(handler);
}
void DeviceResources::DeviceRestored(event_token const& token) noexcept {
    m_deviceRestored.remove(token);
}

HRESULT STDMETHODCALLTYPE DeviceResources::GetDevice(ID3D12Device** device) noexcept {
    if (!device)
        return E_POINTER;
    *device = nullptr;
    if (!m_ready)
        return E_NOT_VALID_STATE;
    m_d3dDevice.copy_to(device);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE DeviceResources::GetCommandQueue(ID3D12CommandQueue** queue) noexcept {
    if (!queue)
        return E_POINTER;
    *queue = nullptr;
    if (!m_ready)
        return E_NOT_VALID_STATE;
    m_commandQueue.copy_to(queue);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE DeviceResources::GetSwapChain(IDXGISwapChain3** swapChain) noexcept {
    if (!swapChain)
        return E_POINTER;
    *swapChain = nullptr;
    if (!m_ready || !m_outputSize.Width)
        return E_NOT_VALID_STATE;
    m_swapChain.copy_to(swapChain);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE DeviceResources::GetFrame(ID3D12GraphicsCommandList** commandList,
                                                    D3D12_CPU_DESCRIPTOR_HANDLE* renderTargetView) noexcept {
    if (commandList)
        *commandList = nullptr;
    if (renderTargetView)
        *renderTargetView = {};
    if (!commandList || !renderTargetView)
        return E_POINTER;
    if (!m_ready || !m_frameOpen)
        return E_NOT_VALID_STATE;
    m_commandList.copy_to(commandList);
    renderTargetView->ptr = m_rtvDescriptorHeap->GetCPUDescriptorHandleForHeapStart().ptr +
                            static_cast<SIZE_T>(m_backBufferIndex) * m_rtvDescriptorSize;
    return S_OK;
}

} // namespace winrt::Shared2::implementation
