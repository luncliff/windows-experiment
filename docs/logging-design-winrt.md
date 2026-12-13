# Logging: Windows-native design (option W)

- Goal: logging with Windows features only. No logging library. Minimal own code.
- Basis: [Windows.Foundation.Diagnostics](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics) plus built-in Windows tools.
- Rule: prefer APIs also available in C#. Same calls in App1 (C++/WinRT) and UITests (C#).
- Status: draft for decision. No code change. Companion of [logging-survey.md](./logging-survey.md).

## 1. Summary

- **Event source:** one Windows 10-style [LoggingChannel](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingchannel) per module. Unique name per module.
- **Call style:** `LogMessage` for text. `LogEvent` with [LoggingFields](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.loggingfields) for important events. Event name as stable ID, like .NET `EventId`.
- **Durable output:** one [FileLoggingSession](https://learn.microsoft.com/en-us/uwp/api/windows.foundation.diagnostics.fileloggingsession) in App1. ETL files in app data.
- **Text and stdout:** not in the app. Conversion after the run with built-in [tracerpt](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/tracerpt_1).
- **Debugger line:** optional, Debug builds only. `OutputDebugStringW` (C#: `Debug.WriteLine`).
- **Own code:** one accessor per module, one optional format helper, session start in `App::OnLaunched`. About 30 lines.
- **Removed:** spdlog, fmt, `NullLoggingChannel`, `StreamLoggingChannel`.

```mermaid
flowchart LR
    subgraph App1 [App1.exe, packaged]
        A[App1 code] --> CA[LoggingChannel WinExp.App1]
        S[Shared1 code, static lib] --> CS[LoggingChannel WinExp.Shared1]
        FS[FileLoggingSession App1]
    end
    subgraph Shared2 [Shared2.dll]
        D[DeviceResources] --> CD[LoggingChannel WinExp.Shared2]
    end
    CA --> ETW((ETW))
    CS --> ETW
    CD --> ETW
    ETW --> FS
    FS --> ETL[(app data Logs/*.etl)]
    ETW -.->|optional| WPR[WPR / xperf: out-of-process capture]
    ETL --> TR[tracerpt: XML, CSV]
    WPR --> TR
    TR --> OUT[stdout, test logs, CI artifacts]
```

## 2. Probe results (this machine, 2026-12)

- Probe: .NET 10 console, TFM `net10.0-windows10.0.19041.0` (same as UITests). Unpackaged. Not admin.
- `new LoggingChannel(name, new LoggingChannelOptions())`: works unpackaged. `Enabled` false until a session listens.
- `LoggingSession` plus `AddLoggingChannel`: works unpackaged, without admin. `Enabled` true, `Level` follows the session.
- `SaveToFileAsync`: ETL file written (1.5 KB for 6 events).
- `tracerpt probe.etl -of XML`: full decode. Provider name, event name, level, opcode, field names and values.
  - `LogMessage`: event `LogMsgInformation`, field `StringMessage`.
  - `LogEvent("SettingsSaved", fields)`: event `SettingsSaved`, fields `Key`, `Count`, `Wide`.
  - `StartActivity` and `Close`: opcode 1 (Start), then `ActivityClosed` with opcode 2 (Stop).
  - Korean text and `✓`: intact in XML.
- `Get-WinEvent -Path probe.etl`: **fails** ("not supported by this version of Windows"). `tracerpt` is the built-in reader.
- `FileLoggingSession` unpackaged: **fails**, `InvalidOperationException` `0x80073D54` (`APPMODEL_ERROR_NO_PACKAGE`). Needs package identity. App1 has it. UITests and UnitTestApp1 host: check.
- Two channels with the **same name**: same `Id`, both `Enabled`. Only the first channel's events recorded. Rule: unique name per module.

## 3. Module and type design

- One accessor per module. Function-local static. Thread-safe init. `LoggingChannel` is agile.
- Names: `WinExp.App1`, `WinExp.Shared1`, `WinExp.Shared2`. Capture tools list each provider: `*WinExp.App1` form (leading `*` = TraceLogging name).
- ETW provider ID: hash of the name. Same ID in C++ and C# for the same name. Needed by tools that want GUIDs (`logman`).
- Shared2 owns its channel. No logger object across the DLL boundary. No interop contract change.
- Shared1 owns its channel. Linked into App1 and UnitTestApp1. Same name in both processes: fine (per process).

```mermaid
classDiagram
    direction LR
    class LoggingChannel {
        <<WinRT, Windows.Foundation.Diagnostics>>
        +Name
        +Id
        +Enabled
        +Level
        +IsEnabled(level)
        +LogMessage(text, level)
        +LogEvent(name, fields, level)
        +StartActivity(name, fields, level)
    }
    class LoggingFields {
        <<WinRT>>
        +AddString(name, value)
        +AddInt32(name, value)
        +AddGuid(name, value)
        +... write-only
    }
    class LoggingActivity {
        <<WinRT>>
        +LogEvent(name)
        +StopActivity(name)
        +Close()
    }
    class FileLoggingSession {
        <<WinRT>>
        +AddLoggingChannel(channel, level)
        +CloseAndSaveToFileAsync()
        +LogFileGenerated event
    }
    class App1Log {
        <<App1, own code>>
        +app_log() LoggingChannel
    }
    class Shared1Log {
        <<Shared1, own code>>
        +shared1_log() LoggingChannel
        +log_format(channel, level, fmt, args)
    }
    class Shared2Log {
        <<Shared2, own code>>
        +shared2_log() LoggingChannel
    }
    App1Log --> LoggingChannel
    Shared1Log --> LoggingChannel
    Shared2Log --> LoggingChannel
    LoggingChannel ..> LoggingFields : uses
    LoggingChannel --> LoggingActivity : StartActivity
    FileLoggingSession o-- LoggingChannel : listens
```

Shape (illustrative, not final code):

```cpp
// Shared1/Log.h
namespace winexp {
winrt::Windows::Foundation::Diagnostics::LoggingChannel const& shared1_log();

template <class... Args>
void log_format(winrt::Windows::Foundation::Diagnostics::LoggingChannel const& channel,
                winrt::Windows::Foundation::Diagnostics::LoggingLevel level,
                std::wformat_string<Args...> fmt, Args&&... args) {
    if (!channel.IsEnabled(level))
        return; // no listener: no format cost
    channel.LogMessage(std::format(fmt, std::forward<Args>(args)...), level);
}
}

// Shared1/Log.cpp
winrt::Windows::Foundation::Diagnostics::LoggingChannel const& winexp::shared1_log() {
    using namespace winrt::Windows::Foundation::Diagnostics;
    static LoggingChannel channel{L"WinExp.Shared1", LoggingChannelOptions{}};
    return channel;
}
```

```csharp
// C#: same API, no helper needed
var log = new LoggingChannel("WinExp.UITests", new LoggingChannelOptions());
if (log.IsEnabled(LoggingLevel.Information))
    log.LogMessage($"window found: {name}", LoggingLevel.Information);
```

- `log_format`: the only helper. Skip it if call sites stay few.
- Level map: spdlog `debug` to `Verbose`, `info` to `Information`, `warn` to `Warning`, `error` to `Error`. `Critical` for unrecoverable.
- Structured events only where a test or tool reads fields. Text messages elsewhere. No schema project.

## 4. Output routes

| Route | Mechanism | Owner | Format | Notes |
|---|---|---|---|---|
| App durable log | `FileLoggingSession` | App1 `OnLaunched` | ETL | rollover at 256 KB; `LogFileGenerated` event; app-side cleanup |
| Crash snapshot | `LoggingSession` + `SaveToFileAsync` | App1 | ETL | later, only on need; async in a crash handler is fragile |
| Debugger | `OutputDebugStringW` in `log_format` | Debug builds | text | optional; locale conversion loss possible |
| Out-of-process capture | WPR profile or `xperf -on *WinExp.App1` | developer, CI | ETL | session start may need admin or Performance Log Users (**unverified**) |
| Text, CSV, stdout | `tracerpt x.etl -of XML` or `-of CSV` | test harness, CI | text | built into Windows; run after capture |
| Analysis | WPA | developer | ETL | next to PIX captures |

- No in-app stdout. App1 is `/SUBSYSTEM:WINDOWS`. Text for consoles comes from `tracerpt`.
- `FileLoggingSession`: max 4 sessions per app. One is enough.
- File location: docs say `ApplicationData\Logs`. Exact packaged path **unverified**. Use the `LogFileGenerated` path and `CloseAndSaveToFileAsync` result, not a guessed path.

### Test routes

- UnitTestApp1: no log assertions by default (YAGNI). Logs still flow when a session listens.
  - On need: `LoggingSession` in the test, `SaveToFileAsync`, `tracerpt`. Slow, file-based. Prefer asserting on state, not logs.
- UITests (C#): read App1 logs after the run.
  - Option 1: graceful App1 close, then read ETL files from the package app data folder, then `tracerpt`.
  - Option 2: wrap the run in WPR or `logman` capture of the three `WinExp` providers, then `tracerpt`. Independent of App1 file sessions.
  - Output: XML or CSV into the test results folder. Print summary lines to stdout for CI logs.

```mermaid
sequenceDiagram
    participant H as UITests (C#)
    participant W as WPR or logman
    participant A as App1.exe
    participant E as ETW
    participant T as tracerpt
    H->>W: start capture (WinExp providers)
    H->>A: launch, drive UI (FlaUI)
    A->>E: LogMessage / LogEvent
    E->>W: events
    H->>A: close
    H->>W: stop capture, save run.etl
    H->>T: tracerpt run.etl -of XML
    T-->>H: run.xml
    H->>H: parse, assert, print to stdout
```

## 5. Error hooks

- C++/WinRT: `winrt_throw_hresult_handler`. One assignment at startup. Called on every `winrt::throw_hresult` with file, line, function, HRESULT.
  - Body: `app_log().LogEvent(L"WinRTError", fields)` with `HResult`, `File`, `Line`, `Function`.
  - Caveat: called for handled throws too. Level `Warning`, not `Error`.
- XAML: `Application.UnhandledException` in App1. `LogEvent(L"Unhandled", ...)` with `Critical`.
- C# analogue: `AppDomain.CurrentDomain.FirstChanceException` and `Application.UnhandledException`.

## 6. Activities

- `StartActivity` for timed scopes: start-up, settings load, device creation, frame batches.
- Close required: `Close()` emits the Stop event (probe: `ActivityClosed`, opcode 2).
- C#: `using var activity = log.StartActivity(...)`.
- C++/WinRT: no `using`. Explicit `Close()` or a scope guard. Stop event on final release without `Close()`: **unverified**.

## 7. C++/WinRT and C# availability

| Feature | C++/WinRT | C# (.NET 10, Windows SDK projection) |
|---|---|---|
| `LoggingChannel`, `LoggingFields`, `LoggingActivity` | yes | yes (probe) |
| `LoggingSession`, `SaveToFileAsync` | yes | yes (probe, unpackaged) |
| `FileLoggingSession` | yes, packaged | yes, packaged only (probe: `0x80073D54` unpackaged) |
| Format text | `std::format` | string interpolation |
| Activity close | `Close()` or scope guard | `using` |
| Debugger text | `OutputDebugStringW` | `System.Diagnostics.Debug.WriteLine` |
| Throw hook | `winrt_throw_hresult_handler` | `AppDomain.FirstChanceException` |
| Unhandled hook | `Application::UnhandledException` | `Application.UnhandledException` |
| ETL to text | `tracerpt` (CLI) | `tracerpt` (CLI) |

## 8. Limits

- No in-process reader. ETL only. Text needs `tracerpt` or WPA.
- `LoggingFields` write-only. A custom `ILoggingTarget` cannot see field values.
- No live text tail in the app. Live view: WPA, or `tracerpt -rt` on a real-time session (**unverified**).
- Not visible in Visual Studio Output window without the optional debugger line.
- File rollover at 256 KB. Files possibly overwritten by later sessions. Cleanup by the app.
- Duplicate channel names lose events (probe). Naming rule enforced by review.

## 9. Compared with C and plog

| | W. Windows-native | C. In-house logger | P. plog |
|---|---|---|---|
| Own code | about 30 lines | about 80 lines | setup only |
| Dependencies | none (OS) | none | header-only port |
| Text file in app | no, ETL | yes | yes |
| stdout | after run, `tracerpt` | only with handle | only with handle |
| Structured fields | yes, `LoggingFields` | no | no |
| Timing, activities, WPA | yes | no | no |
| Same API in C# | yes | no | no |
| Test capture | ETL plus `tracerpt` | in-memory vector | custom `IAppender` |
| Overhead with no listener | `IsEnabled` check only | level check, then sink writes | level check, then appender writes |
| Main risk | tooling to read logs | own code to keep small | stream macros, slow upstream |

```mermaid
flowchart TD
    Q1{Human-readable text file written by the app required?}
    Q1 -- No --> Q2{tracerpt step acceptable in test and CI scripts?}
    Q1 -- Yes --> C[C. In-house logger]
    Q2 -- Yes --> W[W. Windows-native]
    Q2 -- No --> C
    W --> Q3{Visual Studio Output window needed?}
    Q3 -- Yes --> WD[W plus Debug-only OutputDebugStringW]
    Q3 -- No --> WN[W only]
```

## 10. Recommendation

- **W, with the Debug-only debugger line**, if ETL plus `tracerpt` is acceptable for files and tests.
  - Fits "Windows features first", "same API in C#", "minimum library use".
  - Least own code. Structured events and activities for free.
- **C** only if an app-written text file or live stdout is a hard requirement.
- W and C combine later: C's sinks behind `log_format`. No call-site change.

## 11. Migration (after approval)

1. `Log.h`, `Log.cpp` in Shared1: `shared1_log`, `log_format`. `app_log` in App1. `shared2_log` in Shared2.
2. `FileLoggingSession` start in `App::OnLaunched`. Close on exit.
3. Replacement of the 14 `spdlog::` calls and the `App1/pch.cpp` setup. Shared2 `OutputDebugStringW` calls to `shared2_log`.
4. Removal of `spdlog` from [vcpkg.json](../vcpkg.json) and `SPDLOG_USE_STD_FORMAT`. Check: no `spdlogd.dll`, `fmtd.dll` in `AppX`.
5. Deletion of `NullLoggingChannel`, `StreamLoggingChannel` from [Shared1/pch.h](../Shared1/pch.h). Update of [developer-concerns.md](../developer-concerns.md) and [TODO.md](../TODO.md).
6. UITests capture script (WPR or `logman` plus `tracerpt`) when the first log-based UI test exists.

## 12. Open questions

1. Is ETL plus `tracerpt` acceptable as the only file format?
2. Is the Visual Studio Output window line wanted in Debug builds?
3. First test route: App1 ETL files after close, or WPR/`logman` around the run?
4. Capture rights on CI and dev machines: admin or Performance Log Users?

## 13. Verification status

| Claim | Status |
|---|---|
| Channel, session, `SaveToFileAsync`, unpackaged, not admin | C# probe on this machine |
| `tracerpt` decodes names, fields, levels, opcodes, Unicode | C# probe plus `tracerpt -of XML` |
| `Get-WinEvent` cannot read the saved ETL | probe |
| `FileLoggingSession` needs package identity | probe, `0x80073D54` |
| Duplicate channel names lose events | probe |
| Same calls work in C++/WinRT | API docs; not built in this repo |
| `FileLoggingSession` inside packaged App1 | **unverified** |
| WPR/`logman` capture without admin | **unverified** |
| Activity Stop on final release without `Close()` | **unverified** |
| `tracerpt -rt` live view | **unverified** |
