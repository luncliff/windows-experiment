# Logging: decision notes

Goal: decide how App1, Shared1 and the test apps log after spdlog. Rules: KISS and YAGNI. Prefer the C++ standard library and the Windows platform over a new dependency.

Status: decision pending. Nothing in the code has changed.

## 1. Today

| Fact | Evidence |
|---|---|
| About 14 `spdlog::` calls outside setup, in App1 (`App`, `MainWindow`, `SettingsViewModel`, `TestPage1`) and Shared1 (`BasicViewModel`). Messages are mostly wide strings. | Search for `spdlog::` |
| Setup in [App1/pch.cpp](./App1/pch.cpp) sends output to OutputDebugString (Debug only) and stdout. There is no file sink. | `make_logger`, `set_log_stream` |
| spdlog comes from vcpkg as a DLL with external fmt. The package ships `spdlogd.dll` and `fmtd.dll`. | `x64/Debug/App1/AppX/` |
| App1 defines `SPDLOG_USE_STD_FORMAT`, but the spdlog DLL was built with `SPDLOG_FMT_EXTERNAL`. Headers and binary disagree on the format backend. It builds today; whether it is ABI-safe is **unverified**. | [App1/App1.vcxproj](./App1/App1.vcxproj), `vcpkg_installed/.../share/spdlog` |
| Shared2 (DLL) uses `OutputDebugStringW` directly. | [Shared2/DeviceResources.cpp](./Shared2/DeviceResources.cpp) |
| `NullLoggingChannel` and `StreamLoggingChannel` in [Shared1/pch.h](./Shared1/pch.h) are an experiment. Nothing calls them. | Search for callers |

The needs as stated: stdout, a file, and "complicated routes for test builds". Only stdout and the debugger are in use today. The test routes are not yet defined.

## 2. What the Windows Runtime actually provides

All from Microsoft Learn and the Microsoft logging sample.

