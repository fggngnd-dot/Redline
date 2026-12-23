#!/usr/bin/env python3
"""Mend the three small faults check_pack.py finds in packs built outside build_car.py:

    python3 tools/cars/repair_pack.py assets/cars/<slug>/<slug>.carpack [...]

- normals that aren't unit length are scaled back to one (a zero normal takes its faces'
  averaged normal, or straight up if it has none);
- zero-area triangles (all three corners on one line or point) are dropped;
- a face shaded from behind (its corners' normals lean away from the side it is wound to, the
  side the game draws) gets corners of its own, with those normals turned to its front.

Everything else in the pack (points, colours, materials, uv, mesh order) is written back as
it was, in the format it came in (tools/cars/oneoffs/pack.py packs its RLCARPK3 through here too). Rewrites the file in place; run check_pack.py afterwards.
"""
import struct
import sys
import zlib

import numpy as np

sys.path.insert(0, __import__("os").path.dirname(__file__))
from check_pack import read_pack  # noqa: E402


def mend(m, turn=True):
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
    m = dict(m, N=N, T=T)
    # Shaded from behind. (Not on glass, which both sides of a pane may share: callers pass turn=False.)
    away = np.zeros(len(T), bool)
    if turn and len(T):
        size = np.linalg.norm(fn, axis=1, keepdims=True)
        face = fn / size
        away = (np.einsum("ij,ij->i", face, N[T].sum(axis=1)) < 0.0) & (size[:, 0] > 1e-9)
    if away.any():
        old = T[away].ravel()
        n, f = N[old], np.repeat(face[away], 3, axis=0)
        lean = np.einsum("ij,ij->i", n, f)
        n = n - 2.0 * np.minimum(lean, 0.0)[:, None] * f  # mirrored to the front of the face
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        T = T.copy()
        T[away] = np.arange(len(old), dtype=T.dtype).reshape(-1, 3) + len(P)
        m = {k: np.concatenate([m[k], m[k][old]]) for k in ("P", "C", "M", "UV")}
        m.update(N=np.concatenate([N, n]), T=T)
        # Corners nothing uses any more go.
        used, again = np.unique(T, return_inverse=True)
        m = dict({k: m[k][used] for k in ("P", "N", "C", "M", "UV")}, T=again.reshape(-1, 3).astype(T.dtype))
    return m, int((~keep).sum()), int(off.sum()), int(away.sum())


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


def small_steps(P):
    """RLCARPK3's points: 16-bit steps across the mesh's own box. (box min, box size, steps)"""
    low = P.min(axis=0).astype("<f4")
    size = np.maximum(P.max(axis=0) - low, 1e-6).astype("<f4")
    return low, size, np.clip(np.round((P - low) / size * 65535.0), 0, 65535)


def planes(a, dtype):
    """One stream of an RLCARPK3 mesh: stored as differences, then split into byte planes."""
    a = np.asarray(a).astype(dtype)
    d = np.diff(a, prepend=np.zeros(1, a.dtype)).astype(dtype)  # wraps, on purpose
    return d.view(np.uint8).reshape(-1, d.dtype.itemsize).T.tobytes()


def octahedral(N):
    n = N / np.maximum(np.abs(N).sum(axis=1, keepdims=True), 1e-9)
    x, y, back = n[:, 0], n[:, 1], n[:, 2] < 0
    sign = lambda v: np.where(v >= 0, 1.0, -1.0)  # noqa: E731
    u, v = np.where(back, (1 - np.abs(y)) * sign(x), x), np.where(back, (1 - np.abs(x)) * sign(y), y)
    return [np.round((np.clip(q, -1, 1) * 0.5 + 0.5) * 65535.0) for q in (u, v)]


def write_small_pack(path, meshes):
    """RLCARPK3 (the layout is in tools/cars/oneoffs/pack.py). Each mesh is mended at the steps it is stored
    in, where a triangle smaller than a step may have closed up."""
    out = bytearray(b"RLCARPK3") + struct.pack("<I", len(meshes))
    for name, m in meshes.items():
        low, size, Q = small_steps(m["P"])
        m = mend(dict(m, P=(Q / 65535.0 * size + low).astype(np.float32)), "glass" not in name)[0]
        Q = np.clip(np.round((m["P"] - low) / size * 65535.0), 0, 65535)
        raw = b"".join([planes(Q[:, k], "<u2") for k in range(3)] + [planes(o, "<u2") for o in octahedral(m["N"])]
                       + [planes(np.round(np.clip(m["C"][:, k], 0, 1) * 255.0), "u1") for k in range(3)] + [planes(m["M"], "u1")]
                       + [planes(np.ascontiguousarray(m["UV"][:, k], "<f4").view("<u4"), "<u4") for k in range(2)]
                       + [planes(m["T"].ravel(), "<u4")])
        z, nb = zlib.compress(raw, 9), name.encode()
        out += struct.pack("<I", len(nb)) + nb + struct.pack("<II", len(m["P"]), m["T"].size)
        out += low.tobytes() + size.tobytes() + struct.pack("<I", len(z)) + z
    with open(path, "wb") as f:
        f.write(out)


def main():
    for path in sys.argv[1:]:
        with open(path, "rb") as f:
            small = f.read(8) == b"RLCARPK3"
        meshes = read_pack(path)
        report = []
        for name in list(meshes):
            mended, dropped, fixed, turned = mend(meshes[name], "glass" not in name)
            if dropped or fixed or turned:
                meshes[name] = mended
                report.append("%s: %d normals mended, %d flat triangles dropped, %d faces shaded from the front" % (name, fixed, dropped, turned))
        if report:
            (write_small_pack if small else write_pack)(path, meshes)
        print(path, "; ".join(report) or "nothing to mend")


if __name__ == "__main__":
    main()
