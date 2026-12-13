using System.Diagnostics;
using FlaUI.Core;
using FlaUI.Core.AutomationElements;
using FlaUI.Core.Conditions;
using FlaUI.UIA3;

namespace UITests;

/// <summary>Registers the built App1 package once, then launches a fresh instance per test.</summary>
[TestClass]
public abstract class AppFixture
{
    const string AppId = "App";
    static string? s_aumid;

    UIA3Automation? _automation;
    Application? _app;

    protected Window MainWindow { get; private set; } = null!;
    protected ConditionFactory By => _automation!.ConditionFactory;
    protected Process AppProcess => Process.GetProcessById(_app!.ProcessId);

    [AssemblyInitialize]
    public static void RegisterApp(TestContext _)
    {
        // APP1_AUMID lets CI point at an already registered package.
        s_aumid = Environment.GetEnvironmentVariable("APP1_AUMID");
        if (s_aumid is not null)
            return;

        var root = AppContext.BaseDirectory;
        while (root is not null && !File.Exists(Path.Combine(root, "windows-experiment.sln")))
            root = Path.GetDirectoryName(root.TrimEnd(Path.DirectorySeparatorChar));
        Assert.IsNotNull(root, "windows-experiment.sln not found above the test binaries");

        var configuration = Environment.GetEnvironmentVariable("APP1_CONFIGURATION") ?? "Debug";
        var psi = new ProcessStartInfo("powershell.exe")
        {
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            ArgumentList =
            {
                "-NoProfile", "-ExecutionPolicy", "Bypass",
                "-File", Path.Combine(root, "scripts", "register-app.ps1"),
                "-Project", "App1", "-Configuration", configuration,
            },
        };
        using var ps = Process.Start(psi)!;
        // Drain stderr concurrently: a full stderr pipe would block the script while we wait on stdout.
        var stderrTask = ps.StandardError.ReadToEndAsync();
        var stdout = ps.StandardOutput.ReadToEnd();
        ps.WaitForExit();
        var stderr = stderrTask.Result;
        Assert.AreEqual(0, ps.ExitCode, $"register-app.ps1 failed: {stderr}");

        var family = stdout.Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries).Last();
        s_aumid = $"{family}!{AppId}";
    }

    [TestInitialize]
    public void LaunchApp()
    {
        _automation = new UIA3Automation();
        _app = Application.LaunchStoreApp(s_aumid!);
        MainWindow = _app.GetMainWindow(_automation, TimeSpan.FromSeconds(30))
            ?? throw new AssertFailedException("App1 did not show a main window");
        // The window frame is shown before the XAML content is ready for input.
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByAutomationId("SettingsItem")) is not null, "NavigationView did not load", seconds: 30);
    }

    [TestCleanup]
    public void CloseApp()
    {
        _app?.Close();
        _app?.Dispose();
        _automation?.Dispose();
    }

    protected AutomationElement Find(string automationId) =>
        MainWindow.FindFirstDescendant(By.ByAutomationId(automationId))
        ?? throw new AssertFailedException($"No element with AutomationId '{automationId}'");

    protected AutomationElement FindText(string text) =>
        MainWindow.FindFirstDescendant(By.ByName(text))
        ?? throw new AssertFailedException($"No element named '{text}'");

    /// <summary>Presses a button through UIA; repeated mouse clicks on the same spot are dropped by the XAML button.</summary>
    protected void Press(string automationId) => Find(automationId).Patterns.Invoke.Pattern.Invoke();

    /// <summary>Selects a NavigationView entry by its visible name or AutomationId (the Settings item's name is localized).</summary>
    protected void Navigate(string nameOrId) =>
        (MainWindow.FindFirstDescendant(By.ByName(nameOrId).Or(By.ByAutomationId(nameOrId)))
        ?? throw new AssertFailedException($"No navigation item '{nameOrId}'")).Patterns.SelectionItem.Pattern.Select();
}

static class Retry
{
    public static void Until(Func<bool> condition, string failure, int seconds = 10)
    {
        var deadline = DateTime.UtcNow.AddSeconds(seconds);
        while (!condition())
        {
            if (DateTime.UtcNow > deadline)
                Assert.Fail(failure);
            Thread.Sleep(100);
        }
    }
}
