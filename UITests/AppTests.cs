namespace UITests;

[TestClass]
public sealed class AppTests : AppFixture
{
    [TestMethod]
    public void MainWindow_IsShown()
    {
        StringAssert.Contains(MainWindow.Title, "WinUI");
        Assert.IsNotNull(FindText("Test1"));
        Assert.IsNotNull(FindText("Support"));
        Assert.IsNotNull(Find("SettingsItem"));
    }

    [TestMethod]
    [DataRow("Test1", "Test Page 1")]
    [DataRow("Support", "Frequently Asked Questions")]
    [DataRow("SettingsItem", "Application Settings")]
    public void Navigation_ShowsPage(string menuItem, string pageText)
    {
        Navigate(menuItem);
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByName(pageText)) is not null,
            $"'{pageText}' was not shown after selecting '{menuItem}'", seconds: 15);
    }

    [TestMethod]
    public void TestPage_ButtonUpdatesStatusAfterReturning()
    {
        Navigate("Test1");
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByAutomationId("TestButton")) is not null, "Test1 page not shown", seconds: 15);
        Retry.Until(() => Find("GraphicsStatusText").Name.StartsWith("Graphics: frame "), "Test1 did not render a frame");
        Navigate("Support");
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByName("Frequently Asked Questions")) is not null, "Could not leave Test1");
        Navigate("Test1");
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByAutomationId("TestButton")) is not null, "Could not reopen Test1");
        Retry.Until(() => Find("GraphicsStatusText").Name.StartsWith("Graphics: frame "), "Test1 did not render after returning");
        var before = Find("StatusTextBlock").Name;
        Press("TestButton");
        Retry.Until(() => Find("StatusTextBlock").Name.StartsWith("TestPage1 has"),
            $"status text stayed '{before}' after the click");
    }

    [TestMethod]
    public void TestPage_ResizesRenderedBuffers()
    {
        Navigate("Test1");
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByAutomationId("GraphicsStatusText")) is not null,
            "Test1 page not shown");
        MainWindow.Patterns.Transform.Pattern.Resize(900, 650);
        Retry.Until(() => Find("GraphicsStatusText").Name.StartsWith("Graphics: frame "), "No rendered frame");
        var before = Find("GraphicsStatusText").Name;
        var oldSize = System.Text.RegularExpressions.Regex.Match(before, @"\((\d+) x (\d+)\)").Value;
        MainWindow.Patterns.Transform.Pattern.Resize(1100, 800);
        Retry.Until(() =>
        {
            var status = Find("GraphicsStatusText").Name;
            var size = System.Text.RegularExpressions.Regex.Match(status, @"\((\d+) x (\d+)\)").Value;
            return status.StartsWith("Graphics: frame ") && size.Length > 0 && size != oldSize;
        }, "Rendered buffer dimensions did not change after resizing");
    }

    [TestMethod]
    public void TestPage_EmitsPixEventsWhileRendering()
    {
        Navigate("Test1");
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByAutomationId("GraphicsStatusText")) is { } status
            && status.Name.StartsWith("Graphics: frame "), "Test1 did not render a frame", seconds: 15);
        // Rendered frames went through PIX markers; they are captured when PIX attaches to this process.
        using var app = AppProcess;
        var pix = app.Modules.Cast<System.Diagnostics.ProcessModule>()
            .SingleOrDefault(m => m.ModuleName.StartsWith("WinPixEventRuntime", StringComparison.OrdinalIgnoreCase));
        Assert.IsNotNull(pix, "App1 did not load WinPixEventRuntime while rendering");
        Assert.AreEqual("WinPixEventRuntime.dll", pix.ModuleName, "the UAP variant needs the *_APP CRT");
        StringAssert.StartsWith(pix.FileName, Path.GetDirectoryName(app.MainModule!.FileName)!,
            "WinPixEventRuntime.dll must be packaged next to App1.exe");
    }

    [TestMethod]
    public void Settings_CounterIncrementDecrementReset()
    {
        Navigate("SettingsItem");
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByAutomationId("ResetCounterButton")) is not null, "Settings page not shown", seconds: 15);

        string Counter() => Find("CounterTextBlock").Name;

        Press("ResetCounterButton");
        Retry.Until(() => Counter() == "0", "reset did not zero the counter");

        Press("IncrementButton");
        Press("IncrementButton");
        Retry.Until(() => Counter() == "2", "two increments should give 2");

        Press("DecrementButton");
        Retry.Until(() => Counter() == "1", "decrement should give 1");

        Press("ResetCounterButton");
        Retry.Until(() => Counter() == "0", "reset did not zero the counter");

        // The counter is unsigned, so it must stay at 0.
        Press("DecrementButton");
        Assert.AreEqual("0", Counter());
    }
}
