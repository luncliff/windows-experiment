<#
.SYNOPSIS
    Run MSBuild to generate the .msixbundle of the single-project MSIX (App1)
    The package is unsigned unless -CertificateThumbprint is given.

.EXAMPLE
    PS> publish.ps1 -OutDir "$(Get-Location)/outputs"
#>
param
(
    [Parameter(Mandatory = $true)][String]$OutDir,
    [String]$Configuration = "Debug",
    [String]$ProjectPath = "$PSScriptRoot/../App1/App1.vcxproj",
    [String]$CertificateThumbprint
)

$msbuildArgs = @(
    (Resolve-Path $ProjectPath).Path, "-restore", "-nologo", "-nodeReuse:true",
    "-p:Platform=x64", "-p:Configuration=$Configuration",
    "-p:GenerateAppxPackageOnBuild=true",
    "-p:AppxBundle=Always",
    "-p:UapAppxPackageBuildMode=SideloadOnly",
    "-p:AppxBundlePlatforms=x64",
    "-p:AppxPackageDir=$OutDir\"
)
if ($CertificateThumbprint) {
    $msbuildArgs += "-p:AppxPackageSigningEnabled=true", "-p:PackageCertificateThumbprint=$CertificateThumbprint"
} else {
    $msbuildArgs += "-p:AppxPackageSigningEnabled=false"
}

& MSBuild @msbuildArgs
exit $LASTEXITCODE
