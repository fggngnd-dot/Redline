"""Looks at a vehicle from all round and lists what is seen from behind: the game doesn't draw it, so it is a hole there.

    python tools/cars/reworked/see_through.py <folder>/<key> [--lod 1] [--raw]     (--raw: as built, before the importer turns anything)
"""
import argparse
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import facing  # noqa: E402
from glb import Glb  # noqa: E402


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("base"); ap.add_argument("--lod", type=int, default=0); ap.add_argument("--raw", action="store_true")
    a = ap.parse_args(); end = "_LOD%d" % a.lod if a.lod else ""
    pieces = {n: v for n, v in Glb(a.base + ("_lods.glb" if a.lod else ".glb")).nodes.items() if v[1] and n.endswith(end)}
    seats = list(json.load(open(a.base + ".json")).get("redline", {}).get("seats", {}).values())
    if not a.raw:
        facing.face_out(pieces, seats=seats)
    parts = [(P, T, n + "/" + m["name"]) for n, (_, pr) in pieces.items() for P, _, T, m in pr if len(T)]
    front, back = facing.views(parts, 60000, seats, seed=2); total = front.sum() + back.sum(); at = 0; seen = {}
    c = np.round(np.concatenate([np.sort(P[T].reshape(len(T), 9), 1) for P, T, _ in parts]), 5)  # a doubled sheet: its other side is drawn
    _, same, uses = np.unique(c, axis=0, return_inverse=True, return_counts=True); back[uses[same.reshape(-1)] > 1] = 0
    for P, T, n in parts:
        seen[n] = seen.get(n, 0) + back[at:at + len(T)].sum() / total; at += len(T)
    print("%s LOD%d, %d triangles: %.2f%% of the views land on a back" % (os.path.basename(a.base), a.lod, sum(len(p[1]) for p in parts), 100 * back.sum() / total))
    for k, v in sorted(seen.items(), key=lambda q: -q[1])[:8]:
        print("   %5.2f%%  %s" % (100 * v, k))


if __name__ == "__main__":
    main()
