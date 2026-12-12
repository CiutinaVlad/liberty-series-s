# Series S quick menu (drop-in, not yet wired)

Written in the cloud on 2026-12-12 against upstream LibertyRecomp `1922957d`
(the pinned submodule), without the laptop branch. Not compiled yet.

To wire on the laptop branch:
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

`resolution_scale` 2x will still crash until the scaled-resolve buffers stop
using reserved (tiled) resources; see docs/CLOUD-RESEARCH-2026-12-12.md.
