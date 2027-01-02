"""Teo's trainers: a cupsole, a leather upper of overlapping panels, padded
collar, tongue and real laces, sculpted as one distance field.

    python shoes.py out.npz [grid mm [old.npz]]        (left shoe; the right is its mirror; with old.npz only the laces are made anew)
"""
import sys

import numpy as np
from scipy.interpolate import PchipInterpolator
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

from field import as_distance, grid, normals, relax, spline, surface
from groom import smooth

OUT = np.array([(107, -50, 34.5), (109, -10, 32.5), (113, 40, 36), (114, 92, 45.5), (111, 130, 46), (103, 164, 38)], float)   # the last seen from below: x, z, radius
ZS = np.array([-90, -70, -40, 0, 30, 60, 100, 150, 185, 206.0])
TOP = PchipInterpolator(ZS, [74, 98, 106, 113, 112, 98, 80, 67, 60, 50])                                                      # how high the upper stands along the foot


def outline(X, Z, grow=0.0):
    """Distance to the last's outline on the ground plane."""
    C = np.array([np.interp(np.linspace(0, len(OUT) - 1, 60), np.arange(len(OUT)), PchipInterpolator(np.arange(len(OUT)), OUT[:, k])(np.arange(len(OUT)))) for k in range(3)]).T
    d = np.full(X.shape, 1e9, np.float32)
    for (ax, az, ar), (bx, bz, br) in zip(C[:-1], C[1:]):
        ex, ez = bx - ax, bz - az; t = np.clip(((X - ax) * ex + (Z - az) * ez) / (ex * ex + ez * ez + 1e-9), 0, 1)
        d = np.minimum(d, np.hypot(X - ax - t * ex, Z - az - t * ez) - (ar + t * (br - ar)))
    return d - grow


def middle(z):
    return np.interp(z, OUT[:, 1], OUT[:, 0])


def join(a, b, k):
    h = np.maximum(k - np.abs(a - b), 0) / k
    return np.minimum(a, b) - h ** 3 * k / 6


def regions(x, y, z):
    """The upper's panels, 0..1: where each lies. x: outward from the middle of the foot (mm)."""
    r = {}
    r["toebox"] = smooth(z, 118, 121) * smooth(y, 26, 29)
    r["mudguard"] = smooth(z - 0.9 * np.maximum(44 - y, -40) + 0.004 * x * x, 150, 153)                                    # the toe's bumper
    r["eyestay"] = smooth(np.abs(x) - 13 - 0.05 * np.maximum(z - 40, 0), 0, 2.5) * (1 - smooth(np.abs(x) - 31 - 0.03 * (110 - z), 0, 2.5)) * smooth(z, 22, 25) * (1 - smooth(z, 116, 119)) * smooth(y, 62, 66)
    r["tongue"] = (1 - smooth(np.abs(x) - 13 - 0.05 * np.maximum(z - 40, 0), 0, 2)) * smooth(z, 8, 12) * (1 - smooth(z, 108, 112)) * smooth(y, 60, 66)
    r["heel"] = smooth(-z - 0.45 * (y - 40), 22, 25)
    r["collar"] = smooth(y - np.interp(z, [-90, -60, 0, 30], [68, 82, 88, 92]), 0, 9) * (1 - smooth(z, 26, 40))
    r["stripe"] = smooth(6.0 - np.abs(z - 8 - 0.95 * (22 - np.abs(y - 57))), 0, 1.0) * smooth(y, 34, 36) * (1 - smooth(y, 78, 80)) * (np.abs(x) > 20)   # one chevron, pointing forward
    return r


def build(h):
    d, ax = grid((48, -4, -106), (176, 150, 226), h)
    X, Y, Z = np.meshgrid(*ax, indexing="ij")
    flat = outline(X, Z)
    # the upper: the outline leaning in as it rises
    top = TOP(np.clip(Z, -90, 206)).astype(np.float32); u = np.clip((Y - 14) / (top - 14), 0, 1.4)
    lean = 30 * u ** 3.4 + 5 * u + 5 * smooth(Z, 120, 200) * u * u
    up = as_distance(np.maximum(flat + lean, -60), h); up = -join(-up, -(Y - top), 26); up = np.maximum(up, 8 - Y)
    x = X - middle(Z); r = regions(x, Y, Z)
    layer = 1.5 * r["mudguard"] + 1.7 * r["eyestay"] + 1.6 * r["heel"] + 1.0 * r["stripe"] + 5.0 * r["collar"] * smooth(np.abs(up), 0, 1) - 1.6 * r["tongue"] - 0.7 * r["toebox"] * (1 - r["mudguard"])
    layer = layer + 4.0 * r["collar"]
    up = up - gaussian_filter(layer.astype(np.float32), 0.55 / h)
    # where the foot goes in
    ank = np.sqrt(((X - 107) / 33) ** 2 + ((Z + 26) / 47) ** 2 + (np.maximum(118 - Y, 0) / 46) ** 2)
    up = np.maximum(up, -as_distance((ank - 1).astype(np.float32) * 30, h))
    # the cupsole: a wall that flares, a rolled lip, a groove with its stitching
    wall = 5.2 + 1.6 * smooth(12 - Y, 0, 12) - 1.0 * np.exp(-((Y - 21.5) / 1.4) ** 2) - 0.6 * np.exp(-((Y - 11) / 0.9) ** 2)
    lift = 6 * smooth(Z, 150, 212) ** 1.5; q = Y - lift                                                                     # the toe springs off the ground
    side = flat - wall; cap = np.maximum(q - 27.5, 1.2 - q)
    sole = np.maximum(side, cap); k = 3.2; sole = np.where((side > -k) & (cap > -k), np.hypot(np.maximum(side + k, 0), np.maximum(cap + k, 0)) - k, sole)
    tread = 1.8 * (smooth(np.abs(((Z + 0.35 * np.abs(X - 110)) % 11) - 5.5), 1.4, 2.4)); sole = np.maximum(sole, np.where(flat < 2, 3.0 - tread - q + 0.0, -9))
    d = np.minimum(up, sole).astype(np.float32)
    V, F = surface(d, (48, -4, -106), h); V = relax(V, F, 3)
    return V, F


