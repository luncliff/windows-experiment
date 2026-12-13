# Logging: survey and decision notes

- Goal: logging for App1, Shared1, test apps after spdlog.
- Rules: KISS, YAGNI. Standard library and Windows platform first. New dependency only with clear gain.
- Status: decision pending. No code change.

## 1. Recommendation

- **Windows-native alternative: W.** `LoggingChannel` per module, `FileLoggingSession`, `tracerpt` for text. No library, same API in C#. Design and probe results: [logging-design-winrt.md](./logging-design-winrt.md). Preferred if ETL plus `tracerpt` is acceptable.
- **First choice: C. Small in-house logger in Shared1.** About 80 lines. `std::format`, `std::wformat_string`, Win32. No dependency.
- **Library alternative: plog.** Smallest maintained library with native `wchar_t` on Windows. Header-only, no dependency.
- **Fallback: keep spdlog.** Fix the format-backend mismatch only.
- **ETW: WinRT `LoggingChannel` later.** Only for a real tracing need. Added as one more sink.
- **Not chosen:** Quill, Boost.Log, Abseil, log4cplus, g3log, glog, easyloggingpp, loguru, binlog. Reasons in section 5.

```mermaid
flowchart TD
    Q1{Need beyond levels, sinks, wide strings?}
    Q1 -- No --> Q2{Accept ~80 lines of own code?}
    Q1 -- "Yes: async, structured, config files" --> X[Re-open survey. Not today's need]
    Q2 -- Yes --> C[C. In-house logger]
    Q2 -- No --> Q3{Accept plog stream macros?}
    Q3 -- Yes --> P[plog]
    Q3 -- No --> A[Keep spdlog, fix macro mismatch]
    C --> E{ETW tracing needed?}
    P --> E
    A --> E
    E -- Yes --> L[Add LoggingChannel sink]
    E -- No --> Done[Done]
```

## 2. Today

