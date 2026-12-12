# Patches to upstream/LibertyRecomp

Applied in order by scripts/build_upstream.ps1 (skipped when already applied). Each file belongs to one patch only: when a later change touches a file another patch already modifies, that earlier patch is regenerated with the full diff (e.g. 0003 also holds the UWP source swap for src/ui/CMakeLists.txt, 0012 the UWP user folder, 0013 the LSS_UWP root options). A first line 'Repo: <path>' targets a submodule.
- 0020: enable D3D12 DRED breadcrumbs without the debug layer (src/ui/d3d12/d3d12_provider.cpp).
- 0021: LSS_PIPELINE_TRACE env logs each D3D12 pipeline creation (src/graphics/d3d12/pipeline_cache.cpp).
- 0022: LSS_FAST_MUL env drops the SM3 zero-multiply emulation in the DXBC translator (src/graphics/pipeline/shader/dxbc_translator_alu.cpp); off by default.
- 0023: LSS_NO_CONTINUE env emits forward jumps without continue in if-chain mode (src/graphics/pipeline/shader/dxbc_translator.cpp).
- 0024: GPU frame timer for the perf HUD in the D3D12 command processor (src/graphics/d3d12/command_processor.cpp; LSS_GPU_FRAME_TIMER, set by 0011 on rexgpu-xenos).
