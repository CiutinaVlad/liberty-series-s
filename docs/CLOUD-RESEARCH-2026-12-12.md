# Cloud research, 2026-12-12 (no laptop, no console)

Read against upstream LibertyRecomp at the pinned `1922957d` (ReXGlue in
`glue/rexglue-sdk-main`). The laptop branch may have changed some of this;
check each point there first.

## 1. "I change the resolution but it stays 720p"

- `resolution_scale` (and `draw_resolution_scale_x/y`) are integer only
  (1x = 720p, 2x = 1440p) and marked **requires restart**
  (`src/graphics/pipeline/texture/cache.cpp:66-78`). Changing it in the menu
  does nothing until the game is relaunched.
- The stock menu's "Save" writes `exe_dir/<app>.toml`
  (`include/rex/ui/overlay/settings_overlay.h`, `src/ui/rex_app.cpp:173`). On
  Xbox the exe folder is the read-only package folder, so the save most
  likely fails silently and the next boot reads the old value: 720p again.
- Fix: load and save the config from a writable place (USB
  `E:\LibertyRecomp\native.toml` or LocalState) and show "restart needed".
  The new quick menu does both.
- Even when saved, 2x will crash at boot until point 2 is done.
- Note: the TV output resolution (FSR upscale target) is separate from the
  render resolution. FSR to 4K still renders at 720p.

## 2. Making 1440p (2x) work

The 2x crash dump pointed at memory mapping. Confirmed in code: with scale > 1
the D3D12 texture cache creates 2 GB **reserved (tiled) buffers** for scaled
resolves and maps 16 MB heaps into them (`src/graphics/d3d12/texture_cache.cpp`
~1087-1196, `CreateReservedResource`). That is the same feature that trapped
the Xbox GPU driver for shared memory, which we already replaced with a plain
buffer.

Plan: on Xbox, replace the reserved 2 GB buffers with **committed buffers in
small chunks** (e.g. 64 MB windows, 32 MB overlap, created only when a resolve
touches that range). A 1280x720 target at 2x is ~29 MB per resolve, so it fits
a window. Memory cost is only the ranges GTA IV actually resolves into, not
2 GB. Budget check: 5 GB UWP game limit, so cap total scaled-resolve memory
(~512 MB) and fall back to 1x on overflow.

GPU cost: intro was GPU 80-90% at 720p, so 1440p native will not hold 30 fps.
1440p is worth it only after the GPU wins below, or as "2x + lower FPS cap".
Middle ground later: 1.5x (1080p) needs fractional scaling (big job).

## 3. Running better: what to try, in order

**Biggest likely win, found second pass:** upstream's GTA IV defaults are PC
"enhanced" settings, far above what the 360 did (`gta4-recomp/src`):
draw distance **3x**, shadow distance **2x**, point-shadow cache 4096x4096,
reflections **1080p**, traffic and pedestrians **1.25x**. Unless native.toml
overrides them, Series S is rendering a much heavier game than the 360 did.
The quick menu keeps resolution and world detail separate: "Render
resolution" (720p / 1440p) + "Upscaler", and "World detail" (Xbox 360
original / Balanced / Enhanced PC), plus each world setting on its own. So
1440p + 360 world is just two picks. Test "Xbox 360 original" first.
Also `gta4_frame_limit` (30/40/60/unlocked): a steady 30 or 40 feels better
than swinging 40-50.

Cheap toggles (one build, test each; all are in the quick menu or toml):
1. `readback_memexport = false`. Default true makes the CPU wait for the GPU
   after shader memory writes, a classic stall. Watch for broken particles/
   water if GTA IV relies on it.
2. `occlusion_query_enable = false` (hot reload). Saves query readback
   syncs; may break sun flare/corona visibility.
3. `anisotropic_override = 3` (4x) instead of 16x. Series S has ~224 GB/s
   memory bandwidth; 16x on everything costs real GPU time.
4. `clear_memory_page_state = false`. Less per-frame CPU work; test for
   stale textures.
5. Confirm the app is set as **Game** (not App) in Dev Home. Apps get a
   much smaller share of GPU and memory. Our 5 GB figure suggests Game, but
   verify after each fresh install.

Bigger work:
6. Measure before guessing: add a tiny frame-time overlay (CPU frame ms,
   GPU ms from D3D12 timestamp queries, draws per frame). GPU swinging
   25-90% means part of the time we are CPU or sync bound, not GPU bound.
7. Thread layout for 4 cores: keep the guest main thread, the GPU command
   processor and audio each on their own core; shader compile threads at
   lower priority on the 4th. This should also fix sound drops during
   first-time shader compiles.
8. Shader hitches: the persistent cache broke the GPU because cached
   pipeline blobs were reused. Instead store only the translated DXBC on USB
   and rebuild pipelines at boot on background threads (we already prebuild
   ~370). That removes translation cost but never feeds the driver old blobs.
9. Uncapped FPS: vsync off stalled the game. Likely the guest frame pacing
   waits on a vblank interrupt we only raise on present. Raise the guest
   vblank on a timer instead so it never depends on present timing.

## 4. Controller-friendly menu

Drop-in code in `platform/uwp/quick_menu/` (quick menu + performance overlay
with FPS, frame time graph, CPU %, GPU ms / busy %), (syntax-checked against upstream
headers, not built). One column, D-pad driven, curated settings, saves to a
writable path, shows "restart needed". Wiring steps in its README.

## Needs the laptop / console

Pushing the laptop branch, building, installing, testing every point above,
and the pause-menu Back crash (needs the dump).
