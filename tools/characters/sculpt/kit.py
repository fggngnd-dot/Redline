"""More clothes for the street's people, cut and draped the way Teo's and Mara's own are, one garment to a file, so that
any of them goes with any trousers and anybody of the same base wears it. The cloth is painted pale and undyed: each
person's colours are dyed in vertex by vertex when they are packed.

    blender -b --factory-startup --python-use-system-env -P kit.py -- game.npz wardrobe.npz outfolder garment [size]
    REDLINE_PERSON=mara sews for her base, nothing for his. Garments: see KIT; "chinos" repaints the jeans.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils.bvhtree import BVHTree
from scipy.spatial import cKDTree

import body as B
import clothes as K
import people
import wardrobe as D
from bake import Chart, mix, noise, unit
from clothes import arm, clip, rims, shell, tidy
from field import normals, surface
from gamemesh import arrays, make, unwrap
from groom import smooth
from pack import BONES
from person import WOMAN
from wardrobe import groove, on_sleeve, stitch

TAU = 2 * np.pi


# ---- the patterns: loose shells round the body, cut at neck, cuffs and hem --------------------
def hung(b, lo, hi, h, blur, ease, top, flare):
    """A shell that wraps the body above `top` and hangs from it below: at each height as wide as the widest part above it, never in between the legs."""
    from scipy.ndimage import gaussian_filter
    from scipy.spatial import ConvexHull
    slow = 170.0; d, ax = b.field(lo, hi, h, blur); P = np.stack(np.meshgrid(*ax, indexing="ij"), -1); e = ease(P); d = d - e; V = b.V[(np.abs(b.V[:, 0]) < 235) & (b.V[:, 1] < top + 20)]; XZ = P[:, 0][..., [0, 2]]
    for j, y in enumerate(ax[1]):
        if y > top: continue
        q = ConvexHull(V[V[:, 1] > min(y, top) - 6][:, [0, 2]]).equations; far = np.full(XZ.shape[:2], -1e9)
        for nx, nz, c in q: far = np.maximum(far, XZ[..., 0] * nx + XZ[..., 1] * nz + c)
        far = far - e[:, j] - flare * (top - y); far = np.where(np.abs(XZ[..., 0]) < 330, far, 60.0); t = smooth(top - y, 0, slow); d[:, j] = np.where(np.abs(XZ[..., 0]) < 330, d[:, j] * (1 - t) + far * t, d[:, j])
    d = gaussian_filter(d.astype(np.float32), 0.7); d[[0, -1]] = 5; d[:, [0, -1]] = 5; d[:, :, [0, -1]] = 5; V, F = surface(d, lo, h); return K.relax(V, F, 12), F


def upper(sleeve, trunk, hem, cuff, neck, wave=6, open_=0, scoop=None, hangs=None):
    """sleeve/trunk: (ease at the top, ease lower down, ease in the last band or None)."""
    def cut(b):
        def ease(P):
            l, f, o = arm(P); y = P[..., 1]; sl = (l > 40) & (np.abs(P[..., 0]) > (180 if WOMAN else 195))
            a = sleeve[0] + (sleeve[1] - sleeve[0]) * smooth(l, 60, 260)
            if sleeve[2] is not None: a = a + (sleeve[2] - sleeve[1]) * smooth(l, cuff - 62, cuff - 38)
            t = trunk[0] + (trunk[1] - trunk[0]) * smooth(1400 - y, 0, 260) - 3 * smooth(y, 1490, 1530)
            if trunk[2] is not None: t = t + (trunk[2] - trunk[1]) * smooth(hem + 85 - y, 0, 30)
            return np.where(sl, a, t)
        V, F = hung(b, (-660, hem - 50, -290), (660, 1600, 290), 7.5, 15, ease, *hangs) if hangs else shell(b, (-660, hem - 50, -240), (660, 1600, 240), 7.5, 15, ease)
        V, F = clip(V, F, V[:, 1] - hem - wave * np.cos(np.arctan2(V[:, 0], V[:, 2]) * 2))
        l, f, o = arm(V); V, F = clip(V, F, np.where((np.abs(V[:, 0]) > 190) & (np.hypot(f, o) < 150), cuff - l, 50))      # only the arm: a long coat's sides are as far out as the hands are
        if scoop: x, t = np.abs(V[:, 0]), smooth(V[:, 2], -34, 34); V, F = clip(V, F, np.where(x < 125, 1521 * (1 - t) + t * (scoop + (1518 - scoop) * np.clip(x / 92, 0, 1.2) ** 2.4) - V[:, 1], 50.0))
        else: V, F = clip(V, F, -K.neckline(V, *neck))
        if open_: V, F = clip(V, F, np.where(V[:, 2] > 0, np.abs(V[:, 0]) - open_ - 26 * smooth(1480 - V[:, 1], 0, 420), 50))
        return tidy(V, F)
    return cut


def skirt(b):
    """To the knee, close at the waist and over the hips, then straight down with a little flare."""
    V, F = hung(b, (-330, 470, -300), (330, 1130, 270), 7.5, 10, lambda P: 5.0 + 5 * smooth(1000 - P[..., 1], 0, 160), 950, 0.17)
    V, F = clip(V, F, 1048 + 8 * smooth(-V[:, 2], -40, 80) - V[:, 1]); return tidy(*clip(V, F, V[:, 1] - 520))


def shorts(b):
    """Cotton shorts to just above the knee, loose round the thigh."""
    rise = K.RISE if WOMAN else 0; hem = 600 if WOMAN else 560
    ease = lambda P: 4.0 + 9 * smooth(960 - P[..., 1], 0, 150) + 11 * smooth(800 - P[..., 1], 0, 180)                  # noqa: E731
    V, F = shell(b, (-300, hem - 40, -225), (300, 1120, 190), 7.5, 11, ease, slit=838); V, F = clip(V, F, 1008 + rise + 8 * smooth(-V[:, 2], -40, 80) - V[:, 1]); return tidy(*clip(V, F, V[:, 1] - hem - 0.06 * V[:, 2]))


LOWER = ("skirt", "shorts", "bunker")


def hold(hem, cuff, grip, neck=1492):
    return lambda P: np.maximum.reduce([smooth(P[:, 1], neck, neck + 25), 0.5 * smooth(P[:, 1], neck - 32, neck - 18) * (P[:, 2] > 20) * (np.abs(P[:, 0]) < 90), grip * smooth(arm(P)[0], cuff - 40, cuff - 18) * (np.abs(P[:, 0]) > 250), 0.6 * grip * smooth(-P[:, 1], -hem - 40, -hem - 12)])


H = (1500, 1558, 0)                                                        # where a collar is sewn on: front, back, how far the sides stay up
COAT = dict(extra=0.022, bend=9.0, mass=0.55, frames=64, tension=20, cloth="melton", band=0, thick=3.4, trim="collar")      # a wool overcoat to the middle of the thigh, buttoned up
SHORTS = dict(make=shorts, extra=0.012, bend=9.0, mass=0.32, frames=44, tension=24, hold=lambda P: smooth(P[:, 1], 955, 985), cloth="drill", band=0, thick=1.8, trim=None)
KIT = dict(
    shorts=SHORTS,
    coat=dict(COAT, make=upper((15, 28, None), (15, 32, None), 640, 566, H, 0, hangs=(1050, 0.075)), hold=hold(640, 566, 0, 1505)),
    hoodie=dict(make=upper((13, 24, 7), (13, 29, 13), 918, 562, H, 0), extra=0.030, bend=7.0, mass=0.42, frames=64, tension=18, hold=hold(918, 562, 1, 1505), cloth="fleece", band=48, thick=3.0, trim="hood"),
    shirt=dict(make=upper((9, 17, 8), (9, 23, None), 892, 562, H, 10), extra=0.026, bend=2.6, mass=0.24, frames=64, tension=18, hold=hold(892, 562, 1, 1505), cloth="poplin", band=0, thick=1.0, trim="collar"),
    polo=dict(make=upper((8, 19, None), (8, 21, None), 904, 236, H, 5), extra=0.016, bend=1.6, mass=0.26, frames=60, tension=16, hold=hold(904, 236, 0, 1505), cloth="pique", band=0, thick=1.3, trim="collar"),
    crew=dict(make=upper((8, 21, None), (7, 21, None), 900, 214, (1474, 1532, -6)), extra=0.014, bend=0.9, mass=0.20, frames=60, tension=14, hold=hold(900, 214, 0), cloth="jersey", band=0, thick=1.1, trim=None)) if not WOMAN else dict(
    shorts=dict(SHORTS, hold=lambda P: smooth(P[:, 1], 1000, 1030)), skirt=dict(make=skirt, extra=0.018, bend=3.5, mass=0.34, frames=56, tension=20, hold=lambda P: smooth(P[:, 1], 985, 1015), cloth="drill", band=0, thick=1.8, trim=None),
    coat=dict(COAT, make=upper((11, 22, None), (11, 24, None), 610, 562, H, 0, hangs=(1075, 0.065)), hold=hold(610, 562, 0, 1505)),
    crew=dict(make=upper((5, 10, None), (5, 14, None), 925, 150, (1478, 1534, -8)), extra=0.010, bend=1.0, mass=0.20, frames=60, tension=15, hold=hold(925, 150, 0, 1478), cloth="jersey", band=0, thick=1.1, trim=None),
    sweater=dict(make=upper((10, 23, 6), (9, 26, 12), 925, 560, (1490, 1538, -8), 0), extra=0.026, bend=6.0, mass=0.40, frames=64, tension=17, hold=hold(925, 560, 1, 1478), cloth="wool", band=44, thick=3.2, trim=None),
    blouse=dict(make=upper((7, 15, 6), (7, 20, None), 905, 560, H, 10), extra=0.024, bend=1.6, mass=0.20, frames=64, tension=17, hold=hold(905, 560, 1, 1505), cloth="poplin", band=0, thick=0.9, trim="collar"),
    cardigan=dict(make=upper((12, 22, 9), (13, 25, None), 868, 560, (1470, 1556, -4), 4, open_=26), extra=0.020, bend=4.5, mass=0.36, frames=68, tension=19, hold=hold(868, 560, 1, 1500), cloth="wool", band=0, thick=2.6, trim=None, over="crew"))


# ---- cloth, painted undyed --------------------------------------------------------------------
def base(k, X, uvmm):
    P = k.of(X); Q = P * 0.01; u, v = uvmm.T; return P, Q, u, v, noise(Q, 60, 3, 6), noise(Q, 2.4, 4, 5)


def folds(info, k):
    """Rubbed ridges and dusty valleys, for knits and work cotton. Not for shirting or coat cloth: there it reads as shading painted on."""
    r = np.clip(k.of(info["ridge"]), -1, 1); return 1 + 0.10 * np.clip(r, 0, 1) - 0.16 * np.clip(-r, 0, 1)


def ribs(P, L, g, wide=3.4):
    """The knitted bands at cuffs, hem and neck: (where, height)."""
    l, f, o = arm(P); slv = on_sleeve(P); hem, cuff = g["hem"], g["cuff"]; n = g["band"] or 0
    on = (slv & (l > cuff - 52)) | (~slv & (P[:, 1] < hem + n)) if n else np.zeros(len(P), bool)
    w = np.cos(L.ra * TAU / wide); return on, np.sign(w) * np.abs(w) ** 0.65


def jersey(k, X, info, uvmm, L, g):
    P, Q, u, v, fuzz, big = base(k, X, uvmm); knit = np.sin(u * TAU / 1.6) * (0.55 + 0.45 * np.sin(v * TAU / 1.7)); neck = ~on_sleeve(P) & (P[:, 1] > (1390 if WOMAN else 1440)); band = neck & (L.r < 17); rib = np.sin(L.ra * TAU / 2.6)
    c = 0.60 * (0.94 + 0.10 * big) * (0.965 + 0.035 * knit + 0.06 * (fuzz - 0.5)) * folds(info, k); h = 0.055 * knit + 0.10 * fuzz
    h = np.where(band, 0.22 * rib + 0.5, h) - 0.7 * groove(L.r - 17.5, 0.9) * neck; st = ~neck * np.maximum(stitch(L.r, L.ra, 19), stitch(L.r, L.ra, 22.5))
    h += 0.22 * st - 0.25 * groove(L.r - 24, 1.0) * ~neck + 0.25 * groove(L.s - 3, 1.6) - 0.45 * groove(L.s, 1.0) * (L.r > 8); return c * (1 + 0.06 * st), h, 0.88 - 0.05 * fuzz


def pique(k, X, info, uvmm, L, g):
    P, Q, u, v, fuzz, big = base(k, X, uvmm); cell = np.sin(u * TAU / 2.4) * np.sin(v * TAU / 2.0); slv = on_sleeve(P); cuff = slv & (L.r < 24); rib = np.cos(L.ra * TAU / 2.6)
    c = 0.58 * (0.94 + 0.10 * big) * (0.95 + 0.05 * cell + 0.05 * (fuzz - 0.5)) * folds(info, k); h = np.where(cuff, 0.25 * rib + 0.4, 0.14 * cell + 0.05 * fuzz) - 0.6 * groove(L.r - 24.5, 0.9) * slv
    st = ~slv * (P[:, 1] < 1300) * np.maximum(stitch(L.r, L.ra, 18), stitch(L.r, L.ra, 21)); h += 0.2 * st - 0.4 * groove(L.s, 1.0) * (L.r > 8); d = placket(P, 1325); h += 0.8 * (1 - smooth(d, -0.6, 0.6)) + 0.2 * stitch(-d, P[:, 1], 2.4)
    return c, h, 0.86 - 0.04 * fuzz


def placket(P, low):
    """Signed distance to the strip the buttons sit on."""
    return np.maximum(np.abs(P[:, 0]) - 15, low - P[:, 1]) + 1e3 * ((P[:, 2] < 0) | on_sleeve(P))


def poplin(k, X, info, uvmm, L, g):
    P, Q, u, v, fuzz, big = base(k, X, uvmm); weave = np.sin(u * TAU / 0.95) * np.sin(v * TAU / 0.95); slv = on_sleeve(P); l, f, o = arm(P)
    slub = noise(np.column_stack([u * 1.0, v * 0.04, u * 0]), 1.0, 2, 8) + noise(np.column_stack([u * 0.04, v * 1.0, u * 0]), 1.0, 2, 9) - 1
    c = 0.62 * (0.985 + 0.02 * big) * (1 + 0.05 * slub + 0.02 * weave); h = 0.03 * weave + 0.03 * slub
    pucker = noise(np.column_stack([L.sa * 0.16, L.s * 0.04, L.sa * 0]), 1.0, 2, 14) - 0.5; h += 0.45 * pucker * groove(L.s, 10) - 0.5 * groove(L.s, 0.8) + 0.3 * groove(L.s - 3, 2)
    d = placket(P, 0); cuff = slv & (l > g["cuff"] - 58); edge = l - (g["cuff"] - 58) + 1e3 * ~slv
    pocket = np.maximum(np.abs(P[:, 0] - 78) - 46, np.abs(P[:, 1] - 1322) - 54 + 0.25 * np.abs(P[:, 0] - 78) * (P[:, 1] < 1322)) + 1e3 * ((P[:, 2] < 0) | slv | WOMAN)
    h += 0.7 * (1 - smooth(d, -0.6, 0.6)) + 0.7 * cuff * smooth(edge, 0, 1.2) + 0.45 * (1 - smooth(pocket, -0.6, 0.6))
    st = np.maximum.reduce([stitch(-d, P[:, 1], 3.2, 2.2, 0.8, 0.35), stitch(-pocket, P[:, 0] + P[:, 1], 2.2, 2.2, 0.8, 0.35), stitch(edge, np.arctan2(f, o) * 40, 4, 2.2, 0.8, 0.35), stitch(L.s, L.sa, 5, 2.2, 0.8, 0.35), stitch(L.r, L.ra, 7, 2.2, 0.8, 0.35) * ~cuff])
    return c * (1 - 0.10 * st), h + 0.10 * st, 0.80 - 0.05 * fuzz


def melton(k, X, info, uvmm, L, g):
    """Heavy felted wool: no weave to see, a short nap, seams sunk deep; one front laps over the other, two slanted pockets, a vent behind."""
    P, Q, u, v, fuzz, big = base(k, X, uvmm); slv = on_sleeve(P); nap = noise(np.column_stack([u * 0.9, v * 0.25, u * 0]), 1.0, 3, 21); fleck = noise(np.column_stack([u, v, u * 0]), 0.9, 2, 22)
    lap = P[:, 0] - (30 if WOMAN else -30) * 1.0; lap = np.where((P[:, 2] > 0) & ~slv, lap * (1 if WOMAN else -1), 1e3); x, y = np.abs(P[:, 0]), P[:, 1]; py = 1010 if WOMAN else 975; px = (x - (118 if WOMAN else 128)) * 0.94 + (y - py) * 0.30
    welt = np.maximum(np.abs(px) - 13, np.abs(y - py) - 80) + 1e3 * ((P[:, 2] < 0) | slv); vent = np.abs(P[:, 0]) + 1e3 * ((P[:, 2] > 0) | (y > 860) | slv); l, f, o = arm(P); tab = np.maximum(np.abs(l - (g["cuff"] - 62)) - 17, -(o + 4)) + 1e3 * ~slv
    c = 0.56 * (0.985 + 0.02 * big) * (0.965 + 0.05 * nap + 0.06 * (fleck - 0.5)); h = 0.30 * nap + 0.12 * fuzz
    h += 1.6 * (1 - smooth(lap, -0.9, 0.9)) * (lap > -900) * (lap < 900) + 1.3 * (1 - smooth(welt, -0.9, 0.9)) + 1.1 * (1 - smooth(tab, -0.9, 0.9)) - 1.0 * groove(L.s, 1.4) * (L.r > 10) + 0.4 * groove(L.s - 5, 3.0) - 1.4 * groove(vent, 1.2)
    st = np.maximum.reduce([stitch(-lap, y, 7, 3.4, 1.2, 0.5), stitch(-welt, y, 4, 3.0, 1.0, 0.5), stitch(L.r, L.ra, 26, 3.4, 1.2, 0.5)]); return c * (1 - 0.40 * groove(lap - 1.0, 1.4) - 0.35 * groove(welt - 1.0, 1.4) - 0.5 * groove(vent, 1.6)), h - 0.25 * st, 0.95 - 0.03 * fuzz


def flannel(k, X, info, uvmm, L, g, ground=(0.30, 0.040, 0.032), bars=(0.018, 0.018, 0.024), line=(0.42, 0.36, 0.26)):
    """The same shirt in brushed check: a deep red ground crossed by near-black, with a thin pale line."""
    c, h, r = poplin(k, X, info, uvmm, L, g); P, Q, u, v, fuzz, big = base(k, X, uvmm); slv = on_sleeve(P); l, f, o = arm(P); u = np.where(slv, l, u); v = np.where(slv, np.arctan2(f, o) * 62 * 6 / TAU, v)      # round the sleeve in one piece, meeting itself under the arm
    a, b = (np.where(np.abs(((q % 62) / 62) - 0.5) < 0.24, 1.0, 0.0) for q in (u, v)); thin = np.maximum(np.abs((u + 31) % 62 - 31) < 1.4, np.abs((v + 31) % 62 - 31) < 1.4)
    twill = 0.5 + 0.5 * np.sin((u + v) * TAU / 1.7); dark = np.where(twill > 0.5, a, b) * 0.55 + (a + b) * 0.225; col = np.float32(ground) * (1 - dark[:, None]) + np.float32(bars) * dark[:, None]
    col = mix(col, line, 0.55 * thin); return col * (c / 0.62 * (0.85 + 0.3 * fuzz))[:, None], h + 0.08 * fuzz, r + 0.08


def plaidb(*a): return flannel(*a, ground=(0.055, 0.105, 0.19), bars=(0.012, 0.018, 0.034), line=(0.46, 0.44, 0.38))


def plaidg(*a): return flannel(*a, ground=(0.055, 0.105, 0.052), bars=(0.022, 0.020, 0.016), line=(0.44, 0.33, 0.10))


def fleece(k, X, info, uvmm, L, g):
    P, Q, u, v, fuzz, big = base(k, X, uvmm); knit = np.sin(u * TAU / 1.5) * (0.6 + 0.4 * np.sin(v * TAU / 1.6)); on, rib = ribs(P, L, g); slv = on_sleeve(P)
    x, y = np.abs(P[:, 0]), P[:, 1] - g["hem"] - 50; pouch = np.maximum.reduce([x - 142 + 0.62 * np.clip(y - 62, 0, 200), y - 172, -y]) + 1e3 * ((P[:, 2] < 0) | slv)      # the pocket in front, its sides cut slanting
    c = 0.56 * (0.93 + 0.12 * big) * (0.97 + 0.03 * knit + 0.10 * (fuzz - 0.5)) * folds(info, k); c = np.where(on, c * (0.90 + 0.10 * rib), c); h = np.where(on, 0.5 * rib + 0.1 * fuzz, 0.05 * knit + 0.14 * fuzz)
    st = np.maximum.reduce([stitch(-pouch, P[:, 0] + P[:, 1], 3), stitch(-pouch, P[:, 0] + P[:, 1], 7), stitch(L.s, L.sa, 4) * ~on]); h += 1.3 * (1 - smooth(pouch, -1.2, 0.8)) - 0.7 * groove(L.s, 1.2) + 0.4 * groove(L.s - 4, 2.5) + 0.15 * st
    return c * (1 - 0.35 * groove(pouch - 0.8, 1.2)), h, 0.90 - 0.04 * fuzz


def wool(k, X, info, uvmm, L, g):
    """A chunky hand knit: rows of plaited stitches, a cable down each side of the front."""
    P, Q, u, v, fuzz, big = base(k, X, uvmm); on, rib = ribs(P, L, g, 6.0); slv = on_sleeve(P); edge = (L.r < 26) & ~(slv & (g["band"] == 0)) if g["band"] == 0 else (L.r < 22) & ~slv & (P[:, 1] > 1300)
    a = (u / 5.2) % 1 - 0.5; stitch_ = np.abs(np.sin((v / 4.0 + 0.9 * np.abs(a)) * TAU / 2)) ** 0.6 * np.cos(a * TAU / 2) ** 0.7; plait = np.exp(-((np.abs(u - 0) % 74 - 37) / 13) ** 2) * ~slv; twist = 0.5 + 0.5 * np.sin(v * TAU / 34 + np.tanh(((np.abs(u) % 74) - 37) / 3.5) * 1.6)
    r2 = np.cos(L.ra * TAU / 6.0); r2 = np.sign(r2) * np.abs(r2) ** 0.6; h = 0.75 * stitch_ + 0.25 * fuzz + 1.4 * plait * twist; h = np.where(on, 1.0 * rib + 0.2 * fuzz, h); h = np.where(edge & ~on, 1.0 * r2 + 0.3 + 0.2 * fuzz, h)
    c = 0.58 * (0.93 + 0.12 * big) * (0.80 + 0.20 * stitch_ + 0.14 * (fuzz - 0.5)) * folds(info, k); c = np.where(on, 0.56 * (0.86 + 0.14 * rib), c); return np.where(edge & ~on, 0.56 * (0.86 + 0.14 * r2), c), h - 0.8 * groove(L.s, 1.6), 0.93 - 0.03 * fuzz


def twill(k, X, info, uvmm, L, g):
    """Cotton trousers: a fine twill, pressed, with slanted pockets, a yoke-less seat with two welts, and a plain fly."""
    P, Q, u, v, fuzz, big = base(k, X, uvmm); x, y, z = np.abs(P[:, 0]), K.lower(P[:, 1]), P[:, 2]; t = np.sin((u + v) * TAU / 1.5); worn = D.creases(P, 31); hi, lo = np.clip(worn / 2, 0, 1), np.clip(-worn, 0, 1)
    slant = np.abs((x - 128) * 0.93 + (y - 925) * 0.36) + 1e3 * ((z < -10) | (np.abs(y - 915) > 72)); welt = np.maximum(np.abs(x - 82) - 62, np.abs(y - 920) - 5) + 1e3 * (z > -20); fly = np.abs(np.abs(P[:, 0] - 17) - 17 * (P[:, 0] < 0)) + 1e3 * ((z < 0) | (y < 870) | (P[:, 0] < 0))
    c = 0.56 * (0.94 + 0.10 * big) * (0.97 + 0.03 * t + 0.05 * (fuzz - 0.5)) * (1 + 0.09 * hi - 0.13 * lo); st = np.maximum.reduce([stitch(slant, P[:, 1], 5, 2.4, 0.8, 0.35), stitch(fly, P[:, 1], 1, 2.4, 0.8, 0.35), stitch(L.s, L.sa, 5, 2.4, 0.8, 0.35) * (x > 60)])
    h = 0.03 * t + 0.6 * worn - 0.7 * groove(slant, 1.0) - 0.7 * groove(L.s, 0.9) + 0.5 * (1 - smooth(welt, -0.8, 0.8)) - 0.8 * groove(welt - 0.8, 0.8) + 0.12 * st; return c * (1 - 0.35 * groove(slant, 1.2) - 0.30 * groove(welt - 0.6, 1.0)), h, 0.84 - 0.04 * fuzz


def drill(k, X, info, uvmm, L, g):
    """Skirts and shorts: a close cotton twill, sun-softened at the folds, a deep stitched hem; the shorts have slanted pockets."""
    P, Q, u, v, fuzz, big = base(k, X, uvmm); x, y, z = np.abs(P[:, 0]), K.lower(P[:, 1]), P[:, 2]; t = np.sin((u + v) * TAU / 1.4); up = P[:, 1] - g["hem"]
    slant = np.abs((x - 128) * 0.93 + (y - 925) * 0.36) + 1e3 * ((z < -10) | (np.abs(y - 915) > 72) | (g["hem"] < 540)); c = 0.56 * (0.93 + 0.12 * big) * (0.97 + 0.03 * t + 0.06 * (fuzz - 0.5)) * folds(info, k)
    st = np.maximum.reduce([stitch(slant, P[:, 1], 5, 2.4, 0.8, 0.35), stitch(L.s, L.sa, 5, 2.4, 0.8, 0.35), stitch(L.r, L.ra, 30, 2.4, 0.8, 0.35) * (up < 60)])
    h = 0.03 * t + 0.05 * fuzz - 0.7 * groove(slant, 1.0) - 0.7 * groove(L.s, 0.9) + 0.3 * groove(L.s - 3, 2) - 0.3 * groove(L.r - 31, 1.2) * (up < 60) + 0.12 * st; return c * (1 - 0.35 * groove(slant, 1.2) - 0.08 * st), h, 0.86 - 0.04 * fuzz


# ---- trims ------------------------------------------------------------------------------------
def solid(P, n, m):
    """Triangles of an n by m grid of points closed round m."""
    q = np.arange(n * m).reshape(n, m); a, b = q[:-1], q[1:]; f = np.stack([a, b, np.roll(b, -1, 1), np.roll(a, -1, 1)], -1).reshape(-1, 4); f = np.vstack([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])
    e = (n - 1) * m; f = np.vstack([f] + [[[0, j + 1, j], [e, e + j, e + j + 1]] for j in range(1, m - 1)]); c = P.reshape(n, m, 3).mean(1).repeat(m, 0)
    fn = np.cross(P[f[:, 1]] - P[f[:, 0]], P[f[:, 2]] - P[f[:, 0]]); return f if (fn * (P[f].mean(1) - c[f[:, 0]])).sum() > 0 else f[:, ::-1]


def round_neck(V, F, X):
    """The neck edge from the middle of the front, over the left shoulder, round the back to the front again; evenly spaced."""
    r = D.neckline(X, F); r = r[:-1] if r[0] == r[-1] else r; s = int(np.argmax(X[r, 2] - 0.6 * np.abs(X[r, 0]))); r = np.roll(r, -s); P = V[r]
    if P[len(P) // 4, 0] < 0: P = np.roll(P[::-1], 1, 0)
    P, s = D.even_line(P, 12.0, True); P = np.vstack([P, P[:1]]); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; t = np.linspace(0, s[-1], 121); return np.column_stack([np.interp(t, s, P[:, j]) for j in range(3)])


def collar(V, F, X, BV, BN, soft, big=1.0, snug=False):
    """A shirt collar worn with the top button open: a stand that follows the neck, and a leaf folded down over it to two points."""
    R = round_neck(V, F, X)[4:-4]; n = len(R); t = np.linspace(0, 1, n); front = 1 - smooth(np.minimum(t, 1 - t), 0.0, 0.30); mid = R.mean(0); out = unit((R - mid) * [1, 0, 1]); up = np.array([0, 1.0, 0])
    lean = 0.12 + 0.55 * front; stand = (25 - 9 * front)[:, None] * (0.6 + 0.4 * big); leaf = big * (36 + 20 * np.exp(-(np.minimum(t, 1 - t) / 0.055) ** 2) + 6 * front)[:, None]; rise = unit(up + out * lean[:, None]); fall = unit(-up + out * (0.42 + 0.35 * front)[:, None] + np.column_stack([np.sign(R[:, 0]) * 0.25 * front, 0 * t, 0 * t]))
    R0 = R
    if snug:                                                                                 # a uniform's collar band closes in on the neck from where the shirt ends
        nk = BV[(BV[:, 1] > 1490) & (BV[:, 1] < 1580) & (np.abs(BV[:, 0]) < 90)]; away = cKDTree(nk).query(R + up * 12)[0]; R = R - out * smooth_line_(np.clip(away - 4.5, 0, 24.0))[:, None]; rise = unit(up + out * (0.02 + 0.38 * front)[:, None])
    T_ = R + rise * stand; tip = T_ + out * 3.0; w = 1.3 if soft else 1.0 if big == 1 else 2.6; prof = [R0 - up * 5 - out * 0.4, R + rise * stand * 0.5, T_ + up * 0.8, tip + up * 0.4]
    for q in (0.12, 0.30, 0.5, 0.72, 0.9, 1.0): prof.append(tip + fall * leaf * q + out * (2.2 * np.sin(np.pi * q) + 0.6))
    back = [p + 0 for p in prof[:3:-1]]; under_ = [p - out * w * 1.3 + up * 0.2 for p in back] + [T_ + out * 1.6 - up * 2.5, R + rise * stand * 0.5 + out * 1.6, R0 - up * 5 + out * 1.4]
    P = np.stack(prof + under_, 1); m = P.shape[1]; P = P.reshape(-1, 3)
    tree = cKDTree(np.vstack([V, BV])); S, SN = np.vstack([V, BV]), np.vstack([normals(V, F), BN])
    for _ in range(3): d, i = tree.query(P); off = ((P - S[i]) * SN[i]).sum(1); P = P + SN[i] * ((2.0 - off).clip(0, 14) * (d < 26))[:, None]            # it lies on the shirt and the neck, never in them
    return P, solid(P, n, m)


def smooth_line_(a):
    from scipy.ndimage import gaussian_filter1d
    return gaussian_filter1d(a, 6, mode="nearest")


def hood(V, F, X):
    """The hood down: a soft bag of double cloth lying between the shoulder blades, open at the top, its edge rolled round the neck to the front."""
    R = round_neck(V, F, X); lo, h = np.array([-210.0, 1290, -235]), 5.0; n = (int(420 / h) + 1, int(330 / h) + 1, int(380 / h) + 1); ax = [lo[i] + h * np.arange(n[i]) for i in range(3)]; G = np.stack(np.meshgrid(*ax, indexing="ij"), -1).reshape(-1, 3)
    fine = np.linspace(0, 120, 480); line = np.column_stack([np.interp(fine, np.arange(121), R[:, j]) for j in range(3)]); t = fine / 120; front = 1 - smooth(np.minimum(t, 1 - t), 0, 0.33); mid = R.mean(0); out = unit((line - mid) * [1, 0, 1])
    line = line + out * (5 + 9 * (1 - front))[:, None] + [0, 1, 0] * (5 + 11 * (1 - front))[:, None]; rad = 8.5 + 8.5 * (1 - front) ** 1.5; d, i = cKDTree(line).query(G, workers=-1); roll = d - rad[i]
    e = lambda c, r: (lambda q: (np.linalg.norm(q, axis=1) - 1) * min(r))((G - np.array(c)) / np.array(r))                                              # noqa: E731
    back = V[(np.abs(V[:, 0]) < 40) & (np.abs(V[:, 1] - 1450) < 15) & (V[:, 2] < 0), 2].min(); bag = e((0, 1462, back - 14), (122, 100, 40)); k = 26.0; q = np.clip(0.5 + 0.5 * (bag - roll) / k, 0, 1); s = bag * (1 - q) + roll * q - k * q * (1 - q)
    mouth_ = e((0, 1556, back + 6), (88, 62, 38)); s = np.maximum(s, -mouth_); ang = np.arctan2(G[:, 0], 1600 - G[:, 1]); s = s + 3.2 * np.sin(ang * 9 + 1.2 * np.sin(G[:, 1] * 0.03)) * np.exp(-((G[:, 1] - 1470) / 70) ** 2) * (G[:, 2] < back + 20) + 1.6 * np.sin(d * 0.35 + t[i] * 40) * (G[:, 1] > 1500)
    from scipy.ndimage import gaussian_filter
    s = gaussian_filter(s.reshape(n).astype(np.float32), 0.9); P, T = surface(s, lo, h); o = make("hood", P, T.astype(np.int32)); m = o.modifiers.new("d", "DECIMATE"); m.ratio = min(1, 9000 / len(T)); bpy.context.view_layer.objects.active = o; bpy.ops.object.modifier_apply(modifier="d"); P, T = arrays(o); bpy.data.objects.remove(o)
    return P, T


def rod(path, r, m=7):
    path = np.asarray(path, float); d = unit(np.gradient(path, axis=0)); s = unit(np.cross(d, [0, 0.2, 1.0])); u = np.cross(s, d); k = np.linspace(0, TAU, m, endpoint=False); r = np.broadcast_to(r, len(path))[:, None, None]
    P = (path[:, None] + r * (s[:, None] * np.cos(k)[None, :, None] + u[:, None] * np.sin(k)[None, :, None])).reshape(-1, 3); return P, solid(P, len(path), m)


def laid(V, N, path, lift):
    """A path put down on the cloth in front."""
    ok = N[:, 2] > 0.2; t = cKDTree(V[ok][:, :2]); i = t.query(np.asarray(path)[:, :2], k=6)[1]; Q = np.array(path, float); Q[:, 2] = V[ok][i][..., 2].mean(1) + lift; return Q


def main():
    a = sys.argv[sys.argv.index("--") + 1:]; name = a[3]; size = int(a[4]) if len(a) > 4 else 2048; t0 = time.time(); out = dict(names=[], textures=[]); folder = a[2]; os.makedirs(folder, exist_ok=True)
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    J = np.load(a[1], allow_pickle=True)["jeans"].item()
    if name == "chinos":                                                                         # the jeans' own cut and texture layout, in another cloth
        V, T = J["v"].astype(float), J["t"]; first = (J["col"] > 0.99).all(1)[T].all(1); T = T[first]; UV = J["uv"][T].astype(float); q = np.round(V, 3); _, i, inv = np.unique(q, axis=0, return_index=True, return_inverse=True); P, F = V[i], inv.reshape(-1)[T]
        lab = np.zeros(len(F), int); E = np.sort(np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1)
        import scipy.sparse as sp
        n, comp = sp.csgraph.connected_components(sp.coo_matrix((np.ones(len(E)), (E[:, 0], E[:, 1])), (len(V),) * 2)); lab = comp[T[:, 0]]; lab, pa, pb = D.clean(lab, F); g = dict(hem=52, cuff=0, band=0)
        k = Chart(P, F, UV, normals(P, F), size); e, d = P[F[:, 1:]] - P[F[:, :1]], UV[:, 1:] - UV[:, :1]; ratio = np.sqrt(np.linalg.norm(np.cross(e[:, 0], e[:, 1]), axis=1).sum() / np.abs(np.linalg.det(d)).sum()); L = D.Seams(k.P, *D.lines(P, F, lab, pa, pb))
        c, h, r = twill(k, P, {}, (k.UV[k.t] * k.b).sum(1) * ratio, L, g); tree = BVHTree.FromPolygons(P.tolist(), F.tolist()); k.write(folder, name, np.repeat(c[:, None], 3, 1) * [1.0, 0.985, 0.95], k.tangent(h), k.of(D.occluded(P, normals(P, F), tree)), r); print("chinos %.0f s" % (time.time() - t0)); return
    g = KIT[name]; b = K.Body(a[0]); BV, BT, BN = b.V, b.T, b.N; BW = np.load(a[0].replace(".npz", "-weights.npy")).astype(float)
    # ---- drape it over the body, the jeans and anything worn under it
    k = (J["col"] > 0.99).all(1); jt = J["t"][k[J["t"]].all(1)]; q, i, inv = np.unique(np.round(J["v"], 3), axis=0, return_index=True, return_inverse=True); layers = [(J["v"][i].astype(float), inv.reshape(-1)[jt], J["w"][i].astype(float))]
    if name in LOWER: worn, layers = layers, []
    if g.get("over"): U = np.load(os.path.join(folder, g["over"] + ".npz"), allow_pickle=True); layers.append((U["shell_v"], U["shell_f"], U["shell_w"]))
    low = make("low", BV, BT); m = low.modifiers.new("d", "DECIMATE"); m.ratio = 0.22; bpy.context.view_layer.objects.active = low; bpy.ops.object.modifier_apply(modifier="d"); lv, lf = arrays(low); bpy.data.objects.remove(low)
    X, F = g["make"](b); K.GARMENTS[name] = g; W = K.weights(name, X, F, BV, BW); print(name, len(X), "vertices", len(F), "triangles", flush=True)
    hem = np.percentile(X[X[:, 1] < X[:, 1].min() + 60, 1], 5); cuff = arm(X)[0][np.abs(X[:, 0]) > 190].max() if name not in LOWER else 0; g = dict(g, hem=hem, cuff=cuff)
    keep = os.path.join(folder, name + "-drape.npy")                                            # REUSE=1: the last drape again, when only trims or cloth changed
    if os.environ.get("REUSE") and os.path.exists(keep) and len(np.load(keep)) == len(X): V = np.load(keep)
    else: V = K.settle(K.drape(name, X, F, W, [(lv, lf, BW[b.tree.query(lv)[1]])] + layers), F); np.save(keep, V)
    V = K.clear(V, F, [(BV, BT)] + [(v, f) for v, f, _ in layers], 5.0 if g["thick"] > 2 else 3.5)
    N = normals(V, F); _, avg = D.ridge(V, F, N, 1); edge = np.zeros(len(V)); edge[np.unique(rims(F))] = 1; soft = V.copy()
    for _ in range(8): soft = soft + 0.5 * (avg @ soft - soft) * (1 - edge)[:, None]
    if name == "coat":                                                                          # below the waist heavy wool hangs from the hips: the pattern itself, level at the hem, with a few soft folds that open downwards. The drape twisted it and caught the hem in itself
        t = np.where(on_sleeve(X), 1.0, smooth(X[:, 1], 930, 1130))[:, None]; V, soft, sm = X + (V - X) * t, X + (soft - X) * t, None; band = (smooth(X[:, 1], 700, 860) * (1 - smooth(X[:, 1], 1080, 1200)) * ~on_sleeve(X))[:, None]; sm = V.copy()
        for turn in range(5):                                                                    # smoothed, held clear of the waistband under it, smoothed again: no line shows through
            for _ in range(60 if turn < 4 else 25): sm = sm + 0.5 * (avg @ sm - sm) * (1 - edge)[:, None]
            if turn < 4: sm = K.clear(sm, F, [(BV, BT)] + [(v, f) for v, f, _ in layers], 17.0)
        V, soft = V + (sm - V) * band, soft + (sm - soft) * band
        fallen = ((1 - smooth(X[:, 1], hem + 60, 1010)) * ~on_sleeve(X))[:, None]; mid = V[(X[:, 1] < 900) & ~on_sleeve(X)].mean(0) * [1, 0, 1]; pull = (V - mid) * (np.array([0.89, 1, 0.92] if WOMAN else [0.87, 1, 0.91]) ** fallen - 1) * [1, 0, 1]; V, soft = V + pull, soft + pull      # its own weight draws it in: it falls nearly straight, not like a bell
        NX = normals(X, F); an = np.arctan2(X[:, 0], X[:, 2]); open_ = 1 - smooth(X[:, 1], hem, 960); front = 1 - 0.75 * np.exp(-(X[:, 0] / 70) ** 2) * (X[:, 2] > 0)
        wave = 0.5 * np.cos(6 * an + 0.7) + 0.32 * np.cos(9 * an + 2.1 + 0.5 * np.sin(an)) + 0.35 * np.cos(4 * an - 1.0); fall = NX * [1, 0, 1] * (13.0 * wave * open_ * front * ~on_sleeve(X))[:, None]; V, soft = V + fall, soft + fall
    elif hem < 750 and name not in ("shorts", "bunker"):                                                                              # a long hem: heavy cloth falls in a few broad folds, and its edge runs level all the way round
        broad = soft.copy(); calm = 0.8 * (1 - smooth(X[:, 1], 1150, 1400)) * ~on_sleeve(X)
        for _ in range(70): broad = broad + 0.5 * (avg @ broad - broad) * (1 - edge)[:, None]
        soft = V = V + (broad - V) * calm[:, None]; r = np.unique(rims(F)); r = r[(X[r, 1] < hem + 45) & ~on_sleeve(X[r])]; mid = V[r].mean(0); an = np.arctan2(V[r, 0] - mid[0], V[r, 2] - mid[2])
        H = lambda t: np.column_stack([np.ones(len(t))] + [f(n * t) for n in range(1, 5) for f in (np.cos, np.sin)]); line = H(an) @ np.linalg.lstsq(H(an), V[r], rcond=None)[0]; line[:, 1] = mid[1] + 0.25 * (line[:, 1] - mid[1])      # noqa: E731
        step = line - V[r]; d, i = cKDTree(V[r]).query(V, k=10); w = 1 / (d + 4.0) ** 2; w /= w.sum(1, keepdims=True); move = (step[i] * w[..., None]).sum(1) * (1 - smooth(d[:, 0], 0, 190))[:, None]; soft = V = V + move * ~on_sleeve(X)[:, None]; print("hem levelled: moved %.1f mm at most" % np.linalg.norm(step, axis=1).max())
    V = V + (soft - V) * dict(fleece=0.85, wool=0.85).get(g["cloth"], 0.45); V = K.clear(V, F, [(BV, BT)] + [(v, f) for v, f, _ in layers], 4.0 if g["thick"] > 2 else 3.0)
    if name == "coat": room = K.clear(V, F, [layers[0][:2]], 20.0); V = V + (room - V) * (1 - smooth(X[:, 1], 700, 900))[:, None]      # room for a thigh coming forward
    # below the waist it goes with the trousers under it, so no thigh comes through when they walk
    jv, _, jw = (worn if name in LOWER else layers)[0]; d, i = cKDTree(jv).query(V, k=60); w = np.exp(-((d - d[:, :1]) / (45.0 if g["hem"] < 750 else 28.0)) ** 2); w /= w.sum(1, keepdims=True); low = ((1 - smooth(X[:, 1], 940, 1060)) * ~on_sleeve(X))[:, None]; W = W + ((jw[i] * w[..., None]).sum(1) - W) * low
    if hem < 750 and name not in ("shorts", "bunker"):                                                          # a long hem is one piece across both legs: it passes from one to the other between them, and goes all the way with each thigh or that would come through
        n_ = [BONES.index(q) for q in ("Pelvis", "ThighL", "ThighR")]; own = np.zeros_like(W); hips = smooth(X[:, 1], 830, 1010); wide = 118 if name == "coat" else 72; left = smooth(V[:, 0], -wide, wide); own[:, n_[0]] = hips; own[:, n_[1]] = (1 - hips) * left; own[:, n_[2]] = (1 - hips) * (1 - left)
        share = ((1 - smooth(X[:, 1], 940, 1060)) * ~on_sleeve(X))[:, None]; W = W * (1 - share) + own * share
    if g["trim"] is None and not g.get("over") and name not in LOWER: C = {"tee_v": V, "tee_f": F, "tee_cut": X, "tee_w": W}; D.collar(C, BV, BN, BW, "tee", 3.0 if WOMAN else 1.8, 26); V, W = C["tee_v"], C["tee_w"]
    if not g.get("over") and name not in LOWER: V = D.armpits(V, F, X, W)
    V = people.evened(V, V, F)
    if name == "bunker":                                                                       # heavy trousers stand straight over the boot, they don't crumple
        t = 0.88 * (1 - smooth(X[:, 1], 430, 780))[:, None]; t = np.maximum(t, (1 - smooth(X[:, 1], 110, 220))[:, None]); off = np.zeros_like(V)
        for s in (1, -1): q = (X[:, 0] * s > 0); z = q & (X[:, 1] > 300) & (X[:, 1] < 380); off[q] = (V - X)[z].mean(0) * [1, 0, 1]
        V = V * (1 - t) + (X + off) * t
    if name == "turnout":                                                                      # a stiff lined skirt: it hangs in broad folds only
        q = X[:, 1] < 1010; q = np.nonzero(q & (np.abs(X[:, 0]) < 300))[0]; hang = (V - X)[q]; i = cKDTree(X[q]).query(X[q], k=24)[1]
        for _ in range(60): hang = hang[i].mean(1)
        V = V.copy(); V[q] += (X[q] + hang - V[q]) * (1 - smooth(X[q, 1], 890, 1000))[:, None]
    if name == "blazer":                                                                       # its free edges run clean
        r = rims(F); u_, inv = np.unique(r, return_inverse=True); inv = inv.reshape(-1, 2); P = V[u_].copy(); nb = np.maximum(np.bincount(inv.reshape(-1), minlength=len(u_)), 1)[:, None]
        for q in range(50):
            m_ = np.zeros_like(P); np.add.at(m_, inv[:, 0], P[inv[:, 1]]); np.add.at(m_, inv[:, 1], P[inv[:, 0]]); P = P + (0.5 if q % 2 == 0 else -0.505) * (m_ / nb - P) if q > 9 else P + 0.5 * (m_ / nb - P)
        step = P - V[u_]; d, i = cKDTree(V[u_]).query(V, k=5); w = 1 / (d + 0.5) ** 2; w /= w.sum(1, keepdims=True); V = V + (step[i] * w[..., None]).sum(1) * (1 - smooth(d[:, 0], 0, 26))[:, None]
    if WOMAN and name in ("jacket", "blazer", "dress"):                                                 # stiff cloth spans the chest like a tent from its highest points instead of following it
        from scipy.sparse import coo_matrix, diags
        from scipy.spatial import ConvexHull
        on_ = (smooth(X[:, 1], 1040, 1110) * (1 - smooth(X[:, 1], 1400, 1470)) * (1 - smooth(np.abs(X[:, 0]), 120, 172)) * smooth(X[:, 2], 0, 30))[:, None]; q = np.unique(F); p = V[q][(X[q, 2] > 20) & (X[q, 1] > 1020) & (X[q, 1] < 1490) & (np.abs(X[q, 0]) < 165)]; E_ = ConvexHull(p).equations; E_ = E_[E_[:, 2] > 1e-3]
        top = np.array([(-(E_[:, 0] * v[0] + E_[:, 1] * v[1] + E_[:, 3]) / E_[:, 2]).min() if w_ > 0 else v[2] for v, w_ in zip(V, on_[:, 0])]); S_ = V.copy(); S_[:, 2] += np.clip(top - V[:, 2], 0, 60) * (0.60 if name == "dress" else 0.80) * on_[:, 0]
        e_ = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); e_ = np.vstack([e_, e_[:, ::-1]]); A_ = coo_matrix((np.ones(len(e_)), e_.T), (len(V),) * 2).tocsr(); A_.data[:] = 1; A_ = diags(1 / np.maximum(np.asarray(A_.sum(1)).ravel(), 1)) @ A_
        for _ in range(60): S_ = S_ + 0.5 * on_ * (A_ @ S_ - S_)
        V = K.clear(S_, F, [(BV, BT)], 5.0)
    if not g.get("over") and name not in LOWER:                                                # a neckband under tension spans the hollows beside the neck in one oval, it doesn't dip into them
        r = np.unique(rims(F)); r = r[(X[r, 1] > 1400) & (np.abs(X[r, 0]) < 135)]; mid = V[r].mean(0); an = np.arctan2(V[r, 0] - mid[0], V[r, 2] - mid[2]); H = lambda a: np.column_stack([np.ones(len(a)), np.cos(a), np.sin(a), np.cos(2 * a), np.sin(2 * a)])      # noqa: E731
        step = H(an) @ np.linalg.lstsq(H(an), V[r], rcond=None)[0] - V[r]; d, i = cKDTree(V[r]).query(V, k=8); w = 1 / (d + 2.0) ** 2; w /= w.sum(1, keepdims=True); V = V + (step[i] * w[..., None]).sum(1) * (1 - smooth(d[:, 0], 4, 62))[:, None]; print("neck oval: moved %.1f mm at most" % np.linalg.norm(step, axis=1).max())
    V = K.clear(V, F, [(BV, BT)], 2.2)                              # neck, cuffs and hem to a clean curve before the seams are laid along them
    W = W / W.sum(1, keepdims=True); N = normals(V, F)
    # ---- pattern pieces, cloth
    c = X[F].mean(1); l, f, o = arm(c); side = (c[:, 0] > 0).astype(int); slv = on_sleeve(c); up = np.tile([0, 1.0, 0], (len(X), 1)); sv = on_sleeve(X); up[sv] = -B.U; up[sv, 0] *= np.sign(X[sv, 0])
    lab = np.where(slv, 4 + 2 * side + (f > -4), np.where(c[:, 2] > -20, 1 + 2 * side * bool(g.get("over")), 2)); lab = (c[:, 2] > -10) + 2 * side * (name in ("shorts", "bunker")) + 1 if name in LOWER else lab; lab, pa, pb = D.clean(lab, F); UV = unwrap(X, F, lab, up); e, d = X[F[:, 1:]] - X[F[:, :1]], UV[:, 1:] - UV[:, :1]; ratio = np.sqrt(np.linalg.norm(np.cross(e[:, 0], e[:, 1]), axis=1).sum() / np.abs(np.linalg.det(d)).sum())
    info = dict(ridge=np.clip(D.ridge(V, F, N, 14)[0] / 3.0, -1, 1)); k = Chart(V, F, UV, N, size); uvmm = (k.UV[k.t] * k.b).sum(1) * ratio; L = D.Seams(k.of(X), *D.lines(X, F, lab, pa, pb)); trims = []
    if g["trim"] == "collar": P, T = collar(V, F, X, BV, BN, g["cloth"] == "pique", 1.55 if name == "coat" else 1.0, g["cloth"] in ("serge", "broadcloth")); trims.append(("collar", P, T, 1.0, 0.95))
    if g["trim"] == "stand": P, T = standup(V, F, X, BV, BN, g["high"]); trims.append(("collar", P, T, 1.0, 0.95))
    if g["trim"] == "hood":
        P, T = hood(V, F, X); trims.append(("hood", P, T, 1.0, 0.95))
        for s in (1, -1): y = np.linspace(1482, 1330 + 22 * s, 26); path = laid(V, N, np.column_stack([s * (30 + 5 * np.sin((1482 - y) / 40.0) + 3 * s), y, y * 0]), 3.2); P, T = rod(path, np.where(np.arange(26) > 23, 3.0, 2.3)); trims.append(("string" + "LR"[s < 0], P, T, 0, 0))
    if g["trim"] == "collar":
        big = 2.1 if name == "coat" else 1.0
        for j, y in enumerate(np.arange(1398, hem + 260, -118) if name == "coat" else np.arange(1440 if g["cloth"] == "pique" else 1452, 1340 if g["cloth"] == "pique" else hem + 60, -44 if g["cloth"] == "pique" else -82)):
            q = laid(V, N, [(0, y + s, 0) for s in (-2, 0, 2)], (2.9 if WOMAN else 1.4) + (1.2 if name == "coat" else 0))[1]; k_ = np.linspace(0, TAU, 14, endpoint=False); P = np.vstack([q + np.column_stack([big * r * np.cos(k_), big * r * np.sin(k_), np.full(14, 1.3 * z if big > 1 else z)]) for r, z in ((5.3, -0.8), (5.5, 0.9), (4.6, 1.5), (3.6, 1.0))]); trims.append(("button%d" % j, P, solid(P, 4, 14), 0, 0))
    occ = [(BV, BT), (V, F)] + [(v, f) for v, f, _ in layers] + [(P, T) for n_, P, T, _, _ in trims if n_ in ("hood", "collar")]; at = np.cumsum([0] + [len(v) for v, _ in occ]); tree = BVHTree.FromPolygons(np.vstack([v for v, _ in occ]).tolist(), np.vstack([f + m for (_, f), m in zip(occ, at)]).tolist()); ao = k.of(D.occluded(V, N, tree)); print("shaded %.0f s" % (time.time() - t0), flush=True)
    for tex, fn in [(name, globals()[g["cloth"]])] + ([("flannel", flannel), ("plaidb", plaidb), ("plaidg", plaidg)] if name == "shirt" else []):
        col, h, r = fn(k, X, info, uvmm, L, g); col = np.repeat(col[:, None], 3, 1) if col.ndim == 1 else col; k.write(folder, tex, col, k.tangent(h), ao, r); out["textures"].append(tex)
    l, _, _ = arm(X); sv = on_sleeve(X); loose = np.where(sv, 0.30 * smooth(l, 120, 200) * (cuff < 300), 0.30 * smooth(hem + 150 - X[:, 1], 0, 150) * (g["band"] == 0)); loose = D.swing(X, sv) if g.get("over") else loose
    V2, F2, UV2, src = D.lining(V, F, UV, g["thick"], 330 if g.get("over") else 40); cc = np.ones((len(V2), 3)); cc[len(V):] = 0.85; out[name] = D.put(V2, normals(V2, F2), UV2, W[src], F2, cc, loose[src], name); out["names"].append(name)
    # trims are cut from the same cloth: laid flat onto a plain patch of its texture
    spot = np.where((np.abs(X[:, 0]) < 60) & (X[:, 2] < -20) & (np.abs(X[:, 1] - 1200) < 60))[0] if name not in LOWER else np.arange(1); uv_of = np.zeros((len(X), 2)); uv_of[F.reshape(-1)] = UV.reshape(-1, 2); mid = uv_of[spot].mean(0); wt = cKDTree(V)
    for n_, P, T, share, dim in trims:
        d, i = wt.query(P, k=8); w = 1 / (d + 6); w /= w.sum(1, keepdims=True); PW = (W[i] * w[..., None]).sum(1)
        if n_[:6] == "button": PW = np.tile(PW.mean(0), (len(P), 1))
        N_ = normals(P, T); ax = np.abs(N_[T].mean(1)); flat = np.stack([np.where((ax[:, 2] >= ax[:, 0])[:, None], P[T][..., 0], P[T][..., 2]), P[T][..., 1]], -1); flat = mid + (flat - [0, 1450]) / ratio * 0.6; col = 0.55 + 0.45 * D.occluded(P, N_, tree)[:, None] if share else 1.0
        out[n_] = D.put(P, N_, flat if share else np.zeros((len(T), 3, 2)), PW, T, np.broadcast_to(np.asarray(col) * [1, 1, 1], (len(P), 3)), np.zeros(len(P)), name if share else ""); out["names"].append(n_)
    # ---- what it hides: skin, and the trousers' top
    ct, rt = cKDTree(V), cKDTree(V[np.unique(rims(F))])

    def under(P, N_, margin): d, i = ct.query(P); off = V[i] - P; s = np.linalg.norm(off - N_ * (off * N_).sum(1)[:, None], axis=1); return (d < 70) & (s < 16) & ((off * N_).sum(1) > -4) & (rt.query(P)[0] > margin)
    hid = under(BV, BN, 10 if name == "skirt" else 34); hid &= (BV[:, 1] > hem + 8) & (np.abs(BV[:, 0]) < 260) if name in LOWER else BV[:, 1] < np.where((np.abs(BV[:, 0]) < 95) & (BV[:, 2] > -30), 1375 if WOMAN else 1420, 1495 if WOMAN else 1520); out["hidden_v"] = hid; out["jeans_hidden_v"] = J["v"][:, 1] > hem + 55 if not g.get("over") else np.zeros(len(J["v"]), bool)
    out["shell_v"], out["shell_f"], out["shell_w"] = V, F, W; out["cut_x"], out["cut_f"], out["cut_uv"] = X, F, UV; np.savez(os.path.join(folder, name + ".npz"), **out); print("%s done, %d triangles, %.0f s" % (name, sum(len(out[q]["t"]) for q in out["names"]), time.time() - t0))


import duty                                                                     # noqa: E402      uniforms
duty.join(globals())


if __name__ == "__main__": main()
