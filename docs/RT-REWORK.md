# Render target rework: research notes and plan

Goal: cut GPU time per frame on the Series S. Today the game runs at about 33 fps at 720p (GPU about 29-31 ms), almost the same on the Xbox 360 preset as on Enhanced. So the cost is fixed emulation work, not settings.

Baseline to beat: **0.2.44.0, 720p, under the tracks (Hove Beach): about 33 fps, GPU about 29-30 ms.**

## What we measured (Xbox, LSS_PASS / LSS_RESOLVE logs)

| Step | GPU per frame | Notes |
|---|---|---|
| Render target switches (`RenderTargetCache::Update` when the bound targets change) | **about 17 ms (about 60%)** | about 65-70 switches per frame |
| Resolves (EDRAM copies to textures) | about 2.7 ms | about 30 per frame, all on the direct host path (fallback = 0) |
| Main scene (rt0 base 512, pitch 1280) | about 2.5-6 ms | 2,400-3,900 draws |
| Everything else | a few ms | half-resolution post passes, shadow maps |

Ruled out (tested on the Xbox):
- **Per-bit stencil transfer draws** (Series S has no PS stencil reference, so each depth transfer adds 8 draws). Skipping them saved nothing measurable and broke the image (stencil masks). Not the cost.
- **Copy path** (direct vs EDRAM dump): every resolve already takes the direct path.
- V-Sync was a side issue (fixed in 0.2.43).

## How a switch works (D3D12, host render target path; ROV is not supported on the Series S)

1. `RenderTargetCache::Update` (pipeline/render_target/cache.cpp) builds a key for each bound target: EDRAM base, pitch, MSAA, format. Formats that share storage map to one resource format (`GetColorResourceFormat`), so 7e3 vs 7e3-as-16 does not transfer.
2. It claims the EDRAM tiles the draw can touch (`ChangeOwnership`). Any range last owned by a different key produces a **transfer**: the old target's pixels are copied into the new host target with a full-rectangle pixel-shader draw (`PerformTransfersAndResolveClears`, d3d12/render_target_cache.cpp).
3. Before each transfer, the source target is transitioned to PIXEL_SHADER_RESOURCE. On AMD that can force decompression of the whole target. It goes back to RENDER_TARGET / DEPTH_WRITE afterwards.

GTA IV reuses the same EDRAM ranges with different pitches all frame long: base 0 is used at pitches 1280, 640, 320 and 280, and bases 512/720/1024/1536 at both 1280 and 640. Every change of pitch or format on a range is a new key, so the data is copied again, even when the next draw overwrites it completely (full-screen post passes, the "draws=1/frame" passes in the logs).

## Plan, by expected gain and risk

1. **Measure transfers exactly** (diagnostic only, no visual change). Per frame, log for each transfer: source key → destination key, pixels copied, and what the first draw into the destination does: full-target quad without blending (contents unused) vs anything else. Output tells how many of the ~17 ms are transfers whose result is never read.
2. **Skip transfers whose result is never read.** If the draw that triggers the switch covers the whole claimed range, writes all channels without blending and does not read depth/stencil (typical full-screen post-process quad), the old contents are dead and the transfer can be dropped. The ownership still changes. Risk: medium; a wrong guess shows as stale patches, so it is gated by a cvar and checked visually in the same spot.
3. **Batch transitions.** Transition all sources of one switch in one barrier batch, and keep a target in SRV state while it stays a source for several transfers in a row. Removes repeated decompress and recompress. Risk: low.
4. **Keep one host target per range when only the pitch differs** (alias views instead of copies). Large change; only if 1-3 leave a big remainder.

Each step ships only if it beats the 0.2.44.0 baseline in the same spot with an identical picture.
