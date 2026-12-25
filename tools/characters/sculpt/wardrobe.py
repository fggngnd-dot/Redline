"""The draped clothes made ready for the game: pattern pieces unwrapped along
the grain, fabric painted thread by thread, seams and stitching where the
pieces meet, hems with real thickness, a zip, smooth weights taken from the
body, and the skin (or cloth) underneath left out where nothing can see it.

    blender -b --factory-startup --python-use-system-env -P wardrobe.py -- game.npz clothes.npz shoes.npz out.npz [size]
    (needs game-weights.npy from pack.py; textures go to a folder named after out)
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
import scipy.sparse as sp
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from scipy.spatial import cKDTree

import body as B
from bake import Chart, cells, mix, noise, unit
from clothes import arm, lower, rims
from field import normals
from gamemesh import arrays, make, reduce, unwrap
from groom import smooth
from pack import BONES, RIG, K, bind, joints
from person import FACE_E, FACE_F, WOMAN


def row(n, c):
    return np.tile(np.float32(c), (n, 1))


def blend(a, b, t):
    return a * (1 - t[:, None]) + b * t[:, None]


def on_sleeve(X, seam=12):
    l, f, o = arm(X)
    return (l > seam) & (np.abs(X[..., 0]) > 172) & ((l < 120) | (np.hypot(f, o) < 125))         # not the hips, which lie "along the arm" too, but far below it


# ---- pattern pieces ----------------------------------------------------------------
def pieces(name, X, F):
    """Which pattern piece each triangle belongs to, and the grain (which way is up)."""
    c = X[F].mean(1); l, f, o = arm(c); side = (c[:, 0] > 0).astype(int); y, z = c[:, 1], c[:, 2]
    up = np.tile([0, 1.0, 0], (len(X), 1))
    if name == "jeans": return 1 + 2 * side + (z > -8), up                              # front and back of each leg
    slv, sv = on_sleeve(c), on_sleeve(X)
    up[sv] = -B.U; up[sv, 0] *= np.sign(X[sv, 0])
    if name == "tee" and WOMAN: return np.where(slv, 4 + 2 * side + (f > -4), np.where(z > -20, 1, 2)), up      # a sleeve in two halves lies flat, so its ribs run true
    if name == "tee": return np.where(slv, 4 + side, np.where(z > -20, 1, 2)), up
    lab = np.where(slv, 4 + 2 * side + (f > -4), np.where(z > -20, 1 + 2 * side, 2))
    lab = np.where(slv & (l > 508), 10 + 2 * side + (f > -4), lab)                       # knitted cuffs, hem band, collar
    lab = np.where(~slv & (y < 995), 20 + np.where(z > -20, side, 2), lab)
    return np.where(~slv & (y > np.interp(z, [0, 66], [1534, 1478])), 30 + np.where(z > -20, side, 2), lab), up


def clean(lab, F):
    """A triangle mostly ringed by another piece joins it. Also returns the pairs of neighbours."""
    E = np.sort(np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]), 1); tri = np.tile(np.arange(len(F)), 3); o = np.lexsort((E[:, 1], E[:, 0]))
    same = (E[o][1:] == E[o][:-1]).all(1); pa, pb = tri[o][1:][same], tri[o][:-1][same]
    for _ in range(8):
        df = lab[pa] != lab[pb]; n = np.bincount(np.r_[pa, pb], np.r_[df, df].astype(float), len(F)); new = lab.copy()
        for x, w in ((pa, pb), (pb, pa)):
            m = df & (n[x] >= 2); new[x[m]] = lab[w[m]]
        lab = new
    return lab, pa, pb


def lines(X, F, lab, pa, pb):
    """Points along every seam and along every open edge, with the line's direction."""
    m = lab[pa] != lab[pb]; seams = []
    for i, j in zip(F[pa[m]], F[pb[m]]):
        e = [q for q in i if q in j]
        if len(e) == 2: seams.append(e)

    def pts(e):
        e = np.array(e).reshape(-1, 2); A, D = X[e[:, 0]], X[e[:, 1]] - X[e[:, 0]]; s = np.arange(6) / 6
        return (A[:, None] + D[:, None] * s[None, :, None]).reshape(-1, 3), np.repeat(unit(D), 6, 0)
    P, D = pts(seams); t = cKDTree(P); near = t.query_ball_point(P, 22)                  # sewn straight, whatever way the triangles run
    P = np.array([P[i].mean(0) for i in near]); D = unit(np.array([(D[i] * np.sign((D[i] @ D[k]))[:, None]).mean(0) for k, i in enumerate(near)]))
    return (P, D), pts(rims(F))


class Seams:
    """Distance to, and position along, the nearest seam (s, sa) and open edge (r, ra)."""
    def __init__(self, P, seam, rim):
        self.P = P; self.s, self.sa = self.to(seam); self.r, self.ra = self.to(rim)

    def to(self, line):
        d, i = cKDTree(line[0]).query(self.P, workers=-1); t = line[1][i]
        t = t * np.where((t * [1, 1.7, 1.3]).sum(1, keepdims=True) < 0, -1, 1)
        return d, (self.P * t).sum(1)


def stitch(d, along, at, length=3.4, gap=0.9, wide=0.45):
    """A row of thread `at` mm from a line."""
    t = np.abs((along % (length + gap)) - (length + gap) / 2) - length / 2
    return (1 - smooth(np.abs(d - at), wide * 0.6, wide * 1.7)) * (1 - smooth(t, -0.4, 0.5))


def groove(d, w):
    return np.exp(-(d / w) ** 2)


# ---- fabrics: colour (linear), height (mm), roughness, metal --------------------------
def tee_cloth(k, X, info, uvmm, L):
    P, n = k.of(X), len(k.t); Q = P * 0.01; u, v = uvmm.T
    knit = np.sin(u * 2 * np.pi / 1.6) * (0.55 + 0.45 * np.sin(v * 2 * np.pi / 1.7 + np.abs(((u / 1.6) % 1) - 0.5) * 4)); fuzz = noise(Q, 60, 3, 6)
    c = row(n, (0.52, 0.505, 0.47)) * (0.93 + 0.12 * noise(Q, 3.0, 4, 5))[:, None] * (0.965 + 0.035 * knit + 0.06 * (fuzz - 0.5))[:, None]
    h = 0.055 * knit + 0.10 * fuzz; neck = P[:, 1] > 1440; band = neck & (L.r < 19); rib = np.sin(L.ra * 2 * np.pi / 2.6)
    h = np.where(band, 0.22 * rib + 0.5, h); c = np.where(band[:, None], c * (0.95 + 0.05 * rib)[:, None], c); h -= 0.7 * groove(L.r - 19.5, 0.9) * neck
    st = ~neck * np.maximum(stitch(L.r, L.ra, 19), stitch(L.r, L.ra, 22.5)); h += 0.22 * st - 0.25 * groove(L.r - 24, 1.0) * ~neck
    c = mix(c, (0.60, 0.585, 0.55), 0.6 * st); h += 0.25 * groove(L.s - 3, 1.6) - 0.45 * groove(L.s, 1.0) * (L.r > 8)
    return c, h, 0.88 - 0.05 * fuzz, 0.0


def rib_knit(k, X, info, uvmm, L):
    """Her top: a fine two-by-two rib in deep rust, with a flat band at the neck and cuffs."""
    P, n = k.of(X), len(k.t); Q = P * 0.01; u, v = uvmm.T; fuzz = noise(Q, 60, 3, 6)
    slv = on_sleeve(P, 0); _, f, o = arm(P); u = np.where(slv, np.arctan2(f, o) * 54 * 3.6 / (2 * np.pi), u); u, v = u, np.where(slv, arm(P)[0], v)      # down the sleeve the ribs follow the arm
    rib = np.cos(u * 2 * np.pi / 3.6); rib = np.sign(rib) * np.abs(rib) ** 0.7; loops = np.sin(v * 2 * np.pi / 1.5 + np.abs(((u / 1.8) % 1) - 0.5) * 4)
    hem = (P[:, 1] > 1390) | on_sleeve(P, 480); band = hem & (L.r < 13)
    rib = np.where(band, 0.35 * np.cos(L.ra * 2 * np.pi / 2.4), rib) * (1 - hem * np.exp(-((L.r - 13.5) / 2.2) ** 2))      # both ribs run out where the band is sewn on, so the join is one clean line
    c = row(n, (0.118, 0.030, 0.026)) * (0.92 + 0.14 * noise(Q, 3.0, 4, 5))[:, None] * (0.90 + 0.10 * rib + 0.03 * loops + 0.12 * (fuzz - 0.5))[:, None]
    h = 0.34 * rib + 0.05 * loops + 0.09 * fuzz + 0.30 * (1 - smooth(L.r, 11.5, 15.0)) * hem - 0.16 * groove(L.r - 14.0, 1.8) * hem - 0.30 * groove(L.s, 1.0) * (L.r > 8) * ~on_sleeve(P, 14)
    return c, h, 0.86 - 0.05 * fuzz, 0.0


