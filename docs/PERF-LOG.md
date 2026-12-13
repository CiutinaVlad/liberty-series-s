# Xbox performance log (Series S, Dev Mode)

One entry per Xbox-tested build: what changed, how it was measured, numbers.
Measured remotely (Device Portal launch, TV off), intro cutscene, gta4.log
`LSS_FPS` (2 s windows) and `LSS_SUBMIT`/`LSS_CP` lines.

## 0.2.52.0 - multithreaded GPU submit A/B
- Change: D3D12 command list recorded on a worker thread (`lss_threaded_submit`,
  quick menu "Multithreaded GPU submit (test)"); this build flips it every 30 s
  (`LSS_AB_SUBMIT`) so one unattended run gives both sides.
- Result: (pending)
- Result: crashes in the driver (access violation in umd12ddi on the worker thread)
  ~15 s after switching on; the command list replay it moves is only ~2% of a core.
  Dropped (switch stays Off).

## 0.2.53.0 - draw CPU split
- `LSS_DRAWCPU` now separates BeginSubmission. GPU command thread: executing 100%,
  waiting for the GPU 78-80%; intro ~31 fps, ~43k draws/s.

## 0.2.54.0 - host occlusion queries off (`occlusion_query_enable=false`)
- Each GTA occlusion query ended the submission and waited for the GPU to drain.
- Result (same spot, ~5 min into the intro): **31 -> 41 fps (+32%)**, 43k -> 54k draws/s.
  Queries now report "visible" (possible: light coronas through walls).
- GPU frame 24.2 ms: stencil-bit transfer draws 13.1 ms (54%), transfer copy draws
  2.8 ms, resolves 2.2 ms, main passes ~5 ms. GPU-bound now (CP waits 72%).

## 0.2.55.0 - skip dead render target transfers (`lss_skip_dead_transfers=true`)
- Transfers 34 -> 25 per frame, stencil-bit draws 13.1 -> 9.2 ms, transfer copies
  2.8 -> 1.9 ms; GPU frame 24.2 -> 23.4 ms; intro 39-40 fps (scene-to-scene noise ~2 fps).

## 0.2.56.0 - ceiling test: per-bit stencil transfers skipped (`lss_skip_stencil_transfer`, glitches)
- GPU frame 23.4 -> 11.4 ms, GPU command thread idle 31%, **~53 fps**. The per-bit
  stencil transfer draws (8 per depth transfer, Series S has no PS stencil reference)
  are the single biggest GPU cost. Not shippable (stencil masks break).

