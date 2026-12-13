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
    public void TestPage_ButtonUpdatesStatus()
    {
        Navigate("Test1");
        Retry.Until(() => MainWindow.FindFirstDescendant(By.ByAutomationId("TestButton")) is not null, "Test1 page not shown", seconds: 15);
        var before = Find("StatusTextBlock").Name;
        Press("TestButton");
        Retry.Until(() => Find("StatusTextBlock").Name.StartsWith("TestPage1 has"),
            $"status text stayed '{before}' after the click");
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
