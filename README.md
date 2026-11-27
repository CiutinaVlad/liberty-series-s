# liberty-series-s

Series S (UWP, Dev Mode) port layer for a GTA IV Xbox 360 static recompilation.

The game side comes from [LibertyRecomp](https://github.com/OZORDI/LibertyRecomp) (GPL-3.0), pinned as a submodule in `upstream/`. This repo adds only what the console needs: a UWP app shell, a D3D12 swap chain on `CoreWindow`, a guest-memory allocator that fits a UWP game's 5 GB RAM budget, and packaging scripts.

**No game files live here, ever.** You provide your own legally owned GTA IV (USA) disc and title update v8 in `private/`, which is git-ignored.

## Status

| Milestone | State |
| --- | --- |
| 4a. Blank D3D12 UWP app deploys and runs on Series S | Code written, not yet built on Windows |
| 1. LibertyRecomp builds and boots on PC with your dump | Not started |
| 2. Profile PC build against Series S limits | Not started |
| 4b. Link the recompiled game into the UWP app | Not started |
| 5. Title screen on Series S | Not started |

Full plan: [docs/PLAN.md](docs/PLAN.md).

## Layout

```
upstream/LibertyRecomp/   game recomp (submodule, pinned)
platform/uwp/             UWP app: App.cpp, guest_memory.*, Package.appxmanifest, Assets/
cmake/uwp-x64.cmake       WindowsStore toolchain settings
scripts/check_dump.py     verifies your dump locally (title ID, TU v8, RPFs)
scripts/package.ps1       configure + build the .appx for Dev Mode
patches/                  small diffs applied on top of upstream (empty for now)
private/                  your dump; never committed
```

## Build the blank app (milestone 4a)

Needs Windows 10/11 with Visual Studio 2022 (workloads: **Desktop development with C++**, **Universal Windows Platform development**; components: **C++ Clang Compiler for Windows**, **C++ CMake tools**, **Windows 11 SDK 10.0.22621** or newer), CMake 3.29+.

```powershell
git clone --recurse-submodules --shallow-submodules https://github.com/CiutinaVlad/liberty-series-s
cd liberty-series-s
.\scripts\package.ps1            # configure + build Release, produces an .appx under build\
```

Then deploy it to the console: see [docs/DEVMODE.md](docs/DEVMODE.md).

On the TV you should see a dark blue screen; press **A** to cycle colours. A red screen means the guest-memory test failed (attach the VS debugger and read the `[lss]` lines in Output).

## Check your dump

```
python scripts/check_dump.py private
```

## Licence

Code in this repo is intended to be GPL-3.0 to match LibertyRecomp. Keep the repo private while it contains anything derived from your game.
