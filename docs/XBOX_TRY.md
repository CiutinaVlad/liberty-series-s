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
