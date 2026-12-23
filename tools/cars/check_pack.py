#!/usr/bin/env python3
"""Reads a built car pack back and checks it the way the game will use it.

    python3 tools/cars/check_pack.py assets/cars/*/*.carpack

For every mesh (body, glass, mid, far, and the loose pieces of a .near.carpack): no NaN or infinite points, unit normals, only the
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
MID_TRIANGLES = 66000  # a body this light serves as its own middle distance


def read_small_pack(data):
    """RLCARPK3 (tools/cars/oneoffs/pack.py): the same meshes in 16-bit steps, difference coded and byte planed."""
    (count,) = struct.unpack_from("<I", data, 8)
    at, meshes = 12, {}
    for _ in range(count):
        (nlen,) = struct.unpack_from("<I", data, at)
        name = data[at + 4:at + 4 + nlen].decode()
        at += 4 + nlen
        nv, ni = struct.unpack_from("<II", data, at)
        low, size = np.frombuffer(data, "<f4", 3, at + 8), np.frombuffer(data, "<f4", 3, at + 20)
        (nz,) = struct.unpack_from("<I", data, at + 32)
        raw = np.frombuffer(zlib.decompress(data[at + 36:at + 36 + nz]), np.uint8)
        at += 36 + nz
        o = 0

        def take(n, dtype):
            nonlocal o
            width = np.dtype(dtype).itemsize
            a = raw[o:o + n * width].reshape(width, n).T.copy().view(dtype).ravel()
            o += n * width
            return np.cumsum(a, dtype=dtype)

        P = np.stack([take(nv, "<u2") for _ in range(3)], 1).astype(np.float32) / 65535.0 * size + low
        u, v = (take(nv, "<u2").astype(np.float32) / 65535.0 * 2.0 - 1.0 for _ in range(2))
        w = 1.0 - np.abs(u) - np.abs(v)
        t = np.maximum(-w, 0.0)
        N = np.stack([u - np.where(u >= 0, t, -t), v - np.where(v >= 0, t, -t), w], 1)
        N /= np.linalg.norm(N, axis=1, keepdims=True)
        C = np.stack([take(nv, "u1") for _ in range(3)], 1).astype(np.float32) / 255.0
        M = take(nv, "u1")
        UV = np.stack([take(nv, "<u4").view("<f4") for _ in range(2)], 1)
        T = take(ni, "<u4").reshape(-1, 3)
        if o != len(raw):
            raise ValueError("%s: %d bytes left over" % (name, len(raw) - o))
        meshes[name] = dict(P=P, N=N, C=C, M=M, UV=UV, T=T)
    return meshes


def read_pack(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] == b"RLCARPK3":
        return read_small_pack(data)
    if data[:8] != b"RLCARPK2":
        raise ValueError("not an RLCARPK2 or RLCARPK3 file")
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
    if "glass" not in name:
        ok = area2 > 1e-8
        vn = N[T[:, 0]] + N[T[:, 1]] + N[T[:, 2]]
        dots = np.einsum("ij,ij->i", fn[ok], vn[ok])
        flipped = np.mean(dots < 0.0)
        if flipped > 0.02:
            fails.append("%s: %.2f%% of faces wound against their normals" % (name, 100 * flipped))
    return dict(tris=len(T), verts=len(P))


def check_pack(path):
    fails = []
    try:
        meshes = read_pack(path)
    except Exception as e:  # noqa: BLE001
        return ["%s: unreadable (%s)" % (path, e)], {}
    # A .near.carpack holds the close-up model's loose pieces; the whole bodies are in the light pack beside it.
    # A light pack may do without a "mid" when its body is no heavier than one (The Collection: the game draws the
    # body until the far model takes over), and a trailer with nothing to see through has no glass in either.
    near = path.endswith(".near.carpack")
    beside = path[:-len(".near.carpack")] + ".carpack" if near else path[:-len(".carpack")] + ".near.carpack"
    needs = MESHES
    if near:
        needs = ()
        if not os.path.exists(beside):
            fails.append("no light pack beside it")
    elif os.path.exists(beside):
        if "body" in meshes and len(meshes["body"]["T"]) <= MID_TRIANGLES:
            needs = [n for n in needs if n != "mid"]
        if "glass" not in meshes and not any("glass" in n for n in read_pack(beside)):
            needs = [n for n in needs if n != "glass"]
    for need in needs:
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
