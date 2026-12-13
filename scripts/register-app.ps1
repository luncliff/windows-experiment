<#
.SYNOPSIS
    Stage the loose MSIX layout of a built project from its .build.appxrecipe and register it (needs Developer Mode).
.EXAMPLE
    ./scripts/register-app.ps1 -Project App1 -Configuration Debug
#>
param(
    [string]$Project = 'App1',
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [ValidateSet('x64', 'ARM64')][string]$Platform = 'x64'
)
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot
$recipe = Join-Path $root "$Platform\$Configuration\$Project\$Project.build.appxrecipe"
if (-not (Test-Path $recipe)) { throw "Build $Project first: $recipe not found" }

[xml]$xml = Get-Content $recipe
$layout = $xml.SelectSingleNode("//*[local-name()='LayoutDir']").InnerText
$files = $xml.SelectNodes("//*[local-name()='AppXManifest' or local-name()='AppxPackagedFile']")

Get-Process -Name $Project -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$layout\*" } | Stop-Process -Force
Remove-Item $layout -Recurse -Force -ErrorAction SilentlyContinue
foreach ($f in $files) {
    $src = [uri]::UnescapeDataString($f.GetAttribute('Include'))
    $dst = Join-Path $layout $f.SelectSingleNode("*[local-name()='PackagePath']").InnerText
    New-Item -ItemType Directory -Force -Path (Split-Path $dst) | Out-Null
    Copy-Item $src $dst -Force
}

Add-AppxPackage -Register (Join-Path $layout 'AppxManifest.xml') -ForceUpdateFromAnyVersion
$name = $xml.SelectSingleNode("//*[local-name()='PackageIdentityName']").InnerText
Get-AppxPackage -Name $name | Select-Object -ExpandProperty PackageFamilyName