def creases(P, seed=11):
    """The folds a pair of jeans keeps from being worn, as height in mm. Each is a curved line on the leg, by the angle round it
    (0 front, 90 outer side, 180 back, 270 inner side) and the height; no two alike, and the legs don't match."""
    rng = np.random.default_rng(seed); out = np.zeros(len(P), np.float32); y = P[:, 1]; ys = np.arange(40.0, 1040.0, 20.0)
    for s in (1, -1):
        leg = np.where(P[:, 0] * s > 0)[0]; Q = P[leg] * [s, 1, 1]; mid = []
        for q in ys:
            m = np.abs(Q[:, 1] - q) < 15; mid.append([(Q[m, a].min() + Q[m, a].max()) / 2 for a in (0, 2)] + [np.ptp(Q[m, 2]) / 2] if m.sum() > 30 else [np.nan] * 3)
        mid = np.array(mid); ok = ~np.isnan(mid[:, 0]); cx, cz, R = (np.interp(Q[:, 1], ys[ok], mid[ok, a]) for a in range(3))
        ang = np.degrees(np.arctan2(Q[:, 0] - cx, Q[:, 2] - cz)) % 360; got = []
        j = lambda w: rng.uniform(-w, w)                                                   # noqa: E731
        for i in range(6): got.append((-62 + j(8), 856 + 9 * i + j(5), 38 + 5 * i + j(16), 880 + 22 * i + j(9), 8 + j(6), 5.5 + j(1.5), 1.9 + j(0.6)))        # whiskers, out from the fly
        for i in range(4): got.append((-78 + j(8), 838 - 22 * i + j(6), 2 - 8 * i + j(16), 792 - 42 * i + j(14), -10 + j(8), 8 + j(2), 2.9 + j(0.7)))      # pulled down from the crotch
        for i in range(3): got.append((128 + j(10), 838 - 20 * i + j(6), 238 + j(12), 846 - 22 * i + j(7), -16 + j(6), 7 + j(2), 1.9 + j(0.5)))                # under the seat
        for i in range(8):                                                                    # behind the knee: they cross into a honeycomb
            up = 13 * (-1) ** i; got.append((112 + j(14), 566 - 19 * i + up + j(5), 246 + j(14), 566 - 19 * i - up + j(5), -7 + j(7), 5.5 + j(1.5), 2.5 + j(0.6)))
        for i in range(5):                                                                    # from there round to the front, below the kneecap
            a = 1 if i % 2 else -1; got.append((a * (105 + j(10)), 535 - 24 * i + j(8), a * (28 + j(14)), 478 - 26 * i + j(12), 6 + j(6), 7.5 + j(2), 1.9 + j(0.5)))
        for i in range(5): got.append((rng.uniform(0, 360), 400 - 32 * i + j(12), None, 330 - 34 * i + j(14), j(10), 12 + j(3), 3.1 + j(0.8)))                  # long slack ones on the shin
        for i in range(5): got.append((rng.uniform(-60, 200), 740 - 34 * i + j(12), None, 690 - 34 * i + j(14), j(8), 12 + j(3), 2.4 + j(0.7)))                  # and a few on the thigh
        for i in range(11):                                                                   # stacked over the shoe, half round, now from one side, now the other
            a = 180 * (i % 2) + j(35); got.append((a - 85 + j(20), 246 - 15.5 * i + j(4), a + 85 + j(20), 240 - 15.5 * i + j(6), -9 + j(6), 6.5 + j(1.5), 2.9 + j(0.7)))
        for a0, y0, a1, y1, bow, wide, tall in got:
            a1 = a0 + rng.choice([-1, 1]) * rng.uniform(50, 95) if a1 is None else a1; t = np.linspace(0, 1, 40); wob = 2.2 * np.sin(t * rng.uniform(5, 11) + rng.uniform(0, 6))
            la = a0 + (a1 - a0) * t; ly = y0 + (y1 - y0) * t + bow * 4 * t * (1 - t) + wob; am = (a0 + a1) / 2
            near = np.where((Q[:, 1] > ly.min() - 3.5 * wide) & (Q[:, 1] < ly.max() + 3.5 * wide))[0]; da = (ang[near] - am + 180) % 360 - 180
            keep = np.abs(da) < abs(a1 - a0) / 2 + 30; near, da = near[keep], da[keep]; k = np.pi / 180 * np.median(R[near]) if len(near) else 1.0
            line = np.column_stack([(la - am) * k, ly]); fine = np.linspace(0, 39, 400); line = np.column_stack([np.interp(fine, np.arange(40), line[:, a]) for a in (0, 1)])
            d, i = cKDTree(line).query(np.column_stack([da * k, Q[near, 1]]), workers=-1); along = i / 399; end = np.clip(np.minimum(along, 1 - along) / 0.38, 0, 1) ** 0.8
            w = wide * (0.7 + 0.5 * end); out[leg[near]] += (tall * end * (np.exp(-(d / w) ** 2) - 0.42 * np.exp(-(d / (2.3 * w)) ** 2))).astype(np.float32)
    return out


def slack(P, seed=5):
    """The folds a light jacket hangs in, as height in mm: drawn from the shoulder blades down to the waist, gathered over the
    knitted band, and bunched inside the elbow. Drawn on the pattern as (across, up) for the body, (round, along) for a sleeve."""
    rng = np.random.default_rng(seed); out = np.zeros(len(P)); slv = on_sleeve(P); l, f, o = arm(P); j = lambda w: rng.uniform(-w, w)          # noqa: E731

    def draw(who, A, B, x0, y0, x1, y1, bow, wide, tall):
        t = np.linspace(0, 1, 200); n = unit(np.array([[y0 - y1, x1 - x0]], float))[0]; s = bow * 4 * t * (1 - t) + 2.5 * np.sin(t * rng.uniform(4, 8) + rng.uniform(0, 6))
        line = np.column_stack([x0 + (x1 - x0) * t + n[0] * s, y0 + (y1 - y0) * t + n[1] * s]); d, i = cKDTree(line).query(np.column_stack([A[who], B[who]]), workers=-1)
        end = np.clip(np.minimum(i, 199 - i) / 80, 0, 1); end = end * end * (3 - 2 * end); w = wide * (0.7 + 0.4 * end); out[who] += tall * end * (np.exp(-(d / w) ** 2) - 0.40 * np.exp(-(d / (2.2 * w)) ** 2))
    back = np.where(~slv & (P[:, 2] < 0))[0]
    for s in (1, -1):
        for i in range(4): draw(back, P[:, 0], P[:, 1], s * (118 - 14 * i + j(8)), 1372 - 34 * i + j(14), s * (72 - 34 * i + j(14)), 1175 - 28 * i + j(18), s * j(14), 18 + j(3), 3.9 + j(0.8))
        for i in range(2): draw(back, P[:, 0], P[:, 1], s * (150 + j(6)), 1290 - 90 * i + j(12), s * (88 + j(12)), 1150 - 60 * i + j(14), s * j(10), 17 + j(3), 3.6 + j(0.7))
    for who, n in ((back, 9), (np.where(~slv & (P[:, 2] >= 0))[0], 8)):                              # the cloth blouses over the band in short upright gathers
        for i in range(n):
            x = -168 + 336 * (i + 0.5) / n + j(12)
            if who is back or abs(x) > 70: draw(who, P[:, 0], P[:, 1], x, 1004 + j(4), x + j(20), 1066 + j(20), j(5), 8 + j(2), 3.8 + j(1.0))
    for s in (1, -1):
        who = np.where(slv & (P[:, 0] * s > 0))[0]; rnd = np.arctan2(f, o) * 55                       # inside the elbow, and slack lines on the forearm
        for i in range(6): draw(who, rnd, l, 62 + j(16), 228 + 20 * i + j(6), 148 + j(16), 238 + 18 * i + j(10), j(8), 8 + j(2), 2.8 + j(0.8))
        for i in range(3): draw(who, rnd, l, -90 + 75 * i + j(20), 340 + 24 * i + j(12), -50 + 75 * i + j(25), 440 + 14 * i + j(12), j(10), 11 + j(3), 2.2 + j(0.6))
    return out


def crumple(P, seed=23):
    """The smaller, sharper folds of a light jacket, as height in mm: fanned out from the crook of the elbow, stacked above the
    cuffs, pulled from the armpits over chest and back, and gathered over the band. Drawn like `slack`; the two sides don't match."""
    rng = np.random.default_rng(seed); out = np.zeros(len(P), np.float32); slv = on_sleeve(P); l, f, o = arm(P); TURN = 2 * np.pi * 55
    j = lambda w: rng.uniform(-w, w)                                                       # noqa: E731

    def draw(who, A, B, x0, y0, x1, y1, bow, wide, tall, turn=None):
        t = np.linspace(0, 1, 240); n = unit(np.array([[y0 - y1, x1 - x0]], float))[0]; s = bow * 4 * t * (1 - t) + rng.uniform(1.0, 2.6) * np.sin(t * rng.uniform(5, 11) + rng.uniform(0, 6))
        line = np.column_stack([x0 + (x1 - x0) * t + n[0] * s, y0 + (y1 - y0) * t + n[1] * s]); mid = (x0 + x1) / 2; a = A[who]
        if turn: a = mid + (a - mid + turn / 2) % turn - turn / 2
        r = 4 * wide; near = (a > line[:, 0].min() - r) & (a < line[:, 0].max() + r) & (B[who] > line[:, 1].min() - r) & (B[who] < line[:, 1].max() + r)
        if not near.any(): return
        d, i = cKDTree(line).query(np.column_stack([a[near], B[who][near]]), workers=-1); end = np.clip(np.minimum(i, 239 - i) / 95, 0, 1); end = end * end * (3 - 2 * end); w = wide * (0.6 + 0.55 * end)
        out[who[near]] += (tall * end * (np.exp(-(d / w) ** 1.6) - 0.42 * np.exp(-(d / (2.2 * w)) ** 2))).astype(np.float32)
    rnd = np.arctan2(f, o) * 55                                                             # round the sleeve in mm: 0 outside, 86 in front, 173 inside
    for s in (1, -1):
        who = np.where(slv & (P[:, 0] * s > 0))[0]
        for i in range(9):                                                                  # from the crook of the elbow, up and down round to the back of it
            a = -1 if i % 2 else 1; k = i - 4; got = (104 + j(10), 292 + 9 * k + j(5), 104 + a * (92 + j(26)), 292 + 27 * k + j(11))
            draw(who, rnd, l, *got, j(9), 6.5 + j(1.8), 3.0 + j(0.8), TURN)
        for i in range(8):                                                                  # pushed up over the cuff, half round, now one side, now the other
            c = 172 * (i % 2) + j(40); w = 62 + j(20); y = 497 - 14.5 * i + j(4); draw(who, rnd, l, c - w, y + j(8), c + w, y + j(8), 7 * (-1) ** i + j(5), 6.0 + j(1.5), (2.9 + j(0.7)) * (1 - 0.06 * i), TURN)
        for i in range(5): c = rng.uniform(-150, 150); draw(who, rnd, l, c, 95 + 26 * i + j(10), c + rng.choice([-1, 1]) * (70 + j(20)), 130 + 27 * i + j(12), j(10), 9 + j(2.5), 2.2 + j(0.6), TURN)      # slack on the upper arm
        for i in range(5): draw(who, rnd, l, 168 + j(10), 30 + 15 * i + j(5), 168 + rng.choice([-1, 1]) * (88 + j(18)), 62 + 24 * i + j(9), j(9), 7 + j(2), 2.6 + j(0.6), TURN)                       # out from the armpit
        for i in range(4): c = rng.uniform(-170, 170); draw(who, rnd, l, c, 345 + 18 * i + j(8), c + j(60), 410 + 14 * i + j(12), j(9), 8 + j(2), 2.2 + j(0.6), TURN)                                 # long ones down the forearm
    x, y = P[:, 0], P[:, 1]
    for face, s in ((face, s) for face in (0, 1) for s in (1, -1)):
        who = np.where(~slv & ((P[:, 2] < 0) if face else (P[:, 2] >= 0)) & (x * s > -40))[0]
        for i in range(5): draw(who, x, y, s * (164 + j(7)), 1352 - 27 * i + j(9), s * (84 - 7 * i + j(16)), 1296 - 47 * i + j(16), s * j(12), 8 + j(2), 2.6 + j(0.7))      # pulled from the armpit
        for i in range(3): draw(who, x, y, s * (134 - 17 * i + j(8)), 1452 - 5 * i + j(6), s * (106 - 26 * i + j(12)), 1368 - 9 * i + j(14), s * j(8), 9 + j(2), 1.7 + j(0.4))    # and from the shoulder
        for i in range(8):                                                                  # gathered into the band
            at = 26 + 19.5 * i + j(6)
            if face or at > 58: draw(who, x, y, s * at, 1000 + j(3), s * (at + j(13)), 1044 + 14 * (i % 3) + j(12), j(5), 5.2 + j(1.3), 3.0 + j(0.8))
        for i in range(4): draw(who, x, y, s * (158 + j(8)), 1068 + 27 * i + j(8), s * (78 + j(24)), 1050 + 23 * i + j(14), s * (8 + j(6)), 8 + j(2), 2.5 + j(0.6))          # where it sags over it at the sides
    pocket = (P[:, 0] > 172) * smooth(62 - np.abs(f - 26), 0, 34) * smooth(100 - np.abs(l - 150), 0, 30)                 # a zipped pocket is stiff: it lies flat
    return out * np.where(slv, 1.55 * (1 - 0.88 * pocket), 1.0)


