# Patches to upstream/LibertyRecomp

Applied in order by scripts/build_upstream.ps1 (skipped when already applied). Each file belongs to one patch only: when a later change touches a file another patch already modifies, that earlier patch is regenerated with the full diff (e.g. 0003 also holds the UWP source swap for src/ui/CMakeLists.txt, 0012 the UWP user folder, 0013 the LSS_UWP root options). A first line 'Repo: <path>' targets a submodule.
