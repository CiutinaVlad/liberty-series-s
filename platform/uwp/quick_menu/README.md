# Series S quick menu + performance overlay

Written in the cloud on 2026-12-12, wired on the laptop branch for 0.2.38.0:
- `platform/common/lss_gamepad_overlay.cpp` owns the menu and the HUD: View + Menu
  (0.6 s) toggles the menu, F6 on PC (arrows / Enter / Backspace / S save / R default
  while it is open). The game gets no controller input while the menu is open.
- It saves to ReXApp's `config_path_`, the data root's `native.toml` that boot loads.
  The boot code no longer overwrites a saved file (it used to, every start).
- `gpu_frame_timer.cpp` is built into rexgpu-xenos.dll (patch 0011 CMake, hooks in
  patch 0024) and exports `LssGpuFrameMs()` for the HUD.

Original wiring notes:
1. Add `quick_menu.cpp` to the gta4-recomp UWP target.
2. Where View+Menu currently opens `rex::ui::SettingsDialog`, open
   `QuickMenu` instead on Xbox (keep the full list on PC / behind a
   "More settings" entry later).
3. Each frame, fill `QuickMenuPad` from the XInput/Windows.Gaming.Input state
   the View+Menu hook already reads, call `SetPad`, and swallow that input so
   the game doesn't also see it.
4. Pass a writable save path, e.g. `E:\LibertyRecomp\native.toml` (USB) or
   `ApplicationData::Current().LocalFolder() / "native.toml"`, and make sure
   boot reads the same file.

Performance overlay (`perf_hud.*`), toggled from the quick menu
("Performance overlay": Off / FPS / FPS + CPU/GPU), hot reload:
5. Add `perf_hud.cpp`; create one `PerfHud` at startup and draw it every host
   frame after the game image (it hides itself when off).
6. GPU numbers need `GpuFrameTimer` in the D3D12 command processor: `Init`
   with device + direct queue, `Begin` on the first command list of a guest
   frame, `End(cmd, fence_value)` before the frame's last submit, and
   `Poll(fence->GetCompletedValue())` once per frame. Without it the overlay
   shows "GPU --" and everything else still works.
7. CPU % is whole-process CPU over all cores the app can see.

`resolution_scale` 2x will still crash until the scaled-resolve buffers stop
using reserved (tiled) resources; see docs/CLOUD-RESEARCH-2026-12-12.md.
