#pragma once
#include "TestPage1.g.h"

#include <winrt/Shared1.h>
#include <winrt/Shared2.h>
#include "..\Shared2\DeviceResourcesInterop.h"
#include <microsoft.ui.xaml.media.dxinterop.h>

namespace winrt::App1::implementation {
using Microsoft::UI::Xaml::DispatcherTimer;
using Microsoft::UI::Xaml::RoutedEventArgs;
using Microsoft::UI::Xaml::Navigation::NavigationEventArgs;
using winrt::Microsoft::UI::Xaml::SizeChangedEventArgs;
using winrt::Windows::Foundation::IInspectable;
using winrt::Windows::Foundation::TimeSpan;

struct TestPage1 : TestPage1T<TestPage1> {
  private:
    Shared2::DeviceResources resources{nullptr};
    Shared1::BasicViewModel viewmodel0{nullptr};
    DispatcherTimer timer0{};
    com_ptr<::Shared2::Interop::IDeviceResourcesNative> native;
    com_ptr<ISwapChainPanelNative> bridge;
    Shared2::DeviceResources::DeviceLost_revoker deviceLostRevoker;
    Shared2::DeviceResources::DeviceRestored_revoker deviceRestoredRevoker;
    bool active{};
    bool graphicsFailed{};
    uint64_t frameCount{};

    void start_graphics();
    void stop_graphics();
    void resize_panel();
    void attach_swap_chain();
    void report_graphics_error(hresult_error const& error, wchar_t const* operation);
    void on_device_lost(Shared2::DeviceResources const&, IInspectable const&);
    void on_device_restored(Shared2::DeviceResources const&, IInspectable const&);

  public:
    TestPage1() noexcept(false);

    void OnNavigatedTo(const NavigationEventArgs&);
    void OnNavigatedFrom(const NavigationEventArgs&);

    void on_test_button_click(IInspectable const&, RoutedEventArgs const&);
    void panel0_size_changed(IInspectable const&, SizeChangedEventArgs const&);
    void panel0_loaded(IInspectable const&, RoutedEventArgs const&);
    void panel0_unloaded(IInspectable const&, RoutedEventArgs const&);
    void panel0_scale_changed(Microsoft::UI::Xaml::Controls::SwapChainPanel const&, IInspectable const&);
    void on_timer_tick(IInspectable const&, IInspectable const&);

    Shared1::BasicViewModel ViewModel() noexcept;
};
} // namespace winrt::App1::implementation

namespace winrt::App1::factory_implementation {
struct TestPage1 : TestPage1T<TestPage1, implementation::TestPage1> {};
} // namespace winrt::App1::factory_implementation
