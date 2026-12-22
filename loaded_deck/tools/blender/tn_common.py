"""Surfaces and small makers shared by the Tokyo kit's rooms."""
import math

import numpy as np

from fk_geo import ISLE, PI, Part, R, S, T, flat, rad
from fk_surface import SURF, X, metal, paint, smudge, surf, wood

HINOKI, SUGI, PLY = ("#dcb884", "#b78a52"), ("#a8764a", "#6d4424"), ("#c79a5c", "#9a6c36")
for _k, _w, _g in (("hinoki", HINOKI, (0.38, 0.56)), ("sugi", SUGI, (0.42, 0.62)), ("keyaki", ("#a8632c", "#5f2f10"), (0.12, 0.26)), ("ebony", ("#2a1a12", "#0e0705"), (0.12, 0.24))):
    for _ax, _f in {"x": lambda n: (n.x, n.y, n.z), "y": lambda n: (n.y, n.x, n.z), "z": lambda n: (n.z, n.x, n.y), "u": lambda n: (n.u, n.v, n.v * 0.3)}.items():
        SURF[f"{_k}_{_ax}"] = lambda n, f=_f, w=_w, g=_g: wood(n, *f(n), *w, gloss=g)


def printed(name, rough=(0.4, 0.6), foil_col="#d9a950", grime=0.25, h=0.00003, m=0.0, bump=None):
    """Registers sheet_<name>: a surface that shows a printed sheet through its own texture coordinates."""
    def fn(n):
        c, cover, foil = n.art(name, n.u, n.v)
        g = metal(n, foil_col, (0.18, 0.32), tarnish="#7a5120", tar=0.25)
        age = n.ss(n.noise(n.vec(n.u * 24, n.v * 24, 1), 1.0, 5, 0.65), 0.45, 0.8)
        c = n.mix(c, n.shade(c, 0.70), age * grime)
        c = n.mix(n.mix(c, g["c"], foil), "#3a2c1c", n.cavity(0.006) * 0.35)
        d = dict(c=c, r=n.lerp(smudge(n, *rough), g["r"], foil), m=n.max(foil, m) if m else foil, h=cover * h, bevel=0.0006)
        if bump:
            d["h"] = d["h"] + bump(n)
        return d
    SURF["sheet_" + name] = fn


def lit_sheet(name):
    """The same for back-lit glass and cloth: the game makes its colour glow."""
    SURF["sheet_" + name] = lambda n: dict(c=n.art(name, n.u, n.v)[0], r=smudge(n, 0.1, 0.2))


def decal(name, x0, y0, x1, y1, w=None, h=None, dens=1.0, nu=1, nv=1, fn=None):
    """A printed patch facing +Z, centred on the origin: shows (x0, y0)-(x1, y1) of sheet `name`.
    fn(x, y) -> (x, y, z) bends it."""
    w, h = w or x1 - x0, h or y1 - y0
    fn = fn or (lambda x, y: (x, y, 0.0))
    v, f, uv = [], [], []
    for i in range(nu + 1):
        for j in range(nv + 1):
            v.append(fn(w * (i / nu - 0.5), h * (j / nv - 0.5)))
    at = lambda i, j: (x0 + (x1 - x0) * i / nu, y0 + (y1 - y0) * j / nv)
    for i in range(nu):
        for j in range(nv):
            f.append((i * (nv + 1) + j, (i + 1) * (nv + 1) + j, (i + 1) * (nv + 1) + j + 1, i * (nv + 1) + j + 1))
            uv.append((at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)))
    return Part(v, f, uv, "sheet_" + name, dens)


def round_decal(name, r, x=0.0, y=0.0, dens=1.0, segs=48, scale=1.0):
    """A printed disc facing +Z; (x, y) is its middle on the sheet, scale the sheet's size over its own."""
    v = [(0.0, 0.0, 0.0)] + [(r * math.cos(2 * PI * k / segs), r * math.sin(2 * PI * k / segs), 0.0) for k in range(segs)]
    f = [(0, k + 1, (k + 1) % segs + 1) for k in range(segs)]
    return Part(v, f, [[(x + v[i][0] * scale, y + v[i][1] * scale) for i in q] for q in f], "sheet_" + name, dens)


def behind(p, d=0.0015):
    """The back of a cloth: the same picture seen from the other side."""
    q = p.copy()
    n = np.zeros_like(p.v)
    for f in p.f:
        k = np.cross(p.v[f[1]] - p.v[f[0]], p.v[f[2]] - p.v[f[0]])
        for i in f:
            n[i] += k
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    q.v = p.v - n * d
    q.f, q.uv, q.flip, q.is_dup = [f[::-1] for f in p.f], [u[::-1] for u in p.uv], not p.flip, True
    return q


