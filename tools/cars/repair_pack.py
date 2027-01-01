#!/usr/bin/env python3
"""Mend the two small faults check_pack.py finds in packs built outside build_car.py:

    python3 tools/cars/repair_pack.py assets/cars/<slug>/<slug>.carpack [...]

- normals that aren't unit length are scaled back to one (a zero normal takes its faces'
  averaged normal, or straight up if it has none);
- zero-area triangles (all three corners on one line or point) are dropped.

Everything else in the pack (points, colours, materials, uv, mesh order) is written back as
it was. Rewrites the file in place; run check_pack.py afterwards.
"""
import struct
import sys
import zlib

import numpy as np

sys.path.insert(0, __import__("os").path.dirname(__file__))
from check_pack import read_pack  # noqa: E402


def mend(m):
    P, N, T = m["P"], m["N"].copy(), m["T"]
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = np.cross(b - a, c - a)
    keep = np.linalg.norm(fn, axis=1) >= 1e-12
    T = T[keep]
    fn = fn[keep]
    length = np.linalg.norm(N, axis=1)
    off = np.abs(length - 1.0) > 0.02
    tiny = length < 1e-3
    if tiny.any():
        acc = np.zeros_like(N)
        for k in range(3):
            np.add.at(acc, T[:, k], fn)
        al = np.linalg.norm(acc, axis=1)
        acc[al < 1e-12] = (0.0, 1.0, 0.0)
        N[tiny] = acc[tiny]
        length = np.linalg.norm(N, axis=1)
    N[off] /= length[off, None]
    return dict(m, N=N, T=T), int((~keep).sum()), int(off.sum())


def write_pack(path, meshes):
    out = bytearray(b"RLCARPK2")
    out += struct.pack("<I", len(meshes))
    for name, m in meshes.items():
        raw = b"".join((
            np.ascontiguousarray(m["P"], "<f4").tobytes(),
            np.clip(np.round(m["N"] * 32767.0), -32767, 32767).astype("<i2").tobytes(),
            np.clip(np.round(m["C"] * 65535.0), 0, 65535).astype("<u2").tobytes(),
            np.ascontiguousarray(m["M"], "<u2").tobytes(),
            np.ascontiguousarray(m["UV"], "<f4").tobytes(),
            np.ascontiguousarray(m["T"], "<u4").tobytes(),
        ))
        z = zlib.compress(raw, 9)
        nb = name.encode()
        out += struct.pack("<I", len(nb)) + nb
        out += struct.pack("<III", len(m["P"]), m["T"].size, len(z)) + z
    with open(path, "wb") as f:
        f.write(out)


def main():
    for path in sys.argv[1:]:
        meshes = read_pack(path)
        report = []
        for name in list(meshes):
            meshes[name], dropped, fixed = mend(meshes[name])
            if dropped or fixed:
                report.append("%s: %d normals mended, %d flat triangles dropped" % (name, fixed, dropped))
        write_pack(path, meshes)
        print(path, "; ".join(report) or "nothing to mend")


if __name__ == "__main__":
    main()
