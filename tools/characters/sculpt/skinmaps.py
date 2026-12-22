"""Teo's skin, painted texel by texel onto the game mesh: colour, normals and
AO/roughness, taken from the full sculpt (millions of triangles) and from
where each spot is on the body. No photos: every pore, freckle and shaved
hair comes from the functions below.

    python skinmaps.py head.npz body.npz game.npz outfolder [size]
"""
import math
import os
import sys
import time

import numba as nb
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter
from scipy.spatial import cKDTree

import body as B
import groom
from field import Sculpt, normals
from groom import smooth

EYES = B.EYES
CHARTS = ["face", "scalp", "body", "limbs", "hands"]


# ---- noise ---------------------------------------------------------------------
@nb.njit(cache=True, inline="always")
def _h(x, y, z, s):
    n = (x * 374761393 + y * 668265263 + z * 2147483647 + s * 1274126177) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n = ((n ^ (n >> 16)) * 2246822519) & 0xFFFFFFFF
    return ((n ^ (n >> 13)) & 0xFFFFFF) / 16777215.0


@nb.njit(cache=True, parallel=True)
def noise(P, scale, octaves, seed):
    """Smooth value noise in 3D, 0..1."""
    out = np.zeros(len(P), np.float32)
    for i in nb.prange(len(P)):
        a, t, f, v = 1.0, 0.0, scale, 0.0
        for o in range(octaves):
            x, y, z = P[i, 0] * f + 31.7 * o, P[i, 1] * f + 11.3 * o, P[i, 2] * f + 5.1 * o
            ix, iy, iz = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
            fx, fy, fz = x - ix, y - iy, z - iz
            fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10); fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10); fz = fz * fz * fz * (fz * (fz * 6 - 15) + 10)
            s = 0.0
            for dx in range(2):
                for dy in range(2):
                    for dz in range(2):
                        w = (fx if dx else 1 - fx) * (fy if dy else 1 - fy) * (fz if dz else 1 - fz)
                        s += w * _h(ix + dx, iy + dy, iz + dz, seed + o)
            v += a * s; t += a; a *= 0.55; f *= 2.03
        out[i] = min(1.0, max(0.0, 0.5 + (v / t - 0.5) * 1.6))
    return out


@nb.njit(cache=True, parallel=True)
def cells(P, scale, seed):
    """Distance to the nearest cell middle, and to the nearest cell wall."""
    n = len(P); a = np.zeros(n, np.float32); e = np.zeros(n, np.float32)
    for i in nb.prange(n):
        x, y, z = P[i, 0] * scale, P[i, 1] * scale, P[i, 2] * scale
        ix, iy, iz = int(math.floor(x)), int(math.floor(y)), int(math.floor(z))
        d1, d2 = 9.0, 9.0
        for dx in range(-1, 2):
            for dy in range(-1, 2):
                for dz in range(-1, 2):
                    cx, cy, cz = ix + dx, iy + dy, iz + dz
                    q = (cx + _h(cx, cy, cz, seed) - x) ** 2 + (cy + _h(cx, cy, cz, seed + 1) - y) ** 2 + (cz + _h(cx, cy, cz, seed + 2) - z) ** 2
                    if q < d1: d1, d2 = q, d1
                    elif q < d2: d2 = q
        a[i] = math.sqrt(d1); e[i] = 0.5 * (math.sqrt(d2) - math.sqrt(d1))
    return a, e


# ---- which triangle paints which texel -------------------------------------------
@nb.njit(cache=True)
def raster(uv, n):
    tri = np.full((n, n), -1, np.int32); bar = np.zeros((n, n, 3), np.float32)
    for t in range(len(uv)):
        a, b, c = uv[t, 0] * n - 0.5, uv[t, 1] * n - 0.5, uv[t, 2] * n - 0.5
        d = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(d) < 1e-9: continue
        x0, x1 = max(0, int(min(a[0], b[0], c[0]))), min(n - 1, int(max(a[0], b[0], c[0])) + 1)
        y0, y1 = max(0, int(min(a[1], b[1], c[1]))), min(n - 1, int(max(a[1], b[1], c[1])) + 1)
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                w1 = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / d
                w2 = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / d
                w0 = 1 - w1 - w2
                if w0 > -1e-4 and w1 > -1e-4 and w2 > -1e-4:
                    tri[y, x] = t; bar[y, x, 0] = w0; bar[y, x, 1] = w1; bar[y, x, 2] = w2
    return tri, bar


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def mix(a, b, t):
    return a + (np.asarray(b, np.float32) - a) * t[:, None].astype(np.float32)


