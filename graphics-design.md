# DeviceResources: Shared2 resources, App1 rendering

## Contract and ownership

[Shared2.DeviceResources](./Shared2/DeviceResources.idl) is a MIDL 3.0 runtime class implemented with C++/WinRT. App1 and the native tests activate the same DLL through the generated projection. Project references provide `Shared2.winmd`; generated package manifests register the runtime class under `Shared2.dll`. There is no custom class factory or machine-wide COM registration.

Shared2 owns the D3D12 device, queue, composition swap chain, allocators, command list, targets, descriptors and fences. It does not depend on WinUI or retain any XAML object. [TestPage1](./App1/TestPage1.xaml.cpp) owns the panel, event handlers, attachment and example clear commands.

MIDL defines the lifecycle and notifications. The small [native interop interface](./Shared2/DeviceResourcesInterop.h) exposes device, queue, swap chain and prepared frame access on that same runtime object. This is deliberately C++-only: `winrt::com_ptr<T>` is a C++ ownership type, not a MIDL parameter type. It cannot replace native COM ABI signatures. Consumers query with `.as<IDeviceResourcesNative>()` and receive the returned COM references directly into `com_ptr::put()`. They never include Shared2's implementation header, encode pointers as integers, or wrap native objects in fake `IInspectable` values. [Microsoft's MIDL/native interop guidance](https://learn.microsoft.com/en-us/uwp/midl-3/intro#use-cases-for-midl-30)

The default configuration is two BGRA8 buffers, D24/S8 depth, feature level 12.0 and vsync. The configurable constructor supports two or three buffers, supported flip-model formats, an optional depth format, and a tearing preference. Invalid dimensions/formats are rejected before invalid native calls. Debug builds enable the optional D3D12 debug layer once and can fall back to WARP; Release reports an unsupported adapter instead of silently using software.

## Frame sequence

All access is serialized by the caller; App1 uses its UI thread. The object is not a concurrent renderer.

```cpp
winrt::Shared2::DeviceResources resources;
auto native = resources.as<::Shared2::Interop::IDeviceResourcesNative>();
resources.Resize({640, 480});

if (resources.Prepare()) {
    {
        winrt::com_ptr<ID3D12GraphicsCommandList> commands;
        D3D12_CPU_DESCRIPTOR_HANDLE target{};
        winrt::check_hresult(native->GetFrame(commands.put(), &target));
        const float color[]{0, 0.2f, 0.4f, 1};
        commands->ClearRenderTargetView(target, color, 0, nullptr);
    }
    // False means device recovery completed, but this frame was not presented.
    bool presented = resources.Present();
}
resources.WaitForGpu();
```

`Prepare` waits for the selected allocator's fence before resetting it and transitions its back buffer to render-target state. App1 records commands; Shared2 closes/submits the list, signals its fence and presents. `Prepare` returns false after device recovery without leaving a frame open. `Present` returns false when device removal prevented presentation.

Do not resize, wait or explicitly recreate during an open frame. Do not retain frame pointers/descriptor handles across resize or device recreation. Release client back-buffer references before resize; keeping one makes DXGI reject ResizeBuffers, and that error is propagated. Shared2 waits for pending GPU work, clears recorded commands and releases its buffer references before resizing. A failed resize invalidates OutputSize/frame access until a later successful resize.

Queue access supports client uploads/copies; it does not transfer synchronization ownership. Serialize those submissions with frame/lifecycle calls and call `WaitForGpu` before releasing resources they reference. Explicit waits propagate failures. Destruction is noexcept and reports unavoidable cleanup failures to the debugger.

## XAML integration and cleanup

[TestPage1.xaml](./App1/TestPage1.xaml) binds named Loaded, Unloaded, SizeChanged and CompositionScaleChanged handlers. App1 converts the panel's logical dimensions to positive physical pixel dimensions using CompositionScaleX/Y, then applies the inverse scale with `IDXGISwapChain2::SetMatrixTransform`. A zero layout size pauses the timer rather than creating a zero-sized swap chain.

App1 alone queries `ISwapChainPanelNative` and attaches/detaches the chain. It creates graphics resources when the active page loads, renders a clear-color frame, and uses the existing timer to demonstrate further frames. No render thread or shader pipeline is needed for this example.

Navigation away/unload stops rendering first, revokes device-event subscriptions, detaches the chain, releases native references and explicitly waits before releasing DeviceResources. Cleanup is idempotent. Weak event delegates avoid retaining a page through a timer or device notification.

Graphics errors stop rendering, go through App1's logger, and appear separately in `GraphicsStatusText`, leaving the existing ViewModel/button behavior usable. Successful presentation shows a frame count and physical buffer size for the integration test.

## Device removal

DEVICE_REMOVED/DEVICE_RESET from prepare, resize or presentation triggers one reconstruction attempt. Shared2 logs the failing HRESULT and device-removed reason, raises DeviceLost before release, rebuilds device/size-dependent resources, then raises DeviceRestored. App1 detaches/releases its old native references on loss and reacquires/attaches the new chain on restoration. It does not record into an old frame after recovery.

`RecreateDevice` exposes the same reconstruction path for explicit client recovery. Failed Shared2 reconstruction remains not-ready and propagates its exception; it does not loop or pretend rendering succeeded.

C++/WinRT's `winrt::event` does not propagate subscriber exceptions back to the event source. Therefore App1 catches attachment/client-restoration failures inside its notification handlers, reports them visibly, and leaves rendering stopped. Notifications are not a transactional callback contract; subscribers must release old native resources on DeviceLost and handle their own failures.

Native tests cover GPU readback of the clear color, multiple frame buffers, resize ordering/failure, repeated explicit recreation, and runtime device removal with `ID3D12Device5::RemoveDevice` during prepare/present/resize. UI tests cover actual frame status, resize and navigation return. Programmatic removal is not a physical GPU unplug/TDR or a multi-monitor DPI-change test.

## Microsoft sample references

Adapted patterns use `winrt::com_ptr` and `winrt::check_hresult` instead of sample WRL/ThrowIfFailed idioms; relevant Microsoft MIT attribution is retained in the implementation.

- [DirectML DeviceResources](https://github.com/microsoft/DirectML/blob/master/Samples/DirectMLSuperResolution/DeviceResources.cpp): device/size resource separation, GPU waits, device-loss notification and recreation.
- [directx-vs-templates C++/WinRT DeviceResources](https://github.com/walbourn/directx-vs-templates/blob/main/d3d12game_uwp_cppwinrt_dr/DeviceResources.cpp): the same DeviceResources shape written with C++/WinRT `com_ptr`, maintained by the DirectX team's Chuck Walbourn.
- [media-foundation XamlSwapchainSample](https://github.com/microsoft/media-foundation/tree/master/samples/XamlSwapchainSample): app-side `ISwapChainPanelNative` attachment of a composition swap chain.
- [D3D12HelloTriangle](https://github.com/microsoft/DirectX-Graphics-Samples/blob/master/Samples/Desktop/D3D12HelloWorld/src/HelloTriangle/D3D12HelloTriangle.cpp): native command recording and ClearRenderTargetView; the example here needs no triangle assets.
- [D3D12HelloFrameBuffering](https://github.com/microsoft/DirectX-Graphics-Samples/blob/master/Samples/Desktop/D3D12HelloWorld/src/HelloFrameBuffering/D3D12HelloFrameBuffering.cpp): per-frame allocators and fences.
- [Author APIs with C++/WinRT](https://learn.microsoft.com/en-us/windows/apps/develop/cpp-winrt/author-apis): runtime classes and generated activation.
- [WinUI 3 SetSwapChain](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/win32/microsoft.ui.xaml.media.dxinterop/nf-microsoft-ui-xaml-media-dxinterop-iswapchainpanelnative-setswapchain): the native panel attachment boundary.
- [CompositionScaleChanged](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.controls.swapchainpanel.compositionscalechanged): inverse composition scaling.
- [ID3D12Device5::RemoveDevice](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device5-removedevice): deterministic runtime-removal test, not a test-only API in Shared2.

## Not Vulkan image sharing

Attaching a chain tells XAML where to present. [Issue #4](https://github.com/luncliff/windows-experiment/issues/4) concerns Vulkan accessing image contents. The issue's [DXGI shared-handle API](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgiresource1-createsharedhandle) exports an NT handle for a resource created for sharing. Its [DxgiWsi.h example](https://github.com/krOoze/Hello_Triangle/blob/dxgi_interop/src/WSI/DxgiWsi.h) instead uses [D3D12 CreateSharedHandle](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-createsharedhandle) and [Vulkan memory import](https://docs.vulkan.org/refpages/latest/refpages/source/VkImportMemoryWin32HandleInfoKHR.html). Import support, handle lifetime and cross-API synchronization remain outside this example.
