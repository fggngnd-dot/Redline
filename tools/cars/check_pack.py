#!/usr/bin/env python3
"""Reads a built car pack back and checks it the way the game will use it.

    python3 tools/cars/check_pack.py assets/cars/*/*.carpack

For every mesh (body, glass, mid, far): no NaN or infinite points, unit normals, only the
materials the car shaders know, indices in range, almost no zero-area triangles, and faces
wound to agree with their normals (a flipped face shades black or vanishes). The body must
also match its design's length, width and height (tools/cars/designs/<slug>.json).
Exit code 1 on any failure. Needs only numpy.
"""
import json
import os
import struct
import sys
import zlib

import numpy as np

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Material ids a car pack may use (redline::Material): Plain, Emissive, Paint, Metal, CarGlass, Lamp.
CAR_MATERIALS = {0, 6, 11, 12, 13, 14}
MESHES = ("body", "glass", "mid", "far")


def read_pack(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"RLCARPK2":
        raise ValueError("not an RLCARPK2 file")
    at = 8
    (count,) = struct.unpack_from("<I", data, at)
    at += 4
    meshes = {}
    for _ in range(count):
        (nlen,) = struct.unpack_from("<I", data, at)
        at += 4
        name = data[at:at + nlen].decode()
        at += nlen
        nv, ni, nz = struct.unpack_from("<III", data, at)
        at += 12
        raw = zlib.decompress(data[at:at + nz])
        at += nz
        o = 0

        def take(dtype, n, width):
            nonlocal o
            a = np.frombuffer(raw, dtype, n * width, o).reshape(n, width) if width > 1 else np.frombuffer(raw, dtype, n, o)
            o += a.nbytes
            return a

        P = take("<f4", nv, 3)
        N = take("<i2", nv, 3).astype(np.float32) / 32767.0
        C = take("<u2", nv, 3).astype(np.float32) / 65535.0
        M = take("<u2", nv, 1)
        UV = take("<f4", nv, 2)
        T = take("<u4", ni, 1).reshape(-1, 3)
        if o != len(raw):
            raise ValueError("%s: %d bytes left over" % (name, len(raw) - o))
        meshes[name] = dict(P=P, N=N, C=C, M=M, UV=UV, T=T)
    return meshes


def check_mesh(name, m, fails):
    P, N, M, T = m["P"], m["N"], m["M"], m["T"]
    if len(P) == 0 or len(T) == 0:
        fails.append("%s: empty" % name)
        return
    if not np.all(np.isfinite(P)) or not np.all(np.isfinite(m["UV"])):
        fails.append("%s: NaN or infinite points" % name)
    nl = np.linalg.norm(N, axis=1)
    bad_n = np.mean(np.abs(nl - 1.0) > 0.02)
    if bad_n > 0.001:
        fails.append("%s: %.2f%% of normals are not unit length" % (name, 100 * bad_n))
    mats = set(int(x) for x in np.unique(M))
    if not mats <= CAR_MATERIALS:
        fails.append("%s: unknown materials %s" % (name, sorted(mats - CAR_MATERIALS)))
    if T.max() >= len(P):
        fails.append("%s: index %d past %d vertices" % (name, int(T.max()), len(P)))
        return
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = np.cross(b - a, c - a)
    area2 = np.linalg.norm(fn, axis=1)
    degenerate = area2 < 1e-12
    if np.mean(degenerate) > 0.01:
        fails.append("%s: %.2f%% zero-area triangles" % (name, 100 * np.mean(degenerate)))
    # Winding: the face's own normal against its corners' shading normals, on faces big
    # enough to judge and not seen from both sides (glass is drawn double-sided).
    if name != "glass":
        ok = area2 > 1e-8
        vn = N[T[:, 0]] + N[T[:, 1]] + N[T[:, 2]]
        dots = np.einsum("ij,ij->i", fn[ok], vn[ok])
        flipped = np.mean(dots < 0.0)
        if flipped > 0.02:
            fails.append("%s: %.2f%% of faces wound against their normals" % (name, 100 * flipped))
    return dict(tris=len(T), verts=len(P))


def check_pack3(path):
    """An RLCARPK3 pack (the Collection's one-offs and the handed-over vehicles: tools/cars/oneoffs/pack.py,
    tools/cars/newset/convert.py): read back with the new set's reader and held to its rules."""
    sys.path.insert(0, os.path.join(REPO, "tools", "cars", "newset"))
    from check import read, sane  # noqa: E402
    try:
        meshes = read(path)
    except Exception as e:  # noqa: BLE001
        return ["%s: unreadable (%s)" % (path, e)], {}
    fails, stats = [], {}
    if not meshes:
        fails.append("no meshes")
    for name, m in meshes.items():
        fails += ["%s: %s" % (name, b) for b in sane(name, m)]
        stats[name] = dict(tris=len(m["T"]), verts=len(m["P"]))
    return fails, stats


def check_pack(path):
    with open(path, "rb") as f:
        if f.read(8) == b"RLCARPK3":
            return check_pack3(path)
    fails = []
    try:
        meshes = read_pack(path)
    except Exception as e:  # noqa: BLE001
        return ["%s: unreadable (%s)" % (path, e)], {}
    for need in MESHES:
        if need not in meshes:
            fails.append("missing mesh '%s'" % need)
    stats = {}
    for name, m in meshes.items():
        s = check_mesh(name, m, fails)
        if s:
            stats[name] = s
    slug = os.path.splitext(os.path.basename(path))[0]
    dpath = os.path.join(REPO, "tools", "cars", "designs", slug + ".json")
    if "body" in meshes and os.path.exists(dpath):
        d = json.load(open(dpath))
        P = meshes["body"]["P"]
        size = P.max(axis=0) - P.min(axis=0)
        # Bodies carry mirrors, bumpers and kit past the design's lines: a generous band.
        if not (d["length"] - 0.1 < size[2] < d["length"] + 0.7):
            fails.append("body %.2f m long, design %.2f" % (size[2], d["length"]))
        if not (d["width"] - 0.1 < size[0] < d["width"] + 0.6):
            fails.append("body %.2f m wide, design %.2f" % (size[0], d["width"]))
        if not (d["roofHeight"] - 0.1 < P[:, 1].max() < d["roofHeight"] + 0.45):
            fails.append("body %.2f m tall, design %.2f" % (P[:, 1].max(), d["roofHeight"]))
    return fails, stats


def main(argv):
    paths = argv[1:]
    if not paths:
        print(__doc__)
        return 2
    bad = 0
    for path in paths:
        fails, stats = check_pack(path)
        tris = ", ".join("%s %d" % (k, v["tris"]) for k, v in stats.items())
        print("%-60s %s  [%s]" % (os.path.relpath(path, REPO), "FAIL" if fails else "ok", tris))
        for f in fails:
            print("    -", f)
        bad += bool(fails)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
