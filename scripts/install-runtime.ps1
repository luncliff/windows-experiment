<#
.SYNOPSIS
    Install the Windows App Runtime framework packages (x64) that App1 and UnitTestApp1 depend on.
    Needs the NuGet packages to be restored first (msbuild -restore).
#>
$dir = Get-ChildItem "$env:USERPROFILE\.nuget\packages\microsoft.windowsappsdk.runtime\*\tools\MSIX\win10-x64" -Directory |
    Sort-Object { [version]$_.Parent.Parent.Parent.Name } | Select-Object -Last 1
if (-not $dir) { throw "Microsoft.WindowsAppSDK.Runtime is not restored. Run msbuild -restore first." }

# The framework package first, then the helper packages that depend on it
foreach ($name in 'Microsoft.WindowsAppRuntime.2', 'Microsoft.WindowsAppRuntime.Main.2', 'Microsoft.WindowsAppRuntime.Singleton.2', 'Microsoft.WindowsAppRuntime.DDLM.2') {
    Add-AppxPackage -Path (Join-Path $dir.FullName "$name.msix")
}
