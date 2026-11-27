# Configure and build the UWP package for Xbox Series X|S Dev Mode.
# Usage: .\scripts\package.ps1 [-Configuration Release|Debug]
param([string]$Configuration = "Release")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# The blank app (milestone 4a) does not need the LibertyRecomp submodule (~1.5 GB+).
# Fetch it only when you start on the game: git submodule update --init --depth 1

cmake --preset uwp-x64
cmake --build --preset ("uwp-x64-" + $Configuration.ToLower())

$appx = Get-ChildItem -Recurse -Path "build/uwp-x64" -Include *.appx, *.msix -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($appx) {
    Write-Host "`nPackage: $($appx.FullName)"
    Write-Host "Install it via Device Portal (https://<console-ip>:11443) or deploy from Visual Studio. See docs/DEVMODE.md."
} else {
    Write-Host "`nBuild finished but no .appx was found. Open build/uwp-x64/LibertySeriesS.sln and use"
    Write-Host "Project > Publish > Create App Packages (sideloading, x64), or deploy with F5 to Remote Machine."
}