def denim(k, X, info, uvmm, L):
    P, n = k.of(X), len(k.t); Q = P * 0.01; u, v = uvmm.T; ax, y, z = np.abs(P[:, 0]), lower(P[:, 1]), P[:, 2]; FAR = 1e3
    fold = k.of(info["ridge"])                                                          # + where the drape stands proud: that is where denim wears
    warp = noise(np.column_stack([u * 0.9, v * 0.012, u * 0]), 1.0, 3, 7); slub = noise(np.column_stack([u * 0.35, v * 0.02, u * 0]), 1.0, 2, 8)
    twill = np.sin((u + v) * 2 * np.pi / 1.9); fuzz = noise(Q, 70, 2, 9); big = noise(Q, 1.6, 4, 10)
    spot = lambda cx, cy, w, h_: np.exp(-(((ax - cx) / w) ** 2 + ((y - cy) / h_) ** 2))   # noqa: E731
    wear = 0.18 + 0.34 * spot(104, 735, 54, 165) * (z > -8) + 0.55 * spot(104, 500, 42, 60) * (z > 0) + 0.42 * spot(78, 905, 52, 66) * (z < -20)
    fan, rr = np.arctan2(y - 905, ax - 28), np.hypot(y - 905, ax - 28)
    whisker = np.maximum(np.cos(fan * 21) - 0.45, 0) * np.exp(-((rr - 62) / 34) ** 2) * (z > 10) * (np.abs(fan + 0.1) < 0.62)
    worn = creases(P); high = np.clip(worn / 1.6, 0, 1); low = np.clip(-worn / 0.9, 0, 1)
    wear = np.clip(wear * (0.65 + 0.7 * big) + 0.12 * whisker + 0.06 * fold + 0.20 * high * (0.6 + 0.8 * fuzz) - 0.12 * low, 0, 1)
    edge = groove(L.r, 2.2) * (1 - WOMAN * (y > 900)) + 0.55 * groove(L.s - 1.2, 1.6) * (0.4 + 0.6 * noise(Q, 9, 2, 11))
    # pockets, yoke and fly as distances, so stitching and thickness follow their outlines
    a, b = ax - 80, y - 895; b = b + 14 * (1 - np.abs(a) / 70).clip(0) * (b < 0)
    pocket = np.maximum(np.abs(a) - 70, np.abs(b) - 76) + FAR * (z > -20); yoke = np.abs(y - 1000 + 0.16 * (158 - ax)) + FAR * (z > -20)
    hip = np.abs(np.hypot(ax - 158, (y - 1012) / 1.25) - 62) + FAR * ((z < -8) | (y > 1004))
    fly = np.abs(np.abs(P[:, 0] - 8) - 30) + FAR * ((z < 0) | (P[:, 0] < 4) | (y < 868))
    band = y > 900; st = np.maximum(stitch(L.r, L.ra, 13, 3.0, 1.0) * (y < 300), np.maximum(stitch(L.r, L.ra, 3, 3.0, 1.0), stitch(L.r, L.ra, 38, 3.0, 1.0)) * band)
    for d, s, rows in ((-pocket, v + u, (3, 9)), (np.where(L.s < 30, L.s, FAR), L.sa, (3, 9)), (yoke, u, (3, 9)), (hip, v + u, (3, 9)), (fly, v, (0, 6))):
        for at in rows: st = np.maximum(st, stitch(d, s, at, 3.0, 1.0, 0.42))
    deep = row(n, (0.0155, 0.0260, 0.0580)); pale = np.float32((0.205, 0.270, 0.360))
    t = np.clip(np.clip(wear + 0.55 * edge, 0, 1) * 0.80 + 0.07 * (warp - 0.5) + 0.05 * (slub - 0.5) + 0.07 * twill + 0.16 * (fuzz - 0.5), 0, 1)
    c = deep + (pale - deep) * t[:, None]; c = mix(c, (0.290, 0.135, 0.040), 0.88 * st)
    c *= (1 - 0.35 * groove(pocket - 0.8, 0.9) - 0.30 * groove(L.s, 0.7) - 0.25 * groove(hip, 0.8) - 0.25 * groove(yoke, 0.8))[:, None]
    c = mix(c, (0.09, 0.075, 0.055), 0.22 * smooth(150 - y, 0, 110) * big)                 # street dirt at the hem
    hem = y < 300; c *= (1 - 0.40 * band * groove(L.r - 41, 0.9))[:, None] * (1 - 0.20 * low)[:, None]
    h = band * (0.9 * (1 - smooth(L.r, 40, 41)) - 0.5 * groove(L.r - 41, 0.9)) + 0.05 * twill + 0.04 * warp + 0.08 * fuzz + 0.16 * st + 0.55 * (1 - smooth(pocket, -0.6, 0.6)) + 0.35 * (1 - smooth(L.s, 10.5, 11.5)) - 0.7 * groove(L.s, 0.9)
    h += hem * (0.55 * (1 - smooth(L.r, 14.5, 15.5)) + 0.25 * np.sin(L.ra * 0.55) * groove(L.r - 8, 5)) - 0.5 * groove(hip, 1.0) - 0.4 * groove(yoke, 1.0) + worn
    return c, h, 0.80 + 0.06 * fuzz, 0.0


def nylon(k, X, info, uvmm, L):
    P, n = k.of(X), len(k.t); Q = P * 0.01; u, v = uvmm.T; ax, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]; l, f, o = arm(P); FAR = 1e3
    slv = on_sleeve(P); X_ = k.of(X);       # texel by texel, so the edge of the knit is a clean line
    collar = ~slv & (X_[:, 1] > np.interp(X_[:, 2], [0, 66], [1534, 1478])); knit = collar | (slv & (arm(X_)[0] > 508)) | (~slv & (X_[:, 1] < 995))
    fuzz = noise(Q, 70, 2, 12); big = noise(Q, 2.0, 3, 13)
    K_ = 0.36 if FACE_E else 1.0; T = lambda his, hers: tuple(K_ * q * t for q, t in zip(hers, (0.92, 0.97, 1.08) if FACE_E else (1, 1, 1))) if WOMAN else his                                         # olive for him, a warm black for her        # noqa: E731
    c = row(n, T((0.040, 0.047, 0.030), (0.026, 0.024, 0.026))) * (0.90 + 0.20 * big)[:, None]; c = mix(c, T((0.085, 0.090, 0.062), (0.066, 0.062, 0.065)), np.where(slv, 0.12, 0.30) * np.clip(k.of(info["ridge"]), 0, 1))
    thread = noise(np.column_stack([u * 1.1, v * 0.10, u * 0]), 1.0, 2, 15) + noise(np.column_stack([u * 0.10, v * 1.1, u * 0]), 1.0, 2, 16) - 1; c *= (1 + 0.16 * thread)[:, None]; rough = 0.70 + 0.08 * big + 0.03 * thread
    pucker = noise(np.column_stack([L.sa * 0.14, L.s * 0.035, L.sa * 0]), 1.0, 2, 14) - 0.5                       # seams draw the cloth up
    worn = crumple(P) * (1 - knit); high, low = np.clip(worn / 2.2, 0, 1), np.clip(-worn / 1.0, 0, 1); c = mix(c, T((0.092, 0.098, 0.066), (0.072, 0.067, 0.070)), 0.30 * high * (0.6 + 0.8 * fuzz)); c *= (1 - 0.24 * low)[:, None]; rough = rough - 0.08
    h = 0.75 * worn + 0.05 * thread + 0.03 * fuzz + (0.22 if FACE_F else 0.7) * pucker * groove(L.s, 13) - 0.8 * groove(L.s, 0.9) + 0.35 * groove(L.s - 3.5, 2.5)
    # welt pockets on the fronts, a zipped one on the left sleeve
    a, b = ax - 128, y - 1105; a, b = a * 0.90 + b * 0.43, -a * 0.43 + b * 0.90; welt = np.maximum(np.abs(a) - 9, np.abs(b) - 72) + FAR * ((z < 0) | slv)
    right = FAR * (P[:, 0] < 172); zipd = np.maximum(np.abs(f - 26) - 4.5, np.abs(l - 150) - 62) + right; patch = np.maximum(np.abs(f - 8) - 40, np.abs(l - 150) - 74) + right
    h += 0.8 * (1 - smooth(welt, -1, 0.6)) - 0.9 * groove(a - 8, 0.9) * (np.abs(b) < 70) * (welt < 5) + 0.5 * (1 - smooth(patch, -0.7, 0.7))
    st = np.maximum.reduce([stitch(d, s, at, 2.6, 0.8, 0.38) for d, s, at in ((L.s, L.sa, 6.5), (welt, b, 2.4), (-patch, l + f, 3), (L.r, L.ra, 17))])
    c = mix(c, T((0.062, 0.070, 0.048), (0.050, 0.046, 0.048)), 0.8 * st); h += 0.12 * st
    teeth = (np.abs(f - 26) < 2.2) & (zipd < 0); wave = np.sin(l * 2 * np.pi / 2.6); metal = np.where(teeth & (wave > -0.2), 0.9, 0.0)
    c = np.where((zipd < 0)[:, None], np.float32(T((0.020, 0.022, 0.016), (0.016, 0.015, 0.016))), c); c = np.where(teeth[:, None], np.float32((0.42, 0.40, 0.36)) * (0.6 + 0.4 * metal[:, None]), c)
    h += np.where(teeth, 0.35 * wave + 0.6, 0); rough = np.where(teeth, 0.32, rough)
    # the knitted parts: fine ribs running away from the edge
    d, i = cKDTree(info["neck"][0]).query(P); across = np.where(collar, info["neck"][1][i], np.where(slv, np.arctan2(f, o) * 31, u)); rib = np.cos(across * 2 * np.pi / 3.3); rib = np.sign(rib) * np.abs(rib) ** 0.6; loops = np.sin(v * 2 * np.pi / 1.3)
    c = np.where(knit[:, None], np.float32(T((0.026, 0.031, 0.020), (0.021, 0.019, 0.021))) * (0.80 + 0.32 * rib + 0.10 * loops + 0.22 * (fuzz - 0.5))[:, None], c)
    h = np.where(knit, 0.55 * rib + 0.06 * loops + 0.10 * fuzz - 0.6 * groove(L.s, 1.2), h)
    return c, h, np.where(knit, 0.90, rough + (0.12 * (metal < 0.1) if FACE_E else 0)), metal


