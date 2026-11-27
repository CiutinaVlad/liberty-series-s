#!/usr/bin/env python3
"""Check your own GTA IV (Xbox 360, USA) dump before building. Runs locally, sends nothing anywhere.

Usage: python scripts/check_dump.py private

Expects:
  private/game/default.xex      base executable (title ID 545407F2)
  private/update/default.xexp   title update v8 patch (raw file)
  private/game/common, private/game/xbox360  RPF data folders
"""
import hashlib
import struct
import sys
from pathlib import Path

GTA4_TITLE_ID = 0x545407F2
XEX_HEADER_EXECUTION_INFO = 0x00040006
XEX_MODULE_FLAG_PATCH_DELTA = 0x20  # XEXP files are delta patch modules


def read_xex2(path: Path):
    data = path.read_bytes()[:0x10000]  # headers live at the start
    if data[:4] != b"XEX2":
        raise ValueError(f"{path} is not an XEX2 file (magic {data[:4]!r})")
    module_flags, _pe_offset, _reserved, _security_offset, header_count = struct.unpack_from(">5I", data, 4)
    exec_info = None
    for i in range(header_count):
        key, value = struct.unpack_from(">2I", data, 0x18 + i * 8)
        if key == XEX_HEADER_EXECUTION_INFO and value + 24 <= len(data):
            media_id, version, base_version, title_id = struct.unpack_from(">4I", data, value)
            exec_info = dict(media_id=media_id, version=version, base_version=base_version, title_id=title_id)
    return module_flags, exec_info


def fmt_version(v: int) -> str:
    # major.minor.build.qfe packed as 4.4.16.8 bits
    return f"{v >> 28}.{(v >> 24) & 0xF}.{(v >> 8) & 0xFFFF}.{v & 0xFF}"


def sha1(path: Path) -> str:
    h = hashlib.sha1()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    root = Path(sys.argv[1] if len(sys.argv) > 1 else "private")
    ok = True

    xex = root / "game" / "default.xex"
    if not xex.is_file():
        print(f"MISSING  {xex}")
        return 1
    flags, info = read_xex2(xex)
    if not info:
        print(f"FAIL     {xex}: no execution info header")
        return 1
    tid_ok = info["title_id"] == GTA4_TITLE_ID
    ok &= tid_ok
    print(f"{'OK  ' if tid_ok else 'FAIL'}     default.xex title ID {info['title_id']:08X} "
          f"(want {GTA4_TITLE_ID:08X}), version {fmt_version(info['version'])}, media {info['media_id']:08X}")
    print(f"         default.xex sha1 {sha1(xex)}")

    xexp = root / "update" / "default.xexp"
    if xexp.is_file():
        pflags, pinfo = read_xex2(xexp)
        is_patch = bool(pflags & XEX_MODULE_FLAG_PATCH_DELTA)
        tid = pinfo["title_id"] if pinfo else 0
        good = is_patch and tid == GTA4_TITLE_ID
        ok &= good
        ver = fmt_version(pinfo["version"]) if pinfo else "?"
        base = fmt_version(pinfo["base_version"]) if pinfo else "?"
        print(f"{'OK  ' if good else 'FAIL'}     default.xexp patch={is_patch} title ID {tid:08X}, "
              f"{base} -> {ver}")
        print(f"         default.xexp sha1 {sha1(xexp)}  (LibertyRecomp's installer checks this against TU v8)")
    else:
        ok = False
        print(f"MISSING  {xexp}  (title update v8 is required)")

    for sub in ("common", "xbox360"):
        d = root / "game" / sub
        rpfs = list(d.rglob("*.rpf")) if d.is_dir() else []
        good = len(rpfs) > 0
        ok &= good
        print(f"{'OK  ' if good else 'MISSING'}     game/{sub}: {len(rpfs)} RPF archives")

    print("\nDump looks complete." if ok else "\nFix the items above before building.")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
