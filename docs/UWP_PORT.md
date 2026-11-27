# UWP / Xbox port of the RexGlue GTA IV app

Status (2026-11-28): the Windows desktop build (`gta4_desktop`, D3D12 + Xenos plugin,
shared CRT) boots GTA IV and plays the opening cutscene on the laptop at ~6-10 fps.
This document is the work list for running the same code as a UWP app on Series X|S.

## What blocks a UWP build today

`dumpbin /dependents` on the desktop binaries shows imports that do not exist for
UWP / Xbox: USER32, GDI32, IMM32, SHELL32, SETUPAPI, HID, WINMM, VERSION (all from
SDL3 and the desktop window/input/audio code), dbghelp (our diagnostics only), and the
desktop CRT (MSVCP140/VCRUNTIME140 instead of the `_app` CRT in the VCLibs package).

## Components

| # | Piece | Desktop today | UWP replacement |
|---|-------|---------------|-----------------|
| 1 | Surface + swap chain | `Win32HwndSurface`, `CreateSwapChainForHwnd` | `CoreWindowSurface`, `CreateSwapChainForCoreWindow` (D3D12 presenter) |
| 2 | Window | `window_sdl.cpp` | `window_corewindow.cpp` (C++/WinRT CoreWindow: size, visibility, close, key events) |
| 3 | App context + entry | `windowed_app_context_sdl.cpp`, `windowed_app_main_sdl.cpp` | CoreApplication `IFrameworkView`, dispatcher-driven UI loop |
| 4 | Controller input | `input/sdl` (+ `input/xinput`) | Windows.Gaming.Input driver (XInput as fallback for laptop tests) |
| 5 | Audio | `audio/sdl` | XAudio2 driver |
| 6 | App-side SDL users | button-prompt detection, Sony feedback, install dialog, voice audio | stub / compile out (`LSS_UWP`) |
| 7 | Memory | `VirtualAlloc` | `VirtualAllocFromApp` (already in `memory_win.cpp` when not desktop) |
| 8 | Files | `LIBERTY_RECOMP_ROOT` env var | `ApplicationData::LocalFolder()` or a removable-storage folder chosen at first run |
| 9 | Link | kernel32/user32/... + desktop CRT | `WindowsApp.lib` + store CRT (`lib\x64\store`), `/APPCONTAINER` |
| 10 | Package | - | `AppxManifest.xml` (Windows.Xbox + Windows.Desktop for laptop tests), MakeAppx + SignTool, VCLibs dependency |

Order: 1 -> 3 -> 2 (window on screen, presenter running) -> 9/10 (package runs on the
laptop as UWP) -> 4 -> 5 -> 8 -> Xbox Dev Mode deploy.

## Performance notes

- The Xenos plugin emulates the 360 GPU (Xenia-style). LibertyRecomp's fast
  `gta4-native` renderer is Vulkan/Metal only; porting it to D3D12 is the fallback if
  the Series S is too slow with Xenos.
- Turn off diagnostics/Tracy for measurements.