def leather(k):
    """The trainers: which panel each spot is on, and what that panel is made of."""
    from shoes import middle, regions
    P, n = k.P, len(k.t); Q = P * 0.01; x = P[:, 0] - middle(P[:, 2]); r = regions(x, P[:, 1], P[:, 2]); big = noise(Q, 4.0, 4, 20); fuzz = noise(Q, 60, 2, 21)
    y0 = P[:, 1] - 6 * smooth(P[:, 2], 150, 212) ** 1.5; sole = 1 - smooth(y0, 27.2, 28.2); upper = 1 - sole
    c = row(n, (0.60, 0.585, 0.545)) * (0.92 + 0.12 * big)[:, None]
    c = blend(c, np.float32((0.26, 0.085, 0.052) if WOMAN else (0.040, 0.050, 0.034)) * (0.8 + 0.4 * big)[:, None], np.maximum(r["heel"], r["stripe"]) * upper)
    suede = np.maximum(r["mudguard"], r["eyestay"]) * upper; c = blend(c, np.float32((0.58, 0.545, 0.49) if WOMAN else (0.43, 0.405, 0.355)) * (0.85 + 0.35 * fuzz)[:, None], suede)
    mesh = r["tongue"] * upper; weave = np.sin(P[:, 0] * 4.4) * np.sin(P[:, 2] * 4.4); c = blend(c, np.float32((1, 0.98, 0.93)) * (0.50 + 0.05 * weave)[:, None], mesh)
    c = blend(c, np.float32((0.62, 0.60, 0.55)) * (0.93 + 0.1 * big)[:, None], sole)
    dirt = np.clip(0.55 * sole * smooth(24 - y0, 0, 22) + 0.35 * groove(y0 - 29, 4) + 0.12, 0, 1) * smooth(big, 0.30, 0.80); c = mix(c, (0.150, 0.125, 0.095), 0.75 * dirt)
    c = mix(c, (0.16, 0.13, 0.10), 0.9 * smooth(4 - y0, 0, 2))
    _, wall = cells(Q, 95.0, 22); h = 0.05 * smooth(wall, 0, 0.14) * upper * (1 - suede) + 0.10 * fuzz * suede + 0.10 * weave * mesh + 0.03 * fuzz * sole
    hx = (x + 200) % 7 - 3.5; hz = (P[:, 2] + 3.5 * (np.floor((x + 200) / 7) % 2)) % 7 - 3.5                       # the perforated toe
    hole = (1 - smooth(np.hypot(hx, hz), 0.75, 1.15)) * (np.abs(x) < 26) * (P[:, 2] > 124) * (P[:, 2] < 152) * (r["mudguard"] < 0.5) * (P[:, 1] > 48)
    c = mix(c, (0.05, 0.045, 0.04), 0.9 * hole); h -= 0.8 * hole
    return c, h, 0.46 + 0.10 * big * upper + 0.38 * np.maximum(suede, mesh) + 0.10 * sole


# ---- geometry -------------------------------------------------------------------------
def ridge(V, F, N, rounds):
    """How far each spot stands proud of the cloth around it, and the neighbour-averaging matrix."""
    e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); A = sp.coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (len(V),) * 2).tocsr(); A = ((A + A.T) > 0).astype(float)
    W = sp.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A; X = V.copy()
    for _ in range(rounds): X = 0.5 * (X + W @ X)
    return ((V - X) * N).sum(1), W


def neckline(X, F):
    """The open edge at his neck, in order: a jacket's from the left front round to the right front, a shirt's all the way round from the nape."""
    to = {}
    for i, j in rims(F).tolist(): to[i] = j
    r = [i for i in to if X[i, 1] > 1470 and abs(X[i, 0]) < 130]; q = r[int(np.argmin(X[r, 2]))]; loop = [q]           # start at the nape, where it is one line
    while to[loop[-1]] != q: loop.append(to[loop[-1]])
    loop = np.array(loop)
    if X[loop, 1].min() > (1300 if WOMAN else 1440): return loop
    on = X[loop, 1] > 1507; n = len(loop); a = int(np.argmin(on)); z = n - int(np.argmin(on[::-1])); run = np.r_[loop[z:], loop[:a]]
    return run if X[run[0], 0] > 0 else run[::-1]


def even_line(P, wide, closed=False):
    """A line of points drawn smooth over `wide` mm, its two ends kept, or closed on itself."""
    if closed: n = len(P); Q, s = even_line(np.vstack([P, P, P]), wide); return Q[n:2 * n], s[:n]
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; g = np.exp(-0.5 * ((s[:, None] - s) / wide) ** 2) * np.gradient(s); A = np.column_stack([np.ones(len(s)), s])
    Q = np.empty_like(P)
    for i in range(len(s)):                                                              # a straight line fitted round each point: a plain average would pull a curve in
        G = A * g[i][:, None]; Q[i] = A[i] @ np.linalg.lstsq(G.T @ A, G.T @ P, rcond=None)[0]
    return P + (Q - P) * smooth(np.minimum(s, s[-1] - s), 0, 10)[:, None], s