- About 14 `spdlog::` calls outside setup. App1: `App`, `MainWindow`, `SettingsViewModel`, `TestPage1`. Shared1: `BasicViewModel`.
- Mostly wide-string messages. `hstring` passed as `std::wstring_view`.
- Setup in [App1/pch.cpp](../App1/pch.cpp): `msvc_sink` (Debug only) plus stdout. No file sink.
- stdout in App1: usually silent. App1 links `/SUBSYSTEM:WINDOWS`. No console unless a parent passes or redirects handles ([GetStdHandle](https://learn.microsoft.com/en-us/windows/console/getstdhandle)).
- spdlog from vcpkg as DLL, external fmt. `spdlogd.dll` and `fmtd.dll` packaged into `AppX`.
- Macro mismatch: App1 defines `SPDLOG_USE_STD_FORMAT`. The spdlog DLL was built with `SPDLOG_FMT_EXTERNAL`. Builds today. ABI safety **unverified**.
- Shared2 (DLL): `OutputDebugStringW` directly ([Shared2/DeviceResources.cpp](../Shared2/DeviceResources.cpp)).
- `NullLoggingChannel`, `StreamLoggingChannel` in [Shared1/pch.h](../Shared1/pch.h): experiment. No callers.
- Stated needs: stdout, file, "complicated routes" for test builds. Test routes not defined yet.

```mermaid
flowchart LR
    subgraph App1 [App1.exe, packaged, /SUBSYSTEM:WINDOWS]
        A[App, MainWindow, ViewModels] -->|spdlog::info| R[spdlog default logger]
    end
    subgraph Shared1 [Shared1.lib]
        B[BasicViewModel] -->|spdlog::info| R
    end
    R --> M[msvc_sink: debugger, Debug only]
    R --> S[stdout sink: usually no handle]
    subgraph Shared2 [Shared2.dll]
        D[DeviceResources] -->|OutputDebugStringW| M2[debugger]
    end
    R -.->|links| DLL[(spdlogd.dll + fmtd.dll)]
```

## 3. Windows Runtime and platform facts

- **[LoggingChannel](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingchannel):** ETW event source, not a sink.
  - Two- and three-argument constructors: Windows 10 mode. Self-describing [TraceLogging](https://learn.microsoft.com/en-us/windows/win32/tracelogging/trace-logging-about) events. Channel name equals ETW provider name.
  - One-argument constructor: Windows 8.1 compatibility mode.
  - Structured data: `LogEvent(name, LoggingFields, level)`.
- **[LoggingActivity](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingactivity):** Start event on create, Stop event on close. Nesting allowed.
- **Sessions:** only in-app sinks. ETL output only.
  - [LoggingSession](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingsession): last 260 KB in memory. `SaveToFileAsync` on demand. Max 4 sessions per app.
  - [FileLoggingSession](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.fileloggingsession): files in `ApplicationData\Logs`. Rollover at 256 KB. Possible overwrite by a new session. Cleanup by the app.
  - Readers: WPA, `tracerpt`, `xperf`. Not a text editor. Out-of-process capture: `xperf -on *ChannelName` ([Logging sample](https://github.com/microsoft/Windows-universal-samples/tree/main/Samples/Logging)).
- **No stdout, text-file or debugger output in WinRT logging.** Those come from Win32 and standard C++.
- **[OutputDebugStringW](https://learn.microsoft.com/en-us/windows/win32/api/debugapi/nf-debugapi-outputdebugstringw):** debugger output. Conversion to system locale. Possible loss of some Unicode characters. No effect without a debugger.
- **[ILoggingChannel](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.iloggingchannel):** extends `IClosable`. Only `LogMessage` and `LogValuePair(name, int32)`. Structured events on `ILoggingTarget`.
  - Custom implementation: no ETW, no session plumbing.
  - Shared1 types: no `IClosable`. Probe result: `Close()` fails with `E_NOINTERFACE`.
- **C++/WinRT error hook:** `winrt_throw_hresult_handler` in `winrt/base.h`. One process-wide function pointer. Called on every `winrt::throw_hresult` with file, line, function, HRESULT.
  - Use: route WinRT failures into the logger with one assignment at startup.
  - Source only: [cppwinrt base_error.h](https://github.com/microsoft/cppwinrt/blob/master/strings/base_error.h). Not on Microsoft Learn ([Error handling with C++/WinRT](https://learn.microsoft.com/en-us/windows/uwp/cpp-and-winrt-apis/error-handling) does not mention it).
- **WIL:** not a logger. `wil::SetResultLoggingCallback` forwards WIL failures ([wiki](https://github.com/microsoft/wil/wiki/Error-logging-and-observation)). Repo does not use WIL. Not needed now.
- **Conclusion:** WinRT logging good for ETW tracing (timing, activities, WPA next to PIX). No in-app stdout or text file. Wrapping it in an own interface: no gain. Using it directly: option W, [logging-design-winrt.md](./logging-design-winrt.md).

```mermaid
classDiagram
    direction LR
    class IClosable {
        <<interface>>
        +Close()
    }
    class ILoggingChannel {
        <<interface>>
        +Name
        +Enabled
        +Level
        +LogMessage()
        +LogValuePair()
        +LoggingEnabled
    }
    class ILoggingTarget {
        <<interface>>
        +IsEnabled()
        +LogEvent()
        +StartActivity()
    }
    class LoggingChannel {
        ETW provider
    }
    class LoggingActivity {
        Start and Stop events
    }
    class LoggingSession {
        in-memory, SaveToFileAsync
    }
    class FileLoggingSession {
        LocalState Logs, 256 KB rollover
    }
    IClosable <|-- ILoggingChannel
    ILoggingChannel <|.. LoggingChannel
    ILoggingTarget <|.. LoggingChannel
    ILoggingTarget <|.. LoggingActivity
    LoggingSession o-- ILoggingChannel : AddLoggingChannel
    FileLoggingSession o-- ILoggingChannel : AddLoggingChannel
```

## 4. Library survey

- Versions, licenses, `supports`: vcpkg ports at the pinned baseline `9eec002d…` (`https://github.com/microsoft/vcpkg/blob/9eec002df1cd109f8f104cd966a763daf9751489/ports/<port>/vcpkg.json`).
- Activity: GitHub API, checked 2026-12-14.

| Library | vcpkg baseline | License | Upstream state | Wide strings | Sinks / test capture | KISS fit |
|---|---|---|---|---|---|---|
| In-house (C) | n/a | n/a | ours | native `wchar_t`, `std::wformat_string` | callable list, lambda sink | best |
| [plog](https://github.com/SergiusTheBest/plog) | 1.1.11 | MIT | active; release 2025-08 | native `wchar_t` on Windows by default | Console, RollingFile, DebugOutput, EventLog, custom `IAppender`, `DynamicAppender` | good |
| [spdlog](https://github.com/gabime/spdlog) | 1.17.0 | MIT | active; release 2026-01 | opt-in UTF-8 conversion; vcpkg `wchar` feature | many sinks, `dist_sink`, custom `base_sink` | ok, already here |
| [Quill](https://github.com/odygrd/quill) | 13.0.0 (upstream 14.1.0) | MIT | active | **unverified** | custom `Sink`, filters, named args | over-scope |
| [Boost.Log](https://www.boost.org/doc/libs/release/libs/log/) | 1.92.0 | BSL-1.0 | active | yes, wide records | sinks, filters, attributes | heavy |
| [Abseil log](https://abseil.io/docs/cpp/guides/logging) | 20260107.1 | Apache-2.0 | active | **unverified** | `LogSink` extension | heavy |
| [log4cplus](https://github.com/log4cplus/log4cplus) | 2.2.0.1 | Apache-2.0, BSD-2, Zlib | active | `UNICODE` build | appenders, config files | heavy |
| [g3log](https://github.com/KjellKod/g3log) | 2.6 | Unlicense | active | **unverified** | async sinks | async, `!uwp` |
| [loguru](https://github.com/emilk/loguru) | 2.1.0 | public domain / Unlicense | active | `char` printf API | callbacks, files | no wide API |
| [glog](https://github.com/google/glog) | 0.7.1 | BSD-3 | **archived** | no | limited | rejected |
| [easyloggingpp](https://github.com/abumq/easyloggingpp) | 9.97.1 | MIT | **archived** | yes | yes | rejected |
| binlog | 2021-04-16 | Apache-2.0 | stale port | n/a | binary log | `!uwp`, rejected |

### plog details (only library alternative)

- Header-only. About 1000 lines. No third-party dependency. No `windows.h` dependency ([README](https://github.com/SergiusTheBest/plog)).
- Windows native char: `wchar_t` by default. `PLOG_ENABLE_WCHAR_INPUT` on by default for Windows. Files in UTF-8 with BOM.
- Appenders: `ConsoleAppender`, `ColorConsoleAppender`, `RollingFileAppender`, `DebugOutputAppender`, `EventLogAppender`.
- Multiple appenders per logger: `addAppender`. Runtime add and remove: `DynamicAppender`, thread-safe.
- Custom appender: one `write(const Record&)` override. Test capture fits here.
- Cross-module: local instance per module by default on Windows. `PLOG_EXPORT` / `PLOG_IMPORT` for sharing. Chained loggers for DLL to EXE.
- Lazy evaluation: no formatting cost for filtered levels.
- Limits:
  - Stream style `PLOGI << ...`. No `std::format` API. Workaround: `PLOGI << std::format(L"...", ...)`.
  - Synchronous only. About 8–25 µs per call (README numbers, old hardware).
  - Short macro names `LOG_*` may clash. Use the `PLOG*` forms.
  - vcpkg baseline 1.1.11. Upstream releases slow.

### Why not the others

- **Quill:** async backend thread, C++17, sinks fixed at logger creation. Strong for low latency. Not our need. Wide strings unverified. Baseline 13 vs upstream 14: version drift in docs.
- **Boost.Log:** about 40 Boost ports. Port marked `!uwp`. Too heavy.
- **Abseil:** large library. `FATAL` and `CHECK` terminate the process. Stream style. Too heavy for logging alone.
- **log4cplus:** log4j model, config files. Too much surface.
- **g3log:** async only. Port `!uwp`.
- **loguru:** printf with `char`. No wide-string API.
- **glog, easyloggingpp:** archived upstream.
- **binlog:** binary format, stale port, `!uwp`.

## 5. Options compared

| | A. Keep spdlog | B. WinRT/ETW only | C. In-house (recommended) | P. plog |
|---|---|---|---|---|
| New code | none | little | about 80 lines, one header, one `.cpp` | setup only |
| Dependencies | spdlog and fmt DLLs in package | none | none | header-only port |
| stdout / text file | when handles exist / yes | no / ETL only | when handles exist / yes | when handles exist / yes |
| Debugger | `msvc_sink` | no | `OutputDebugStringW` | `DebugOutputAppender` |
| Test capture | custom `base_sink` | ETW session | lambda sink | custom `IAppender` |
| Wide strings | UTF-8 via opt-in macro | native | native | native |
| Call style | `fmt` or `std::format` | WinRT methods | `std::format` | `<<` streams |
| C++20/23 fit | good | WinRT projection | best | C++03-era API |
| Risk | macro mismatch; 2 DLLs | no file, no stdout | own code to keep small | macro clashes; slow upstream |

## 6. Design of C

- Levels: `debug`, `info`, `warn`, `error`. Level check before formatting.
- Format: `std::format` with `std::wformat_string`. `hstring` via `std::wstring_view`. No conversion at call sites.
- Sinks: plain callables `void(log_level, std::wstring_view)`. Registration once at startup. One mutex for writes.
- Built-in sinks:
  - debugger: `OutputDebugStringW`. App1 Debug builds.
  - file: `std::ofstream` under `ApplicationData::Current().LocalFolder()`. App1 durable output.
  - stdout: UTF-8 conversion once. Registration only if `GetStdHandle(STD_OUTPUT_HANDLE)` is neither null nor `INVALID_HANDLE_VALUE`. No `AllocConsole`, no `AttachConsole`.
- Test builds: UnitTestApp1 sink appends to `std::vector<std::wstring>`. Assertions on that vector. No mock framework.
- Optional one-liner: `winrt_throw_hresult_handler` to log every WinRT throw.
- Placement: Shared1 (static library). App1 and UnitTestApp1 link it.
- Shared2 (DLL): stays on `OutputDebugStringW`. Callback through the interop contract only on a concrete need.

```mermaid
classDiagram
    direction LR
    class log_level {
        <<enumeration>>
        debug
        info
        warn
        error
    }
    class logger_api {
        <<Shared1 free functions>>
        +add_log_sink(log_sink)
        +set_log_level(log_level)
        +log_debug(fmt, args)
        +log_info(fmt, args)
        +log_warn(fmt, args)
        +log_error(fmt, args)
    }
    class log_sink {
        <<callable>>
        +operator()(log_level, wstring_view)
    }
    class debugger_sink {
        OutputDebugStringW
    }
    class file_sink {
        ofstream in LocalFolder
    }
    class stdout_sink {
        UTF-8, only with handle
    }
    class capture_sink {
        vector of wstring, tests only
    }
    logger_api --> log_level
    logger_api o-- "0..*" log_sink
    log_sink <|.. debugger_sink
    log_sink <|.. file_sink
    log_sink <|.. stdout_sink
    log_sink <|.. capture_sink
```

Shape (illustrative, not final code):

```cpp
enum class log_level { debug, info, warn, error };
using log_sink = std::function<void(log_level, std::wstring_view)>;

void add_log_sink(log_sink sink);            // startup only
void set_log_level(log_level min) noexcept;
template <class... Args>
void log_info(std::wformat_string<Args...> fmt, Args&&... args);  // log_debug/warn/error likewise
```

```mermaid
sequenceDiagram
    participant T as UnitTestApp1 test
    participant L as Shared1 logger
    participant S as capture_sink
    participant C as code under test
    T->>L: add_log_sink(capture)
    T->>L: set_log_level(debug)
    T->>C: run scenario
    C->>L: log_warn(L"settings missing {}", key)
    L->>L: level check, std::format
    L->>S: (warn, text)
    S->>S: lines.push_back(text)
    T->>S: assert lines contain "settings missing"
```

- Out of scope (YAGNI): categories, per-category filters, message templates, named properties, scopes, enrichers, config files, async threads, rotation, dependency injection.
- Later need: one more sink or a prefix argument. No framework.
- Ideas from .NET [logging](https://learn.microsoft.com/en-us/dotnet/core/extensions/logging/overview), minimum only:
  - Callers log; startup owns destinations. Like providers on `ILoggerFactory`.
  - Level check before work.
  - Small replaceable sinks. Like a [custom provider](https://learn.microsoft.com/en-us/dotnet/core/extensions/logging/custom-provider).

### Target routing

```mermaid
flowchart LR
    subgraph Callers
        A1[App1 code]
        S1[Shared1 code]
        W[winrt_throw_hresult_handler, optional]
    end
    A1 --> L[Shared1 logger: level check + std::format]
    S1 --> L
    W --> L
    L --> D[debugger sink: App1 Debug]
    L --> F[file sink: LocalState/logs]
    L --> O[stdout sink: only with handle]
    L --> T[capture sink: UnitTestApp1]
    L -.->|later, only on need| E[LoggingChannel: ETW]
    F -.->|read by| U[UITests, out-of-process]
```

## 7. Migration (after approval)

1. Logger in Shared1. Unit tests: level filter, capture sink.
2. Replacement of the 14 `spdlog::` calls and the `App1/pch.cpp` setup.
3. Removal of `spdlog` from [vcpkg.json](../vcpkg.json) and `SPDLOG_USE_STD_FORMAT` from App1. Check: no `spdlogd.dll`, `fmtd.dll` in `AppX`.
4. Deletion of `NullLoggingChannel`, `StreamLoggingChannel` from [Shared1/pch.h](../Shared1/pch.h). Update of [developer-concerns.md](../developer-concerns.md) sections 2–3 and [TODO.md](../TODO.md) section 3.

## 8. Later, only on need

- ETW tracing (frame timing next to PIX): one Windows 10-style `LoggingChannel` with explicit name as an extra sink, or `LoggingActivity` in that code. Capture out-of-process with WPR or xperf.
- UI tests reading App1 logs: file sink in package LocalState, or ETW capture. Choice per actual test.

## 9. Open questions

1. Is removing the spdlog and fmt DLLs a goal, or is option A with a fixed `SPDLOG_USE_STD_FORMAT` acceptable?
2. Which test route comes first: in-process capture (UnitTestApp1), a log file read by UITests, or ETW?
3. Is ETW tracing a near-term need? If not, leave it out.
4. If a library is preferred over own code, is plog's `<<` stream style acceptable?

## 10. Verification status

| Claim | Status |
|---|---|
| WinRT logging behavior, limits, file locations | Microsoft Learn, Logging sample. Not exercised in this app |
| `ILoggingChannel` members; missing `IClosable` in Shared1 types | Learn, SDK headers, compiled probe |
| `winrt_throw_hresult_handler` hook | Local `winrt/base.h` and cppwinrt source. Not on Learn |
| spdlog and fmt DLLs in `AppX` | Local Debug build output |
| Macro mismatch harmless | **Unverified** |
| App1 without standard handles by default | `/SUBSYSTEM:WINDOWS`, GetStdHandle docs. Not checked under UITests launcher |
| Port versions, licenses, `supports` | vcpkg manifests at baseline |
| Upstream archive state and releases | GitHub API, 2026-12-14 |
| plog features and limits | plog README. Not built in this repo |
| Wide strings in Quill, Abseil, g3log | **Unverified** |
| Size estimate for C | Estimate. Nothing written |
