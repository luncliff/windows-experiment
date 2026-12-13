

## Guidelines

- Build and test before and after source changes. Use the [README.md](../README.md) and [analysis.yml](./workflows/analysis.yml) to confirm latest build/test steps.
- Toolchain: Visual Studio 2026 (MSVC v145), C++23, Windows App SDK as `PackageReference` (versions in [Directory.Packages.props](../Directory.Packages.props)), vcpkg in manifest mode. App1 is a single-project MSIX (no wapproj).
- A new native DLL that must run inside the MSIX goes through [NativeBinaries.targets](../NativeBinaries.targets) (packaged only if it is a `Content` item with `CopyToOutputDirectory`).
- Don't let NuGet build assets select the UAP variant of a native DLL. The `*_APP` CRT it imports is not available to the desktop-hosted app. WinPixEventRuntime is consumed with `ExcludeAssets="build"` through [WinPixEventRuntime.targets](../WinPixEventRuntime.targets).
- Try web search to gather more references. If search result is not useful, request to user to provide more context or details. List the references in the README.md file's "References" section.

## Code Design and Implementation Strategies

The followings are for [App1](../App1/App1.vcxproj) project and [Shared1](../Shared1/Shared1.vcxproj) project.

### XAML Page

- The [MainWindow](../App1/MainWindow.xaml) class implements page navigation and frame management. See [MainWindow::on_item_invoked](../App1/MainWindow.xaml.cpp) function.
- The [ViewModelProvider](../App1/ViewModelProvider.idl) class helps the XAML Pages access to multiple ViewModel instances. Most of the ViewModel instances will be created in [App](../App1/App.xaml.cpp) class. They will be constructed and assigned in `OnLaunched` function, when they have runtime concerns. For the other cases, they will be created in the `App` class constructor.
- Each Page will use Navigation parameters to acquire its required ViewModel instances.
  - For example, [SettingsPage](../App1/SettingsPage.xaml.cpp) class overrides XAML Control virtual functions like [Page.OnNavigatedFrom](https://learn.microsoft.com/en-us/uwp/api/windows.ui.xaml.controls.page.onnavigatedfrom) and [Page.OnNavigatedTo](https://learn.microsoft.com/en-us/uwp/api/windows.ui.xaml.controls.page.onnavigatedto). For those existing functions in XAML, it will use PascalCase.
- Like the [on_settings_changed](../App1/MainWindow.xaml.cpp) function of the MainWindow class, some classes may register event handlers to [SettingsViewModel](../App1/SettingsViewModel.idl) class. They will use event to read changed settings, then change their status and UI/UX related behaviors.
- The [UITests](../UITests/UITests.csproj) project drives App1 with FlaUI. `x:Name` is exposed as the UIA AutomationId, so name every control a UI test needs. Don't rely on localized text (the Settings item is found by `SettingsItem`).

### :construction: XAML UserControl

(TBD)

## References

Always prefer search existing code and web posts, before creating new one.

The followings are mostly examples, references to help developers.

### C++/WinRT & WinUI 3

For Windows platform.

- https://learn.microsoft.com/en-us/windows/uwp/cpp-and-winrt-apis/
  - https://learn.microsoft.com/en-us/windows/uwp/cpp-and-winrt-apis/get-started
  - https://learn.microsoft.com/en-us/windows/uwp/cpp-and-winrt-apis/faq
- https://github.com/microsoft/WindowsAppSDK-Samples
- https://github.com/microsoft/Windows-universal-samples

### DirectX, DXGI(DirectX Graphics Infrastructure)

Start search from the [DirectX Landing Page](https://devblogs.microsoft.com/directx/landing-page/)

- [DirectX graphics and gaming](https://learn.microsoft.com/en-us/windows/win32/directx)
- [Direct3D 12 programming guide](https://learn.microsoft.com/en-us/windows/win32/direct3d12/directx-12-programming-guide)
  - [Direct3D 12 reference](https://learn.microsoft.com/en-us/windows/win32/direct3d12/direct3d-12-reference)
- [DXGI Reference](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/d3d10-graphics-reference-dxgi)
  - [Programming Guide for DXGI](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dx-graphics-dxgi-overviews)
- https://github.com/microsoft/DirectX-Graphics-Samples
- https://github.com/microsoft/DirectX-SDK-Samples (legacy samples)
- https://github.com/microsoft/DirectML
  - https://github.com/microsoft/DirectML/tree/master/Samples/DirectMLSuperResolution
- https://github.com/walbourn/directx-vs-templates (For DeviceResources class and its usage)
  - [Working with D3D12 and vcpkg](https://github.com/walbourn/directx-vs-templates/tree/main/d3d12game_vcpkg)
  - [Workign with C++/WinRT](https://github.com/walbourn/directx-vs-templates/tree/main/d3d12game_uwp_cppwinrt_dr)
- [DirectX Agility SDK](https://devblogs.microsoft.com/directx/directx12agility/)

### Windows Media Foundation SDK

- https://github.com/microsoft/media-foundation
  - https://github.com/microsoft/media-foundation/tree/master/samples/XamlSwapchainSample

### Helpful Information, Blog Posts

The following blogs require more complicated search, but will be helpful for developer to gather more details and understand API concepts.

- [The Old New Thing - Practical development throughout the evolution of Windows](https://devblogs.microsoft.com/oldnewthing/)
- [Games for Windows and the DirectX SDK blog](https://walbourn.github.io/tags/)
- [DirectX Developer Blog](https://devblogs.microsoft.com/directx/)

### MSVC

When more details are required for compiler options, see the following manuals.
Expect MSVC 170 or later. (Add `?view=msvc-170` after the following URLs)

- [Compiler options listed by category](https://learn.microsoft.com/en-us/cpp/build/reference/compiler-options-listed-by-category#header-unitsmodules)
- [Compiler options listed alphabetically](https://learn.microsoft.com/en-us/cpp/build/reference/compiler-options-listed-alphabetically)


### vcpkg package manager

The project is using vcpkg manifest mode.
Current dependency and configuration can be found in the [vcpkg.json manifest](../vcpkg.json) file and [vcpkg configuration](../vcpkg-configuration.json) file.

- https://learn.microsoft.com/en-us/vcpkg/
- https://github.com/microsoft/vcpkg
- https://github.com/microsoft/vcpkg-tool
- https://github.com/luncliff/vcpkg-registry

When `vcpkg search` command is not available in the current developer environment, we have to search packages from the web. In the case, we will use the vcpkg.io.

For example, if we are searching `directx-agility` and `directx-headers`, the following URLs will give more information.

- https://vcpkg.io/en/package/directx12-agility
- https://vcpkg.io/en/package/directx-headers