def finer(V, T, N, W):
    """The skin round the neck with a point in the middle of every edge too: between its corners a big flat triangle came up through the collar."""
    t = T[(np.abs(V[T, 1] - 1530) < 90).all(1) & (np.abs(V[T, 0]) < 160).all(1)]; e = np.unique(np.sort(np.vstack([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1), axis=0)
    return np.vstack([V, V[e].mean(1)]), np.vstack([N, unit(N[e].sum(1))]), np.vstack([W, W[e].mean(1)])


def collar(C, BV, BN, BW, name="bomber", gap=5.5, deep=42):
    """A knitted collar is elastic: its edge is one smooth line that hugs his neck, never in it, and it goes where the skin under it goes."""
    V, F, X = C[name + "_v"], C[name + "_f"], C[name + "_cut"]; W = C[name + "_w"].astype(float); r = neckline(X, F); closed = name == "tee"; tree = cKDTree(BV); _, avg = ridge(V, F, normals(V, F), 1)
    far, _ = cKDTree(X[r]).query(X); near = (1 - smooth(far, 0.55 * deep, deep + 2)) * ~on_sleeve(X) * (np.abs(X[:, 0]) < 130); edge = np.zeros(len(V)); edge[np.unique(rims(F))] = 1; rough = V.copy(); kink = lambda: np.linalg.norm(V[r][1:-1] - 0.5 * (V[r][2:] + V[r][:-2]), axis=1).max()                 # noqa: E731
    was = kink()
    for _ in range(4):
        for _ in range(8): V = V + 0.5 * (avg @ V - V) * (near * (1 - edge))[:, None]    # the knit lies smooth
        d, q = tree.query(V, k=6); out = ((V - BV[q].mean(1)) * unit(BN[q].mean(1))).sum(1); push = (gap - out).clip(0, 25) * near * (d[:, 0] < 40)
        for _ in range(6): push = np.maximum(push, 0.95 * (avg @ push))
        V = V + unit(BN[q].mean(1)) * push[:, None]
        L, _ = even_line(V[r], 11.0, closed); d, i = cKDTree(V[r]).query(V); V = V + (L - V[r])[i] * (np.exp(-(d / 9) ** 2) * near)[:, None]
    d, q = tree.query(V, k=12); k = 1 / (d + 4); S = (BW[q] * k[..., None]).sum(1) / k.sum(1)[:, None]
    for _ in range(25): S = S + 0.5 * (avg @ S - S)
    k = (1 - smooth(far, 6, deep)) * near; W = W * (1 - k[:, None]) + S * k[:, None]; print(name, "neck: edge kinks %.1f mm, now %.1f; moved %.1f mm at most" % (was, kink(), np.linalg.norm(V - rough, axis=1).max()))
    C[name + "_v"], C[name + "_w"] = V, W / W.sum(1, keepdims=True)


def edges(C, BV, BN):
    """The jacket's other edges: each cuff a smooth elastic ring that turns with the wrist as one piece, each front one long even line, stiff with its zip."""
    V, F, X, W = C["bomber_v"], C["bomber_f"], C["bomber_cut"], C["bomber_w"].astype(float); l, f, o = arm(X); slv = on_sleeve(X); tree = cKDTree(BV); was = V.copy()
    for s in (1, -1):
        m = np.where(slv & (X[:, 0] * s > 0) & (l > 484))[0]; t, up = np.arctan2(f[m], o[m]), (l[m] - 535) / 30; k = smooth(l[m], 486, 512)[:, None]; core = l[m] > 506
        ring = np.column_stack([a * h for a in (np.ones(len(m)), up) for h in [np.ones(len(m))] + [g(n * t) for n in (1, 2, 3) for g in (np.sin, np.cos)]])
        fit = ring @ np.linalg.lstsq(ring[core], V[m][core], rcond=None)[0]; line = np.column_stack([np.ones(len(m)), up]); w = (line @ np.linalg.lstsq(line[core], W[m][core], rcond=None)[0]).clip(0)
        d, q = tree.query(fit, k=6); n = unit(BN[q].mean(1)); out = ((fit - BV[q].mean(1)) * n).sum(1); gap = (3.0 - out[d[:, 0] < 40]).max(initial=0)          # wide enough for his wrist all round
        c = line @ np.linalg.lstsq(line[core], fit[core], rcond=None)[0]; r = fit - c; fit = fit + unit(r) * min(gap, 8.0); V[m] += (fit - V[m]) * k; W[m] += (w / w.sum(1, keepdims=True) - W[m]) * k; print("cuff opened %.1f mm" % min(gap, 8.0))
    e = np.unique(rims(F)); e = e[(np.abs(X[e, 0]) < 60) & (X[e, 2] > 0) & (X[e, 1] < 1500)]
    if FACE_F: e = e[~((X[e, 1] < X[e, 1].min() + 3) & (np.abs(X[e, 0]) > 34))]                  # not the first centimetres of the hem: drawn into the front's line, they crumpled the corner
    for s in (1, -1):
        q = e[X[e, 0] * s > 0]; q = q[np.argsort(-X[q, 1])]; L, at = even_line(V[q], 38.0); g = np.exp(-0.5 * ((at[:, None] - at) / 25.0) ** 2); S = (g / g.sum(1, keepdims=True)) @ W[q]
        near = np.where(~slv & (X[:, 0] * s > 0) & (X[:, 2] > 0) & (np.abs(X[:, 0]) < 130))[0]; d, i = cKDTree(X[q]).query(X[near]); k = np.exp(-(d / 24) ** 2)[:, None]; V[near] += (L - V[q])[i] * k; W[near] += (S[i] - W[near]) * k
    # the band sits on his hips: it goes with them (and a little with the thighs), or they would push out through it when he runs
    m = np.where(~slv & (X[:, 1] < 1130))[0]; J, JW = C["jeans_v"].astype(float), C["jeans_w"].astype(float).copy()
    d, i = cKDTree(J).query(V[m], k=160); g = np.exp(-((d - d[:, :1]) / 30.0) ** 2); g /= g.sum(1, keepdims=True)
    low = (1 - smooth(X[m, 1], 985, 1130))[:, None]; W[m] += ((JW[i] * g[..., None]).sum(1) - W[m]) * 0.9 * low
    print("jacket edges moved %.1f mm at most" % np.linalg.norm(V - was, axis=1).max()); C["bomber_v"], C["bomber_w"] = V, W / W.sum(1, keepdims=True)


def lining(V, F, UV, thick, reach):
    """Turns the cloth in at its open edges: a rim as thick as the cloth, and its inner side as far in as can be seen."""
    N = normals(V, F); r = rims(F); far = cKDTree(V[np.unique(r)]).query(V)[0]; m = (far[F] < reach).all(1); T = F[m][:, ::-1]
    used, inv = np.unique(T, return_inverse=True); U = V[used] - N[used] * thick; at = {q: i + len(V) for i, q in enumerate(used)}
    look = {(t[i], t[(i + 1) % 3]): (uv[i], uv[(i + 1) % 3]) for t, uv in zip(F.tolist(), UV) for i in range(3)}
    # the fold itself is round: a line of points half way through the cloth stands out past the edge
    e = np.array([(a, b) for a, b in r.tolist() if a in at and b in at]); o = np.zeros((len(V), 3)); d = np.cross(V[e[:, 1]] - V[e[:, 0]], N[e].mean(1)); np.add.at(o, e[:, 0], d); np.add.at(o, e[:, 1], d)
    lip = np.unique(e); mid = {q: i + len(V) + len(used) for i, q in enumerate(lip)}; M = V[lip] - N[lip] * thick * 0.5 + unit(o[lip]) * thick * 0.42
    q, quv = [], []
    for a, b in e.tolist():
        ua, ub = look[(a, b)]
        for lo, hi in ((lambda k: k, mid.get), (mid.get, at.get)): q += [(lo(b), lo(a), hi(a)), (lo(b), hi(a), hi(b))]; quv += [(ub, ua, ua), (ub, ua, ub)]
    return np.vstack([V, U, M]), np.vstack([F, inv.reshape(-1, 3) + len(V), np.array(q)]), np.concatenate([UV, UV[m][:, ::-1], np.array(quv)]), np.r_[np.arange(len(V)), used, lip]


def occluded(P, N, tree, rays=40, reach=150.0):
    k = np.arange(rays) + 0.5; z = np.sqrt(1 - k / rays); r = np.sqrt(k / rays); a = k * 2.399963; out = np.zeros(len(P))
    for i in range(len(P)):
        n = N[i]; t = np.cross(n, [0, 1.0, 0] if abs(n[1]) < 0.9 else [1.0, 0, 0]); t /= np.linalg.norm(t); b = np.cross(n, t); s = 0.0
        o = Vector(P[i] + n * 1.2)
        for d in ((r * np.cos(a))[:, None] * t + (r * np.sin(a))[:, None] * b + z[:, None] * n).tolist():
            h = tree.ray_cast(o, Vector(d), reach)[3]; s += 1.0 if h is None else (h / reach) ** 0.7
        out[i] = s / rays
    return out


def zipper(X, V, F, N, W, loose):
    """Metal teeth down both fronts of the jacket."""
    BOX = np.array([(0, 1, 3), (0, 3, 2), (4, 6, 7), (4, 7, 5), (0, 4, 5), (0, 5, 1), (2, 3, 7), (2, 7, 6), (0, 2, 6), (0, 6, 4), (1, 5, 7), (1, 7, 3)])
    e = np.unique(rims(F)); e = e[(np.abs(X[e, 0]) < 60) & (X[e, 2] > 0) & (X[e, 1] > 948) & (X[e, 1] < 1486)]; zv, zw, zl = [], [], []
    for s in (1, -1):
        q = e[X[e, 0] * s > 0]; q = q[np.argsort(-X[q, 1])]; A = V[q]; c = np.r_[0, np.cumsum(np.linalg.norm(np.diff(A, axis=0), axis=1))]; t = np.arange(4, c[-1] - 3, 3.0)
        at = lambda M: np.column_stack([np.interp(t, c, M[:, j]) for j in range(3)])       # noqa: E731
        P, n = at(A), unit(at(N[q])); T = unit(np.gradient(P, axis=0)); side = unit(np.cross(T, n)); side *= np.where(side[:, :1] * -s < 0, -1, 1)
        P = P + side * 1.6 - n * 1.4; j = q[np.searchsorted(c, t).clip(0, len(q) - 1)]
        zv.append(np.stack([P + T * a * 0.85 + side * b * 2.3 + n * d * 1.15 for a in (-1, 1) for b in (-1, 1) for d in (-1, 1)], 1)); zw.append(W[j]); zl.append(loose[j])
    V8, W8, L8 = np.concatenate(zv), np.concatenate(zw), np.concatenate(zl); f = V8[:, BOX].reshape(-1, 3, 3); n = np.cross(f[:, 1] - f[:, 0], f[:, 2] - f[:, 0])
    flip = ((n * (f.mean(1) - np.repeat(V8.mean(1), 12, 0))).sum(1) < 0); f[flip] = f[flip][:, ::-1]; n[flip] *= -1; print("zip teeth", len(V8))
    return put(f.reshape(-1, 3), np.repeat(unit(n), 3, 0), np.full((len(f), 3, 2), 0.3), np.repeat(W8, 36, 0), np.arange(len(f) * 3).reshape(-1, 3), (0.62, 0.60, 0.55), np.repeat(L8, 36), "metal")


def put(V, N, UV, W, T, col, loose, layer):
    """Splits vertices at texture seams; ready for pack.py."""
    key = np.column_stack([T.reshape(-1), np.round(np.asarray(UV).reshape(-1, 2) * 65536).astype(np.int64)]); u, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    i = u[:, 0]; col = np.broadcast_to(np.asarray(col, float), (len(V), 3))
    return dict(v=V[i], n=N[i], uv=np.asarray(UV).reshape(-1, 2)[first], w=W[i], t=inv.reshape(-1, 3), col=col[i], loose=np.asarray(loose)[i], layer=layer)


def straight(V):
    """Heavy denim falls in a line from the thigh to the shoe: each leg's outline is drawn straight there, its folds kept, and it breaks over the shoe."""
    V = V.copy(); lo, hi = 95.0, 650.0; ys = np.arange(60.0, 700.0, 10.0)
    for s in (1, -1):
        leg = np.where((V[:, 0] * s > 0) & (V[:, 1] < 700))[0]; P = V[leg] * [s, 1, 1]; y = P[:, 1]; box = []
        for q in ys:
            m = np.abs(y - q) < 14; box.append([P[m, 0].min(), P[m, 0].max(), P[m, 2].min(), P[m, 2].max()] if m.sum() > 8 else [np.nan] * 4)
        box = np.array(box); ok = ~np.isnan(box[:, 0]); now = np.column_stack([np.interp(y, ys[ok], box[ok, k]) for k in range(4)])
        want = np.column_stack([np.interp(y, [lo, hi], [np.interp(lo, ys[ok], box[ok, k]), np.interp(hi, ys[ok], box[ok, k])]) for k in range(4)])
        k = 0.88 * smooth(y, 70, 130) * (1 - smooth(y, 560, 690))
        for a, (i, j) in ((0, (0, 1)), (2, (2, 3))):
            t = (P[:, a] - now[:, i]) / (now[:, j] - now[:, i]); P[:, a] += k * (want[:, i] + t * (want[:, j] - want[:, i]) - P[:, a])
        ang = np.arctan2(P[:, 0] - want[:, :2].mean(1), P[:, 2] - want[:, 2:].mean(1)); out = np.column_stack([np.sin(ang), np.zeros(len(P)), np.cos(ang)])
        stack = np.exp(-((y - 150) / 55) ** 2) * (0.55 + 0.45 * np.cos(ang)) * np.sin(y / 7.2 + 1.3 * np.sin(ang * 1.5 + s) + 0.6 * s)       # the break: a few slack folds above the shoe
        knee = np.exp(-((y - 520) / 45) ** 2) * (np.cos(ang) < -0.2) * np.sin(y / 6.5 + 1.1 * np.sin(ang * 2 + s))                            # and creases behind the knee
        V[leg] = (P + out * (2.8 * stack + 1.6 * knee)[:, None]) * [s, 1, 1]
    return V


def hang(W):
    """The 3x4 matrix that takes each vertex from the A pose it was sewn in to arms hanging straight down, as in the game's rest."""
    J = joints(); M = bind(J); R = dict(RIG); R["UpperArmL"] = (abs(J["UpperArmL"][0]) * K,) + tuple(RIG["UpperArmL"][1:]); R["ForeArmL"] = (R["UpperArmL"][0],) + tuple(RIG["ForeArmL"][1:])
    for k in [k for k in R if k[-1] == "L"]: R[k[:-1] + "R"] = (-R[k][0],) + tuple(R[k][1:])
    over = dict(Spine1="Spine", Neck="Head", ClavL="Chest", ClavR="Chest", HandL="ForeArmL", HandR="ForeArmR", ToeL="FootL", ToeR="FootR"); A = np.zeros((len(BONES), 4, 4))
    for i, n in enumerate(BONES):
        if n in R: t = np.eye(4); t[:3, 3] = R[n]; A[i] = t @ np.array(M[n])
        else: A[i] = A[BONES.index(over.get(n) or "ForeArm" + n[-1])]
    return np.einsum("nb,bij->nij", W / W.sum(1, keepdims=True), A)[:, :3]


def armpits(V, F, X, W, fill=0.45):
    """With the arms down the chest drops straight into the crease beside the arm. Knit bridges it: part of the way up to a line
    from the chest to the front of the arm, level by level. The rest stays, or there'd be a lump there when the arm is raised."""
    A = hang(W.astype(float)); p = (np.einsum("nij,nj->ni", A[:, :, :3], V) + A[:, :, 3]) / K; add = np.zeros(len(V)); _, avg = ridge(V, F, normals(V, F), 1)
    ys = np.arange(1190.0, 1430.0, 8.0)
    for s in (1, -1):
        x, y, z = p[:, 0] * s, p[:, 1], p[:, 2]; ends = []
        for x0 in (106, 172): e = np.array([z[(np.abs(y - q) < 14) & (np.abs(x - x0) < 9)].max(initial=0) for q in ys]); ends.append(np.convolve(np.pad(e, 3, "edge"), np.ones(7) / 7, "valid"))
        t = ((x - 106) / 66).clip(0, 1); a, b = (np.interp(y, ys, e) for e in ends); goal = a + (b - a) * smooth(t, 0, 1)
        m = (x > 96) & (x < 182) & (z > 0); add += m * (goal - z).clip(0, 60) * smooth(x, 96, 118) * (1 - smooth(x, 160, 180)) * smooth(y, 1195, 1255) * (1 - smooth(y, 1385, 1430)) * smooth(z, 0, 25)
    add *= fill
    for _ in range(8): add = 0.4 * add + 0.6 * (avg @ add)
    back = np.linalg.solve(A[:, :, :3], (np.array([0, 0, 1.0]) * add[:, None])[..., None])[..., 0] * K; print("armpits let out %.1f mm at most, %d vertices" % (add.max(), (add > 1).sum())); return V + back


def knit_smooth(C, BV, BN):
    """A close knit stretches flat where a woven shirt would crease: her top lies in broad even curves over the body, and each cuff is one round band."""
    V, F, X, W = C["tee_v"].astype(float), C["tee_f"], C["tee_cut"], C["tee_w"].astype(float); _, avg = ridge(V, F, normals(V, F), 1); edge = np.zeros(len(V)); edge[np.unique(rims(F))] = 1
    slv = on_sleeve(X); l, f, o = arm(X); tree = cKDTree(BV); was = V.copy()
    for _ in range(3):
        for _ in range(18): V = V + 0.5 * (avg @ V - V) * (0.92 * (1 - edge))[:, None]
        d, q = tree.query(V, k=6); n = unit(BN[q].mean(1)); out = ((V - BV[q].mean(1)) * n).sum(1); push = (3.6 - out).clip(0, 25) * (d[:, 0] < 40)
        for _ in range(4): push = np.maximum(push, 0.9 * (avg @ push))
        V = V + n * push[:, None]
    for s in (1, -1):
        m = np.where(slv & (X[:, 0] * s > 0) & (l > 505))[0]; t, up = np.arctan2(f[m], o[m]), (l[m] - 535) / 20; k = smooth(l[m], 507, 530)[:, None]
        ring = np.column_stack([a * h for a in (np.ones(len(m)), up) for h in [np.ones(len(m))] + [g(n_ * t) for n_ in (1, 2, 3) for g in (np.sin, np.cos)]])
        fit = ring @ np.linalg.lstsq(ring, V[m], rcond=None)[0]; d, q = tree.query(fit, k=6); n = unit(BN[q].mean(1)); out = ((fit - BV[q].mean(1)) * n).sum(1); V[m] += (fit + n * (3.0 - out).clip(0, 8)[:, None] - V[m]) * k
        line = np.column_stack([np.ones(len(m)), up]); w = (line @ np.linalg.lstsq(line, W[m], rcond=None)[0]).clip(0); W[m] += (w / w.sum(1, keepdims=True) - W[m]) * k
    print("top smoothed %.1f mm at most" % np.linalg.norm(V - was, axis=1).max()); return V, W


def over_shoes(C, K):
    """The jeans' hems lie outside the trainers with room for the ankle to move: a heel came through one."""
    V, F, sv = C["jeans_v"].astype(float), C["jeans_f"], K["shoe_v"]; S = np.vstack([sv, sv * [-1, 1, 1]]); N = normals(sv, K["shoe_f"]); N = np.vstack([N, N * [-1, 1, 1]]); _, avg = ridge(V, F, normals(V, F), 1)
    d, i = cKDTree(S).query(V, k=8); out = ((V[:, None] - S[i]) * N[i]).sum(2).mean(1); push = (6.0 - out).clip(0, 10) * (d[:, 0] < 16) * (V[:, 1] < 190)
    for _ in range(8): push = np.maximum(push, 0.92 * (avg @ push))
    C["jeans_v"] = V + unit(N[i].mean(1) * [1, 0, 1] + 1e-9) * push[:, None]; print("jeans moved off the shoes %.1f mm at most, %d points" % (push.max(), (push > 0.5).sum()))


def tuck(out, deep=3.8):
    """The laces stay under the trouser legs: where one comes up through the denim, or nearly, it is pressed back below it, with room for the ankle to bend."""
    J = out["jeans"]; on = (J["col"] > 0.99).all(1); V, N = J["v"][on], J["n"][on]; tree = cKDTree(V)              # (the turned-in side is tinted)
    for q in ("laces.L", "laces.R"):
        P = out[q]["v"].astype(float); was = P.copy()
        for _ in range(3):
            d, i = tree.query(P, k=6); w = 1 / (d + 1.0); w = (w / w.sum(1, keepdims=True))[..., None]; n = unit((N[i] * w).sum(1)); off = P - (V[i] * w).sum(1); up = (off * n).sum(1)
            side = np.linalg.norm(off - n * up[:, None], axis=1); P -= n * ((up + deep).clip(0, 40) * (1 - smooth(side, 5, 9)))[:, None]
        out[q] = dict(out[q], v=P.astype(out[q]["v"].dtype), n=normals(P, out[q]["t"])); print(q, "pressed under the jeans %.1f mm at most, %d of %d points" % (np.linalg.norm(P - was, axis=1).max(), (np.linalg.norm(P - was, axis=1) > 0.1).sum(), len(P)))


def settle(C, BV, BN):
    """The draped cloth tidied before anything is baked from it: broad folds in the denim, the tee held behind the jacket's hem."""
    V, F = C["jeans_v"].astype(float), C["jeans_f"]; _, avg = ridge(V, F, normals(V, F), 1); edge = np.zeros(len(V)); edge[np.unique(rims(F))] = 1
    if not WOMAN:                                                                                     # a hem the drape turned up over the shoe is let down again
        X = C["jeans_cut"].astype(float)
        for s in (1, -1):
            m = np.where((X[:, 0] * s > 0) & (X[:, 1] < 260))[0]; off = V[m] - X[m]; off = off - np.median(off, axis=0); far = np.zeros(len(V)); far[m] = smooth(np.linalg.norm(off, axis=1), 20, 34) * (1 - smooth(X[m, 1], 170, 250))
            for _ in range(8): far = np.maximum(far, 0.88 * (avg @ far))
            V[m] -= off * far[m][:, None]; print("hem let down at %d points" % (far[m] > 0.5).sum())
    soft = V.copy()
    for _ in range(10): soft = soft + 0.5 * (avg @ soft - soft)
    V = straight(V + (soft - V) * (0.75 * (1 - edge))[:, None]); V = V + normals(V, F) * (0.9 * creases(C["jeans_cut"]) * (1 - edge))[:, None]; d, i = cKDTree(BV).query(V); out = ((V - BV[i]) * BN[i]).sum(1)
    V = V + BN[i] * ((3.0 - out).clip(0, 12) * (d < 25))[:, None]                                  # never into the leg
    # the inner thighs are cut full, so the legs meet in a narrow point rather than a round arch
    y = V[:, 1]; low = np.sort(y[np.abs(V[:, 0]) < 4])[:20].mean(); inner = smooth(-normals(V, F)[:, 0] * np.sign(V[:, 0]), 0.25, 0.85); drop = low - y
    V[:, 0] -= np.sign(V[:, 0]) * np.minimum(17 * inner * smooth(drop, -14, 24) * (1 - smooth(drop, 50, 230)), 0.72 * np.abs(V[:, 0])); print("crotch at %.0f mm" % low)
    # the waist is sewn to a band, so it runs level and smooth: its edge follows a few slow waves, and the cloth just below goes with it
    r = np.unique(rims(F)); r = r[C["jeans_cut"][r][:, 1] > 850]; mid = V[r].mean(0); t = np.arctan2(V[r, 0] - mid[0], V[r, 2] - mid[2])
    waves = np.column_stack([np.ones(len(t))] + [f(k * t) for k in range(1, 5) for f in (np.sin, np.cos)]); fit = waves @ np.linalg.lstsq(waves, V[r], rcond=None)[0]
    d, i = cKDTree(V[r]).query(V); C["jeans_v"] = V + (fit - V[r])[i] * np.exp(-(d / 14) ** 2)[:, None]
    # the tee is tucked in: from the waistband down it lies between his skin and the denim, and moves with the denim
    V, X = C["tee_v"].astype(float), C["tee_cut"]; J = C["jeans_v"]; JN = normals(J, F); d, i = cKDTree(J).query(V); top = J[:, 1].max()
    tuck = (1 - smooth(V[:, 1], top - 8, top + 45)) * ~on_sleeve(X); inn = ((J[i] - V) * JN[i]).sum(1)
    V = V - JN[i] * ((5.0 - inn).clip(0, 45) * (1 - smooth(V[:, 1], top - 22, top + 8)) * (tuck > 0))[:, None]; W = C["tee_w"] * (1 - tuck[:, None]) + C["jeans_w"][i] * tuck[:, None]
    d, q = cKDTree(BV).query(V, k=4); out = ((V - BV[q[:, 0]]) * BN[q[:, 0]]).sum(1); l, f, o = arm(X); open_ = "bomber_v" in C                    # under the jacket's arms the shirt lies on his skin
    side = np.maximum(smooth(l, -40, 20) * (np.hypot(f, o) < 125) * (np.abs(X[:, 0]) > 150), smooth(np.abs(X[:, 0]), 110, 145) * smooth(X[:, 1], 1080, 1180)) * (d[:, 0] < 70)
    if WOMAN or not open_: side = smooth(l, -70, 20) * (np.hypot(f, o) < 125) * (np.abs(X[:, 0]) > 125) * (d[:, 0] < 60)              # her sleeves are knitted to the arm
    V = V - unit(BN[q].mean(1)) * ((out - (2.5 if open_ and not WOMAN else 3.2)).clip(0, 45) * 0.85 * side)[:, None]
    C["tee_v"], C["tee_w"], C["tee_tuck"], C["waist"] = V, W / W.sum(1, keepdims=True), tuck, top; print("tee tucked in: %d vertices" % (tuck > 0.5).sum())
    # what goes round the waist follows the hips, never one leg: jeans at the top, and the jacket all the way down
    legs = [i for i, q in enumerate(BONES) if q.startswith(("Thigh", "Shin", "Foot", "Toe"))]; hip = BONES.index("Pelvis")

    def follow(W, k):
        W = W.astype(float).copy(); s = (W[:, legs] * k[:, None]).sum(1); W[:, legs] *= 1 - k[:, None]; W[:, hip] += s; return W
    C["jeans_w"] = follow(C["jeans_w"], smooth(lower(C["jeans_v"][:, 1]), 925, 985)); C["tee_w"] = follow(C["tee_w"], tuck)
    if WOMAN or not open_:
        V, C["tee_w"] = knit_smooth(C, BV, BN); d, i = cKDTree(J).query(V, k=5); jn = unit(JN[i].mean(1)); inn = ((J[i] - V[:, None]) * JN[i]).sum(2).min(1)      # smoothing brought some of the tucked part back up to the denim
        C["tee_v"] = V - jn * ((5.0 - inn).clip(0, 30) * (1 - smooth(V[:, 1], top - 16, top - 4)) * (tuck > 0) * (d[:, 0] < 60))[:, None]; C["tee_v"] = armpits(C["tee_v"], C["tee_f"], C["tee_cut"], C["tee_w"])
        if not open_: return
    V, X = C["bomber_v"].astype(float), C["bomber_cut"]; slv = on_sleeve(X); W = follow(C["bomber_w"], np.where(slv, 0.0, 1.0)); d, i = cKDTree(J).query(V, k=6)
    near = (1 - smooth(V[:, 1], top + 5, top + 90)) * ~slv; W = W * (1 - near[:, None]) + follow(C["jeans_w"], np.ones(len(J)))[i].mean(1) * near[:, None]
    # and its band hangs clear of the belt
    _, avg = ridge(V, C["bomber_f"], normals(V, C["bomber_f"]), 1); out = ((V - J[i[:, 0]]) * JN[i[:, 0]]).sum(1); push = (17.0 - out).clip(0, 18) * near * (d[:, 0] < 60)
    for _ in range(12): push = np.maximum(push, 0.96 * (avg @ push)) * ~slv
    V = V + JN[i].mean(1) * [1, 0, 1] * push[:, None]
    # the shoulders and upper sleeves lie close, with a third of the air the drape left under them; the fronts part a little more toward the belt
    d, q = cKDTree(BV).query(V, k=4); out = ((V - BV[q[:, 0]]) * BN[q[:, 0]]).sum(1); l, f, o = arm(X); cap = smooth(l, -60, 10) * (1 - smooth(l, 190, 330)) * (1 - smooth(np.hypot(f, o), 85, 125)) * (np.abs(X[:, 0]) > 120)
    slim = (out - (3.5 if FACE_E else 6.0)).clip(0, 40) * (0.92 if FACE_E else 0.80) * cap * (d[:, 0] < 60)
    slim = np.maximum(slim, (out - 13.0).clip(0, 40) * 0.45 * smooth(np.abs(X[:, 0]), 80, 130) * smooth(X[:, 1], 1040, 1130) * (1 - smooth(X[:, 1], 1330, 1420)) * ~slv * (d[:, 0] < 70))    # and the sides, so he has a waist
    taper = smooth(l, 170, 300) * (1 - smooth(l, 488, 512)) * (np.hypot(f, o) < 135) * slv                                     # the sleeve narrows from the elbow to the cuff
    slim = np.maximum(slim, (out - (12.0 - 5.0 * smooth(l, 300, 490))).clip(0, 45) * 0.68 * taper * (d[:, 0] < 70))
    for _ in range(6): slim = 0.4 * slim + 0.6 * (avg @ slim)
    V = V - unit(BN[q].mean(1)) * slim[:, None]; print("shoulders taken in %.1f mm at most" % slim.max())
    V[:, 0] += np.sign(X[:, 0]) * 13.0 * smooth(1300 - X[:, 1], 0, 280) * (1 - smooth(np.abs(X[:, 0]), 40, 130)) * (X[:, 2] > 0) * ~slv
    # and its fronts hang clear of the shirt, and lean the way the shirt leans, so it never shows through them
    T, TF = C["tee_v"], C["tee_f"]; TN = normals(T, TF); d, i = cKDTree(T).query(V, k=6); front = smooth(V[:, 2], -10, 30) * (1 - smooth(np.abs(X[:, 0]), 120, 165)) * (1 - smooth(X[:, 1], 1400, 1480)) * ~slv
    out = ((V - T[i[:, 0]]) * TN[i[:, 0]]).sum(1); lift = (16.0 - out).clip(0, 20) * front * (d[:, 0] < 60)
    for _ in range(12): lift = np.maximum(lift, 0.96 * (avg @ lift)) * ~slv
    k = 0.8 * front * (1 - near); W = W * (1 - k[:, None]) + C["tee_w"][i].mean(1) * k[:, None]; print("jacket fronts lifted %.1f mm at most" % lift.max())
    V = V + unit(TN[i].mean(1)) * lift[:, None]
    # the knitted band is elastic: it runs smooth round him, whatever the drape crumpled it into, and the cloth above eases into it
    y = X[:, 1]; band = np.where(~slv & (y < 1000))[0]; mid = X[band].mean(0); t = np.arctan2(X[:, 0] - mid[0], mid[2] - X[:, 2]); up = (y - 975) / 25          # 0 at the middle of his back
    ring = lambda m: np.column_stack([f * g for g in (np.ones(len(m)), up[m]) for f in [np.ones(len(m))] + [fn(k * t[m]) for k in range(1, 5) for fn in (np.sin, np.cos)]])       # noqa: E731
    B = ring(band); fit = np.linalg.solve(B.T @ B + 0.02 * len(band) * 1e-2 * np.eye(B.shape[1]), B.T @ V[band]); m = np.where(~slv & (y < 1040))[0]
    k = (1 - smooth(y[m], 994, 1034)) * smooth(np.pi - np.abs(t[m]), 0.10, 0.45); V[m] += (ring(m) @ fit - V[m]) * k[:, None]
    d, i = cKDTree(J).query(V[m], k=6); out = ((V[m] - J[i[:, 0]]) * JN[i[:, 0]]).sum(1); V[m] += JN[i].mean(1) * [1, 0, 1] * (((12.0 if FACE_F else 9.0) - out).clip(0, 15) * (d[:, 0] < 60) * k)[:, None]
    # the drape crumpled him a hook between the shoulder blades, a diagonal across the back and a knot at one hip, there in every pose:
    # the cloth lies calmer, and hangs in the folds a jacket really has
    calm = V.copy(); edge = np.zeros(len(V)); edge[np.unique(rims(C["bomber_f"]))] = 1
    for _ in range(60): calm = calm + 0.5 * (avg @ calm - calm) * (1 - edge)[:, None]
    behind = smooth(-X[:, 2], -50, 10); k = np.where(slv, 0.90 * smooth(l, 200, 280) * (1 - smooth(l, 470, 500)), 0.88 * behind * smooth(y, 1000, 1030) * (1 - smooth(y, 1440, 1490)) * (1 - 0.6 * smooth(np.abs(X[:, 0]), 150, 180) * smooth(y, 1230, 1330)))
    k = np.maximum(k, 0.75 * ~slv * (1 - behind) * smooth(y, 1000, 1025) * (1 - smooth(y, 1090, 1160)) * smooth(np.abs(X[:, 0]), 50, 90))      # and the crumple over the band in front
    if WOMAN: k = np.maximum(k, 0.95 * ~slv * (1 - behind) * smooth(y, 1000, 1030) * (1 - smooth(y, 1440, 1490)))                    # her fronts hang straight from the shoulder
    V = V + (calm - V) * k[:, None]; hang = (slack(X) + 0.9 * crumple(X)) * (1 - edge) * smooth(np.where(slv, 520 - l, y - 996), 0, 14)
    d, i = cKDTree(T).query(V, k=6); out = ((V - T[i[:, 0]]) * TN[i[:, 0]]).sum(1); V = V + TN[i].mean(1) * ((6.0 - out).clip(0, 12) * np.maximum(behind, y < (1500 if WOMAN else 1160)) * ~slv * (d[:, 0] < 40))[:, None]          # never into the shirt
    V = V + normals(V, C["bomber_f"]) * hang[:, None]; print("jacket folds %.1f to %.1f mm" % (hang.min(), hang.max()))
    C["bomber_v"], C["bomber_w"] = V, W; print("jacket moved out %.1f mm at most" % push.max())


def swing(X, slv):
    """How freely the jacket hangs, 0..1."""
    ax, y, z = np.abs(X[:, 0]), X[:, 1], X[:, 2]; side = smooth(np.abs(z) - 14, 0, 75)       # the fronts and the back swing apart: where they meet, at his sides, the cloth stays put or it would tear
    return np.where(slv, 0, np.maximum(0.75 * smooth(110 - ax, 0, 90) * (z > 0) * smooth(1420 - y, 0, 300), 0.28 * side * smooth(1170 - y, 0, 190)))


def belt(V, F, N, W, cut):
    """A leather belt on the waistband: strap, its tongue through the buckle, five denim loops. Gives (name, V, F, W, colour, layer)."""
    r = np.unique(rims(F)); r = r[cut[r][:, 1] > 850]; mid = V[r].mean(0); M = 240; T = np.linspace(-np.pi, np.pi, M, endpoint=False)
    ang = lambda P: np.arctan2(P[:, 0] - mid[0], P[:, 2] - mid[2]); far = lambda P: np.hypot(P[:, 0] - mid[0], P[:, 2] - mid[2])               # noqa: E731
    turn = lambda a, b: np.abs((a - b + np.pi) % (2 * np.pi) - np.pi)                                                                        # noqa: E731
    even = lambda q, s: np.array([np.average(q, weights=np.exp(-(turn(T, t) / s) ** 2)) for t in T])                                          # noqa: E731
    top = even(np.array([V[r[np.argmin(turn(ang(V[r]), t))], 1] for t in T]), 0.10); near = V[V[:, 1] > top.min() - 70]; na, nr = ang(near), far(near)

    def reach(drop):                                                                     # how far out the denim stands, `drop` mm below the edge
        y = np.interp(na, T, top) - near[:, 1]; q = np.array([nr[(turn(na, t) < 0.06) & (np.abs(y - drop) < 9)].max(initial=0) for t in T])
        q = np.where(q > 0, q, np.median(q[q > 0])); return np.maximum(even(q, 0.05), even(q, 0.10))
    hi, lo = reach(6), reach(34)

    def at(t, drop, out):
        drop = np.asarray(drop, float) - (5.0 if WOMAN else 0.0)                           # hers sits on the waistband's very edge
        t = np.asarray(t, float); w = (t + np.pi) % (2 * np.pi) - np.pi; f = lambda q: np.interp(w, np.r_[T, np.pi], np.r_[q, q[0]])             # noqa: E731
        R = f(hi) + (f(lo) - f(hi)) * (np.asarray(drop) - 6) / 28 + out
        return np.stack([mid[0] + np.sin(t) * R, f(top) - drop, mid[2] + np.cos(t) * R], -1)

    def strap(t, half, thick, lift, drop=20.0, closed=False):
        prof = [(-half, 0.4), (-half, thick * 0.7), (-half + 1.2, thick), (0, thick + 0.3), (half - 1.2, thick), (half, thick * 0.7), (half, 0.4), (0, 0.0)]; n, m = len(t), len(prof)
        P = np.stack([at(t, drop + a, lift + o) for a, o in prof], 1).reshape(-1, 3); q = np.arange(n * m).reshape(n, m); nx = np.roll(q, -1, 0) if closed else q[1:]; q = q if closed else q[:-1]
        f = np.stack([q, nx, np.roll(nx, -1, 1), np.roll(q, -1, 1)], -1).reshape(-1, 4); f = np.vstack([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])
        if not closed: e = (n - 1) * m; f = np.vstack([f] + [[[0, j + 1, j], [e, e + j, e + j + 1]] for j in range(1, m - 1)])
        c = P.reshape(n, m, 3).mean(1).repeat(m, 0); fn = np.cross(P[f[:, 1]] - P[f[:, 0]], P[f[:, 2]] - P[f[:, 0]]); return P, np.where((fn * (P[f].mean(1) - c[f[:, 0]])).sum(1)[:, None] > 0, f, f[:, ::-1])

    def rod(path, rad, closed):
        path = np.asarray(path, float); d = unit((np.roll(path, -1, 0) - np.roll(path, 1, 0)) if closed else np.gradient(path, axis=0)); o = np.array([0, 0, 1.0]); s = unit(np.cross(d, o)); u = np.cross(s, d); k = np.linspace(0, 2 * np.pi, 8, endpoint=False)
        P = (path[:, None] + rad * (s[:, None] * np.cos(k)[None, :, None] + u[:, None] * np.sin(k)[None, :, None])).reshape(-1, 3); n = len(path); q = np.arange(n * 8).reshape(n, 8); nx = np.roll(q, -1, 0) if closed else q[1:]; q = q if closed else q[:-1]
        f = np.stack([q, nx, np.roll(nx, -1, 1), np.roll(q, -1, 1)], -1).reshape(-1, 4); f = np.vstack([f[:, [0, 1, 2]], f[:, [0, 2, 3]]]); c = path.repeat(8, 0)
        fn = np.cross(P[f[:, 1]] - P[f[:, 0]], P[f[:, 2]] - P[f[:, 0]]); return P, np.where((fn * (P[f].mean(1) - c[f[:, 0]])).sum(1)[:, None] > 0, f, f[:, ::-1])
    leather_, denim_, steel = (0.21, 0.135, 0.09), (0.235, 0.275, 0.345), (0.62, 0.60, 0.56); R0 = hi[M // 2] + 0.0; a = lambda mm: mm / R0                    # noqa: E731
    got = [("belt", *strap(T, 16.5, 3.2, 1.6, closed=True), leather_, ""), ("tongue", *strap(np.linspace(a(-6), a(92), 40), 16.0, 2.8, 4.8), (0.225, 0.145, 0.095), ""), ("keeper", *strap(np.linspace(a(44), a(53), 5), 18.5, 2.0, 7.4), leather_, "")]
    k = np.linspace(0, 2 * np.pi, 48, endpoint=False); sq = lambda q: np.sign(q) * np.abs(q) ** 0.42                                                                       # noqa: E731
    got.append(("buckle", *rod(at(a(20.5 * sq(np.cos(k))), 20 + 21.5 * sq(np.sin(k)), 8.6), 2.1, True), steel, "metal")); got.append(("prong", *rod(at(a(np.linspace(-20, 21, 12)), 20.0, 9.0 + 1.6 * np.sin(np.linspace(0, np.pi, 12))), 1.6, False), steel, "metal"))
    for j, t in enumerate((-0.62, 1.02 if WOMAN else 0.72, -1.75, 1.75, np.pi)): got.append(("loop%d" % j, *strap(t + np.linspace(a(-5.5), a(5.5), 5), 23.5, 1.8, 4.6), denim_, ""))
    for j, t in enumerate((-0.62, 1.02 if WOMAN else 0.72, -1.75, 1.75, np.pi)):                                    # their two rows of orange thread
        for i, c in enumerate((-3.5, 3.5)): got.append(("thread%d%d" % (j, i), *strap(t + np.linspace(a(c - 0.45), a(c + 0.45), 2), 22.5, 0.35, 6.45), (0.60, 0.40, 0.20), ""))
    tree = cKDTree(V); w0 = lambda P: W[tree.query(np.array(P))[1]]                                                                                                          # noqa: E731
    return [(n, P, f, w0(P), c, l) for n, P, f, c, l in got]


def main():
    a = sys.argv[sys.argv.index("--") + 1:]; size = int(a[4]) if len(a) > 4 else 2048; t0 = time.time(); b = BONES.index
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    G, C, K = np.load(a[0]), np.load(a[1]), np.load(a[2]); BV, BT = G["v"], G["t"]; BN = normals(BV, BT)
    C = {k: C[k] for k in C.files}; settle(C, BV, BN); FACE_F and over_shoes(C, K); jacket = "bomber_v" in C; jacket and edges(C, BV, BN); BW = np.load(a[0].replace(".npz", "-weights.npy")).astype(float); collar(C, *(finer(BV, BT, np.load(a[0].replace(".npz", "-normals.npy")).astype(float), BW) if WOMAN else (BV, BN, BW)), "tee", 3.0 if WOMAN else 1.8, 26); jacket and collar(C, BV, BN, BW)
    folder = a[3].replace(".npz", ""); os.makedirs(folder, exist_ok=True); out = dict(names=[], textures=[], folder=os.path.basename(folder))
    # ---- trainers: a light mesh, its detail baked from the sculpt
    sv, sf = K["shoe_v"], K["shoe_f"]; o = make("shoe", sv, sf); reduce(o, 15000, 0.35 + 0.4 * smooth(sv[:, 1], 28, 40)); V, T = arrays(o); bpy.data.objects.remove(o)
    N = normals(V, T); c = V[T].mean(1); down = unit(np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]))[:, 1] < -0.6; outer = c[:, 0] > 108
    lab, _, _ = clean(np.where(c[:, 1] < 27, np.where(down, 1, 2 + outer), np.where(c[:, 2] > 118, 6, 4 + outer)), T); UV = unwrap(V, T, lab)
    solid = [(BV, BT), (V, T), (V * [-1, 1, 1], T[:, ::-1])] + [(C[q + "_v"], C[q + "_f"]) for q in ("jeans", "tee", "bomber") if q + "_v" in C]; base = np.cumsum([0] + [len(v) for v, _ in solid])
    tree = BVHTree.FromPolygons(np.vstack([v for v, _ in solid]).tolist(), np.vstack([f + m for (_, f), m in zip(solid, base)]).tolist())
    k = Chart(V, T, UV, N, size); hn = normals(sv, sf); d, i = cKDTree(sv).query(k.P, k=4, workers=-1); hn = unit((hn[i] / (d[..., None] + 0.1)).sum(1))
    col, h, rough = leather(k); k.write(folder, "shoes", col, k.tangent(h, hn), k.of(occluded(V, N, tree)), rough); out["textures"].append("shoes")
    for s, nm in ((1, "L"), (-1, "R")):
        for part, v, t, uv, col in (("shoes", V, T, UV, (1, 1, 1)), ("laces", K["lace_v"], K["lace_f"], None, (0.86, 0.85, 0.81))):
            P = v * [s, 1, 1]; t = t[:, ::s]; w = np.zeros((len(P), len(BONES))); toe = smooth(P[:, 2], 100, 142); w[:, b("Toe" + nm)] = toe; w[:, b("Foot" + nm)] = 1 - toe
            uv = np.zeros((len(t), 3, 2)) if uv is None else uv[:, ::s]; name = part + "." + nm
            out[name] = put(P, normals(P, t), uv, w, t, col, np.zeros(len(P)), part if part == "shoes" else ""); out["names"].append(name)
    print("trainers %.0f s, %d triangles each" % (time.time() - t0, len(T)), flush=True)
    # ---- cloth
    cover = {}
    for name, fabric, thick, reach, inner in (("jeans", denim, 1.5, 40, (0.45, 0.48, 0.54)), ("tee", rib_knit, 1.3, 30, (0.85, 0.85, 0.85)), *((("bomber", nylon, 3.4, 330, (1.0, 0.9, 0.8)),) if jacket else ())) if WOMAN else (("jeans", denim, 1.6, 40, (0.75, 0.78, 0.82)), ("tee", tee_cloth, 1.1, 30, (0.95, 0.95, 0.95)), ("bomber", nylon, 3.4, 330, (1.0, 0.9, 0.8))):
        V, F, X = C[name + "_v"].astype(float), C[name + "_f"], C[name + "_cut"]; W = C[name + "_w"]
        N = normals(V, F); lab, up = pieces(name, X, F); lab, pa, pb = clean(lab, F); UV = unwrap(X, F, lab, up)
        e, d = X[F[:, 1:]] - X[F[:, :1]], UV[:, 1:] - UV[:, :1]; ratio = np.sqrt(np.linalg.norm(np.cross(e[:, 0], e[:, 1]), axis=1).sum() / np.abs(np.linalg.det(d)).sum())     # mm across the whole texture
        rd, avg = ridge(V, F, N, 14); info = dict(ridge=np.clip(rd / 3.0, -1, 1), lab=lab)
        if name == "bomber": q, _ = even_line(X[neckline(X, F)].astype(float), 14.0); q = np.vstack([q[0] + 45 * unit(q[:1] - q[4:5]), q, q[-1] + 45 * unit(q[-1:] - q[-5:-4])]); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]; t = np.arange(0, s[-1], 0.1); info["neck"] = np.column_stack([np.interp(t, s, q[:, j]) for j in range(3)]), t
        k = Chart(V, F, UV, N, size); uvmm = (k.UV[k.t] * k.b).sum(1) * ratio
        L = Seams(k.of(X), *lines(X, F, lab, pa, pb)); col, h, rough, metal = fabric(k, X, info, uvmm, L)
        k.write(folder, name, col, k.tangent(h), k.of(occluded(V, N, tree)), rough, metal); out["textures"].append(name)
        l, _, _ = arm(X); ax, y, z = np.abs(X[:, 0]), X[:, 1], X[:, 2]; slv = on_sleeve(X)
        if name == "jeans": loose = 0.30 * smooth(230 - y, 0, 170)
        elif name == "tee": loose = np.where(slv, 0.35 * smooth(l, 120, 200), 0) * (not WOMAN)
        elif name == "bomber": loose = swing(X, slv); out["zip"] = zipper(X, V, F, N, W, loose); out["names"].append("zip")
        V2, F2, UV2, src = lining(V, F, UV, thick, reach); cc = np.ones((len(V2), 3)); cc[len(V):] = inner
        N2 = normals(V2, F2); _, even = ridge(V2, F2, N2, 1)
        for _ in range(dict(jeans=6, bomber=2).get(name, 0)): N2 = unit(0.5 * (N2 + even @ N2))               # shading eased, so small ripples don't flash
        out[name] = put(V2, N2, UV2, W[src], F2, cc, loose[src], name); out["names"].append(name); cover[name] = (cKDTree(V), cKDTree(V[np.unique(rims(F))]), V)
        if name == "jeans":
            for nm, bv, bf, bw, bc, bl in belt(V, F, N, W, X):
                if FACE_F and jacket and nm[:-1] in ("loop", "thread2", "thread3", "thread4") and nm not in ("loop0", "loop1"): continue      # always under her jacket, where one only made a speck in it
                out[nm] = put(bv, normals(bv, bf), np.zeros((len(bf), 3, 2)), bw, bf, bc, np.zeros(len(bv)), bl); out["names"].append(nm)
        print("%-7s %.0f s, %d triangles, %.2f px/mm" % (name, time.time() - t0, len(F2), size / ratio), flush=True)

    # ---- what nothing can see: skin under cloth, cloth under cloth
    def under(P, N, over, margin):
        d, i = over[0].query(P); off = over[2][i] - P; side = np.linalg.norm(off - N * (off * N).sum(1)[:, None], axis=1)
        return (d < 60) & (side < 14) & (((over[2][i] - P) * N).sum(1) > -4) & (over[1].query(P)[0] > margin)
    hid = (BV[:, 1] < 120) & (np.abs(BV[:, 0]) < 200)
    for q in cover: hid |= under(BV, BN, cover[q], 30)
    hid &= BV[:, 1] < np.where((np.abs(BV[:, 0]) < 95) & (BV[:, 2] > -30), 1375 if WOMAN else 1420, 1495 if WOMAN else 1520)              # the neckline shows skin
    tuck(out); out["hidden"] = hid[BT].all(1)
    if not jacket: g = out["tee"]; m = ~(g["v"][:, 1] < C["waist"] - 45)[g["t"]].all(1); g["t"] = g["t"][m]              # tucked away in the jeans
    for q, over, margin in (("tee", "bomber", 34),) if jacket else ():
        g = out[q]; h = under(g["v"], g["n"], cover[over], margin)
        if q == "tee": h &= (np.abs(g["v"][:, 0]) > 135) | (g["v"][:, 2] < 0)                 # the open front shows it
        if q == "tee": h |= on_sleeve(g["v"], 5)                                             # its sleeves are never seen, and the jacket's lie close
        if q == "tee": h |= g["v"][:, 1] < C["waist"] - 45                                    # tucked away in the jeans
        m = ~h[g["t"]].all(1); g["t"] = g["t"][m]; print(q, "triangles hidden under the", over, (~m).sum())
    print("skin left out: %d of %d triangles, %.0f s" % (out["hidden"].sum(), len(BT), time.time() - t0)); np.savez(a[3], **out)


def relace(old, shoes, new):
    """Finished clothes with new laces from the shoes' file and nothing else touched."""
    C = np.load(old, allow_pickle=True); K = np.load(shoes); out = {k: C[k].item() if C[k].ndim == 0 and C[k].dtype == object else C[k] for k in C.files}
    for s, nm in ((1, "L"), (-1, "R")):
        P = K["lace_v"] * [s, 1, 1]; t = K["lace_f"][:, ::s]; w = np.zeros((len(P), len(BONES))); toe = smooth(P[:, 2], 100, 142); w[:, BONES.index("Toe" + nm)] = toe; w[:, BONES.index("Foot" + nm)] = 1 - toe
        out["laces." + nm] = put(P, normals(P, t), np.zeros((len(t), 3, 2)), w, t, (0.86, 0.85, 0.81), np.zeros(len(P)), "")
    tuck(out); np.savez(new, **out)


if __name__ == "__main__":
    if "--relace" in sys.argv: relace(*sys.argv[sys.argv.index("--relace") + 1:])
    else: main()
