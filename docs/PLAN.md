# Plan

The living version of this plan is the doc "GTA IV/V Xbox 360 recomp for Series S: feasibility plan" in the project. Summary:

- **Target:** GTA IV, Xbox 360, USA disc + title update v8 (title ID `545407F2`).
- **Base:** LibertyRecomp (ReXGlue SDK), pinned in `upstream/`. Don't fork the game code unless a patch can't live in `patches/`.
- **Console:** UWP in Dev Mode. Game mode gives 5 GB RAM, 4 exclusive + 2 shared cores, full GPU, D3D12 feature level 11.0, Shader Model 5.1 to 6.4, x64 only. GDK is not available without ID@Xbox.

## Milestones

1. Build LibertyRecomp on a Windows PC with your dump; boot and drive around.
2. Profile on PC against Series S limits (~4.5 GB working set, 6 cores, busy downtown scene).
3. Cut PC-only parts for the console target: Vulkan, Metal, XeSS, online, file-dialog installer.
4. UWP platform layer. **4a:** blank D3D12 app on the console (this repo, now). **4b:** link the recompiled game library.
5. Boot to the title screen on Series S; fix memory, file and missing-Win32 issues in `platform/uwp`.
6. In-game, then performance: enable register-as-local recompiler optimisations, target 1080p30 locked, then 60.
7. Later: episodes (separate XEX), rumble, achievements UI, mods.

## Known porting work for 4b

- ReXGlue's D3D12 backend: audit for anything above FL 11.0 (ROVs, binding tier 3) and add fallbacks.
- All shaders precompiled at build time; don't rely on `dxcompiler.dll` at runtime.
- Replace HWND/SDL window code with `CoreWindow`; replace `VirtualAlloc` with `VirtualAllocFromApp`; commit guest memory on demand (`platform/uwp/guest_memory.*`).
- File paths: `LocalState` or USB only.
- Input: `Windows.Gaming.Input`; audio out: XAudio2.
- Suspend/resume handling.

## Rules

- Never commit game files, recompiled output (`ppc/`), or extracted shaders.
- hedge-dev projects (XenonRecomp, XenosRecomp, UnleashedRecomp) ban AI-assisted contributions: don't send them PRs from this work.
