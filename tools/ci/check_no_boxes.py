#!/usr/bin/env python3
"""Fails when a screenshot has black boxes in it that a reference frame doesn't.

A NaN pixel in the HDR picture (one bad smoke puff or panel) comes out black,
and bloom and local exposure spread it through their blur levels into hard
black rectangles (vvslov's 12-26 playtest, under DLSS). The Windows CI draws a
scene with REDLINE_FX_POISON=1 (a flame past half-float range and a smoke puff
whose glow is +Inf hang in front of the camera) and checks it here against the
same scene drawn without them.

    check_no_boxes.py reference.bmp poisoned.bmp [--tile 32] [--allow 2]

Counts the tiles that are (almost) all pure black in each frame; exits 1 when
the poisoned frame has more than --allow tiles more than the reference.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from compare_frames import read_bmp  # noqa: E402


def black_tiles(path, tile):
    width, height, rows = read_bmp(path)  # rows of packed 3-byte pixels
    found = []
    for ty in range(0, height - tile + 1, tile):
        for tx in range(0, width - tile + 1, tile):
            dark = 0
            for y in range(ty, ty + tile, 2):
                row = rows[y]
                for x in range(tx, tx + tile, 2):
                    if max(row[3 * x:3 * x + 3]) <= 2:
                        dark += 1
            if dark >= 0.97 * (tile // 2) * (tile // 2):
                found.append((tx, ty))
    return width, height, found


def main(argv):
    args = [a for a in argv[1:]]
    tile, allow = 32, 2
    if "--tile" in args:
        i = args.index("--tile")
        tile = int(args[i + 1])
        del args[i:i + 2]
    if "--allow" in args:
        i = args.index("--allow")
        allow = int(args[i + 1])
        del args[i:i + 2]
    if len(args) != 2:
        print(__doc__)
        return 2
    _, _, ref = black_tiles(args[0], tile)
    w, h, bad = black_tiles(args[1], tile)
    print(f"black {tile}px tiles: reference {len(ref)}, poisoned {len(bad)} (frame {w}x{h})")
    extra = [t for t in bad if t not in set(ref)]
    if extra:
        print("  new ones at " + ", ".join(f"({x},{y})" for x, y in extra[:20]))
    if len(bad) - len(ref) > allow:
        print(f"FAIL: {len(bad) - len(ref)} more black tiles than the reference: a NaN reached the picture")
        return 1
    print("OK: no black boxes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
