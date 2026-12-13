#include "pch.h"

#include "TestPage1.xaml.h"
#if __has_include("TestPage1.g.cpp")
#include "TestPage1.g.cpp"
#endif
#include <cmath>
#include <limits>
#include <pix3.h>
#include <spdlog/spdlog.h>

namespace winrt::App1::implementation {

TestPage1::TestPage1() noexcept(false) {
    timer0.Interval(TimeSpan{std::chrono::seconds{1}}); // 1 second interval
    timer0.Tick({get_weak(), &TestPage1::on_timer_tick});
}

Shared1::BasicViewModel TestPage1::ViewModel() noexcept {
    return viewmodel0;
}

void TestPage1::report_graphics_error(hresult_error const& error, wchar_t const* operation) {
    timer0.Stop();
    graphicsFailed = true;
    auto message = std::format(L"Graphics error in {}: 0x{:08X} {}", operation, static_cast<uint32_t>(error.code()),
                               static_cast<std::wstring_view>(error.message()));
    spdlog::error("{}", winrt::to_string(message));
    GraphicsStatusText().Text(message);
}

void TestPage1::start_graphics() {
    if (!active || resources || graphicsFailed)
        return;
    PIXSetMarker(PIX_COLOR_INDEX(8), L"App1 start graphics");
    try {
        resources = Shared2::DeviceResources{};
        native = resources.as<::Shared2::Interop::IDeviceResourcesNative>();
        bridge = SwapChainPanel0().as<ISwapChainPanelNative>();
        deviceLostRevoker = resources.DeviceLost(auto_revoke, {get_weak(), &TestPage1::on_device_lost});
        deviceRestoredRevoker = resources.DeviceRestored(auto_revoke, {get_weak(), &TestPage1::on_device_restored});
        frameCount = 0;
        resize_panel();
    } catch (hresult_error const& error) {
        report_graphics_error(error, L"initialization");
    }
}

void TestPage1::stop_graphics() {
    PIXSetMarker(PIX_COLOR_INDEX(8), L"App1 stop graphics");
    timer0.Stop();
    deviceLostRevoker.revoke();
    deviceRestoredRevoker.revoke();
    native = nullptr;
    auto previous = std::exchange(resources, nullptr);
    HRESULT detach = bridge ? bridge->SetSwapChain(nullptr) : S_OK;
    bridge = nullptr;
    if (FAILED(detach))
        report_graphics_error(hresult_error(detach), L"detach");
    if (previous) {
        try {
            previous.WaitForGpu();
        } catch (hresult_error const& error) {
            report_graphics_error(error, L"shutdown");
        }
    }
}

void TestPage1::resize_panel() {
    PIXScopedEvent(PIX_COLOR_INDEX(7), L"App1 resize panel");
    auto panel = SwapChainPanel0();
    const auto width = panel.ActualWidth(), height = panel.ActualHeight();
    if (!std::isfinite(width) || !std::isfinite(height) || width < 0 || height < 0)
        throw hresult_invalid_argument(L"Invalid panel size.");
    if (width == 0 || height == 0) {
        timer0.Stop();
        GraphicsStatusText().Text(L"Graphics: waiting for layout");
        return;
    }
    const auto pixelSize = [](double length, float scale) {
        const auto pixels = std::ceil(length * scale);
        if (!std::isfinite(scale) || scale <= 0 || !std::isfinite(pixels) || pixels < 1 ||
            pixels > (std::numeric_limits<int32_t>::max)())
            throw hresult_invalid_argument(L"Invalid panel composition scale or pixel size.");
        return static_cast<int32_t>(pixels);
    };
    resources.Resize({pixelSize(width, panel.CompositionScaleX()), pixelSize(height, panel.CompositionScaleY())});
    attach_swap_chain();
    on_timer_tick(nullptr, nullptr);
    if (graphicsFailed)
        return;
    timer0.Start();
}

void TestPage1::attach_swap_chain() {
    com_ptr<IDXGISwapChain3> next;
    check_hresult(native->GetSwapChain(next.put()));
    auto panel = SwapChainPanel0();
    DXGI_MATRIX_3X2_F inverseScale{};
    inverseScale._11 = 1.0f / panel.CompositionScaleX();
    inverseScale._22 = 1.0f / panel.CompositionScaleY();
    check_hresult(next->SetMatrixTransform(&inverseScale));
    check_hresult(bridge->SetSwapChain(next.get()));
}

void TestPage1::on_device_lost(Shared2::DeviceResources const&, IInspectable const&) {
    timer0.Stop();
    auto hr = bridge->SetSwapChain(nullptr);
    if (FAILED(hr)) {
        report_graphics_error(hresult_error(hr), L"device-lost detach");
        return;
    }
    GraphicsStatusText().Text(L"Graphics: restoring device");
}

void TestPage1::on_device_restored(Shared2::DeviceResources const&, IInspectable const&) {
    if (graphicsFailed)
        return;
    try {
        attach_swap_chain();
        GraphicsStatusText().Text(L"Graphics: device restored");
        timer0.Start();
    } catch (hresult_error const& error) {
        report_graphics_error(error, L"device restoration");
    }
}

void TestPage1::panel0_size_changed(IInspectable const&, SizeChangedEventArgs const&) {
    if (!resources || graphicsFailed)
        return;
    try {
        resize_panel();
    } catch (hresult_error const& error) {
        report_graphics_error(error, L"resize");
    }
}

void TestPage1::panel0_scale_changed(Microsoft::UI::Xaml::Controls::SwapChainPanel const&, IInspectable const&) {
    panel0_size_changed(nullptr, nullptr);
}

void TestPage1::panel0_loaded(IInspectable const&, RoutedEventArgs const&) {
    start_graphics();
}

void TestPage1::panel0_unloaded(IInspectable const&, RoutedEventArgs const&) {
    stop_graphics();
    graphicsFailed = false;
}

void TestPage1::OnNavigatedTo(const NavigationEventArgs& e) {
    IInspectable arg0 = e.Parameter();
    if (arg0 == nullptr)
        throw winrt::hresult_invalid_argument(L"TestPage1 requires a ViewModel");

    // Get the ViewModel from the navigation parameter
    viewmodel0 = arg0.try_as<Shared1::BasicViewModel>();
    if (viewmodel0 == nullptr) {
        StatusTextBlock().Text(L"ViewModel is empty");
        return;
    }
    StatusTextBlock().Text(L"ViewModel loaded");

    active = true;
    if (SwapChainPanel0().IsLoaded())
        start_graphics();
}

void TestPage1::OnNavigatedFrom(const NavigationEventArgs&) {
    active = false;
    stop_graphics();
    graphicsFailed = false;
}

void TestPage1::on_test_button_click(IInspectable const&, RoutedEventArgs const&) {
    if (auto viewmodel = ViewModel(); viewmodel) {
        auto itemCount = viewmodel.Items().Size();
        auto message = std::format(L"TestPage1 has {} items in the ViewModel.", itemCount);
        StatusTextBlock().Text(message);
    } else {
        StatusTextBlock().Text(L"TestPage1 is working correctly, but no ViewModel available.");
    }
}

void TestPage1::on_timer_tick(IInspectable const&, IInspectable const&) {
    if (!resources || graphicsFailed)
        return;
    PIXScopedEvent(PIX_COLOR_INDEX(5), L"App1 render frame %llu", frameCount + 1);
    try {
        if (!resources.Prepare())
            return;
        {
            com_ptr<ID3D12GraphicsCommandList> commands;
            D3D12_CPU_DESCRIPTOR_HANDLE target{};
            check_hresult(native->GetFrame(commands.put(), &target));
            const float color[]{0.0f, 0.2f, 0.4f, 1.0f};
            PIXScopedEvent(commands.get(), PIX_COLOR_INDEX(6), L"App1 clear");
            commands->ClearRenderTargetView(target, color, 0, nullptr);
        }
        if (resources.Present()) {
            auto size = resources.OutputSize();
            GraphicsStatusText().Text(
                std::format(L"Graphics: frame {} ({} x {})", ++frameCount, size.Width, size.Height));
        }
    } catch (hresult_error const& error) {
        report_graphics_error(error, L"render");
    }
}

} // namespace winrt::App1::implementation
