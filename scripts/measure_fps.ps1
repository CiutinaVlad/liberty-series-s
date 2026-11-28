# Runs the PC build for a while with LSS_FPS_LOG=1 and reports the guest frame rate
# (average of the samples after the warm-up), to compare settings.
# Usage: measure_fps.ps1 -Name rtv -GameArgs '--render_target_path_d3d12=rtv'
param([string]$Name = "default", [string]$GameArgs = "", [int]$Seconds = 100, [int]$WarmupSamples = 20)
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "upstream\LibertyRecomp\out\build\x64-Clang-Release\gta4_desktop"
$env:LIBERTY_RECOMP_ROOT = "D:\liberty-data"
$env:LSS_FPS_LOG = "1"
$log = Join-Path $root "build\fps_$Name.txt"
$startArgs = @{ FilePath = "$bin\gta4_desktop.exe"; WorkingDirectory = $bin; PassThru = $true;
                RedirectStandardError = $log }
if ($GameArgs) { $startArgs.ArgumentList = $GameArgs }
$p = Start-Process @startArgs
if (-not $p.WaitForExit($Seconds * 1000)) { Stop-Process $p -Force }
$samples = Select-String $log -Pattern 'LSS_FPS ([\d.]+)' | % { [double]$_.Matches[0].Groups[1].Value }
$used = $samples | Select-Object -Skip $WarmupSamples
if (-not $used) { "$Name : no samples (exited?)"; return }
"{0,-12} avg {1:N1} fps  min {2:N1}  max {3:N1}  ({4} samples)" -f $Name,
  ($used | Measure -Average).Average, ($used | Measure -Minimum).Minimum, ($used | Measure -Maximum).Maximum, $used.Count
