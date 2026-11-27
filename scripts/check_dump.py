#!/usr/bin/env python3
"""Check your own GTA IV (Xbox 360, USA) dump before building. Runs locally, sends nothing anywhere.

Usage: python scripts/check_dump.py private

Expects:
  private/game/default.xex      base executable (title ID 545407F2)
  private/update/default.xexp   title update v8 patch (raw file), or the TU's STFS (LIVE) package
  private/game/{common,xbox360,audio}.rpf + common/, xbox360/  disc data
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


STFS_MAGICS = (b"LIVE", b"CON ", b"PIRS")
STFS_CONTENT_TITLE_UPDATE = 0x000B0000


def read_stfs_header(path: Path):
    data = path.read_bytes()[:0x1000]
    content_type, = struct.unpack_from(">I", data, 0x344)
    media_id, version, base_version, title_id = struct.unpack_from(">4I", data, 0x354)
    name = data[0x411:0x411 + 0x80].decode("utf-16-be", errors="replace").split("\0")[0]
    return dict(magic=data[:4].decode().strip(), content_type=content_type, media_id=media_id,
                version=version, base_version=base_version, title_id=title_id, name=name)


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
    stfs = [p for p in (root / "update").glob("*") if p.is_file() and p.name != "default.xexp"
            and p.read_bytes()[:4] in STFS_MAGICS] if (root / "update").is_dir() else []
    if not xexp.is_file() and stfs:
        # Title update as shipped (STFS LIVE/CON package). LibertyRecomp's installer reads these
        # directly; only the header is checked here.
        for pkg in stfs:
            h = read_stfs_header(pkg)
            good = h["title_id"] == GTA4_TITLE_ID and h["content_type"] == STFS_CONTENT_TITLE_UPDATE
            media_match = h["media_id"] == info["media_id"]
            ok &= good and media_match
            print(f"{'OK  ' if good else 'FAIL'}     update package {pkg.name}: {h['magic']} title ID {h['title_id']:08X}, "
                  f"type {h['content_type']:08X}, \"{h['name']}\"")
            print(f"{'OK  ' if media_match else 'FAIL'}     update media {h['media_id']:08X} "
                  f"(disc media {info['media_id']:08X}), version {fmt_version(h['version'])}")
    elif xexp.is_file():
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

    # The Xbox 360 disc keeps common.rpf / xbox360.rpf / audio.rpf at the root next to the
    # common/ and xbox360/ folders (which hold more archives, e.g. xbox360/anim, xbox360/models).
    game = root / "game"
    for name in ("common.rpf", "xbox360.rpf", "audio.rpf"):
        good = (game / name).is_file()
        ok &= good
        print(f"{'OK  ' if good else 'MISSING'}     game/{name}")
    for sub in ("common", "xbox360"):
        good = (game / sub).is_dir()
        ok &= good
        n = len(list((game / sub).rglob("*.rpf"))) if good else 0
        print(f"{'OK  ' if good else 'MISSING'}     game/{sub}/ ({n} RPF archives inside)")

    print("\nDump looks complete." if ok else "\nFix the items above before building.")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