def around_y(r):
    """Bends a decal round a turned thing of radius r, facing +Z."""
    return lambda x, y: (r * math.sin(x / r), y, r * math.cos(x / r))


def vtext(a, s, x, top, h, color, f="brush", gap=1.18, **kw):
    """Japanese written downward; h is the height of one character, top the top of the first."""
    for i, c in enumerate(s):
        a.text(c, x, top - h * (0.5 + gap * i), h * 0.80, color, f, **kw)


def jtext(a, s, x, y, h, color, f="jpfat", gap=1.06, **kw):
    """Japanese written across, centred on x."""
    for i, c in enumerate(s):
        a.text(c, x + (i - (len(s) - 1) / 2) * h * gap, y, h * 0.80, color, f, **kw)


def pp(n, a, period):
    """Distance to the nearest multiple of `period`."""
    return n.m("PINGPONG", a, period / 2)


def tile(n, size, col, grout="#8f8a7d", gap=0.0018, vary=0.12, gloss=(0.06, 0.2), alt=None, share=0.0):
    """Glazed tiles: square, a little uneven, dirt in the joints. size may be (x, y, z)."""
    sx, sy, sz = size if isinstance(size, tuple) else (size,) * 3
    j = X(n, n._value(0.0))
    for a, na, s in ((n.x, n.nx, sx), (n.y, n.ny, sy), (n.z, n.nz, sz)):
        j = n.max(j, n.ss(pp(n, a, s), gap * 0.75, gap * 0.4) * n.ss(n.abs(na), 0.8, 0.5))
    cell = n.vec(n.m("FLOOR", n.x / sx) * 7.31 + 0.5, n.m("FLOOR", n.y / sy) * 5.17 + 0.5, n.m("FLOOR", n.z / sz) * 9.73 + 0.5)
    k = n.noise(cell, 1.37, 0)
    c = n.shade(col, n.ss(k, 0.3, 0.7, 1.0 - vary, 1.0 + vary))
    if alt:
        c = n.mix(c, alt, n.ss(n.noise(cell, 2.11, 0), 0.62 - share * 0.4, 0.63 - share * 0.4))
    dirt = n.ss(n.noise(n.P, 5.0, 5, 0.6), 0.4, 0.7)
    c = n.mix(c, n.mix(grout, "#4b4437", dirt), j)
    c = n.mix(c, "#5d5543", n.cavity(0.02) * 0.35)
    r = n.lerp(smudge(n, *gloss), 0.85, j)
    return dict(c=c, r=r, h=j * -0.0009 + (k - 0.5) * 0.0001 + n.noise(n.P, 30, 2) * 0.00012, bevel=0.0012)


def velvet(n, col, sheen):
    """Pile cloth: bright where it turns away or was brushed, near black in the folds."""
    nap = n.noise(n.vec(n.x * 14, n.y * 5, n.z * 14), 1.0, 4, 0.6)
    fib = n.noise(n.P, 1700.0, 2, 0.7)
    c = n.mix(col, sheen, n.ss(nap, 0.42, 0.72) * 0.45)
    c = n.shade(c, n.ss(fib, 0.3, 0.7, 0.80, 1.18))
    c = n.mix(c, n.shade(col, 0.16), n.cavity(0.05) * 0.8)
    return dict(c=c, r=n.ss(fib, 0.3, 0.7, 0.72, 0.9), h=fib * 0.00015, bevel=0.002)


SURF["velvet_red"] = lambda n: velvet(n, "#7d0a14", "#c42a34")
SURF["velvet_dark"] = lambda n: velvet(n, "#4a0610", "#8d1a28")
SURF["gold_braid"] = lambda n: dict(c=n.mix("#c9953a", "#6b4310", n.cavity(0.006)), r=0.42, m=0.75, h=n.sin(n.u * 5200.0 + n.v * 3800.0) * 0.00012, bevel=0.0006)
SURF["mirror"] = lambda n: dict(c="#eef1f1", r=0.03, m=1.0, bevel=0.0)
SURF["bulb"] = lambda n: dict(c=n.mix("#ffe2ad", "#ffc070", n.ss(n.noise(n.P, 30, 2), 0.3, 0.7)), r=0.3)
SURF["marble"] = lambda n: dict(c=n.mix("#e9e4da", "#8e877c", n.ss(n.abs(n.noise(n.P, 6.0, 6, 0.62, 1.3) - 0.5), 0.045, 0.0) * 0.8), r=smudge(n, 0.05, 0.16), bevel=0.0015)
SURF["cotton"] = lambda n: dict(c=n.mix(n.shade("#e9e3d2", n.ss(n.noise(n.P, 5, 5, 0.6), 0.3, 0.7, 0.86, 1.03)), "#9a8a68", n.ss(n.noise(n.P, 3.1, 6, 0.7), 0.66, 0.85) * 0.5), r=0.93,
                                h=(n.sin(n.x * 5200) + n.sin(n.z * 5200)) * 0.00003 + n.noise(n.P, 26, 4, 0.6) * 0.0012, bevel=0.001)