- **[LoggingChannel](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingchannel) is an ETW event *source*, not a sink.**
  - The two- and three-argument constructors make a Windows 10-style channel. That channel writes self-describing [TraceLogging](https://learn.microsoft.com/en-us/windows/win32/tracelogging/trace-logging-about) events, and the channel name becomes the ETW provider name.
  - The one-argument constructor is a Windows 8.1 compatibility mode.
  - Structured data goes through `LogEvent(name, LoggingFields, level)`.
- **[LoggingActivity](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingactivity)** writes a Start event when created and a Stop event when closed. Activities can be nested.
- **Sessions are the only in-app sinks, and they only produce ETL files.**
  - [LoggingSession](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingsession) keeps the last 260 KB in memory and saves it on demand with `SaveToFileAsync`. An app can have at most 4 sessions.
  - [FileLoggingSession](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.fileloggingsession) writes to `ApplicationData\Logs` and rolls over at 256 KB. A new session can overwrite earlier files, and the app must clean up.
  - You read the output with WPA, `tracerpt` or `xperf`, not a text editor. Out-of-process capture works with `xperf -on *ChannelName` ([Logging sample](https://github.com/microsoft/Windows-universal-samples/tree/main/Samples/Logging)).
- **There is no stdout, text-file or debugger output.** For the debugger, the platform API is [OutputDebugStringW](https://learn.microsoft.com/en-us/windows/win32/api/debugapi/nf-debugapi-outputdebugstringw). It converts the text to the system locale, so some Unicode characters may not display. It does nothing unless a debugger is attached.
- **[ILoggingChannel](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.iloggingchannel)** extends `IClosable` and only offers `LogMessage` and `LogValuePair(name, int32)`. Structured events are on `ILoggingTarget`.
  - A custom implementation gets none of the ETW or session plumbing.
  - The Shared1 types also miss `IClosable`. A probe showed that `Close()` fails with `E_NOINTERFACE`.

Conclusion: the WinRT logging API is good for **ETW tracing** (timing, activities, WPA alongside PIX). It is **not** a general logger with stdout, file and test sinks, and wrapping it to act as one adds code without benefit.

## 3. Options

| | A. Keep spdlog | B. WinRT/ETW only | C. Small in-house logger (recommended) | D. Another library (Quill, Boost.Log, …) |
|---|---|---|---|---|
| New code | None | Little | About 60–100 lines, one header and one `.cpp` | Setup and adapters |
| Dependencies | spdlog and fmt DLLs in the package | None | None (`<format>`, Win32) | New vcpkg port |
| stdout / text file | Yes / yes | No / ETL only | Yes / yes | Yes / yes |
| Debugger output | `msvc_sink` | No | `OutputDebugStringW` | Varies |
| Test capture in-process | Custom `base_sink` | Needs an ETW session | One lambda sink | Custom sink |
| Wide strings (`hstring`) | Converted to UTF-8 by an opt-in macro | Native | Native (`std::wformat_string`) | **Unverified** for Quill |
| C++20/23 fit | fmt- or `std::format`-based; backend macro mismatch today | WinRT projection | `std::format`, `std::source_location` | C++17 libraries |
| Risk | Format-backend mismatch; two DLLs to ship | Can't serve stdout or file needs | We own the code: must keep it small | Most surface area for the least need |

Rejected:
- **B alone**: it can't meet the stdout and text-file needs.
- **D**: against KISS, and it doesn't fix the wide-string friction.
- **`ILoggingChannel` as the project-wide abstraction**: see section 2.

## 4. Recommendation: C

Write the smallest logger that covers today's needs. Add ETW later only if real tracing work needs it.

What it is:
- **Levels:** `debug`, `info`, `warn`, `error`. Check the level before formatting so filtered calls cost almost nothing.
- **Formatting:** `std::format` with `std::wformat_string`. Call sites keep wide strings and `hstring` (via `std::wstring_view`) without converting.
- **Sinks:** plain callables, `void(level, std::wstring_view)`. The app registers them once at startup, and one mutex serializes writes.
- **Built-in sinks:**
  - debugger (`OutputDebugStringW`);
  - stdout (convert to UTF-8 once);
  - file (`std::ofstream` under `ApplicationData::Current().LocalFolder()`).
- **Test builds:** UnitTestApp1 registers a sink that appends to a `std::vector<std::wstring>` and checks it. No mock framework or extra interface.

Shape (illustrative, not final code):

```cpp
enum class log_level { debug, info, warn, error };
using log_sink = std::function<void(log_level, std::wstring_view)>;

void add_log_sink(log_sink sink);            // startup only
void set_log_level(log_level min) noexcept;
template <class... Args>
void log_info(std::wformat_string<Args...> fmt, Args&&... args);  // log_debug/warn/error likewise
```

Explicitly **not** included (YAGNI):
- categories and per-category filters;
- message templates and named properties;
- scopes and enrichers;
- config files;
- async or background threads;
- rotation;
- dependency injection.

If you need one later, add it as a sink or a prefix argument, not as a framework.

Ideas taken from .NET [logging](https://learn.microsoft.com/en-us/dotnet/core/extensions/logging/overview), deliberately kept to the minimum:
1. Callers only log; they don't own destinations. Sinks are configured in one place at startup, like providers on `ILoggerFactory`.
2. Check whether a level is enabled before doing any work.
3. Sinks are small and replaceable, like a [custom provider](https://learn.microsoft.com/en-us/dotnet/core/extensions/logging/custom-provider).

### Placement

- Put the logger in **Shared1** (static library). App1 and UnitTestApp1 link it and share one instance.
- Shared2 is a DLL and keeps using `OutputDebugStringW` until a concrete need appears. Exporting a C++ logger across that DLL boundary is not worth the coupling. If Shared2 ever needs routed logs, pass a callback through its existing interop contract.

### Migration (when approved)

1. Add the logger to Shared1. Unit-test the level filter and the capture sink.
2. Replace the 14 `spdlog::` calls and `App1/pch.cpp` setup.
3. Remove `spdlog` from [vcpkg.json](./vcpkg.json) and `SPDLOG_USE_STD_FORMAT` from App1, and check that `spdlogd.dll` and `fmtd.dll` no longer appear in `AppX`.
4. Delete `NullLoggingChannel`/`StreamLoggingChannel` from [Shared1/pch.h](./Shared1/pch.h) and update [developer-concerns.md](./developer-concerns.md) sections 2–3 and [TODO.md](./TODO.md) section 3.

### Later, only when needed

- **ETW tracing** (for example, frame timing next to PIX): create one Windows 10-style `LoggingChannel` with an explicit name and add it as another sink, or use `LoggingActivity` directly in that code. Capture it out-of-process with WPR or xperf rather than an in-app session.
- **UI tests reading App1 logs**: UITests run App1 out-of-process. Read the file sink from the package's LocalState, or start an ETW capture. Choose when a test actually needs it.

## 5. Decision questions

1. Is removing the spdlog and fmt DLLs the goal, or is keeping spdlog (A) and fixing the `SPDLOG_USE_STD_FORMAT` mismatch acceptable?
2. Which "complicated routes" do test builds need first: in-process capture (UnitTestApp1), a file read by UITests, or ETW?
3. Is ETW tracing a near-term need? If not, leave it out entirely.

## 6. Verification status

| Claim | Status |
|---|---|
| WinRT logging behavior, limits and file locations | Microsoft Learn and the Logging sample README. Not exercised in this packaged app |
| `ILoggingChannel` members and the missing `IClosable` in the Shared1 types | Learn, SDK headers, compiled probe |
| spdlog and fmt DLLs packaged into `AppX` | Local Debug build output |
| Format-backend macro mismatch is harmless | **Unverified** |
| Size estimate for option C | Estimate; nothing has been written yet |