## 0.2.57.0 - copy only stencil bits that can be non-zero
- Tracks the union of guest stencil write masks + stencil clear values; skips bit draws
  outside it. GTA ends up at FF (because color->depth transfers were counted), so no
  saving yet. Run reached gameplay (Roman's apartment): 51 fps, GPU 99%, CPU 31%.
- 0.2.58.0: color->depth transfers copy all 8 bits locally instead of forcing the mask.

## 0.2.58.0 - stencil mask from guest draws/clears only
- `stencil_bits_used=FF` even without color sources: GTA writes or clears all 8 stencil
  bits, so per-bit skipping cannot save anything. Stencil-bit draws stay ~9.2 ms/frame
  (25 depth transfers x 8 draws). Stable, no crash; left installed.

## Where the frame goes now (0.2.58.0, GPU-bound, GPU ~99%)
- GPU frame ~19-23 ms: stencil-bit transfer draws ~9.2 ms (40-48%), transfer copies
  ~1.9 ms, resolves ~2.2 ms, real scene passes ~6-8 ms.
- Next real fix: fewer depth ownership transfers (RT-REWORK step 4: one host target
  per EDRAM range when only the pitch differs) - each avoided depth transfer saves 8
  full-rectangle draws. A cheaper per-bit draw is not possible without PS stencil ref.

## 0.2.59.0 - which depth buffers get copied (`LSS_XFERPAIR`, top pairs per 5 s)
- ~2 times per frame each, GTA moves the same EDRAM depth range between host targets
  that differ only in **depth format** (kD24S8 <-> kD24FS8 at base 0, pitch 7-8 or 16)
  or **MSAA** (4x -> 2x -> 1x at base 0 pitch 16), plus color (8_8_8_8) reinterpreted
  as depth. Each of these depth transfers costs 8 stencil-bit draws on the Series S.
- Fix candidates (ordered by payoff / risk):
  1. Skip a transfer back when the intermediate owner never wrote depth/stencil (round
     trips 4x -> 1x -> 4x for z-test-only passes): needs per-range write tracking in
     the base render target cache.
  2. One host resource for D24S8 and D24FS8 (convert depth in the shader, keep stencil):
     removes the format round trips.
  3. Pitch-only aliasing (RT-REWORK step 4).
- Installed: 0.2.59.0 (= 0.2.58.0 + this log), 39 fps at the measured spot, stable.

## 0.2.60.0 - drop depth transfers whose next draw overwrites depth AND stencil
- A draw with z ALWAYS + write and stencil ALWAYS/REPLACE (write mask FF) is a
  depth+stencil "clear"; transfers into it were dropped entirely.
- Depth transfers 25 -> 8 per frame, stencil-bit draws 9.2 -> 2.5 ms, GPU frame ~13 ms,
  but DEVICE_RESET after ~2 min (newly created depth targets left uninitialized).

## 0.2.61.0 - same rule, keep the depth copy, skip only the 8 stencil-bit draws
- Stencil-bit draws 2.5 ms/frame (x8 transfers), GPU frame **13.6 ms** (was 19-23 ms),
  **~52 fps** at the measured spot; 7+ min run, no device removal. Installed.

## Next: CPU side (plan, from the 0.2.61.0 log, no new build)
- At 52-66 fps: GPU frame ~13.9 ms, total CPU 42% (of all cores), GPU command thread
  busy 70% (13-23% of it waiting for the GPU) and idle 30%. So neither the GPU nor the
  GPU command thread is saturated: the limit is a guest thread (most likely GTA's main /
  render-submit thread) running the recompiled game code.
- Quick menu values in this run are above stock: draw distance 3.0, pedestrian/traffic
  density 1.25, reflections 1080p. Those raise both guest CPU and GPU work; test stock
  values (1.0 / 1.0 / 720p) for headroom first - zero code, one run.
- Diagnostic build next: per guest thread CPU time (QueryThreadCycleTime per XThread,
  logged every 5 s with thread names) to name the bottleneck thread; then profile its
  hot recompiled functions (sampling the thread's RIP with GetThreadContext every 1 ms
  -> histogram of guest function addresses) to find what to hook or skip.
- Pause-menu Back crash: Device Portal crash dumps enabled for 0.2.61.0; read the dump
  with scripts/dump_info.py after the next crash.

## 0.2.63.0 - occlusion queries back on, answered from the previous frame (no stall)
- Streets: main pass ~4,300 draws (0.2.61: ~5,500), 22-30 fps, GPU ~36 ms, GPU command
  thread 100% busy. Stable. Outdoors is limited by GPU and per-draw CPU cost together.

## 0.2.64.0 - quick menu D-pad fix + forced Xbox 360 preset (installed)
- D-pad: the poller posted the pad state to the UI thread every 16 ms; behind slow
  frames those calls queued up and replayed late ("goes haywire"). Now posted only on
  change, and held directions repeat on a timer (0.45 s, then every 0.15 s).
- 360 preset: native.toml is rewritten at boot with the 360 world values, and the config
  loads, but LSS_PERF still reports draw distance 3.0 / density 1.25 / reflections 1080p
  (the upstream defaults). Something applies those after the config - most likely the
  in-game options hook (gta4_frontend_hooks, SetConfigPath). Next: set the 360 values
  after that point (or in the frontend hook) and log them.