def tube(P, r, n=10, flat=0.55, up=None):
    """A lace: a flattened tube along points P."""
    P = np.asarray(P, float); T = np.gradient(P, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True)
    U = np.tile(np.array([0, 1.0, 0]) if up is None else up, (len(P), 1)) if up is None or np.ndim(up) == 1 else np.asarray(up)
    U = U - T * (U * T).sum(1, keepdims=True); U /= np.maximum(np.linalg.norm(U, axis=1, keepdims=True), 1e-6); W = np.cross(T, U)
    a = np.linspace(0, 2 * np.pi, n, endpoint=False)
    V = (P[:, None] + r * (np.cos(a)[None, :, None] * W[:, None] + flat * np.sin(a)[None, :, None] * U[:, None])).reshape(-1, 3)
    i = np.arange((len(P) - 1) * n).reshape(-1, n); j = np.roll(i, -1, 1); F = np.vstack([np.stack([i, i + n, j], -1).reshape(-1, 3), np.stack([j, i + n, j + n], -1).reshape(-1, 3)])
    caps = [np.array([[0, k, k + 1] for k in range(1, n - 1)]), np.array([[0, k + 1, k] for k in range(1, n - 1)]) + (len(P) - 1) * n]
    return V, np.vstack([F] + caps)


def laces(V, F, rows=np.linspace(112, 34, 7), r=2.5, bow=True):
    N = normals(V, F); tree = cKDTree(V)
    def on(x, z, lift):
        y = TOP(z); p = np.array([middle(z) + x, y + 6, z])
        for _ in range(4):
            i = tree.query(p)[1]; p = np.array([p[0], V[i, 1] + 0.0, p[2]])
        i = tree.query(p)[1]; return V[i] + N[i] * lift, N[i]
    out = []
    def strand(pts, r=r):
        p, n = zip(*pts); C = spline(np.array(p), 8); U = spline(np.array(n), 8)
        out.append(tube(C, r, up=U))
    half = lambda z: 17.5 + 0.05 * max(z - 40, 0) + 0.02 * (110 - z)                     # noqa: E731
    for k, z in enumerate(rows):
        w = half(z)
        if k == 0: strand([on(-w, z, 0.2), on(-w * 0.5, z, 2.0), on(0, z, 2.6), on(w * 0.5, z, 2.0), on(w, z, 0.2)])
        else:
            for s, up in ((1, 2.2), (-1, 4.6)): strand([on(-s * half(rows[k - 1]), rows[k - 1], 0.2), on(-s * w * 0.4, z * 0.4 + rows[k - 1] * 0.6, up), on(s * w * 0.4, z * 0.7 + rows[k - 1] * 0.3, up), on(s * w, z, 0.2)])
    # the bow, pressed flat on the tongue: trousers lie over it, and one that stood up came through them
    strand([on(-17, 34, 0.5), on(-7, 33, 3.5), on(0, 32, 3.5), on(6, 31, 2.5)]); strand([on(17, 34, 0.5), on(7, 33, 3.5), on(0, 32, 5), on(-6, 31, 2.5)])
    for s in (1, -1):
        strand([on(0, 32, 3), on(s * 9, 35, 3), on(s * 19, 41, 2), on(s * 24, 49, 1.5), on(s * 19, 54, 2), on(s * 9, 45, 3.5), on(0, 34, 3)])
        strand([on(0, 33, 3), on(s * 5, 42, 4.5), on(s * 9, 53, 4.5), on(s * 14, 64, 3), on(s * 20, 71, 1.5)])
    strand([on(-4.5, 32, 2), on(-2, 33, 4.5), on(2, 33, 4.5), on(4.5, 32, 2)], r + 0.5)
    if not bow: out = out[:2 * len(rows) - 1]
    n0, VV, FF = 0, [], []
    for v, f in out: VV.append(v); FF.append(f + n0); n0 += len(v)
    VV, FF = np.vstack(VV), np.vstack(FF)
    if np.einsum("ij,ij->i", normals(VV, FF)[:10], VV[:10] - VV[:10].mean(0)).mean() < 0: FF = FF[:, ::-1]
    return VV, FF


if __name__ == "__main__":
    h = float(sys.argv[2]) if len(sys.argv) > 2 else 1.0; old = np.load(sys.argv[3]) if len(sys.argv) > 3 else None      # a third name: that shoe, laced anew
    V, F = build(h) if old is None else (old["shoe_v"], old["shoe_f"]); LV, LF = laces(V, F); print("shoe", len(V), "vertices, laces", len(LV))
    np.savez(sys.argv[1], shoe_v=V, shoe_f=F, lace_v=LV, lace_f=LF)