@surf("tatami")
def _(n):
    """Rush matting: stalks across the mat, a groove at every warp."""
    stalk = n.noise(n.vec(n.x * 520, n.z * 6, n.y * 40), 1.0, 2, 0.6)
    warp = n.ss(pp(n, n.z, 0.0155), 0.0, 0.0022)
    alt = n.sin(n.x * 1450.0) * n.sin(n.z * (PI / 0.0155))
    c = n.mix("#b59a55", "#8a7136", n.ss(stalk, 0.32, 0.7))
    c = n.mix(c, "#6d5526", n.ss(n.noise(n.P, 2.6, 5, 0.6), 0.48, 0.8) * 0.5)
    c = n.shade(c, warp * 0.35 + 0.65)
    return dict(c=c, r=n.ss(stalk, 0.3, 0.7, 0.5, 0.72), h=warp * 0.0007 + alt * 0.00025 + stalk * 0.0003, bevel=0.002)


@surf("rattan")
def _(n):
    """Split cane, wrapped: lashings cross the coil, polished by hands."""
    lash = n.ss(n.abs(n.sin(n.u * 640.0)), 0.05, 0.4)
    k = n.noise(n.P, 60, 4, 0.6)
    c = n.mix("#c98f45", "#7c4a1a", n.ss(k, 0.35, 0.72))
    c = n.mix("#3a200c", c, lash * 0.7 + 0.3)
    c = n.mix(c, "#2a1608", n.cavity(0.006) * 0.8)
    return dict(c=c, r=smudge(n, 0.2, 0.42), h=lash * 0.0005, bevel=0.0006)


@surf("ash")
def _(n):
    return dict(c=n.mix("#b9b3a6", "#7d766a", n.ss(n.noise(n.P, 70, 5, 0.7), 0.35, 0.7)), r=0.96, h=n.noise(n.P, 60, 5, 0.65) * 0.005, bevel=0.001)


@surf("cast_iron")
def _(n):
    return dict(c=n.mix("#1d1b1a", "#5a3420", n.ss(n.noise(n.P, 26, 5, 0.7), 0.58, 0.8) * 0.6), r=smudge(n, 0.45, 0.68), m=0.55, h=n.noise(n.P, 420, 3, 0.6) * 0.0002, bevel=0.0012)


def vinyl(n, col):
    """Pressed vinyl seat cloth, cracked where people sit."""
    g = n.vor(n.P, 900.0, "DISTANCE_TO_EDGE")
    crack = n.ss(n.abs(n.noise(n.P, 26, 4, 0.6, 1.0) - 0.5), 0.010, 0.0) * n.ss(n.noise(n.P, 7, 2), 0.5, 0.65)
    c = n.shade(col, n.ss(n.noise(n.P, 12, 4), 0.3, 0.7, 0.88, 1.08))
    c = n.mix(n.mix(c, "#d8c8a8", crack * 0.55), n.shade(col, 0.2), n.cavity(0.01) * 0.7)
    return dict(c=c, r=smudge(n, 0.22, 0.38), h=n.ss(g, 0, 0.14) * 0.00004 - crack * 0.0002, bevel=0.001)


SURF["vinyl_red"] = lambda n: vinyl(n, "#a01218")
SURF["vinyl_brown"] = lambda n: vinyl(n, "#4a2415")
SURF["enamel_white"] = lambda n: paint(n, "#e9e6da", (0.10, 0.22), "#1a1a22", 0.1, 0.45)
SURF["enamel_green"] = lambda n: paint(n, "#1f4a36", (0.12, 0.26), "#1a1a22", 0.1, 0.45)
SURF["paint_pink"] = lambda n: paint(n, "#d9728a", (0.14, 0.28), chips=0.35)
SURF["porcelain_blue"] = lambda n: dict(c=n.mix("#e6ebe8", "#1f3f86", n.ss(n.noise(n.vec(n.x * 16, n.y * 26, n.z * 16), 1.0, 4, 0.6, 2.0), 0.52, 0.56) * n.ss(n.abs(n.y - 0.15), 0.085, 0.075)), r=smudge(n, 0.05, 0.15), bevel=0.001)
SURF["rope"] = lambda n: dict(c=n.mix("#b59a63", "#6d5730", n.ss(n.sin(n.u * 900 + n.v * 700), -0.4, 0.8)), r=0.9, h=n.sin(n.u * 900 + n.v * 700) * 0.0004)
SURF["paper"] = lambda n: dict(c=n.mix("#eadfc4", "#c7b48a", n.ss(n.noise(n.P, 12, 5, 0.6), 0.45, 0.8)), r=0.9, h=n.noise(n.P, 500, 3) * 0.00004)
