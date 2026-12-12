# Patches to upstream/LibertyRecomp

Applied in order by scripts/build_upstream.ps1 (skipped when already applied). Each file belongs to one patch only: when a later change touches a file another patch already modifies, that earlier patch is regenerated with the full diff (e.g. 0003 also holds the UWP source swap for src/ui/CMakeLists.txt, 0012 the UWP user folder, 0013 the LSS_UWP root options). A first line 'Repo: <path>' targets a submodule.
- 0020: enable D3D12 DRED breadcrumbs without the debug layer (src/ui/d3d12/d3d12_provider.cpp).
- 0021: LSS_PIPELINE_TRACE env logs each D3D12 pipeline creation (src/graphics/d3d12/pipeline_cache.cpp); also lss_thread_priorities for its compile threads (0026).
- 0022: LSS_FAST_MUL env drops the SM3 zero-multiply emulation in the DXBC translator (src/graphics/pipeline/shader/dxbc_translator_alu.cpp); off by default.
- 0023: LSS_NO_CONTINUE env emits forward jumps without continue in if-chain mode (src/graphics/pipeline/shader/dxbc_translator.cpp).
- 0024: D3D12 command processor (src/graphics/d3d12/command_processor.cpp): GPU frame timer for the perf HUD (LSS_GPU_FRAME_TIMER, set by 0011 on rexgpu-xenos); readback downscale takes the scaled buffer base from the texture cache (0025); per-pass GPU timing (platform/uwp/quick_menu/gpu_pass_timer.h, cvar lss_gpu_pass_timing, LSS_PASS log lines every 300 frames).
- 0025: committed scaled resolve memory (src/graphics/d3d12/texture_cache.cpp, include/rex/graphics/d3d12/texture_cache.h): cvar d3d12_scaled_resolve_committed (default on for UWP) replaces the tiled 2 GB buffer with merged committed regions, capped by d3d12_scaled_resolve_committed_limit_mb (768).
- 0026: Series S threads and vblank (src/graphics/command_processor.cpp, src/graphics/graphics_system.cpp): cvar lss_thread_priorities (UWP default on; GPU command thread above normal, compile threads below normal, the latter in 0021) and guest_vblank_hz_without_vsync (UWP default 120 instead of a 1 ms vblank with vsync off).
- 0027: D3D12 render target cache (src/graphics/d3d12/render_target_cache.cpp): LSS_RESOLVE log line every 4096 resolves (direct host resolve vs EDRAM dump fallback).
