> **Status 2026-11-29:** build 0.2.37.0 is installed on the Series S and boots/plays (720p, 8x/16x filtering, FSR upscale, ~31-48 fps).
> Open: crash on Back in the pause menu (Device Portal crash dumps enabled for 0.2.37.0), first-time shader stutter, 2x resolution blocked by a driver break in scaled-resolve tiled memory.
> Saves go to E:\LibertyRecomp\saves (safehouse bed / autosave); not yet confirmed written.

# Trying the GTA IV UWP build on the Series S (first test)

Package (built 2026-11-28, untested on hardware):

- `build\gta4_uwp\LibertySeriesS_GTA4_x64.msix` (app)
- `build\gta4_uwp\Microsoft.VCLibs.x64.14.00.appx` (C++ runtime it needs)

What is in it: the recompiled game + RexGlue runtime, DirectX 12 (Xenos GPU emulation),
CoreWindow UI, XInput controllers, XAudio2 sound. No game data.

## 1. Console setup (once)

1. Activate Dev Mode (Dev Mode Activation app from the Microsoft Store), reboot into Dev Home.
2. In Dev Home turn on **Remote Access** (Device Portal) and note the address.

## 2. Install

1. Open `https://<console-ip>:11443` in a browser, sign in.
2. **Add** -> pick the `.msix`; on the next page add the VCLibs `.appx` as a dependency.
3. In Dev Home select *Liberty Series S (GTA IV)* -> View details -> **App type: Game**
   (needed for the 5 GB memory budget).

## 3. Game data

The app looks for `<root>\game\default.xex` in this order:

1. its LocalState folder: `LocalState\LibertyRecomp\game\...`
   (Device Portal -> File Explorer -> LocalAppData -> the package -> LocalState)
2. a USB drive: `<drive>:\LibertyRecomp\game\...`

Copy the whole folder `D:\liberty-data\game` (6.7 GB, TU8 already applied) there.
LocalState is the safer first try: UWP apps may not be allowed to open USB paths
directly; if the USB route fails, use LocalState.

## 4. If it fails

Note what you see (immediate return to Home, black screen, crash after N seconds).
Device Portal -> Crash data / ETW can capture a dump.

## Laptop test instead (needs one setting, your choice)

Either turn on **Developer Mode** (Settings -> System -> For developers) and run
`Add-AppxPackage -Register build\gta4_uwp_layout\AppxManifest.xml`, or trust
`build\gta4_uwp\LibertySeriesS-Dev.cer` in *Local Machine -> Trusted People* and
double-click the `.msix`. For the laptop, the app reads `D:\liberty-data`; grant app
packages access once with
`icacls D:\liberty-data /grant "*S-1-15-2-1:(OI)(CI)M" /T`.

## Status (2026-11-29, build 0.2.28.0)

Works on the Series S (Dev Mode, App type Game): boots, intro cutscene and gameplay
render with sound; car bodies draw. Deploy/test from the laptop with
`scripts\xbox_deploy.ps1 [-WaitSeconds N]` (build, install, launch, pull gta4.log);
console screenshots: Device Portal `/ext/screenshot?download=true`.

Xbox-specific fixes (all in `platform/uwp/corewindow_main.cpp` env settings + patches 0016-0023):
- Picture never reached the TV: presenter waited for an HMONITOR (none on CoreWindow).
- GPU hang with DXBC `switch` control flow: `REX_DXBC_SWITCH=false` (if-chains).
- Driver compiler crash (DRIVER_INTERNAL_ERROR) on big shaders using `continue`-based
  jump dispatch: forward jumps are now emitted without `continue` (`LSS_NO_CONTINUE`);
  remaining ones over 40 KB are skipped (`LSS_MAX_SHADER_BYTES`, `LSS_SKIP_ONLY_JUMPS`).
- Texture cache limits lowered, tiled shared memory off, shader cache on again (0.2.27.0).
- Exceptions in UI callbacks are caught and written to LocalState\crash.txt (0.2.28.0).

Left to do:
- Settings overlay (View+Menu) crashed in 0.2.26.0: needs the crash.txt from 0.2.28.0.
- Stutter: first-time shader compiles (cache helps on later runs); freezes/crashes in
  gameplay not diagnosed yet (logging was off by mistake in 0.2.23-0.2.27).
- 1080p internal resolution needs fractional resolution scale (only integer 2x = 1440p
  exists); 60 fps needs a patch for the game's 30 fps lock.

### Update (build 0.2.34.0)
- Logging: REX_DIAGNOSTICS must stay true (false also stops the log file); categories
  limited to "logging" so the native trace/profiler/presenter hooks no longer cost CPU.
- FPS counter in gta4.log (LSS_FPS): intro runs 31-38 fps at 1280x720.
- Shader cache: ~370 pipelines are recreated at every launch (~66 s, at boot); the D3D12
  pipeline library that would persist them is not supported on Xbox (removes the device).
- Visuals: native.toml with "# lss-xbox" marker: 8x/16x anisotropic filtering, FSR upscale.
- Pause-menu exit crash: no log/crash record; Device Portal crash dumps are enabled for
  the package; read a dump with scripts/dump_info.py.