class High:
    """The full sculpt, to look up the true surface near any spot."""
    def __init__(self, head, body):
        H, D = np.load(head), np.load(body)
        hv, bv = H["head_v"] + [0, EYES, 0], D["body_v"] + [0, EYES, 0]
        hn, bn = normals(hv, H["head_f"]), normals(bv, D["body_f"])
        hk, bk = hv[:, 1] > EYES - 152, bv[:, 1] < EYES - 146
        self.V = np.vstack([hv[hk], bv[bk]]); self.N = np.vstack([hn[hk], bn[bk]])
        self.R = np.vstack([(H["rest"] - H["head_v"])[hk], np.zeros((bk.sum(), 3))])          # to the unbent head
        self.pit = np.concatenate([self.hollow(hv, H["head_f"], hn)[hk], self.hollow(bv, D["body_f"], bn)[bk]])
        self.tree = cKDTree(self.V)

    @staticmethod
    def hollow(V, F, N):
        """How sunk each point is below its surroundings (mm): creases, corners of the eye."""
        import scipy.sparse as sp
        e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); n = len(V)
        A = sp.coo_matrix((np.ones(len(e), np.float32), (e[:, 0], e[:, 1])), (n, n)).tocsr(); A = A + A.T
        W = sp.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
        S = V.astype(np.float32)
        for _ in range(26): S = 0.5 * (S + W @ S)
        return ((S - V) * N).sum(1)

    def at(self, P, N):
        d, i = self.tree.query(P, k=6, workers=-1)
        w = 1 / (d + 0.08) ** 2 * np.clip((self.N[i] * N[:, None]).sum(2) + 0.1, 0.002, 1)
        w /= w.sum(1, keepdims=True); w = w[..., None]
        return unit((self.N[i] * w).sum(1)), (self.R[i] * w).sum(1), (self.pit[i] * w[..., 0]).sum(1)


