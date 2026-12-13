# windows-experiment
Personal WindowsAppSDK, WinUI 3 experiments

![Analysis](https://github.com/luncliff/windows-experiment/actions/workflows/analysis.yml/badge.svg)

- https://github.com/microsoft/WindowsAppSDK
- https://github.com/microsoft/microsoft-ui-xaml

Check current [concerns](./developer-concerns.md) and upcoming [work items](./TODO.md).

- https://github.com/luncliff/windows-experiment/issues  
  The issues and milestones are note organized now. They be overhauled for GitHub Actions workflows soon.

<!-- TODO: Place to put description for the project structure and file organization -->

## How To

### Setup

Tools (also see [.vsconfig](./.vsconfig): `Visual Studio > Tools > Get Tools and Features > Import configuration`)

- Visual Studio 2026 (v18): Desktop development with C++ (MSVC v145, Windows SDK 10.0.26100) and WinUI application development
- [vcpkg](https://github.com/microsoft/vcpkg) 2026.10.16 or later. The manifest baseline is pinned in [vcpkg-configuration.json](./vcpkg-configuration.json)
- .NET SDK 10 or later (for [UITests](./UITests/UITests.csproj))
- Developer Mode on, to register the packaged apps for the tests

```ps1
vcpkg integrate install
```

NuGet packages (Windows App SDK, C++/WinRT, ...) are `PackageReference`s. Their versions are managed in [Directory.Packages.props](./Directory.Packages.props) and restored by `MSBuild -restore`.
The Windows App Runtime framework must be installed to run the apps. Visual Studio does it when deploying. Otherwise, run [install-runtime.ps1](./scripts/install-runtime.ps1) after a restore.

### Build

Build the solution file

- [Shared1](./Shared1/Shared1.vcxproj) implements some Models and ViewModels
- [Shared2](./Shared2/Shared2.vcxproj) exports the [DeviceResources runtime class](./Shared2/DeviceResources.idl) for resource lifetime and recovery, plus a small [native interop contract](./Shared2/DeviceResourcesInterop.h) for D3D12 access through `winrt::com_ptr`. App1 owns XAML integration and the clear-color example; neither consumer includes Shared2 implementation headers.
- [App1](./App1/App1.vcxproj) implements the application. It is a [single-project MSIX](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/single-project-msix) ([Package.appxmanifest](./App1/Package.appxmanifest))
- [UnitTestApp1](./UnitTestApp1/UnitTestApp1.vcxproj) and [UITests](./UITests/UITests.csproj) are the tests

```ps1
# Full build of the projects
MSBuild windows-experiment.sln -restore /p:Platform=x64 /p:Configuration=Debug
```

### Test

#### Unit tests

Our test project is [UnitTestApp1](./UnitTestApp1/UnitTestApp1.vcxproj), a C++/WinRT test app using CppUnitTestFramework.

- [Test apps built with the Windows App SDK and WinUI](https://learn.microsoft.com/en-us/windows/apps/winui/winui3/testing/)
  - [Unit tests for Windows UI Library (WinUI) apps in Visual Studio](https://learn.microsoft.com/en-us/windows/apps/winui/winui3/testing/create-winui-unit-test-project)
- [Microsoft.VisualStudio.TestTools.CppUnitTestFramework API reference](https://learn.microsoft.com/en-us/visualstudio/test/microsoft-visualstudio-testtools-cppunittestframework-api-reference)
- [VSTest.Console.exe command-line options](https://learn.microsoft.com/en-us/visualstudio/test/vstest-console-options#uwp-example) for UWP example

```ps1
# After the build, run tests with /framework option and appxrecipe file
Push-Location x64/Debug/UnitTestApp1
    vstest.console.exe /framework:frameworkuap10 UnitTestApp1.build.appxrecipe
Pop-Location
```

#### UI tests

[UITests](./UITests/UITests.csproj) uses [FlaUI](https://github.com/FlaUI/FlaUI) (UIA3) with MSTest. It registers the built App1 with [register-app.ps1](./scripts/register-app.ps1), launches it and drives the navigation, Test1 page and Settings page.
It needs an interactive desktop session. The XAML `x:Name` is exposed as the UIA AutomationId.

```ps1
MSBuild windows-experiment.sln -restore /p:Platform=x64 /p:Configuration=Debug
dotnet test UITests/UITests.csproj
```

- `APP1_CONFIGURATION`: Debug (default) or Release. Which build to register
- `APP1_AUMID`: skip the registration and launch this already registered app user model id

If Windows rejects registration with `0x80073CFB` after an activation-manifest change, the installed development package has the same identity and version. Deploy with a higher package version, or test a separate development identity; neither requires deleting the existing app's data.

#### PIX traces

Shared2 and App1 emit [WinPixEventRuntime](https://devblogs.microsoft.com/pix/winpixeventruntime/) CPU, queue and command-list markers (`App1 render frame`, `App1 clear`, `Shared2 frame`, `Shared2 present`, resizes and device loss). The NuGet package is wired through [WinPixEventRuntime.targets](./WinPixEventRuntime.targets). Markers compile only in Debug, or when `USE_PIX` is defined.

The UI test run renders, resizes and navigates Test1 in a Debug App1. `TestPage_EmitsPixEventsWhileRendering` checks that the packaged desktop `WinPixEventRuntime.dll` is loaded. To view the markers, install [PIX on Windows](https://devblogs.microsoft.com/pix/download/) and, while `dotnet test` runs, use a [Timing Capture](https://devblogs.microsoft.com/pix/timing-captures/) attached to `App1.exe`. GPU markers need a [GPU capture](https://devblogs.microsoft.com/pix/taking-a-capture/) launched through PIX. The tests don't take captures, because PIX's capturer DLLs aren't in the NuGet package.

### Deploy

[publish.ps1](./scripts/publish.ps1) builds the `.msixbundle` of App1. It is unsigned unless `-CertificateThumbprint` is given. The [deploy workflow](./.github/workflows/deploy.yml) passes the `CODESIGN_THUMBPRINT` repository variable, so set it to sign the bundle on the `CodeSign` runner.

```ps1
./scripts/publish.ps1 -OutDir "$(Get-Location)/outputs" -Configuration Release
```

## References

- https://github.com/PacktPublishing/Modernizing-Your-Windows-Applications-with-the-Windows-Apps-SDK-and-WinUI
- https://github.com/microsoft/WindowsAppSDK-Samples
- [Create your first WinUI 3 (Windows App SDK) project](https://learn.microsoft.com/en-us/windows/apps/winui/winui3/create-your-first-winui3-app)
- [Single-project MSIX packaging](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/single-project-msix)
- [Windows App SDK release notes](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/release-channels)
- [vcpkg releases](https://github.com/microsoft/vcpkg/releases) and [luncliff/vcpkg-registry](https://github.com/luncliff/vcpkg-registry)
- [GitHub-hosted runner images](https://github.com/actions/runner-images) (`windows-latest` is Windows Server 2025 with Visual Studio 2026)
- UI Automation tests
  - https://github.com/FlaUI/FlaUI
  - [WinUI NavigationViewItem selection invokes navigation](https://github.com/microsoft/microsoft-ui-xaml/blob/main/controls/dev/NavigationView/NavigationViewItemAutomationPeer.cpp)
  - [UI Automation overview](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-uiautomationoverview)
  - [AutomationProperties.AutomationId](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.automation.automationproperties.automationid)

### Additional (Design & Implementation)

#### WinUI 3, [C++/WinRT](https://learn.microsoft.com/en-us/windows/uwp/cpp-and-winrt-apis/)

- [Microsoft.UI.Xaml.Controls Namespace](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.controls?view=windows-app-sdk-1.7)
- https://github.com/Lewis-Marshall/WinUI3NavigationExample

Sadly, we can't use CommunityToolkit.

```log
Could not install package 'CommunityToolkit.WinUI.Controls.Primitives 8.2.250402'. You are trying to install this package into a project that targets 'native,Version=v0.0', but the package does not contain any assembly references or content files that are compatible with that framework.
```

- [Windows Community Toolkit Documentation](https://learn.microsoft.com/en-us/dotnet/communitytoolkit/windows/)
- https://github.com/CommunityToolkit/Windows

#### Diagnostics & Logging
- [Logging decision notes](./docs/logging-survey.md) · [Windows-native logging design](./docs/logging-design-winrt.md)
- [Windows.Foundation.Diagnostics namespace](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics) · [LoggingFields](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingfields) · [ILoggingTarget](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.iloggingtarget)
- [tracerpt](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/tracerpt_1) · [Windows Performance Recorder](https://learn.microsoft.com/en-us/windows-hardware/test/wpt/windows-performance-recorder)
- [.NET logging overview](https://learn.microsoft.com/en-us/dotnet/core/extensions/logging/overview) · [custom logging provider](https://learn.microsoft.com/en-us/dotnet/core/extensions/logging/custom-provider)
- LoggingChannel: https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingchannel
- LoggingSession: https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingsession
- [FileLoggingSession](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.fileloggingsession) · [LoggingActivity](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingactivity)
- [Logging sample (Windows-universal-samples)](https://github.com/microsoft/Windows-universal-samples/tree/main/Samples/Logging): C++/WinRT usage and ETW capture with xperf
- [About TraceLogging](https://learn.microsoft.com/en-us/windows/win32/tracelogging/trace-logging-about) · [OutputDebugStringW](https://learn.microsoft.com/en-us/windows/win32/api/debugapi/nf-debugapi-outputdebugstringw)

#### DirectX & DXGI Interop

- [DeviceResources: the Shared2 / App1 boundary](./graphics-design.md) — activation, swap-chain ownership, and how this differs from Vulkan image sharing
- [MIDL 3.0 and native interop](https://learn.microsoft.com/en-us/uwp/midl-3/intro#use-cases-for-midl-30) · [Author APIs with C++/WinRT](https://learn.microsoft.com/en-us/windows/apps/develop/cpp-winrt/author-apis)
- Microsoft implementation examples: [DirectML DeviceResources](https://github.com/microsoft/DirectML/blob/master/Samples/DirectMLSuperResolution/DeviceResources.cpp), [D3D12HelloTriangle](https://github.com/microsoft/DirectX-Graphics-Samples/blob/master/Samples/Desktop/D3D12HelloWorld/src/HelloTriangle/D3D12HelloTriangle.cpp), [D3D12HelloFrameBuffering](https://github.com/microsoft/DirectX-Graphics-Samples/blob/master/Samples/Desktop/D3D12HelloWorld/src/HelloFrameBuffering/D3D12HelloFrameBuffering.cpp)
- [SwapChainPanel composition scale changes](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.controls.swapchainpanel.compositionscalechanged) · [D3D12 runtime device-removal testing](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device5-removedevice)
- [DXGI shared handles](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgiresource1-createsharedhandle) · [DXGI/Vulkan example from #4](https://github.com/krOoze/Hello_Triangle/blob/dxgi_interop/src/WSI/DxgiWsi.h)
- [DirectX 12 Programming Guide](https://learn.microsoft.com/en-us/windows/win32/direct3d12/directx-12-programming-guide)
- [WinPixEventRuntime](https://devblogs.microsoft.com/pix/winpixeventruntime/) · [PIX programmatic capture](https://devblogs.microsoft.com/pix/programmatic-capture/) · [pixtool](https://devblogs.microsoft.com/pix/pixtool/)
- [SwapChainPanel Interop (`ISwapChainPanelNative` in `Microsoft.UI.Xaml` namespace)](https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/win32/microsoft.ui.xaml.media.dxinterop/nn-microsoft-ui-xaml-media-dxinterop-iswapchainpanelnative)
- https://github.com/microsoft/DirectX-Graphics-Samples

### Future Works

The followings are for research for future use.
- https://github.com/microsoft/testfx
- https://devblogs.microsoft.com/dotnet/introducing-mstest-34/ (It's for dotnet. Not C++/WinRT)
