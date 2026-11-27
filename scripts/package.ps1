# Configure and build the UWP package for Xbox Series X|S Dev Mode.
# Usage: .\scripts\package.ps1 [-Configuration Release|Debug] [-Preset uwp-x64|uwp-x64-vs2026]
param(
    [string]$Configuration = "Release",
    [string]$Preset = ""   # empty = pick from the installed Visual Studio
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# The blank app (milestone 4a) does not need the LibertyRecomp submodule (~1.5 GB+).
# Fetch it only when you start on the game: git submodule update --init --depth 1

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
function Find-VS([string]$range, [string[]]$components) {
    if (-not (Test-Path $vswhere)) { return $null }
    $vsArgs = @("-version", $range, "-products", "*", "-latest", "-property", "installationPath")
    foreach ($c in $components) { $vsArgs += @("-requires", $c) }
    $p = & $vswhere @vsArgs
    if ($p) { return ($p | Select-Object -First 1) }
    return $null
}

$uwp = "Microsoft.VisualStudio.ComponentGroup.UWP.VC"
$clang = "Microsoft.VisualStudio.Component.VC.Llvm.ClangToolset"
$vsPath = $null
if (-not $Preset) {
    $vsPath = Find-VS "[17,18)" @($uwp, $clang)
    if ($vsPath) { $Preset = "uwp-x64" }
    else {
        $vsPath = Find-VS "[18,19)" @($uwp)
        if ($vsPath) {
            $Preset = "uwp-x64-vs2026"
            Write-Warning "VS 2022 with UWP C++ + clang-cl not found; using VS 2026 with MSVC (blank app only)."
        } else {
            throw "No Visual Studio with the UWP C++ tools found. Install VS 2022 with 'Universal Windows Platform development' (C++ tools) and 'C++ Clang tools'."
        }
    }
}

# cmake: PATH first, then the copy bundled with Visual Studio.
$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    if (-not $vsPath) { $vsPath = Find-VS "[17,19)" @() }
    $cmake = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if (-not (Test-Path $cmake)) { throw "cmake not found on PATH or in $vsPath" }
}

# Test signing certificate; its subject must match Publisher in Package.appxmanifest.
$subject = "CN=LibertySeriesS-Dev"
$cert = Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $subject -and $_.NotAfter -gt (Get-Date) -and $_.HasPrivateKey } |
    Sort-Object NotAfter -Descending | Select-Object -First 1
if (-not $cert) {
    Write-Host "Creating test signing certificate $subject in Cert:\CurrentUser\My"
    $cert = New-SelfSignedCertificate -Type Custom -Subject $subject -KeyUsage DigitalSignature `
        -FriendlyName "Liberty Series S dev signing" -CertStoreLocation Cert:\CurrentUser\My `
        -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
}

& $cmake --preset $Preset "-DLSS_CERT_THUMBPRINT=$($cert.Thumbprint)"
if ($LASTEXITCODE) { throw "CMake configure failed ($LASTEXITCODE)" }
& $cmake --build --preset ("$Preset-" + $Configuration.ToLower())
if ($LASTEXITCODE) { throw "Build failed ($LASTEXITCODE)" }

$appx = Get-ChildItem -Recurse -Path "build/$Preset" -Include *.appx, *.msix -ErrorAction SilentlyContinue |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($appx) {
    Write-Host "`nPackage: $($appx.FullName)"
    Write-Host "Install it via Device Portal (https://<console-ip>:11443) or deploy from Visual Studio. See docs/DEVMODE.md."
} else {
    Write-Host "`nBuild finished but no .appx was found. Open build/$Preset/LibertySeriesS.sln and use"
    Write-Host "Project > Publish > Create App Packages (sideloading, x64), or deploy with F5 to Remote Machine."
}
