# Liberty Series S: package the UWP build, install it on the Xbox (Dev Mode Device
# Portal), launch it, optionally wait and pull LocalState\gta4.log back.
# Usage: xbox_deploy.ps1 [-Xbox 192.168.1.73] [-NoPackage] [-WaitSeconds 120]
param([string]$Xbox = "192.168.1.73", [switch]$NoPackage, [int]$WaitSeconds = 0)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$x = "https://${Xbox}:11443"
$jar = "$env:TEMP\xdp_cookies.txt"
if (-not $NoPackage) { & "$PSScriptRoot\package_gta4_uwp.ps1" | Select-Object -Last 2 }
$version = ([xml](Get-Content "$root\platform\uwp\gta4\AppxManifest.xml")).Package.Identity.Version
$pfn = "LibertySeriesS.GTA4_${version}_x64__wksgsbbmyn0za"

Remove-Item $jar -EA 0
curl.exe -k -s -m 10 -c $jar -o NUL "$x/api/os/info"
$tok = (Get-Content $jar | Select-String 'CSRF-Token\s+(\S+)$').Matches.Groups[1].Value
Push-Location "$root\build\gta4_uwp"
try {
  curl.exe -k -s -m 900 -b $jar -H "X-CSRF-Token: $tok" -X POST `
    "$x/api/app/packagemanager/package?package=LibertySeriesS_GTA4_x64.msix" `
    -F "LibertySeriesS_GTA4_x64.msix=@LibertySeriesS_GTA4_x64.msix" `
    -F "Microsoft.VCLibs.x64.14.00.appx=@Microsoft.VCLibs.x64.14.00.appx" `
    -F "LibertySeriesS-Dev.cer=@LibertySeriesS-Dev.cer" -w " upload HTTP %{http_code}`n"
} finally { Pop-Location }
for ($i = 0; $i -lt 60; $i++) {
  $s = curl.exe -k -s -m 20 -b $jar "$x/api/app/packagemanager/state" -w " HTTP%{http_code}"
  if ($s -notmatch 'HTTP204') { "install: $s"; break }
  Start-Sleep 5
}
$appid = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes("LibertySeriesS.GTA4_wksgsbbmyn0za!App"))
$pkg = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($pfn))
curl.exe -k -s -m 30 -b $jar -H "X-CSRF-Token: $tok" -H "Content-Length: 0" -X POST "$x/api/taskmanager/app?appid=$appid&package=$pkg" -w "launch HTTP %{http_code}`n"
if ($WaitSeconds -gt 0) {
  Start-Sleep $WaitSeconds
  $log = "$root\build\xbox_gta4_$version.log"
  curl.exe -k -s -m 60 -b $jar "$x/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$pfn&path=%5CLocalState&filename=gta4.log" -o $log
  "log: $log"
  Select-String -Path $log -Pattern 'device removed|DEVICE_HUNG|FPS|fps=' | Select-Object -Last 5 | % { $_.Line.Substring(0, [math]::Min(200, $_.Line.Length)) }
}
