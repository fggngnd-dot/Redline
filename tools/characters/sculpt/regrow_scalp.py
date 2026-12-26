"""Regrow Teo's scalp hair in his finished pack, without the sculpt files or Blender.

    python regrow_scalp.py assets/characters/teo2/teo2.body [out.body]

pack.py grows every hair from the head sculpt (head.npz) inside Blender. To change only the haircut,
this reads the head's skin back out of teo2.body, grows the scalp set again with groom.py on it, and
writes the pack back with only that set replaced: same bones, mesh, brows, lashes, stubble and
expressions (the scalp has no expression offsets). The colours and bone weights are made the way pack.py
makes them. Needs numpy, scipy and numba (groom.py's imports).
"""
import os
import struct
import sys

import numpy as np
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import groom  # noqa: E402

EYES = 1684.0                                                                # body.EYES: the head's own zero, above the floor
VERTEX = np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("c", "<f4", 3), ("loose", "<f4"), ("b", "u1", 4), ("w", "<f4", 4)])


def read(path):
    """The pack's bytes, its parts, vertices, triangles and hair sets (with where each set's bytes start and end)."""
    b = open(path, "rb").read()
    if b[:4] != b"RLB2":
        raise SystemExit(path + ": not an RLB2 body file")
    bones, nv, nt, nparts, nsets = struct.unpack_from("<5I", b, 4)
    o = 24 + bones * 48
    parts = []
    for _ in range(nparts):
        parts.append((b[o:o + 32].split(b"\0")[0].decode(),) + struct.unpack_from("<4I", b, o + 32)); o += 48
    V = np.frombuffer(b, VERTEX, nv, o); o += nv * VERTEX.itemsize
    T = np.frombuffer(b, "<u4", nt * 3, o).reshape(-1, 3); o += nt * 12
    sets = []
    for _ in range(nsets):
        start = o; name = b[o:o + 32].split(b"\0")[0].decode(); n, m, rad = struct.unpack_from("<2If", b, o + 32); o += 68
        o += n * m * 6 + n * 3 + n * 4 + n * 16
        sets.append(dict(name=name, hairs=n, points=m, radius=rad, start=start, end=o))
    return b, parts, V, T, sets


def encode(name, P, rad, colour, bone, weight):
    """One hair set the way pack.py writes it."""
    lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
    out = name.encode().ljust(32, b"\0") + struct.pack("<2If", len(P), P.shape[1], rad) + np.array([lo, hi], "<f4").tobytes()
    out += np.round((P - lo) / (hi - lo) * 65535).astype("<u2").tobytes() + (colour * 255).astype(np.uint8).tobytes()
    return out + np.ascontiguousarray(bone, np.uint8).tobytes() + np.ascontiguousarray(weight, "<f4").tobytes()


def head(parts, V, T):
    """The head's skin in sculpt mm (eyes at 0), its split corners welded back together."""
    vs, fs, base = [], [], 0
    for name, v0, vn, t0, tn in parts:
        if name in ("skin:face", "skin:scalp"):
            vs.append(V["p"][v0:v0 + vn].astype(float)); fs.append(T[t0:t0 + tn].astype(np.int64) - v0 + base); base += vn
    v = np.concatenate(vs) - [0, EYES, 0]
    welded, at = np.unique(np.round(v, 3), axis=0, return_inverse=True)
    return welded, at.ravel()[np.concatenate(fs)]


def neck(P):
    """pack.py's neck(): the stronger neck moves the nape's hair with the skin."""
    y = P[..., 1] - EYES; z = P[..., 2]; s = groom.smooth
    w = s(-y, 60, 100) * (1 - s(-y, 128, 185)) * (1 - s(z, 38, 64) * (1 - s(-y, 112, 130))) * (1 - s(np.abs(P[..., 0]), 85, 130))
    Q = np.array(P, float); Q[..., 0] = P[..., 0] * (1 + 0.06 * w); Q[..., 2] = -14 + (z + 14) * (1 + 0.03 * w)
    return Q


def main():
    src = sys.argv[1]; dst = sys.argv[2] if len(sys.argv) > 2 else src
    b, parts, V, T, sets = read(src)
    hv, hf = head(parts, V, T)
    hairs, _ = groom.grow(hv, hv, hf)                                        # the welded skin stands in for both the rest sculpt and the head
    P, rad = hairs["scalp"]; P = neck(P + [0, EYES, 0]); k = len(P)
    rng = np.random.default_rng(4)
    colour = np.array((0.095, 0.064, 0.046)) * (1 + 0.22 * rng.normal(size=(k, 1)).clip(-2, 2)) * (1 + 0.05 * rng.normal(size=(k, 3))) * groom.scalp_hair.tone
    skin = np.concatenate([np.arange(v0, v0 + vn) for name, v0, vn, _, _ in parts if name.startswith("skin:")])
    under = skin[cKDTree(V["p"][skin]).query(P[:, 0])[1]]                  # each hair rides on the skin under its root
    scalp = next(s for s in sets if s["name"] == "scalp")
    out = b[:scalp["start"]] + encode("scalp", P, rad, colour.clip(0.01, 1), V["b"][under], V["w"][under]) + b[scalp["end"]:]
    open(dst, "wb").write(out)
    L = np.linalg.norm(np.diff(P, axis=1), axis=2).sum(1)
    print("scalp: %d hairs, %d points each, length mm median %.0f, 90%% %.0f, longest %.0f -> %s" % (k, P.shape[1], *np.percentile(L, [50, 90, 100]), dst))


if __name__ == "__main__":
    main()
