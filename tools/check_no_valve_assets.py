#!/usr/bin/env python3
"""ClockSrc public repo release gate.

Fails if Valve game asset files, disc images, or binaries that could carry
game data are present in the tree. Run before any commit or push:

    python3 tools/check_no_valve_assets.py [repo_root]
"""
import os
import sys

BAD_EXT = {
    ".bsp", ".mdl", ".spr", ".wad", ".pak", ".nod", ".nav",
    ".wav", ".mp3", ".tga", ".bmp", ".cdi", ".gdi", ".exe", ".dll",
}
BAD_NAMES = {"ip.bin", "1st_read.bin", "hl.exe", "xash", "timepiece_editor"}
# valve/ and cstrike/ may only contain the placeholder README
GUARDED_DIRS = {"valve", "cstrike"}


def main() -> int:
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(
        os.path.dirname(os.path.abspath(__file__)))
    hits = []
    for dp, dn, fn in os.walk(root):
        if ".git" in dn:
            dn.remove(".git")
        rel = os.path.relpath(dp, root)
        parts = [] if rel == "." else rel.split(os.sep)
        in_guarded = bool(parts) and parts[0].lower() in GUARDED_DIRS
        for f in fn:
            path = os.path.join(dp, f)
            if in_guarded and f.lower() != "readme.md":
                hits.append(path + "  (guarded game-data folder)")
            elif os.path.splitext(f)[1].lower() in BAD_EXT:
                hits.append(path)
            elif f.lower() in BAD_NAMES:
                hits.append(path + "  (binary / boot image)")
    print(f"checked {root} hits={len(hits)}")
    for h in hits:
        print(h)
    if hits:
        print("FAIL: remove these before commit or push. "
              "Valve assets stay on your own hardware only.")
        return 1
    print("PASS: no Valve assets, disc images, or guarded game data found.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