def occlusion(V, T, N, rays=72, reach=260.0):
    """How much sky each vertex sees, from the mesh itself."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    tree = BVHTree.FromPolygons([tuple(v) for v in V], [tuple(t) for t in T.tolist()])
    k = np.arange(rays) + 0.5; z = np.sqrt(1 - k / rays); r = np.sqrt(k / rays); a = k * 2.399963
    out = np.zeros(len(V))
    for i in range(len(V)):
        n = N[i]; t = unit(np.cross(n, [0, 1.0, 0] if abs(n[1]) < 0.9 else [1.0, 0, 0])); b = np.cross(n, t)
        D = (r * np.cos(a))[:, None] * t + (r * np.sin(a))[:, None] * b + z[:, None] * n
        o = Vector(V[i] + n * 0.35); s = 0.0
        for d in D:
            h = tree.ray_cast(o, Vector(d), reach)[3]
            s += 1.0 if h is None else min(1.0, h / reach) ** 0.7
        out[i] = s / rays
    return out


# ---- colour, pores, shine ---------------------------------------------------------
def paint(P, R, N, pit, chart):
    """P: where on the A-posed body (mm, floor 0); R: the same on the unbent head."""
    n = len(P); Q = (P * 0.01).astype(np.float64); H = R - [0, EYES, 0]
    head = smooth(P[:, 1], EYES - 175, EYES - 140) * (np.abs(P[:, 0]) < 130)
    m = groom.masks(H); m = {k: np.asarray(v * (head > 0), np.float32) for k, v in m.items()}
    lips, beard = m["lips"], m["beard"] * smooth(P[:, 1], EYES - 165, EYES - 118)
    big, mid, fine = noise(Q, 2.2, 3, 1), noise(Q, 9.0, 4, 2), noise(Q, 45.0, 3, 3)
    c = mix(np.tile(np.float32([0.355, 0.178, 0.105]), (n, 1)), (0.405, 0.215, 0.130), smooth(big, 0.3, 0.7))
    c = mix(c, (0.33, 0.145, 0.082), 0.45 * smooth(mid, 0.35, 0.75))
    # the rest of the body: joints redder and darker, palms and soles pale and pink
    x, y = np.abs(P[:, 0]), P[:, 1]
    along = (x - B.SHOULDER[0]) * B.U[0] + (y - B.SHOULDER[1]) * B.U[1]; out = (x - B.SHOULDER[0]) * B.N[0] + (y - B.SHOULDER[1]) * B.N[1]
    side = np.column_stack([np.sign(P[:, 0]), np.ones(n), np.ones(n)]); A = P * [1, 1, 1]; A[:, 0] = x
    back = (N * side) @ B.N                                                                   # + the back of the arm, - the palm
    onarm = smooth(along, 40, 90) * (x > 190) * (y < 1500)
    rough = np.zeros(n)
    c = mix(c, (0.300, 0.140, 0.080), 0.40 * onarm * smooth(along, 230, 420) * smooth(back, -0.4, 0.6))     # sun on the forearms
    knuck = np.zeros(n)
    for k, q in B.JOINTS.items():
        if k[-1] != "4" and k != "f1-1": knuck = np.maximum(knuck, np.exp(-((np.linalg.norm(A - q, axis=1) - 7) / 5.5).clip(0) ** 2))
    knuck *= smooth(back, 0.1, 0.8) * onarm
    c = mix(c, (0.335, 0.120, 0.070), 0.55 * knuck)
    palm = onarm * smooth(along, 550, 575) * smooth(-back, 0.05, 0.55)
    c = mix(c, (0.470, 0.235, 0.160), 0.75 * palm); c = mix(c, (0.46, 0.165, 0.110), 0.35 * palm * smooth(mid, 0.35, 0.75))
    elbow = np.exp(-(np.linalg.norm(A - (B.SHOULDER + B.U * 302 - B.Z * 31), axis=1) / 24) ** 2)
    knee = np.exp(-(np.linalg.norm(A - [100, 508, 45], axis=1) / 34) ** 2)
    c = mix(c, (0.255, 0.105, 0.062), 0.55 * np.clip(elbow + knee, 0, 1))
    nip = np.linalg.norm(A - [74, 1326, 100], axis=1)
    c = mix(c, (0.215, 0.080, 0.055), 0.8 * (1 - smooth(nip + 2.5 * mid, 10, 15)))
    sole = smooth(-N[:, 1], 0.3, 0.8) * (y < 40); c = mix(c, (0.47, 0.25, 0.17), 0.7 * sole)
    nail = np.zeros(n)
    for q, ax, r in B.NAILS:
        l = (A - q) @ np.linalg.inv(np.asarray(ax)).T / np.asarray(r)
        nail = np.maximum(nail, (1 - smooth(np.hypot(l[:, 0], l[:, 2]), 0.80, 0.95)) * (np.abs(l[:, 1]) < 2.2) * (l[:, 1] > -0.6))
    # the face
    under, eye, scalp, brow, blood = m["under"], m["eye"], m["scalp"], m["brow"], m["blood"]
    c = mix(c, (0.42, 0.120, 0.072), blood * (0.45 + 0.45 * smooth(mid, 0.2, 0.8)))
    c = mix(c, (0.22, 0.095, 0.075), 0.45 * under); c = mix(c, (0.24, 0.10, 0.070), 0.22 * eye)
    c = mix(c, (0.180, 0.104, 0.078), 0.24 * beard); c = mix(c, (0.15, 0.088, 0.062), 0.62 * scalp); c = mix(c, (0.14, 0.075, 0.050), 0.40 * brow)
    spots = np.zeros(n)                                                                    # freckles and sun marks: small, few, each its own strength
    for scale, seed in ((7.5, 80), (12.0, 84)):
        a, _ = cells(Q, scale, seed); own = noise(Q, scale * 0.45, 1, seed)
        spots = np.maximum(spots, (1 - smooth(a, 0.05, 0.13)) * smooth(own, 0.42, 0.80))
    c = mix(c, (0.20, 0.085, 0.045), 0.42 * spots * (1 - palm) * (1 - lips))
    a, _ = cells(Q, 1.35, 90); mole = (1 - smooth(a, 0.012, 0.020)) * (1 - lips) * (1 - palm); c = mix(c, (0.075, 0.032, 0.020), 0.85 * mole)
    lipc = mix(np.tile(np.float32([0.285, 0.092, 0.072]), (n, 1)), (0.350, 0.128, 0.098), smooth(mid, 0.3, 0.7)); c = c + (lipc - c) * lips[:, None]
    c = mix(c, (0.46, 0.27, 0.17), 0.16 * smooth(fine, 0.3, 0.7))
    c = mix(c, (0.52, 0.30, 0.225), 0.8 * nail)
    c = mix(c, c * [0.60, 0.42, 0.38], np.clip(pit / 1.1, 0, 1) * 0.55)                                 # blood shows where skin folds
    # pores and the net of fine lines between them, in mm of height
    w = Q + 0.012 * (np.column_stack([noise(Q, 30.0, 2, 20 + k) for k in range(3)]) - 0.5)
    p1, _ = cells(w, 105.0, 30); p2, _ = cells(w, 230.0, 40); _, net = cells(w, 150.0, 50); _, wide = cells(w, 62.0, 60)
    pore = smooth(p1, 0.10, 0.42); tiny = smooth(p2, 0.0, 0.5); net = smooth(net, 0.0, 0.12); wide = smooth(wide, 0.0, 0.10)
    onface = head * (1 - scalp)
    hgt = onface * (pore * (0.55 + 0.6 * blood) + 0.30 * tiny + 0.30 * net) + (1 - onface) * (0.75 * wide + 0.35 * net + 0.2 * tiny)
    hgt *= (1 - lips) * (1 - nail)
    hgt += lips * 2.4 * noise(Q * [110 / 14, 1.0, 12 / 14], 14.0, 3, 70)
    hgt += 1.6 * noise(Q, 22.0, 4, 71) * (1 - nail)
    lines = np.abs(np.sin(along * 0.9)); hgt -= 1.3 * knuck * (1 - smooth(lines, 0.0, 0.35))        # the knuckles' folds
    hgt = hgt * 0.115 + 0.18 * nail
    rough = 0.47 + 0.15 * smooth(mid, 0.2, 0.8) - 0.10 * lips + 0.05 * (1 - head)
    oil = np.clip(np.exp(-(H[:, 0] / 16) ** 2) * (H[:, 1] > -48) * (H[:, 2] > 70) + 0.6 * np.exp(-((H[:, 1] - 45) / 22) ** 2) * (H[:, 2] > 60), 0, 1) * head
    rough -= 0.10 * oil; rough += 0.05 * (1 - pore) * onface; rough = rough * (1 - nail) + 0.30 * nail
    return np.clip(c, 0.004, 0.95), hgt, rough



def strokes(c, idx, tree, hairs, colour, strength, n):
    """Draws short hairs into the colour: shaved stubble, the clipped sides, brow roots."""
    flat = c.reshape(-1, 3)
    pts = np.linspace(0, 1, 9)[None, :, None] * (hairs[:, -1] - hairs[:, 0])[:, None] + hairs[:, 0][:, None]
    d, j = tree.query(pts.reshape(-1, 3), workers=-1)
    ok = d < 1.0; px = np.unique(np.stack([np.repeat(np.arange(len(hairs)), 9)[ok], idx[j[ok]]], 1), axis=0)[:, 1]
    count = np.bincount(px, minlength=n * n); k = (1 - (1 - strength) ** count)[:, None]
    flat[:] = flat * (1 - k) + np.float32(colour) * k


def main():
    a = sys.argv[1:]; size = int(a[4]) if len(a) > 4 else 2048
    t0 = time.time(); s = Sculpt(); B.muscles(s); B.hand(s)                                            # nails and joints
    G = np.load(a[2]); V, T, UV, C = G["v"], G["t"], G["uv"].astype(np.float64), G["chart"]
    Nv = normals(V, T); high = High(a[0], a[1]); print("sculpt read %.0f s" % (time.time() - t0))
    aofile = a[2].replace(".npz", "-ao.npy")
    if os.path.exists(aofile) and len(np.load(aofile)) == len(V): ao = np.load(aofile)
    else: ao = occlusion(V, T, Nv); np.save(aofile, ao); print("occlusion %.0f s" % (time.time() - t0))
    H = np.load(a[0]); hairs, _ = groom.grow(H["rest"], H["head_v"], H["head_f"], scalp=30000)
    lift = lambda q: q + [0, EYES, 0]                                                                  # noqa: E731
    os.makedirs(a[3], exist_ok=True)
    for ci, name in enumerate(CHARTS):
        m = np.where(C == ci)[0]; tri, bar = raster(UV[m], size)
        ok = tri >= 0; t = m[tri[ok]]; b = bar[ok][..., None].astype(np.float64)
        P = (V[T[t]] * b).sum(1); N = unit((Nv[T[t]] * b).sum(1))
        hn, dr, pit = high.at(P, N)
        col, hgt, rough = paint(P, P + dr, hn, pit, name)
        # fine height -> slopes along u and v, in mm per mm
        full = np.zeros((size, size)); full[ok] = hgt
        near = distance_transform_edt(~ok, return_distances=False, return_indices=True); full = full[near[0], near[1]]
        gv, gu = np.gradient(full); gu, gv = gu[ok] * size, gv[ok] * size                              # height per unit u, v
        e1, e2 = V[T[t, 1]] - V[T[t, 0]], V[T[t, 2]] - V[T[t, 0]]; d1, d2 = UV[t, 1] - UV[t, 0], UV[t, 2] - UV[t, 0]
        fn = unit(np.cross(e1, e2)); det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]; det = np.where(np.abs(det) < 1e-12, 1e-12, det)[:, None]
        Pu = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) / det; Pv = (e2 * d1[:, :1] - e1 * d2[:, :1]) / det
        area = (np.cross(Pu, Pv) * fn).sum(1, keepdims=True)
        Gu, Gv = np.cross(Pv, fn) / area, np.cross(fn, Pu) / area                                      # surface gradients of u and v
        want = unit(hn - Gu * gu[:, None] - Gv * gv[:, None])
        # into the frame the shader builds (perturbNormal): gradients of u and v laid onto the drawn normal
        Tu, Tv = Gu - N * (Gu * N).sum(1, keepdims=True), Gv - N * (Gv * N).sum(1, keepdims=True)
        k = np.maximum(np.linalg.norm(Tu, axis=1), np.linalg.norm(Tv, axis=1))[:, None]; Tu /= k; Tv /= k
        z = np.clip((want * N).sum(1), 0.15, 1); flat = want - N * (want * N).sum(1, keepdims=True)
        uu, vv, uv_ = (Tu * Tu).sum(1), (Tv * Tv).sum(1), (Tu * Tv).sum(1); D = np.maximum(uu * vv - uv_ ** 2, 0.05)
        fu, fv = (flat * Tu).sum(1), (flat * Tv).sum(1)
        tn = unit(np.column_stack([(fu * vv - fv * uv_) / D, (fv * uu - fu * uv_) / D, z]))
        shade = (ao[T[t]] * b[..., 0]).sum(1) * (1 - 0.65 * np.clip(pit / 0.9, 0, 1))
        img = np.zeros((size, size, 3), np.float32); img[ok] = col
        if name in ("face", "scalp"):
            idx = np.flatnonzero(ok); tree = cKDTree(P)
            strokes(img, idx, tree, lift(hairs["stubble"][0]), (0.045, 0.030, 0.024), 0.24, size)
            hp = hairs["scalp"][0]; strokes(img, idx, tree, lift(hp[:, [0, 1, 2]]), (0.020, 0.013, 0.010), 0.55, size)
            strokes(img, idx, tree, lift(hairs["brow"][0][:, :3]), (0.020, 0.013, 0.010), 0.40, size)
        def save(kind, arr, q):
            arr = arr[near[0], near[1]]                                                                # past the seams, so no gaps show
            im = Image.fromarray((np.clip(arr, 0, 1) * 255 + 0.5).astype(np.uint8)[::-1]); im.save(os.path.join(a[3], "%s_%s.jpg" % (name, kind)), quality=q, subsampling=0)
        save("albedo", np.where(img <= 0.0031308, img * 12.92, 1.055 * np.maximum(img, 1e-6) ** (1 / 2.4) - 0.055), 94)
        q = np.zeros_like(img); q[ok] = tn * 0.5 + 0.5; save("normal", q, 95)
        q[ok] = np.column_stack([shade, rough, np.zeros(len(rough))]); save("arm", q, 92)
        print("%-6s %.0f s, tilt mean %.2f, ao %.2f..%.2f" % (name, time.time() - t0, np.degrees(np.arccos(tn[:, 2])).mean(), shade.min(), shade.max()), flush=True)


main()
