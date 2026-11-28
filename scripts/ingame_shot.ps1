# Starts the PC build, taps Enter/Space to skip the intro, and saves screenshots of the
# game window at intervals, to compare render settings in-game.
# Usage: ingame_shot.ps1 -Name rov -GameArgs '--anisotropic_override=0' -Minutes 5
param([string]$Name = "default", [string]$GameArgs = "", [int]$Minutes = 5)
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "upstream\LibertyRecomp\out\build\x64-Clang-Release\gta4_desktop"
$env:LIBERTY_RECOMP_ROOT = "D:\liberty-data"
$env:LSS_FPS_LOG = "1"
Add-Type @"
using System; using System.Runtime.InteropServices;
public class LssWin2 {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  public struct RECT { public int L, T, R, B; }
}
"@
Add-Type -AssemblyName System.Drawing
function Tap([byte]$vk) { [LssWin2]::keybd_event($vk, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 120; [LssWin2]::keybd_event($vk, 0, 2, [UIntPtr]::Zero) }
function Shot($p, $tag) {
  $h = $p.MainWindowHandle; $r = New-Object LssWin2+RECT; [LssWin2]::GetWindowRect($h, [ref]$r) | Out-Null
  $bmp = New-Object Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T); $g = [Drawing.Graphics]::FromImage($bmp)
  $dc = $g.GetHdc(); [LssWin2]::PrintWindow($h, $dc, 2) | Out-Null; $g.ReleaseHdc($dc)
  $out = Join-Path $root "build\ingame_${Name}_$tag.png"; $bmp.Save($out); $out
}
$sa = @{ FilePath = "$bin\gta4_desktop.exe"; WorkingDirectory = $bin; PassThru = $true; RedirectStandardError = (Join-Path $root "build\ingame_$Name.txt") }
if ($GameArgs) { $sa.ArgumentList = $GameArgs }
$p = Start-Process @sa
$end = (Get-Date).AddMinutes($Minutes); $i = 0
while ((Get-Date) -lt $end) {
  Start-Sleep -Seconds 20; $p.Refresh(); if ($p.HasExited) { "exited (0x{0:X})" -f $p.ExitCode; break }
  [LssWin2]::SetForegroundWindow($p.MainWindowHandle) | Out-Null; Start-Sleep -Milliseconds 300
  Tap 0x0D; Tap 0x20   # Enter, Space: skip cutscenes / confirm
  $i++; if ($i % 3 -eq 0) { Shot $p ("{0:D2}" -f $i) }
}
if (-not $p.HasExited) { Shot $p "final"; Stop-Process $p -Force }
