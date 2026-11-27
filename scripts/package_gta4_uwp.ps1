# Packages the UWP build of the GTA IV app (out\build\x64-Clang-Release-UWP) into a signed
# .msix for Xbox Dev Mode (and laptop testing). Game data is NOT in the package: the app
# looks for <root>\game\default.xex in LocalState\LibertyRecomp, X:\LibertyRecomp on a
# USB drive, or D:\liberty-data (laptop).
#
# Usage: powershell -ExecutionPolicy Bypass -File scripts\package_gta4_uwp.ps1
param([string]$Preset = "x64-Clang-Release")
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "upstream\LibertyRecomp\out\build\$Preset-UWP\gta4_desktop"
$layout = Join-Path $root "build\gta4_uwp_layout"
$out = Join-Path $root "build\gta4_uwp"
if (-not (Test-Path "$bin\gta4_desktop.exe")) { throw "Build the UWP variant first: build_upstream.ps1 -Uwp" }

# Windows SDK tools.
$sdkBin = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Directory |
    Where-Object { Test-Path "$($_.FullName)\x64\makeappx.exe" } | Sort-Object Name -Descending | Select-Object -First 1
$makeappx = "$($sdkBin.FullName)\x64\makeappx.exe"
$signtool = "$($sdkBin.FullName)\x64\signtool.exe"

# Layout: binaries + manifest + assets.
Remove-Item $layout -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$layout\Assets", $out | Out-Null
Copy-Item "$bin\*.exe", "$bin\*.dll" $layout
Remove-Item "$layout\gta4_install_cli.exe" -ErrorAction SilentlyContinue
Copy-Item "$root\platform\uwp\gta4\AppxManifest.xml" $layout
Copy-Item "$root\platform\uwp\Assets\*" "$layout\Assets"

# Test certificate (same one as the blank app).
$subject = "CN=LibertySeriesS-Dev"
$cert = Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } |
    Sort-Object NotAfter -Descending | Select-Object -First 1
if (-not $cert) {
    $cert = New-SelfSignedCertificate -Type Custom -Subject $subject -KeyUsage DigitalSignature `
        -FriendlyName "Liberty Series S dev signing" -CertStoreLocation Cert:\CurrentUser\My `
        -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
}
Export-Certificate -Cert $cert -FilePath "$out\LibertySeriesS-Dev.cer" | Out-Null

$msix = "$out\LibertySeriesS_GTA4_x64.msix"
& $makeappx pack /o /d $layout /p $msix | Select-Object -Last 2
if ($LASTEXITCODE) { throw "makeappx failed" }
& $signtool sign /fd SHA256 /sha1 $cert.Thumbprint $msix | Select-Object -Last 1
if ($LASTEXITCODE) { throw "signtool failed" }

# VCLibs runtime package the app depends on (install it before the .msix).
$vclibs = Get-ChildItem "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10\ExtensionSDKs\Microsoft.VCLibs" -Recurse `
    -Filter "Microsoft.VCLibs.x64.14.00.appx" -ErrorAction SilentlyContinue | Where-Object FullName -match 'Retail' | Select-Object -First 1
if ($vclibs) { Copy-Item $vclibs.FullName $out }

Write-Host "`nPackage: $msix"
Write-Host "Dependency: $out\Microsoft.VCLibs.x64.14.00.appx"
Write-Host "Certificate: $out\LibertySeriesS-Dev.cer (laptop: trust it in Local Machine > Trusted People)"
