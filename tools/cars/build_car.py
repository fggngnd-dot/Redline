"""Builds one of Redline's cars in Blender and writes its car pack.

    python tools/cars/build_car.py tools/cars/designs/toyoyo-calmly.json
        [--out assets/cars] [--samples 48] [--preview out.png]

Runs in headless Blender (the `bpy` module from PyPI: pip install bpy, or
Blender's own Python). The game never needs Blender: the packs it writes are
committed under assets/cars/<slug>/<slug>.carpack and read by
game/src/CarModels.cpp (loadCarPack). A model without a pack keeps the body the
game lofts itself.

What goes in:
  tools/cars/designs/<slug>.json   the game's own measurements for the model
                                   (RedlineSandbox --export-car-designs DIR):
                                   the body's outline from tail to nose, axles,
                                   shut lines, seats. The modelled body follows
                                   them, so crashes, doors and drivers line up.
  tools/cars/styles/<slug>.json    the model's look: lamps, grille, character
                                   lines, trim (anything left out: the class's
                                   default, see STYLE_DEFAULTS).

What comes out (car frame: +Z forward, +X the car's left, y = 0 the ground):
  body   ~100k triangles: the shell with real panel gaps (grooves cut along the
         shut lines), recessed glass seals, modelled lamps (housing, projectors,
         LED strips, bezels), grille, plates, badges, mirrors, handles, wipers,
         and the cabin (seats, dash, gauges, wheel, console, door cards).
         Ambient occlusion is baked into the vertex colours by Cycles.
  glass  the windows, set into their seals (drawn see-through, both faces).
  mid    a lighter copy for 14-32 m (coarser shell, simple cabin).
  far    ~3k triangles past 32 m, the glass opaque (it casts every far car's shadow too).

Every body is drawn from original measurements: no real car is copied.
"""

import argparse
import json
import math
import os
import struct
import sys
import zlib

import numpy as np

try:
    import bpy
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
except ImportError:  # pragma: no cover
    sys.exit("build_car.py needs Blender's Python (pip install bpy)")

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)  # check_pack.py beside this file

# Material ids (engine/include/redline/Mesh.h)
PLAIN, PAINT, METAL, CARGLASS, LAMP = 0, 11, 12, 13, 14

# Colours (sRGB, as the game's vertices carry them)
WHITE = (1.0, 1.0, 1.0)
BLACK_TRIM = (0.025, 0.025, 0.028)
SEAL = (0.018, 0.018, 0.02)
UNDER = (0.035, 0.035, 0.035)
CLADDING = (0.045, 0.045, 0.048)
GAP = (0.012, 0.012, 0.013)
CHROME = (0.85, 0.86, 0.88)
GRILLE_DARK = (0.05, 0.05, 0.055)
HOUSING = (0.03, 0.03, 0.033)
PLATE = (0.86, 0.86, 0.82)
PLATE_BAND = (0.10, 0.20, 0.45)
TYRE_WELL = (0.02, 0.02, 0.022)


def look(mat, col, uvx=0.0, uvy=0.0):
    return (mat, tuple(col), (uvx, uvy))


L_PAINT = look(PAINT, WHITE)
L_TRIM = look(PLAIN, BLACK_TRIM)
L_SEAL = look(PLAIN, SEAL)
L_UNDER = look(PLAIN, UNDER)
L_CLAD = look(PLAIN, CLADDING)
L_GAP = look(PLAIN, GAP)
L_CHROME = look(METAL, CHROME, 0.06)
L_GLASS = look(CARGLASS, (0.02, 0.02, 0.02))
L_HOUSING = look(PLAIN, HOUSING)


# ---------------------------------------------------------------------------
# Styles

STYLE_DEFAULTS = {
    # Character lines: where the side's crease runs (0 = rocker, 1 = window line),
    # how sharp it is (0 soft .. 1 knife), how far the body bulges below it.
    "charLine": 0.62,
    "sideTuck": 0.0,           # supercars: how far the side tucks in under the crease (fraction of half width)
    "scallop": {"depth": 0.0, "front": 0.0, "back": 0.0},  # metres pulled into the doors ahead of the side intakes
    "fenderPeak": 0.0,
    "carbonSill": False,       # a dark sill blade along the bottom of the side between the arches         # metres the bonnet and engine cover sit below the fender tops
    "charSharp": 0.65,
    "rockerSharp": 0.5,
    "hoodSeam": 0.16,          # where the hood meets the fenders, across the top (0 = edge, 1 = middle)
    # Headlights, seen from the front: centre (fraction of half width, metres below the belt),
    # half sizes (fraction of half width, metres), squareness, how the outer end sweeps up (m).
    "head": {"x": 0.72, "y": 0.085, "rx": 0.21, "ry": 0.045, "p": 4.0, "sweep": 0.02, "taper": 0.35,
             "projectors": 2, "drl": "brow"},
    # Tail lights, seen from behind.
    "tail": {"x": 0.74, "y": 0.09, "rx": 0.2, "ry": 0.05, "p": 5.0, "sweep": 0.0, "taper": 0.15,
             "bar": False},
    # Grille: shape (fraction of half width, metres) and pattern: slats, mesh, honeycomb, bars, closed.
    "grille": {"rx": 0.36, "top": 0.06, "bottom": 0.2, "p": 4.0, "pattern": "mesh", "chromeSurround": False},
    "intake": {"rx": 0.62, "y": 0.09, "ry": 0.045, "p": 6.0},
    "fogs": True,
    "plateFront": True,
    "badge": "",
    "interior": "dark",        # dark, grey, tan, red
    "sunroof": False,
    "spoiler": False,
    "hoodScoop": False,
    "roofRails": False,
    "intercooler": False,      # a turbo's intercooler, seen through the lower intake
}

CLASS_STYLES = {
    "sedan": {},
    "hatchback": {"charLine": 0.58, "tail": {"x": 0.78, "y": 0.11, "rx": 0.16, "ry": 0.075, "p": 3.0, "sweep": 0.05,
                                            "taper": 0.3, "bar": False}},
    "muscle": {"charLine": 0.55, "charSharp": 0.85, "head": {"x": 0.7, "y": 0.07, "rx": 0.2, "ry": 0.035, "p": 6.0,
                                                             "sweep": 0.0, "taper": 0.0, "projectors": 2, "drl": "ring"},
               "tail": {"x": 0.0, "y": 0.08, "rx": 0.94, "ry": 0.045, "p": 8.0, "sweep": 0.0, "taper": 0.0, "bar": True},
               "grille": {"rx": 0.9, "top": 0.035, "bottom": 0.13, "p": 8.0, "pattern": "honeycomb",
                          "chromeSurround": False},
               "hoodScoop": True, "spoiler": True, "plateFront": False},
    "suv": {"charLine": 0.6, "head": {"x": 0.7, "y": 0.1, "rx": 0.22, "ry": 0.05, "p": 4.0, "sweep": 0.015,
                                      "taper": 0.3, "projectors": 3, "drl": "brow"},
            "tail": {"x": 0.86, "y": 0.18, "rx": 0.1, "ry": 0.16, "p": 4.0, "sweep": 0.0, "taper": 0.1, "bar": False},
            "grille": {"rx": 0.42, "top": 0.05, "bottom": 0.26, "p": 5.0, "pattern": "bars", "chromeSurround": True},
            "roofRails": True},
    "pickup": {"charLine": 0.6, "charSharp": 0.8,
               "head": {"x": 0.72, "y": 0.09, "rx": 0.2, "ry": 0.065, "p": 6.0, "sweep": 0.0, "taper": 0.1,
                        "projectors": 2, "drl": "c"},
               "tail": {"x": 0.94, "y": 0.2, "rx": 0.05, "ry": 0.17, "p": 6.0, "sweep": 0.0, "taper": 0.0, "bar": False},
               "grille": {"rx": 0.55, "top": 0.03, "bottom": 0.34, "p": 8.0, "pattern": "bars", "chromeSurround": True}},
    "coupe": {"charLine": 0.5, "charSharp": 0.4,
              "head": {"x": 0.66, "y": 0.06, "rx": 0.25, "ry": 0.05, "p": 2.2, "sweep": 0.04, "taper": 0.45,
                       "projectors": 1, "drl": "ring"},
              "tail": {"x": 0.0, "y": 0.06, "rx": 0.92, "ry": 0.03, "p": 10.0, "sweep": 0.0, "taper": 0.0, "bar": True},
              "grille": {"rx": 0.55, "top": 0.16, "bottom": 0.26, "p": 6.0, "pattern": "closed", "chromeSurround": False},
              "fogs": False, "spoiler": True},
}


def merged(base, over):
    out = dict(base)
    for k, v in over.items():
        out[k] = merged(out[k], v) if isinstance(v, dict) and isinstance(out.get(k), dict) else v
    return out


def style_for(design, path):
    st = merged(STYLE_DEFAULTS, CLASS_STYLES.get(design["style"], {}))
    if path and os.path.exists(path):
        with open(path) as f:
            st = merged(st, json.load(f))
    return st


# ---------------------------------------------------------------------------
# Geometry helpers

def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def norm(v):
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, 1e-12)


class Part:
    """Triangles with per-vertex position, normal, colour, material and uv."""

    def __init__(self, name):
        self.name = name
        self.p, self.n, self.c, self.m, self.uv = [], [], [], [], []
        self.tris = []

    def count(self):
        return len(self.p)

    def vertex(self, p, n, lk):
        self.p.append(tuple(float(a) for a in p))
        self.n.append(tuple(float(a) for a in n))
        self.c.append(lk[1])
        self.m.append(lk[0])
        self.uv.append(lk[2])
        return len(self.p) - 1

    def tri(self, a, b, c):
        self.tris.append((a, b, c))

    def extend(self, other):
        base = len(self.p)
        self.p += other.p
        self.n += other.n
        self.c += other.c
        self.m += other.m
        self.uv += other.uv
        self.tris += [(a + base, b + base, c + base) for a, b, c in other.tris]

    def arrays(self):
        return (np.array(self.p, np.float32).reshape(-1, 3), np.array(self.n, np.float32).reshape(-1, 3),
                np.array(self.c, np.float32).reshape(-1, 3), np.array(self.m, np.int32),
                np.array(self.uv, np.float32).reshape(-1, 2), np.array(self.tris, np.int64).reshape(-1, 3))

    def fix_winding(self):
        """Every triangle faces the way its vertices' normals point."""
        P = np.array(self.p)
        N = np.array(self.n)
        fixed = []
        for a, b, c in self.tris:
            fn = np.cross(P[b] - P[a], P[c] - P[a])
            if np.dot(fn, N[a] + N[b] + N[c]) < 0.0:
                fixed.append((a, c, b))
            else:
                fixed.append((a, b, c))
        self.tris = fixed


def add_grid(part, pos, nrm, looks, closed_u=False, flip=False):
    """pos/nrm: [rows, cols, 3]; looks: [rows-1, cols-1] look per quad (None = skip).
    Vertices are shared between quads with the same look."""
    rows, cols = pos.shape[0], pos.shape[1]
    cache = {}

    def vid(i, j, lk):
        key = (i, j, lk)
        v = cache.get(key)
        if v is None:
            n = -nrm[i, j] if flip else nrm[i, j]
            v = part.vertex(pos[i, j], n, lk)
            cache[key] = v
        return v

    qcols = cols - 1 if not closed_u else cols
    for i in range(rows - 1):
        for j in range(qcols):
            lk = looks[i][j]
            if lk is None:
                continue
            j1 = (j + 1) % cols
            a, b, c, d = vid(i, j, lk), vid(i + 1, j, lk), vid(i + 1, j1, lk), vid(i, j1, lk)
            if flip:
                part.tri(a, c, b)
                part.tri(a, d, c)
            else:
                part.tri(a, b, c)
                part.tri(a, c, d)


def superquadric(part, centre, radii, lk, basis=None, e1=0.25, e2=0.25, nu=24, nv=12, cut=None):
    """A rounded box (superellipsoid). e1/e2 < 1 squarer, 1 = ellipsoid. basis: 3x3 columns = axes.
    cut(local point) -> True drops the quad (open shapes)."""
    centre = np.asarray(centre, float)
    radii = np.asarray(radii, float)
    B = np.eye(3) if basis is None else np.asarray(basis, float)

    def sgnpow(x, e):
        return np.sign(x) * np.abs(x) ** e

    pos = np.zeros((nv + 1, nu + 1, 3))
    nrm = np.zeros((nv + 1, nu + 1, 3))
    for i in range(nv + 1):
        v = -math.pi / 2 + math.pi * i / nv
        for j in range(nu + 1):
            u = -math.pi + 2 * math.pi * j / nu
            cv, sv, cu, su = math.cos(v), math.sin(v), math.cos(u), math.sin(u)
            local = np.array([sgnpow(cv, e1) * sgnpow(cu, e2), sgnpow(sv, e1), sgnpow(cv, e1) * sgnpow(su, e2)]) * radii
            nl = np.array([sgnpow(cv, 2 - e1) * sgnpow(cu, 2 - e2) / radii[0], sgnpow(sv, 2 - e1) / radii[1],
                           sgnpow(cv, 2 - e1) * sgnpow(su, 2 - e2) / radii[2]])
            if np.linalg.norm(nl) < 1e-9:
                nl = np.array([0.0, 1.0 if sv > 0 else -1.0, 0.0])
            pos[i, j] = centre + B @ local
            nrm[i, j] = norm(B @ nl)
    looks = [[lk] * nu for _ in range(nv)]
    if cut is not None:
        for i in range(nv):
            for j in range(nu):
                mid = 0.25 * (pos[i, j] + pos[i + 1, j] + pos[i, j + 1] + pos[i + 1, j + 1])
                if cut(B.T @ (mid - centre)):
                    looks[i][j] = None
    start = part.count()
    add_grid(part, pos, nrm, looks)
    # Make sure it faces out.
    _orient_range(part, start)


def _orient_range(part, start_vertex):
    P = np.array(part.p)
    N = np.array(part.n)
    for k in range(len(part.tris)):
        a, b, c = part.tris[k]
        if a < start_vertex:
            continue
        fn = np.cross(P[b] - P[a], P[c] - P[a])
        if np.dot(fn, N[a] + N[b] + N[c]) < 0.0:
            part.tris[k] = (a, c, b)


def tube(part, points, radius, lk, sides=10, caps=True):
    """A round tube along a polyline."""
    pts = [np.asarray(p, float) for p in points]
    start = part.count()
    rings = []
    for k, p in enumerate(pts):
        t = norm(pts[min(k + 1, len(pts) - 1)] - pts[max(k - 1, 0)])
        a = np.array([0.0, 1.0, 0.0]) if abs(t[1]) < 0.9 else np.array([1.0, 0.0, 0.0])
        u = norm(np.cross(t, a))
        v = np.cross(t, u)
        r = radius[k] if hasattr(radius, "__len__") else radius
        ring = []
        for s in range(sides):
            ang = 2 * math.pi * s / sides
            d = u * math.cos(ang) + v * math.sin(ang)
            ring.append(part.vertex(p + d * r, d, lk))
        rings.append(ring)
    for k in range(len(rings) - 1):
        for s in range(sides):
            s1 = (s + 1) % sides
            part.tri(rings[k][s], rings[k + 1][s], rings[k + 1][s1])
            part.tri(rings[k][s], rings[k + 1][s1], rings[k][s1])
    if caps:
        for k, sgn in ((0, -1.0), (len(pts) - 1, 1.0)):
            t = norm(pts[min(k + 1, len(pts) - 1)] - pts[max(k - 1, 0)]) * sgn
            c = part.vertex(pts[k], t, lk)
            ring = [part.vertex(part.p[i], t, lk) for i in rings[k]]
            for s in range(sides):
                part.tri(c, ring[s], ring[(s + 1) % sides])
    _orient_range(part, start)


def box(part, lo, hi, lk):
    lo = np.asarray(lo, float)
    hi = np.asarray(hi, float)
    c = 0.5 * (lo + hi)
    superquadric(part, c, 0.5 * (hi - lo), lk, e1=0.08, e2=0.08, nu=8, nv=4)


# ---------------------------------------------------------------------------
# The body

class Design:
    def __init__(self, d):
        self.d = d
        s = np.array(d["sections"], float)
        order = np.argsort(s[:, 0])
        self.sec = s[order]
        self.L = d["length"]
        self.W = d["width"] * 0.5

    def at(self, z):
        """Interpolated section: halfWidth, bottom, belt, top, cabin, roofHalf."""
        s = self.sec
        z = float(np.clip(z, s[0, 0], s[-1, 0]))
        k = int(np.searchsorted(s[:, 0], z))
        k = min(max(k, 1), len(s) - 1)
        z0, z1 = s[k - 1, 0], s[k, 0]
        f = 0.0 if z1 - z0 < 1e-9 else (z - z0) / (z1 - z0)
        return (1 - f) * s[k - 1, 1:] + f * s[k, 1:]


def hermite(p0, p1, m0, m1, t):
    t2, t3 = t * t, t * t * t
    return (2 * t3 - 3 * t2 + 1) * p0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * p1 + (t3 - t2) * m1


# Profile control points, bottom centre to top centre (half section).
#   0 A bottom centre   1 B floor edge   2 C sill corner   3 D rocker crease
#   4 E lower bulge     5 F character line   6 G window line (belt)   7 H roof rail   8 I top centre
SEG_UNDER, SEG_SILL, SEG_ROCKER, SEG_LOWER, SEG_UPPER, SEG_SHOULDER, SEG_GREEN, SEG_TOP = range(8)


class Profile:
    def __init__(self, design, style, counts):
        self.design = design
        self.style = style
        self.counts = counts  # samples per segment (8 segments)
        # Ring parameters (segment, u) with feature rows added: the hood seam across the top.
        hs = style["hoodSeam"]
        self.params = []
        for sgi, n in enumerate(counts):
            us = [k / n for k in range(n)]
            if sgi == SEG_TOP and n >= 6:
                us += [hs - 0.012, hs - 0.004, hs + 0.004, hs + 0.012]
            if sgi == SEG_LOWER and n >= 4:
                us += [0.0035, 0.012]  # the doors' bottom edge, just above the rocker crease
            us = sorted(set(round(u, 5) for u in us if 0.0 <= u < 1.0))
            self.params += [(sgi, u) for u in us]
        self.params.append((SEG_TOP, 1.0))
        self.half = len(self.params)

    def controls(self, z, sec):
        d = self.design.d
        st = self.style
        W, bottom, belt, top, cabin, roofHalf = sec
        crown = 0.03 + 0.02 * cabin
        shoulder = min(belt, top - crown - 0.03)
        bottom = min(bottom, shoulder - 0.08)
        h = shoulder - bottom
        cl = st["charLine"]
        # Supercar shaping (all 0 for everyday cars): the side tucked in under the crease, a
        # scallop pulled into the doors ahead of the side intakes, fenders that stand proud of a
        # bonnet and engine cover dipped between them.
        tuck = st["sideTuck"]
        sc = st["scallop"]
        scal = 0.0
        if sc["depth"] > 0.0:
            z0, z1 = d["doorFrontZ"] + sc["front"], d["rearAxleZ"] + d["archRadius"] + sc["back"]
            if z1 < z < z0:
                f = (z - z1) / (z0 - z1)  # 0 at the back (deepest, at the intake), 1 at the front
                scal = sc["depth"] * math.sin(math.pi * min(1.0, (1.0 - f) * 1.6) * 0.5) * min(1.0, f * 5.0)
        dip = st["fenderPeak"] * max(0.0, 1.0 - cabin * 3.0)
        P = np.array([
            [0.0, bottom],
            [W * (0.86 - 0.5 * tuck), bottom],
            [W * (0.948 - tuck) - 0.4 * scal, bottom + min(0.03, h * 0.12)],
            [W * (0.972 - 0.85 * tuck) - 0.8 * scal, bottom + min(0.085, h * 0.26)],
            [W * (0.998 - 0.45 * tuck) - scal, bottom + h * (0.26 + 0.5 * (cl - 0.26) * 0.9)],
            [W * 1.0 - 0.35 * scal, bottom + h * cl],
            [W * 0.982, shoulder],
            [roofHalf, top - crown],
            [0.0, top - dip],
        ])
        # Tangent scale per point (small = a crease).
        sharp = np.ones(9)
        sharp[3] = 1.0 - 0.8 * st["rockerSharp"]
        sharp[5] = 1.0 - 0.85 * st["charSharp"]
        sharp[6] = 0.35
        sharp[2] = 0.6
        return P, sharp

    def ring(self, z, sec):
        """Half ring points (x, y) for one station, plus each point's segment and u."""
        P, sharp = self.controls(z, sec)
        ghost0 = np.array([-P[1, 0], P[1, 1]])
        ghost1 = np.array([-P[7, 0], P[7, 1]])
        ext = np.vstack([ghost0, P, ghost1])
        tang = np.zeros_like(P)
        for k in range(9):
            tang[k] = 0.5 * (ext[k + 2] - ext[k]) * sharp[k]
        out = np.zeros((self.half, 2))
        for idx, (sgi, u) in enumerate(self.params):
            if sgi >= 8:
                out[idx] = P[8]
                continue
            if u >= 1.0:
                out[idx] = P[sgi + 1]
                continue
            out[idx] = hermite(P[sgi], P[sgi + 1], tang[sgi], tang[sgi + 1], u)
        if sec[0] < 1e-4:
            out[:, 0] = 0.0
        return out


def station_list(design, step, features):
    """z of every station: even steps along the outline's length (fine where it turns
    fast, at the nose and tail), plus exact feature stations."""
    s = design.sec
    # Length along (z, half width, top, bottom): the ends turn in a centimetre of z.
    pts = np.stack([s[:, 0], s[:, 1], s[:, 4] * 0.5, s[:, 2] * 0.5], axis=1)
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    cum = np.concatenate([[0.0], np.cumsum(seg)])
    n = max(8, int(cum[-1] / step))
    zs = list(np.interp(np.linspace(0, cum[-1], n + 1), cum, s[:, 0]))
    zs += [f for f in features if s[0, 0] < f < s[-1, 0]]
    zs = sorted(zs)
    out = []
    for z in zs:
        if not out or z - out[-1] > 4e-4:
            out.append(z)
        elif z in features:
            out[-1] = z
    out[0], out[-1] = s[0, 0], s[-1, 0]
    return np.array(out)


# Shut lines, as real panels are cut and hemmed: a 3.8 mm gap (production cars run 3-5 mm),
# each panel's edge rolled under on a ~2.5 mm radius (the hem), so a thin bright line of
# reflection runs along every edge, and a dark 9 mm deep slot between them.
GAP_HALF = 0.0019
GAP_ROLL = 0.0025
GAP_DEPTH = 0.009
GAP_ROWS = (0.0015, GAP_HALF + 0.0004, GAP_HALF + 0.001, GAP_HALF + 0.0017, GAP_HALF + GAP_ROLL, 0.008, 0.014)


def gap_push(dz):
    """How far (m) the skin is drawn in at distance dz from a shut line's centre."""
    if dz < GAP_HALF:
        return GAP_DEPTH
    t = GAP_HALF + GAP_ROLL - dz
    if t <= 0.0:
        return 0.0
    return GAP_ROLL - math.sqrt(max(GAP_ROLL * GAP_ROLL - t * t, 0.0))


class Body:
    """The shell as a grid of stations x ring points, with per-quad looks."""

    def __init__(self, design, style, step, counts, fine):
        self.dz = design
        self.style = style
        self.fine = fine
        d = design.d
        self.d = d
        self.prof = Profile(design, style, counts)
        self.seams = [d["doorFrontZ"], d["doorMiddleZ"]] + ([] if d["twoDoors"] else [d["doorRearZ"]])
        self.lids = [d["hoodRearZ"]] + ([d["trunkFrontZ"]] if d["trunkLid"] or d["style"] in ("hatchback", "suv") else [])
        feats = []
        if fine:
            # Rows across every shut line for the cut and its rolled edges (see cut_gaps).
            for z in self.seams + self.lids:
                feats += [z + sg * o for sg in (-1.0, 1.0) for o in GAP_ROWS]
        for key in ("windshieldZ", "roofFrontZ", "roofBackZ", "backlightZ"):
            feats.append(d[key])
        for az in (d["frontAxleZ"], d["rearAxleZ"]):
            r = d["archRadius"]
            feats += [az - r, az + r]
        self.z = station_list(design, step, feats)
        self.secs = np.array([design.at(z) for z in self.z])
        S, H = len(self.z), self.prof.half
        ring = 2 * (H - 1)
        self.ring = ring
        pos = np.zeros((S, ring, 3))
        self.seg = np.zeros(ring, int)
        self.u = np.zeros(ring)
        L = design.L
        for i, z in enumerate(self.z):
            sec = self.secs[i]
            half = self.prof.ring(z, sec)
            t = z / L + 0.5
            bottom, top = sec[1], sec[3]
            rake = self.end_shape(z, half[:, 0], half[:, 1])
            for j in range(H):
                pos[i, j] = (half[j, 0], half[j, 1], z + rake[j])
            for j in range(H, ring):
                m = ring - j
                pos[i, j] = (-half[m, 0], half[m, 1], z + rake[m])
        for j in range(H):
            self.seg[j], self.u[j] = self.prof.params[j]
        for j in range(H, ring):
            m = ring - j
            self.seg[j], self.u[j] = self.prof.params[m - 1]
        self.fair(pos)
        self.pos = pos
        self.base = pos.copy()
        self.nrm = self.normals(pos)
        if fine:
            self.cut_gaps()
            self.nrm = self.normals(self.pos)

    def fair(self, pos, sigma=0.03):
        """Fairs the skin along the car: each ring point's x and y are blurred over ~3 cm of z,
        so the sections' small steps don't break the reflections running down the body (a
        class-A surface keeps its highlight lines continuous). z stays put, so every shut line
        and feature row stays exactly where it was drawn. The tips are left alone."""
        z = self.z
        S = len(z)
        if S < 5:
            return
        src = pos[:, :, :2].copy()
        for i in range(2, S - 2):
            w = np.exp(-0.5 * ((z - z[i]) / sigma) ** 2)
            w[w < 1e-3] = 0.0
            w /= w.sum()
            pos[i, :, :2] = np.tensordot(w, src, axes=(0, 0))

    def end_shape(self, z, x, y):
        """How far each point of a station near the nose or tail is drawn back (m, along z): the
        bumper stands proudest, a chin tucks under it, and above it the fascia leans back to the
        hood's (trunk's) edge; the corners sweep back a little seen from above."""
        d = self.d
        L = self.dz.L
        out = np.zeros_like(y)
        for end, bump, edge, rake in ((1, d["bumperFront"], d["noseHeight"], d["noseRake"]),
                                      (-1, d["bumperRear"], d["tailHeight"], d["tailRake"])):
            w = smoothstep(L * 0.5 - 0.5, L * 0.5 - 0.02, end * z)
            if w <= 0.0:
                continue
            band_top = bump + 0.42 * (edge - bump)
            chin = 0.035 * smoothstep(bump + 0.07, bump - 0.01, y)
            lean = (1.25 * rake + 0.02) * np.clip((y - band_top) / max(edge - band_top, 0.05), 0, 1) ** 1.35
            corner = 0.05 * np.clip(np.abs(x) / self.dz.W, 0, 1) ** 3
            out += -end * w * (chin + lean + corner)
        return out

    def normals(self, pos):
        S, R = pos.shape[0], pos.shape[1]
        a = pos[np.minimum(np.arange(S) + 1, S - 1)]
        b = pos[np.maximum(np.arange(S) - 1, 0)]
        c = np.roll(pos, -1, axis=1)
        e = np.roll(pos, 1, axis=1)
        n = np.cross(c - e, a - b)
        ln = np.linalg.norm(n, axis=-1, keepdims=True)
        n = np.where(ln > 1e-12, n / np.maximum(ln, 1e-12), 0)
        H = self.prof.half
        if n[S // 2, H - 1, 1] < 0:
            n = -n
        # The tips: every ring point is the same; face along the car.
        for i in (0, S - 1):
            if self.secs[i][0] < 1e-4:
                n[i, :] = (0, 0, 1 if i == S - 1 else -1)
        return n

    def in_door_band(self, j, i):
        """Ring point j at station i is on the door skins (between rocker and window line)."""
        sg = self.seg[j]
        return SEG_LOWER <= sg <= SEG_SHOULDER or (sg == SEG_GREEN and self.secs[i][4] < 0.5 and self.u[j] < 0.5)

    def cut_gaps(self):
        """Pushes the shut lines into grooves: the door seams, the hood's and trunk's edges."""
        d = self.d
        depth = GAP_DEPTH
        S, R = self.pos.shape[0], self.ring
        hs = self.style["hoodSeam"]
        door_lo, door_hi = d["doorRearZ"] - 0.004, d["doorFrontZ"] + 0.004
        for i in range(S):
            z = self.z[i]
            for j in range(R):
                push = 0.0
                if self.in_door_band(j, i):
                    for sz in self.seams:
                        push = max(push, gap_push(abs(z - sz)))
                # Door bottoms along the rocker.
                if self.seg[j] == SEG_LOWER and door_lo < z < door_hi:
                    if 0.0 < self.u[j] < 0.006:
                        push = max(push, depth)
                if self.seg[j] == SEG_TOP and self.secs[i][4] < 0.5:
                    for lz in self.lids:
                        push = max(push, gap_push(abs(z - lz)))
                    onLid = z > d["hoodRearZ"] or z < d["trunkFrontZ"]
                    if onLid and abs(self.u[j] - hs) < 0.005:
                        push = max(push, depth)
                if push > 0.0:
                    self.pos[i, j] -= self.nrm[i, j] * push
        self.pushed = np.linalg.norm(self.pos - self.base, axis=-1)

    def look(self, i, j):
        """The quad from station i to i+1 and ring point j to j+1."""
        d = self.d
        st = self.style
        sec = self.secs[i]
        sec1 = self.secs[i + 1]
        zc = 0.5 * (self.z[i] + self.z[i + 1])
        sg = self.seg[j]
        u = self.u[j]
        cabin = 0.5 * (sec[4] + sec1[4])
        if sg in (SEG_UNDER,):
            return L_UNDER
        if self.fine:
            jj = (j + 1) % self.ring
            pushed = max(self.pushed[i, j], self.pushed[i + 1, j], self.pushed[i, jj], self.pushed[i + 1, jj])
            if pushed > GAP_DEPTH * 0.6:  # the cut's walls and floor (the rolled lips stay paint)
                return L_GAP
        cabinHere = cabin > 0.5 and d["backlightZ"] + 0.01 < zc < d["windshieldZ"] - 0.01
        if sg == SEG_GREEN and cabinHere:
            if u < 0.09:
                return L_CHROME if d["chromeTrim"] else L_TRIM
            if u > 0.93:
                return L_SEAL
            if abs(zc - d["doorMiddleZ"]) < (0.035 if not d["twoDoors"] else 0.0):
                return L_TRIM  # B pillar
            pillarC = zc < d["roofBackZ"] - 0.02 and d["style"] not in ("suv",) and not d["bed"]
            if pillarC and d["style"] != "hatchback":
                return L_PAINT
            if zc > d["windshieldZ"] - 0.07 and u > 0.15:
                return L_TRIM  # A pillar
            if d["style"] == "suv" and abs(zc - (d["roofBackZ"] - 0.06)) < 0.035:
                return L_TRIM  # D pillar
            if d["style"] == "hatchback" and zc < d["roofBackZ"] - 0.02 and abs(zc - (d["roofBackZ"] - 0.12)) < 0.04:
                return L_TRIM
            return L_GLASS
        if sg == SEG_TOP and cabin > 0.6:
            x = abs(self.pos[i, j, 0])
            roofEdge = x / max(sec[5], 0.05)
            if d["roofFrontZ"] + 0.012 < zc < d["windshieldZ"] - 0.012 and roofEdge < 0.9:
                return L_GLASS
            if d["backlightZ"] + 0.014 < zc < d["roofBackZ"] - 0.012 and roofEdge < 0.9:
                return L_GLASS
            if st["sunroof"] and d["roofBackZ"] + 0.25 < zc < d["roofFrontZ"] - 0.1 and roofEdge < 0.6:
                return L_GLASS
        if d["bed"] and sg == SEG_TOP and zc < d["backlightZ"] - 0.03:
            x = abs(self.pos[i, j, 0])
            return L_TRIM if x < sec[0] * 0.86 else L_PAINT
        if st["carbonSill"] and sec[1] <= d["clearance"] + 0.05 and sec1[1] <= d["clearance"] + 0.05 and \
                (sg in (SEG_SILL, SEG_ROCKER) or (sg == SEG_LOWER and u < 0.35)):
            return L_CLAD  # a supercar's carbon sill blade between the arches
        if sg == SEG_SILL or (d["blackCladding"] and sg == SEG_ROCKER):
            return L_CLAD if d["blackCladding"] else L_PAINT
        if d["blackCladding"] and sec[1] > d["clearance"] + 0.05 and sg <= SEG_LOWER and u < 0.4:
            return L_CLAD
        if sg == SEG_TOP and cabin < 0.5 and d["windshieldZ"] < zc < d["windshieldZ"] + 0.05:
            return L_TRIM  # the cowl (wipers sit in it)
        return L_PAINT

    def emit(self, part, glass_part):
        S, R = self.pos.shape[0], self.ring
        looks = [[None] * R for _ in range(S - 1)]
        glass_looks = [[None] * R for _ in range(S - 1)]
        for i in range(S - 1):
            for j in range(R):
                lk = self.look(i, j)
                if lk == L_GLASS:
                    glass_looks[i][j] = lk
                    lk = L_SEAL if glass_part is not None else L_GLASS
                    if glass_part is not None:
                        looks[i][j] = None
                        continue
                looks[i][j] = lk
        add_grid(part, self.pos, self.nrm, looks, closed_u=True)
        if glass_part is not None:
            self.emit_glass(part, glass_part, glass_looks)

    def emit_glass(self, part, glass_part, glass_looks):
        """Glass set 9 mm into the body, a black rubber seal lining the opening."""
        S, R = self.pos.shape[0], self.ring
        inset = 0.009
        gpos = self.pos - self.nrm * inset
        add_grid(glass_part, gpos, self.nrm, glass_looks, closed_u=True)
        add_grid(glass_part, gpos - self.nrm * 0.0005, self.nrm, glass_looks, closed_u=True, flip=True)
        # Seal walls around each opening: every edge between a glass quad and a body quad.
        def is_glass(i, j):
            return 0 <= i < S - 1 and glass_looks[i][j % R] is not None

        for i in range(S - 1):
            for j in range(R):
                if not is_glass(i, j):
                    continue
                for (di, dj, e0, e1) in ((-1, 0, (i, j), (i, j + 1)), (1, 0, (i + 1, j + 1), (i + 1, j)),
                                         (0, -1, (i + 1, j), (i, j)), (0, 1, (i, j + 1), (i + 1, j + 1))):
                    if is_glass(i + di, j + dj):
                        continue
                    a0 = (e0[0], e0[1] % R)
                    a1 = (e1[0], e1[1] % R)
                    p0, p1 = self.pos[a0], self.pos[a1]
                    q0, q1 = gpos[a0], gpos[a1]
                    n = norm(np.cross(p1 - p0, self.nrm[a0]))
                    va = part.vertex(p0, n, L_SEAL)
                    vb = part.vertex(p1, n, L_SEAL)
                    vc = part.vertex(q1, n, L_SEAL)
                    vd = part.vertex(q0, n, L_SEAL)
                    part.tri(va, vb, vc)
                    part.tri(va, vc, vd)


# ---------------------------------------------------------------------------
# Parts laid onto the body (lamps, grille, plates, badges, handles)

class Surface:
    def __init__(self, part):
        P, _, _, _, _, T = part.arrays()
        self.tree = BVHTree.FromPolygons([tuple(p) for p in P], [tuple(t) for t in T])

    def hit(self, origin, direction):
        loc, n, _, _ = self.tree.ray_cast(Vector(origin), Vector(direction))
        if loc is None:
            return None, None
        n = np.array(n)
        if np.dot(n, direction) > 0:
            n = -n
        return np.array(loc), n


def outline(shape, W, beltY, front):
    """A lamp/grille outline in the end view: returns f(r, a) -> (x, y) for r 0..1, a angle."""
    cx = shape["x"] * W
    cy = beltY - shape["y"]
    rx = shape["rx"] * W
    ry = shape["ry"]
    p = shape["p"]
    sweep = shape.get("sweep", 0.0)
    taper = shape.get("taper", 0.0)

    def f(r, a):
        c, s = math.cos(a), math.sin(a)
        x = math.copysign(abs(c) ** (2.0 / p), c)
        y = math.copysign(abs(s) ** (2.0 / p), s)
        # Outer end (toward the car's side) sweeps up and narrows.
        k = 0.5 * (x + 1.0)
        yy = y * (1.0 - taper * k) + sweep / max(ry, 1e-3) * k * k
        return (cx + rx * x * r, cy + ry * yy * r)

    return f


def lay_patch(part, surf, f, lk_of, end, rings=10, around=64, lift=0.003, side=1.0, depth=None):
    """A flat outline (end view) projected onto the body's nose (end=+1) or tail (end=-1).
    lk_of(r, a) -> look. depth(r, a) -> extra inward offset (m)."""
    zdir = np.array([0.0, 0.0, -end])
    pos = np.zeros((rings + 1, around + 1, 3))
    nrm = np.zeros_like(pos)
    ok = np.ones((rings + 1, around + 1), bool)
    for ri in range(rings + 1):
        r = ri / rings
        for ai in range(around + 1):
            a = 2 * math.pi * ai / around
            x, y = f(max(r, 1e-3), a)
            x *= side
            origin = np.array([x, y, end * 4.0])
            p, n = surf.hit(origin, zdir)
            if p is None:
                ok[ri, ai] = False
                continue
            off = lift - (depth(r, a) if depth else 0.0)
            pos[ri, ai] = p + n * off
            nrm[ri, ai] = n
    looks = [[None] * around for _ in range(rings)]
    for ri in range(rings):
        for ai in range(around):
            if ok[ri, ai] and ok[ri + 1, ai] and ok[ri, ai + 1] and ok[ri + 1, ai + 1]:
                looks[ri][ai] = lk_of((ri + 0.5) / rings, 2 * math.pi * (ai + 0.5) / around)
    start = part.count()
    add_grid(part, pos, nrm, looks)
    _orient_range(part, start)
    return pos, nrm, ok


def lamp_look(kind):
    return look(LAMP, WHITE, float(kind))


def add_taillights(part, surf, design, style):
    d = design.d
    W = design.W
    sh = style["tail"]
    beltY = d["tailHeight"]
    f = outline(sh, W, beltY, -1)

    def lk(r, a):
        if r > 0.93:
            return L_HOUSING
        x = math.cos(a) * r
        y = math.sin(a) * r
        if sh.get("bar"):
            if abs(x) < 0.12 and abs(y) < 0.5:
                return lamp_look(2)
            if 0.12 <= abs(x) < 0.14:
                return L_HOUSING
            return lamp_look(1)
        if 0.35 < r < 0.45:
            return L_HOUSING  # the lens's inner ring
        if x < -0.35 and r < 0.9 and y < 0.2:
            return lamp_look(2)  # reversing light toward the middle
        return lamp_look(1)

    if sh.get("bar"):
        lay_patch(part, surf, f, lk, -1, rings=8, around=96, lift=0.003, side=1.0)
    else:
        for side in (1.0, -1.0):
            lay_patch(part, surf, f, lk, -1, rings=10, around=64, lift=0.003, side=side)


def add_grille(part, surf, design, style):
    d = design.d
    W = design.W
    g = dict(style["grille"])
    if not d["grille"]:
        g["pattern"] = "closed"
    beltY = noseY = d["noseHeight"]
    top = noseY - g["top"]
    bot = max(d["bumperFront"] + 0.1, noseY - g["bottom"] - 0.12)
    shape = {"x": 0.0, "y": beltY - 0.5 * (top + bot), "rx": g["rx"], "ry": 0.5 * (top - bot), "p": g["p"]}
    f = outline(shape, W, beltY, 1)
    pat = g["pattern"]
    surround = L_CHROME if g.get("chromeSurround") or d["chromeTrim"] else L_TRIM

    def lk(r, a):
        if r > 0.92:
            return surround
        x, y = f(r, a)
        if pat == "closed":
            return L_PAINT if r < 0.85 else L_TRIM
        if pat == "split":  # two openings with a painted bar between them
            if abs(x) < 0.028:
                return L_PAINT
            if abs(x) < 0.04:
                return surround
            return look(METAL, (0.42, 0.43, 0.45), 0.3) if (y * 1000) % 30 < 9 else look(PLAIN, GRILLE_DARK)
        if pat == "bars":
            return look(METAL, (0.42, 0.43, 0.45), 0.3) if (y * 1000) % 45 < 12 else look(PLAIN, GRILLE_DARK)
        if pat == "slats":
            return look(METAL, (0.1, 0.1, 0.11), 0.3) if (y * 1000) % 22 < 7 else look(PLAIN, (0.01, 0.01, 0.01))
        if pat == "honeycomb":
            hx, hy = x / 0.03, y / 0.026
            row = math.floor(hy)
            fx = (hx + 0.5 * (row % 2)) % 1.0
            fy = hy % 1.0
            edge = min(fx, 1 - fx, fy, 1 - fy)
            return look(METAL, (0.08, 0.08, 0.09), 0.35) if edge < 0.16 else look(PLAIN, (0.008, 0.008, 0.009))
        # mesh
        return look(METAL, (0.06, 0.06, 0.065), 0.35) if ((x * 1000) % 18 < 5 or (y * 1000) % 18 < 5) else \
            look(PLAIN, (0.008, 0.008, 0.009))

    def depth(r, a):
        if r > 0.92:
            return 0.0
        lk_here = lk(r, a)
        return 0.0105 if lk_here[0] == PLAIN and lk_here[1][0] < 0.02 else 0.006  # backing deeper than the bars

    if pat != "closed":  # a closed nose is just the paint
        # Only the surround is laid on: the opening itself is cut through the shell and the
        # grille built from real bars in it (add_front_end).
        lay_patch(part, surf, f, lambda r, a: surround if r > 0.92 else None, 1, rings=40, around=160, lift=0.012,
                  depth=depth)
    # Lower intake across the bumper.
    it = style["intake"]
    shape = {"x": 0.0, "y": beltY - (d["bumperFront"] + it["y"]), "rx": it["rx"], "ry": it["ry"], "p": it["p"]}
    f2 = outline(shape, W, beltY, 1)

    def lk2(r, a):
        if r > 0.9:
            return L_TRIM
        x, y = f2(r, a)
        return look(METAL, (0.05, 0.05, 0.055), 0.35) if ((x * 1000) % 16 < 4 or (y * 1000) % 16 < 4) else \
            look(PLAIN, (0.006, 0.006, 0.007))

    lay_patch(part, surf, f2, lambda r, a: L_TRIM if r > 0.9 else None, 1, rings=14, around=128, lift=0.009)
    if style["fogs"]:
        for side in (1.0, -1.0):
            fs = {"x": it["rx"] * 0.92 + 0.08, "y": beltY - (d["bumperFront"] + it["y"]), "rx": 0.055, "ry": 0.022, "p": 2.5}
            fo = outline(fs, W, beltY, 1)
            lay_patch(part, surf, fo, lambda r, a: lamp_look(0) if r < 0.75 else L_TRIM, 1, rings=5, around=32,
                      lift=0.0025, side=side)


# ---------------------------------------------------------------------------
# The front end behind the grille: real openings in the shell, ducts, a grille you can see
# through, and the cooling stack behind it (A/C condenser, radiator with its end tanks and
# fan, an intercooler down in the lower intake on turbo cars).

L_DUCT = look(PLAIN, (0.016, 0.016, 0.018))
L_CORE_TUBE = look(METAL, (0.72, 0.73, 0.75), 0.4)
L_CORE_FIN = look(METAL, (0.50, 0.51, 0.52), 0.5)
L_COND_TUBE = look(METAL, (0.62, 0.63, 0.65), 0.45)
L_COND_FIN = look(METAL, (0.36, 0.37, 0.38), 0.55)
L_TANK = look(PLAIN, (0.03, 0.03, 0.032))
L_IC_BAR = look(METAL, (0.78, 0.79, 0.8), 0.3)
L_IC_FIN = look(METAL, (0.5, 0.51, 0.52), 0.45)
L_IC_TANK = look(METAL, (0.55, 0.55, 0.56), 0.45)
L_SHROUD = look(PLAIN, (0.012, 0.012, 0.013))
# Light comes in through the grille more than a cavity's ambient occlusion lets on: the
# cooling stack keeps at least this much of its colour.
STACK_COLOURS = {L_CORE_TUBE[1], L_CORE_FIN[1], L_COND_TUBE[1], L_COND_FIN[1], L_IC_BAR[1], L_IC_FIN[1]}


def flat_box(part, centre, axes, half, lk, faces=(True,) * 6):
    """An oriented box with flat faces: axes = 3 unit vectors (columns), half = half sizes.
    faces: +a0, -a0, +a1, -a1, +a2, -a2 (leave hidden ones out)."""
    c = np.asarray(centre, float)
    A = [np.asarray(a, float) for a in axes]
    h = half
    k = 0
    for i in range(3):
        for sgn in (1.0, -1.0):
            if faces[k]:
                n = A[i] * sgn
                j, l = (i + 1) % 3, (i + 2) % 3
                f = c + n * h[i]
                u, v = A[j] * h[j], A[l] * h[l]
                q = [f - u - v, f + u - v, f + u + v, f - u + v]
                vs = [part.vertex(p, n, lk) for p in q]
                fn = np.cross(q[1] - q[0], q[2] - q[0])
                if np.dot(fn, n) >= 0:
                    part.tri(vs[0], vs[1], vs[2])
                    part.tri(vs[0], vs[2], vs[3])
                else:
                    part.tri(vs[0], vs[2], vs[1])
                    part.tri(vs[0], vs[3], vs[2])
            k += 1


def quad_both(part, q, lk):
    """A thin plate seen from both sides (two faces)."""
    q = [np.asarray(p, float) for p in q]
    n = norm(np.cross(q[1] - q[0], q[2] - q[0]))
    for s in (1.0, -1.0):
        vs = [part.vertex(p, n * s, lk) for p in q]
        if s > 0:
            part.tri(vs[0], vs[1], vs[2])
            part.tri(vs[0], vs[2], vs[3])
        else:
            part.tri(vs[0], vs[2], vs[1])
            part.tri(vs[0], vs[3], vs[2])


def outline_norm(shape, W, beltY, x, y):
    """How far (x, y) is out along a lamp/grille outline: < 1 inside (the superellipse's own measure)."""
    cx = shape["x"] * W
    cy = beltY - shape["y"]
    rx = shape["rx"] * W
    ry = shape["ry"]
    p = shape["p"]
    u = abs(x - cx) / max(rx, 1e-4)
    v = abs(y - cy) / max(ry, 1e-4)
    return (u ** p + v ** p) ** (1.0 / p)


def grille_shapes(design, style):
    """The openings in the nose: [(shape, beltY, kind)] for the grille (if open) and the lower intake."""
    d = design.d
    W = design.W
    g = dict(style["grille"])
    if not d["grille"]:
        g["pattern"] = "closed"
    noseY = d["noseHeight"]
    top = noseY - g["top"]
    bot = max(d["bumperFront"] + 0.1, noseY - g["bottom"] - 0.12)
    out = []
    if g["pattern"] != "closed":
        out.append(({"x": 0.0, "y": noseY - 0.5 * (top + bot), "rx": g["rx"], "ry": 0.5 * (top - bot), "p": g["p"]},
                    noseY, "grille"))
    it = style["intake"]
    out.append(({"x": 0.0, "y": noseY - (d["bumperFront"] + it["y"]), "rx": it["rx"], "ry": it["ry"], "p": it["p"]},
                noseY, "intake"))
    return out


def cut_openings(body, design, style, inside=0.985):
    """Takes the paint out of the grille and intake openings (shell triangles facing forward
    whose corners all lie inside an outline). The surround laid over the edge hides the steps."""
    W = design.W
    shapes = grille_shapes(design, style)
    P = np.array(body.p)
    N = np.array(body.n)
    keep = []
    removed = 0
    for tri in body.tris:
        drop = False
        if all(N[v][2] > 0.15 and P[v][2] > 0.0 for v in tri):
            for shape, beltY, _ in shapes:
                if all(outline_norm(shape, W, beltY, P[v][0], P[v][1]) < inside for v in tri):
                    drop = True
                    break
        if drop:
            removed += 1
        else:
            keep.append(tri)
    body.tris = keep
    return removed


def _ring(surf, f, r, around, side=1.0, end=1):
    pts = []
    for ai in range(around):
        a = 2 * math.pi * ai / around
        x, y = f(r, a)
        p, n = surf.hit(np.array([x * side, y, end * 4.0]), np.array([0.0, 0.0, -end]))
        pts.append(p)
    return pts


def _face_z(surf, x, y, end=1):
    p, _ = surf.hit(np.array([x, y, end * 4.0]), np.array([0.0, 0.0, -end]))
    return None if p is None else float(p[2])


def add_duct(part, ring, back_z, centre, grow=1.06):
    """Dark walls from the opening's edge straight back to the cooling stack."""
    n = len(ring)
    cx, cy = centre
    for k in range(n):
        a, b = ring[k], ring[(k + 1) % n]
        if a is None or b is None:
            continue
        a2 = np.array([cx + (a[0] - cx) * grow, cy + (a[1] - cy) * grow, back_z])
        b2 = np.array([cx + (b[0] - cx) * grow, cy + (b[1] - cy) * grow, back_z])
        q = [a, b, b2, a2]
        mid = 0.25 * (a + b + a2 + b2)
        inward = norm(np.array([cx - mid[0], cy - mid[1], 0.0]))
        vs = [part.vertex(p, inward, L_DUCT) for p in q]
        part.tri(vs[0], vs[1], vs[2])
        part.tri(vs[0], vs[2], vs[3])


def add_core(part, x0, x1, y0, y1, z, depth, tube_pitch, fin_pitch, lk_tube, lk_fin, fine, tanks=True):
    """A heat exchanger core facing forward at z (its face), `depth` deep: flat tubes across,
    fins standing between them (vertical plates), plastic end tanks at the sides."""
    zc = z - 0.5 * depth
    # The back plate: dark, closes the view.
    flat_box(part, (0.5 * (x0 + x1), 0.5 * (y0 + y1), z - depth - 0.002), np.eye(3), (0.5 * (x1 - x0), 0.5 * (y1 - y0), 0.002),
             L_SHROUD, faces=(False, False, False, False, True, False))
    # Fins: vertical plates through the whole core (between the tubes they're what you see).
    fp = fin_pitch if fine else fin_pitch * 3.0
    x = x0 + 0.5 * fp
    while x < x1:
        quad_both(part, [(x, y0, z - 0.0015), (x, y1, z - 0.0015), (x, y1, z - depth), (x, y0, z - depth)], lk_fin)
        x += fp
    # Tubes: flat bars across, their noses just proud of the fins.
    y = y0 + 0.5 * tube_pitch
    th = 0.0018 if fine else 0.0025
    while y < y1:
        flat_box(part, (0.5 * (x0 + x1), y, zc), np.eye(3), (0.5 * (x1 - x0), th, 0.5 * depth), lk_tube,
                 faces=(False, False, True, True, True, False))
        y += tube_pitch
    if tanks:
        for sx in (x0 - 0.035, x1 + 0.035):
            flat_box(part, (sx, 0.5 * (y0 + y1), zc - 0.005), np.eye(3), (0.035, 0.5 * (y1 - y0) + 0.02, 0.5 * depth + 0.01),
                     L_TANK)


def add_fan(part, cx, cy, z, radius, blades=7):
    """The electric fan behind the radiator: hub, swept blades, a shroud ring."""
    tube(part, [(cx, cy, z + 0.01), (cx, cy, z - 0.04)], radius * 0.22, L_SHROUD, sides=16)
    for b in range(blades):
        a0 = 2 * math.pi * b / blades
        pts = []
        for t in np.linspace(0.0, 1.0, 5):
            r = radius * (0.22 + 0.76 * t)
            a = a0 + 0.35 * t
            pts.append((r, a))
        quad_strip = []
        for r, a in pts:
            w = 0.26 + 0.1 * (r / radius)
            quad_strip.append(((cx + r * math.cos(a - w * 0.5), cy + r * math.sin(a - w * 0.5), z),
                               (cx + r * math.cos(a + w * 0.5), cy + r * math.sin(a + w * 0.5), z - 0.012)))
        for k in range(len(quad_strip) - 1):
            (a0p, a1p), (b0p, b1p) = quad_strip[k], quad_strip[k + 1]
            quad_both(part, [a0p, b0p, b1p, a1p], L_SHROUD)


def add_grille_bars(part, surf, f, shape, W, beltY, pattern, fine, lk_bar, setback=0.012):
    """The grille itself, built from real bars: you see the radiator between them."""
    cx = shape["x"] * W
    cy = beltY - shape["y"]
    rx = shape["rx"] * W
    ry = shape["ry"]
    inside = lambda x, y: outline_norm(shape, W, beltY, x, y) < 0.965

    zcache = {}

    def zat(x, y):
        key = (round(x, 3), round(y, 3))
        if key not in zcache:
            z = _face_z(surf, x, y)
            zcache[key] = z
        return zcache[key]

    def bar(p0, p1, thick, deep, up=None):
        """A straight bar between two face points (thick across, deep going back)."""
        a, b = np.asarray(p0, float), np.asarray(p1, float)
        t = norm(b - a)
        back = np.array([0.0, 0.0, -1.0])
        side = norm(np.cross(back, t))
        c = 0.5 * (a + b) + back * 0.5 * deep
        flat_box(part, c, np.column_stack([t, side, back]).T, (0.5 * np.linalg.norm(b - a), 0.5 * thick, 0.5 * deep), lk_bar,
                 faces=(False, False, True, True, False, True))

    def face_point(x, y):
        z = zat(x, y)
        return None if z is None else np.array([x, y, z - setback])

    step = 1.0 if fine else 2.0
    if pattern in ("mesh",):
        # Diamond wire mesh: two families of bars at +-45 degrees.
        pitch = 0.017 * step
        for sgn in (1.0, -1.0):
            k = -int((rx + ry) / pitch) - 2
            while k * pitch < rx + ry + pitch:
                # Line: x - sgn*y = k*pitch (relative to centre); walk along it in short segments.
                c0 = k * pitch
                seg = []
                tt = -ry - 0.02
                while tt <= ry + 0.02:
                    y = cy + tt
                    x = cx + c0 + sgn * tt
                    seg.append((x, y))
                    tt += pitch * 0.5
                for (xa, ya), (xb, yb) in zip(seg, seg[1:]):
                    if inside(xa, ya) and inside(xb, yb):
                        pa, pb = face_point(xa, ya), face_point(xb, yb)
                        if pa is not None and pb is not None:
                            bar(pa, pb, 0.0032, 0.007)
                k += 1
    elif pattern == "honeycomb":
        # Hexagonal cells (flat-topped), each wall a thin plate 14 mm deep.
        s = 0.0145 * step  # cell edge
        hw = math.sqrt(3) * s
        rows = int(2 * ry / (1.5 * s)) + 3
        cols = int(2 * rx / hw) + 3
        done = set()
        for r in range(-rows // 2 - 1, rows // 2 + 2):
            for c in range(-cols // 2 - 1, cols // 2 + 2):
                hx = cx + c * hw + (0.5 * hw if r % 2 else 0.0)
                hy = cy + r * 1.5 * s
                corners = [(hx + s * math.cos(math.radians(60 * i + 30)), hy + s * math.sin(math.radians(60 * i + 30)))
                           for i in range(6)]
                for i in range(6):
                    a, b = corners[i], corners[(i + 1) % 6]
                    key = tuple(sorted([(round(a[0], 4), round(a[1], 4)), (round(b[0], 4), round(b[1], 4))]))
                    if key in done:
                        continue
                    done.add(key)
                    if inside(*a) and inside(*b):
                        pa, pb = face_point(*a), face_point(*b)
                        if pa is not None and pb is not None:
                            bar(pa, pb, 0.0028, 0.014)
    elif pattern in ("bars", "slats", "split"):
        pitch = {"bars": 0.045, "slats": 0.022, "split": 0.03}[pattern]
        height = {"bars": 0.013, "slats": 0.0065, "split": 0.009}[pattern]
        deep = {"bars": 0.03, "slats": 0.02, "split": 0.022}[pattern]
        y = cy - ry + 0.5 * pitch
        while y < cy + ry:
            # A blade across, following the face, tilted a little so it sheds water.
            xs = np.linspace(cx - rx, cx + rx, int(2 * rx / (0.02 * step)) + 2)
            pts = [face_point(x, y) if inside(x, y) else None for x in xs]
            for pa, pb in zip(pts, pts[1:]):
                if pa is None or pb is None:
                    continue
                t = norm(pb - pa)
                c = 0.5 * (pa + pb) + np.array([0.0, 0.0, -0.5 * deep])
                up = norm(np.array([0.0, 1.0, 0.18]))
                back = norm(np.cross(t, up))
                if back[2] > 0:
                    back = -back
                flat_box(part, c, np.column_stack([t, up, back]).T, (0.5 * np.linalg.norm(pb - pa), 0.5 * height, 0.5 * deep),
                         lk_bar, faces=(False, False, True, True, True, False))
            y += pitch
        if pattern == "split":
            # The painted bar down the middle, between the two halves.
            pts = [face_point(cx, yy) for yy in np.linspace(cy - ry, cy + ry, 12) if inside(cx, yy)]
            for pa, pb in zip(pts, pts[1:]):
                if pa is not None and pb is not None:
                    flat_box(part, 0.5 * (pa + pb) + np.array([0.0, 0.0, 0.004]), np.eye(3),
                             (0.028, 0.5 * abs(pb[1] - pa[1]) + 0.001, 0.016), L_PAINT,
                             faces=(True, True, False, False, True, False))


def add_front_end(part, surf, design, style, fine):
    """Behind the openings: the duct, the grille bars, and the cooling stack."""
    d = design.d
    W = design.W
    shapes = grille_shapes(design, style)
    if not shapes:
        return
    pattern = style["grille"]["pattern"] if d["grille"] else "closed"
    turbo = style.get("intercooler", False)
    # Where the faces are: the cooling stack stands a hand's width behind the deepest opening.
    rings = []
    zs = []
    for shape, beltY, kind in shapes:
        f = outline(shape, W, beltY, 1)
        ring = _ring(surf, f, 0.965, 96 if fine else 48)
        rings.append((shape, beltY, kind, ring))
        zs += [p[2] for p in ring if p is not None]
    if not zs:
        return
    z_stack = min(zs) - (0.13 if fine else 0.13)
    # The stack covers every opening (and then some), inside the body's width.
    xs, ys = [], []
    for shape, beltY, kind, ring in rings:
        for p in ring:
            if p is not None:
                xs.append(abs(p[0]))
                ys.append(p[1])
    half = min(max(xs) * 1.08 + 0.02, W - 0.12)
    y_lo, y_hi = min(ys) - 0.03, max(ys) + 0.03
    for shape, beltY, kind, ring in rings:
        cx, cy = shape["x"] * W, beltY - shape["y"]
        back = z_stack + 0.003
        if kind == "intake" and turbo:
            back = min(p[2] for p in ring if p is not None) - 0.07  # the intercooler sits up in the intake
        add_duct(part, ring, back, (cx, cy))
        f = outline(shape, W, beltY, 1)
        if kind == "grille":
            lk_bar = look(METAL, (0.06, 0.06, 0.065), 0.35)
            if pattern == "bars":
                lk_bar = L_CHROME if style["grille"].get("chromeSurround") else look(METAL, (0.42, 0.43, 0.45), 0.3)
            add_grille_bars(part, surf, f, shape, W, beltY, pattern, fine, lk_bar)
        else:
            add_grille_bars(part, surf, f, shape, W, beltY, "mesh" if fine else "mesh", fine,
                            look(METAL, (0.05, 0.05, 0.055), 0.4), setback=0.010)
            if turbo:
                iw = min(shape["rx"] * W * 0.82, 0.36)
                iy0, iy1 = cy - shape["ry"] * 0.95, cy + shape["ry"] * 0.95
                zf = back - 0.002
                add_core(part, -iw, iw, iy0 - 0.02, iy1 + 0.02, zf, 0.065, 0.0085, 0.004, L_IC_BAR, L_IC_FIN, fine, tanks=False)
                for sx in (-1.0, 1.0):
                    flat_box(part, (sx * (iw + 0.04), cy, zf - 0.035), np.eye(3), (0.04, 0.5 * (iy1 - iy0) + 0.035, 0.04), L_IC_TANK)
                    tube(part, [(sx * (iw + 0.04), cy + 0.06, zf - 0.05), (sx * (iw + 0.05), cy + 0.16, zf - 0.12),
                                (sx * (iw - 0.02), cy + 0.26, zf - 0.2)], 0.032, L_IC_TANK, sides=12)
    # A/C condenser at the front of the stack, the radiator close behind, then the fan shroud.
    add_core(part, -half, half, y_lo, y_hi, z_stack, 0.016, 0.0095, 0.0024, L_COND_TUBE, L_COND_FIN, fine, tanks=False)
    rz = z_stack - 0.035
    add_core(part, -half + 0.05, half - 0.05, y_lo + 0.01, y_hi - 0.01, rz, 0.032, 0.011, 0.0021, L_CORE_TUBE, L_CORE_FIN,
             fine, tanks=True)
    # Radiator cap and the top hose.
    tube(part, [(half - 0.08, y_hi + 0.02, rz - 0.016), (half - 0.08, y_hi + 0.06, rz - 0.016)], 0.022, L_TANK, sides=12)
    tube(part, [(-half + 0.06, y_hi - 0.02, rz - 0.05), (-half + 0.12, y_hi + 0.03, rz - 0.15), (-0.1, y_hi + 0.04, rz - 0.3)],
         0.019, L_TANK, sides=10)
    sz = rz - 0.06
    flat_box(part, (0.0, 0.5 * (y_lo + y_hi), sz), np.eye(3), (half + 0.02, 0.5 * (y_hi - y_lo) + 0.03, 0.004), L_SHROUD,
             faces=(False, False, False, False, True, False))
    if fine:
        r = min(0.5 * (y_hi - y_lo), 0.5 * half) * 0.9
        for sx in ((-0.5 * half, 0.5 * half) if half > 2.2 * r else (0.0,)):
            add_fan(part, sx, 0.5 * (y_lo + y_hi), sz + 0.03, r)


# --- Headlamps as real lamps -------------------------------------------------------------------
# A modern headlamp is a sealed box behind a clear polycarbonate lens: a black housing, vacuum-
# metallised reflectors, projector modules (a chrome shroud round a thick condenser lens), LED
# light guides for the daytime running lights, an amber indicator, a dark bezel. The body is cut
# away inside the lamp's outline, the housing goes back from the cut, and the lens closes it.

L_LAMP_BASIN = look(PLAIN, (0.05, 0.05, 0.055))       # textured black housing
L_REFLECTOR = look(METAL, (0.80, 0.81, 0.84), 0.10)   # vacuum-metallised reflector
L_LAMP_BEZEL = look(METAL, (0.10, 0.10, 0.11), 0.30)  # the smoked inner bezel
L_PROJ_SHROUD = look(METAL, (0.72, 0.73, 0.76), 0.15)
L_LENS = look(PLAIN, (0.30, 0.31, 0.33))              # the clear outer lens (drawn see-through)
L_TAIL_LENS = look(PLAIN, (0.45, 0.03, 0.03))          # red tinted
LAMP_INNER_COLOURS = {L_REFLECTOR[1], L_LAMP_BEZEL[1], L_PROJ_SHROUD[1]}


def lamp_polygon(f, r, side, n=128):
    return [(f(r, 2 * math.pi * k / n)[0] * side, f(r, 2 * math.pi * k / n)[1]) for k in range(n)]


def in_polygon(x, y, poly):
    inside = False
    n = len(poly)
    j = n - 1
    for i in range(n):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi + 1e-12) + xi:
            inside = not inside
        j = i
    return inside


def lamp_outlines(design, style, end):
    """[(outline, side)] for the headlamps (end = 1) or tail lamps (end = -1)."""
    d = design.d
    if end > 0:
        f = outline(style["head"], design.W, d["noseHeight"], 1)
        return [(f, side) for side in (1.0, -1.0)]
    sh = style["tail"]
    f = outline(sh, design.W, d["tailHeight"], -1)
    return [(f, 1.0)] if sh.get("bar") else [(f, side) for side in (1.0, -1.0)]


def refine_near(part, inner, outer, levels, end=1, on_skin=None):
    """Splits the shell's triangles along a cut's edge (some corner inside the `outer` polygon,
    not all inside the `inner` one, end-view x, y, at the front or back) into 4**levels smaller
    ones, so the cut follows the outline closely without refining what the cut takes away."""
    for _ in range(levels):
        P = part.p
        keep = []
        mids = {}

        def mid(a, b):
            key = (min(a, b), max(a, b))
            if key not in mids:
                p = tuple(0.5 * (P[a][i] + P[b][i]) for i in range(3))
                n = norm(np.array(part.n[a]) + np.array(part.n[b]))
                part.p.append(p)
                part.n.append(tuple(float(v) for v in n))
                part.c.append(part.c[a])
                part.m.append(part.m[a])
                part.uv.append(part.uv[a])
                mids[key] = len(part.p) - 1
            return mids[key]

        boxes = []
        for poly in outer:
            xs = [q[0] for q in poly]
            ys = [q[1] for q in poly]
            boxes.append((min(xs), max(xs), min(ys), max(ys)))
        for a, b, c in part.tris:
            zs = (P[a][2], P[b][2], P[c][2])
            split = False
            if (max(zs) > 0.0 if end > 0 else min(zs) < 0.0):
                xs = (P[a][0], P[b][0], P[c][0])
                ys = (P[a][1], P[b][1], P[c][1])
                for k, (x0, x1, y0, y1) in enumerate(boxes):
                    if min(xs) > x1 or max(xs) < x0 or min(ys) > y1 or max(ys) < y0:
                        continue
                    if all(in_polygon(P[v][0], P[v][1], inner[k]) for v in (a, b, c)):
                        continue
                    if any(in_polygon(P[v][0], P[v][1], outer[k]) for v in (a, b, c)):
                        split = on_skin is None or on_skin(a, b, c)
                        break
            if not split:
                keep.append((a, b, c))
                continue
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            keep += [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
        part.tris = keep


def cut_lamps(body, surf, design, style, r_cut=0.93, levels=2):
    """Takes the paint out of the head and tail lamp openings, after refining the shell there."""
    return sum(_cut_lamps(body, surf, design, style, r_cut, levels, end) for end in (1, -1))


def _cut_lamps(body, surf, design, style, r_cut, levels, end):
    polys = []
    outer = []
    for f, side in lamp_outlines(design, style, end):
        polys.append(lamp_polygon(f, r_cut, side))
        outer.append(lamp_polygon(f, 1.12, side))

    def on_skin(a, b, c):
        """Is the triangle on the outer skin there (what a ray from in front meets first), not
        something deeper (a pickup's bed, the cabin)?"""
        P = body.p
        m = [(P[a][i] + P[b][i] + P[c][i]) / 3.0 for i in range(3)]
        z = _face_z(surf, m[0], m[1], end)
        return z is not None and abs(z - m[2]) < 0.03

    refine_near(body, polys, outer, levels, end, on_skin)
    P = body.p
    N = body.n
    keep = []
    removed = 0
    for tri in body.tris:
        drop = False
        if all(N[v][2] * end > -0.05 and P[v][2] * end > 0.0 for v in tri) and on_skin(*tri):
            for poly in polys:
                if all(in_polygon(P[v][0], P[v][1], poly) for v in tri):
                    drop = True
                    break
        if drop:
            removed += 1
        else:
            keep.append(tri)
    body.tris = keep
    return removed


def dome(part, centre, axis, radius, height, lk, sides=20, rings=4):
    """A shallow spherical cap facing along `axis` (a projector's lens)."""
    c = np.asarray(centre, float)
    ax = norm(np.asarray(axis, float))
    u = norm(np.cross(ax, np.array([0.0, 1.0, 0.0]) if abs(ax[1]) < 0.9 else np.array([1.0, 0.0, 0.0])))
    v = np.cross(ax, u)
    R = (radius ** 2 + height ** 2) / (2 * height)  # the sphere's radius
    start = part.count()
    grid = []
    for ri in range(rings + 1):
        rr_ = radius * ri / rings
        h = math.sqrt(max(R * R - rr_ * rr_, 0.0)) - (R - height)
        row = []
        for s in range(sides):
            a = 2 * math.pi * s / sides
            p = c + ax * h + (u * math.cos(a) + v * math.sin(a)) * rr_
            n = norm(p - (c + ax * (height - R)))
            row.append(part.vertex(p, n, lk))
        grid.append(row)
    for ri in range(rings):
        for s in range(sides):
            s1 = (s + 1) % sides
            part.tri(grid[ri][s], grid[ri + 1][s], grid[ri + 1][s1])
            part.tri(grid[ri][s], grid[ri + 1][s1], grid[ri][s1])
    _orient_range(part, start)


def add_headlights(part, surf, design, style, lens_part=None, fine=True):
    add_lamps(part, surf, design, style, 1, lens_part, fine)


def add_lamps(part, surf, design, style, end, lens_part=None, fine=True):
    """Head (end = 1) or tail (end = -1) lamps, built as real lamps in a cut in the body."""
    d = design.d
    W = design.W
    tail = end < 0
    sh = style["tail"] if tail else style["head"]
    beltY = d["tailHeight"] if tail else d["noseHeight"]
    f = outline(sh, W, beltY, end)
    nproj = 0 if tail else sh.get("projectors", 2)
    drl = ("bar" if sh.get("bar") else "c") if tail else sh.get("drl", "brow")
    cx, cy = sh["x"] * W, beltY - sh["y"]
    rx, ry = sh["rx"] * W, sh["ry"]
    sweep, taper = sh.get("sweep", 0.0), sh.get("taper", 0.0)
    depth = min(0.085, max(0.05, 1.6 * ry))
    around = 96 if fine else 40

    def at(u, v):
        """A point in the lamp's own units (u, v in -1..1), as the outline places it."""
        k = 0.5 * (u + 1.0)
        return cx + rx * u, cy + ry * (v * (1.0 - taper * k)) + sweep * k * k

    def reflector_look(r, a):
        x = math.cos(a) * r
        y = math.sin(a) * r
        if tail:
            if r > 0.86:
                return L_LAMP_BEZEL
            if sh.get("bar"):
                return lamp_look(2) if abs(x) < 0.12 and abs(y) < 0.5 else lamp_look(1)
            if x < -0.35 and y < 0.2:
                return lamp_look(2)    # the reversing light, toward the middle
            return lamp_look(1)        # red: tail and brake
        if y < -0.55 and x > 0.35:
            return lamp_look(3)        # the amber indicator, low on the outer end
        if y < -0.35 or r > 0.86:
            return L_LAMP_BEZEL        # the bezel round the bottom and edge
        return L_REFLECTOR

    for _, side in lamp_outlines(design, style, end):
        # The housing lip round the cut, a black band just under the lens.
        lay_patch(part, surf, f, lambda r, a: L_HOUSING if r > 0.86 else None, end, rings=14, around=around, lift=0.0025,
                  side=side)
        # The housing: walls from the cut straight back, closing in a little.
        ring = _ring(surf, f, 0.88, around, side, end)
        pts = [p for p in ring if p is not None]
        if len(pts) < 8:
            continue
        centre = np.mean(np.array(pts), axis=0)
        back = []
        for p in ring:
            if p is None:
                back.append(None)
                continue
            q = centre + (p - centre) * 0.86
            back.append(np.array([q[0], q[1], p[2] - end * depth]))
        n = len(ring)
        for k in range(n):
            a, b = ring[k], ring[(k + 1) % n]
            a2, b2 = back[k], back[(k + 1) % n]
            if a is None or b is None or a2 is None or b2 is None:
                continue
            mid = 0.25 * (a + b + a2 + b2)
            inward = norm(np.array([centre[0] - mid[0], centre[1] - mid[1], 0.0]) + 1e-6)
            vs = [part.vertex(p, inward, L_LAMP_BASIN) for p in (a, b, b2, a2)]
            part.tri(vs[0], vs[1], vs[2])
            part.tri(vs[0], vs[2], vs[3])
        # The reflector bowl at the back: deepest in the middle, bezel and indicator round it.
        rings_n = 8 if fine else 3
        bc = np.mean(np.array([p for p in back if p is not None]), axis=0)
        start = part.count()
        grid = []
        for ri in range(rings_n + 1):
            r = ri / rings_n
            row = []
            for k in range(n):
                q = back[k] if back[k] is not None else bc
                p = bc + (q - bc) * r
                p = p + np.array([0.0, 0.0, -end * 0.018 * (1.0 - r * r)])
                row.append(p)
            grid.append(row)
        for ri in range(rings_n):
            for k in range(n):
                k1 = (k + 1) % n
                a = 2 * math.pi * (k + 0.5) / n
                lk = reflector_look((ri + 0.5) / rings_n, a)
                q = [grid[ri][k], grid[ri][k1], grid[ri + 1][k1], grid[ri + 1][k]]
                nn = norm(np.cross(q[1] - q[0], q[2] - q[0]) + np.cross(q[2] - q[0], q[3] - q[0]))
                if nn[2] * end < 0:
                    nn = -nn
                vs = [part.vertex(p, nn, lk) for p in q]
                part.tri(vs[0], vs[1], vs[2])
                part.tri(vs[0], vs[2], vs[3])
        _orient_range(part, start)

        # Projector modules along the lamp: a chrome shroud, a dark flange, the lens.
        for k in range(nproj):
            u = -0.55 + 1.1 * (k + 0.5) / nproj if nproj > 1 else 0.0
            x, y = at(u, 0.05)
            x *= side
            zf = _face_z(surf, x, y)
            if zf is None:
                continue
            kk = 0.5 * (u + 1.0)
            rp = min(0.62 * ry * (1.0 - taper * kk), 0.42 * rx * 1.1 / max(nproj, 1), 0.04)
            front = zf - 0.012
            tube(part, [(x, y, front), (x, y, front - 0.045)], [rp * 1.18, rp * 1.05], L_PROJ_SHROUD, sides=24 if fine else 10)
            if fine:
                tube(part, [(x, y, front + 0.001), (x, y, front - 0.002)], rp * 1.32, L_LAMP_BEZEL, sides=24)
            dome(part, (x, y, front - 0.001), (0.0, 0.0, 1.0), rp, rp * 0.3, lamp_look(0), sides=24 if fine else 10,
                 rings=4 if fine else 2)

        # Multi-element LED headlamps: a row of small square cells, each a chrome reflector
        # pocket with its LED chip and a tiny lens, black fins between them (style "leds": N).
        nled = 0 if tail else sh.get("leds", 0)
        for k in range(nled):
            u = -0.62 + 1.24 * (k + 0.5) / nled
            x, y = at(u, -0.1)
            x *= side
            zf = _face_z(surf, x, y)
            if zf is None:
                continue
            kk = 0.5 * (u + 1.0)
            cw = min(0.5 * rx * 1.24 / nled, 0.024)
            ch = min(0.32 * ry * (1.0 - taper * kk), 0.02)
            front = zf - 0.012
            depth = 0.016
            mid = front - depth * 0.5
            B = np.eye(3)
            flat_box(part, (x, y, front - depth), B, (cw, ch, 0.001), L_PROJ_SHROUD)          # the back of the pocket
            for sy in (1.0, -1.0):                                                            # its top and bottom
                flat_box(part, (x, y + sy * ch, mid), B, (cw, 0.001, depth * 0.5), L_PROJ_SHROUD)
            for sx in (1.0, -1.0):                                                            # the fins either side
                flat_box(part, (x + sx * cw, y, mid), B, (0.0012, ch * 1.08, depth * 0.5 + 0.001), L_LAMP_BASIN)
            if fine:
                flat_box(part, (x, y, front - depth + 0.003), B, (cw * 0.28, ch * 0.28, 0.0015), L_LAMP_BEZEL)  # the chip's board
            flat_box(part, (x, y, front - depth + 0.005), B, (cw * 0.16, ch * 0.16, 0.0012), lamp_look(0))  # the LED
            dome(part, (x, y, front - 0.004), (0.0, 0.0, 1.0), min(cw, ch) * 0.7, min(cw, ch) * 0.25, lamp_look(0),
                 sides=16 if fine else 8, rings=3 if fine else 1)
        if not tail and sh.get("indicatorStrip"):
            # A sequential amber strip along the bottom edge of the lamp.
            strip = []
            for t in np.linspace(-0.7, 0.7, 20):
                x, y = at(t, -0.72)
                zf = _face_z(surf, x * side, y)
                if zf is not None:
                    strip.append((x * side, y, zf - 0.014))
            if len(strip) > 2:
                tube(part, strip, 0.0032, lamp_look(3), sides=8 if fine else 4)

        # LED light guides (the daytime running lights).
        path = []
        if drl == "brow":
            path = [f(0.74, a) for a in np.linspace(0.12 * math.pi, 0.88 * math.pi, 24)]
        elif drl == "ring":
            path = [f(0.76, a) for a in np.linspace(0.0, 2 * math.pi, 49)]
        elif drl == "c" and tail:   # a light guide round the outer half of a tail lamp
            path = [f(0.74, a) for a in np.linspace(-0.5 * math.pi, 0.5 * math.pi, 24)]
        elif drl == "bar":
            ends = [f(0.6, a) for a in (0.0, math.pi)]
            path = [(ends[1][0] + (ends[0][0] - ends[1][0]) * t, ends[0][1]) for t in np.linspace(0.0, 1.0, 24)]
        elif drl == "c":
            path = [f(0.76, a) for a in np.linspace(-0.55 * math.pi, 0.55 * math.pi, 24)]
        guide = []
        for x, y in path:
            zf = _face_z(surf, x * side, y, end)
            if zf is not None:
                guide.append((x * side, y, zf - end * 0.016))
        if len(guide) > 2:
            tube(part, guide, 0.0042, lamp_look(1 if tail else 0), sides=10 if fine else 5)
            tube(part, [(p[0], p[1] - 0.006, p[2] - end * 0.004) for p in guide], 0.0055, L_LAMP_BEZEL, sides=6, caps=False)

        # The clear outer lens over all of it.
        if lens_part is not None:
            lens = L_TAIL_LENS if tail else L_LENS
            lay_patch(lens_part, surf, f, lambda r, a: lens if r < 0.93 else None, end, rings=14, around=around, lift=0.004,
                      side=side)


FONT_5X7 = {
    "0": ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    "2": ["01110", "10001", "00001", "00010", "00100", "01000", "11111"],
    "3": ["11111", "00010", "00100", "00010", "00001", "10001", "01110"],
    "4": ["00010", "00110", "01010", "10010", "11111", "00010", "00010"],
    "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    "6": ["00110", "01000", "10000", "11110", "10001", "10001", "01110"],
    "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    "8": ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
    "9": ["01110", "10001", "10001", "01111", "00001", "00010", "01100"],
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    "C": ["01110", "10001", "10000", "10000", "10000", "10001", "01110"],
    "D": ["11100", "10010", "10001", "10001", "10001", "10010", "11100"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "F": ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    "G": ["01110", "10001", "10000", "10111", "10001", "10001", "01111"],
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "J": ["00111", "00010", "00010", "00010", "00010", "10010", "01100"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "N": ["10001", "10001", "11001", "10101", "10011", "10001", "10001"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "V": ["10001", "10001", "10001", "10001", "10001", "01010", "00100"],
    "W": ["10001", "10001", "10001", "10101", "10101", "10101", "01010"],
    "X": ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
    "Y": ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
    "Z": ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
    "I": ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "Q": ["01110", "10001", "10001", "10001", "10101", "10010", "01101"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    "'": ["00100", "00100", "01000", "00000", "00000", "00000", "00000"],
    " ": ["00000"] * 7,
}


def stamp_text(part, origin, right, up, n, text, h, raise_, lk, align=0.0):
    """Raised block letters (5 x 7) standing `raise_` off a surface: centred on `origin` when
    align = 0, starting there when -1, ending there when 1."""
    px = h / 7.0
    adv = 6.0 * px
    total = adv * len(text) - px
    x0 = -0.5 * total - 0.5 * align * total
    for k, ch in enumerate(text.upper()):
        rows = FONT_5X7.get(ch, FONT_5X7[" "])
        for ri, row in enumerate(rows):
            ci = 0
            while ci < 5:
                if row[ci] != "1":
                    ci += 1
                    continue
                cj = ci
                while cj < 5 and row[cj] == "1":
                    cj += 1
                cx = x0 + k * adv + 0.5 * (ci + cj) * px
                cy = 0.5 * h - (ri + 0.5) * px
                centre = origin + right * cx + up * cy + n * (0.5 * raise_)
                flat_box(part, centre, (right, up, n), (0.5 * (cj - ci) * px, 0.5 * px, 0.5 * raise_), lk,
                         faces=(True, True, True, True, True, False))
                ci = cj


def plate_text(seed):
    """A Kaskaw passenger plate: two letters, a space, five digits (no I, O or Q: they read as 1 and 0)."""
    rng = np.random.default_rng(seed)
    letters = "ABCDEFGHJKLMNPRSTUVWXYZ"
    return "".join(rng.choice(list(letters), 2)) + " " + "".join(str(int(v)) for v in rng.integers(0, 10, 5))


def add_plate(part, surf, design, end, y, seed=7):
    """A Kaskaw plate (30 x 15 cm): white, the state's name in the blue band across the top, the
    number stamped in dark blue across the middle, a thin border."""
    text = plate_text(seed + int(design.W * 1000))
    band_text = "KASKAW"
    # Characters 6.6 cm tall, 3.6 cm advance (as real plates are: ~70 mm tall).
    ch, adv, cw = 0.066, 0.034, 0.026

    # The plate's plane, from its middle: a flat stamped sheet on a dark backing.
    c, n = surf.hit(np.array([0.0, y, end * 4.0]), np.array([0.0, 0.0, -end]))
    if c is None:
        return
    # Stands off on its bracket clear of the grille surround and the intake's trim ring (lifted up
    # to 12 mm), which would otherwise cut across the number.
    face = c + n * 0.016
    right = norm(np.cross(np.array([0.0, 1.0, 0.0]), n))  # across the plate as you face it
    up = norm(np.cross(n, right))
    flat_box(part, face - n * 0.008, (right, up, n), (0.159, 0.082, 0.008), L_TRIM)  # the bracket behind it
    flat_box(part, face + up * (-0.012), (right, up, n), (0.152, 0.064, 0.0004), look(PLAIN, PLATE),
             faces=(True, True, True, True, True, False))
    flat_box(part, face + up * 0.064, (right, up, n), (0.152, 0.012, 0.0004), look(PLAIN, PLATE_BAND),
             faces=(True, True, True, True, True, False))
    # The embossed rim round the edge.
    for cy_, hx, hy in ((0.0745, 0.149, 0.0015), (-0.0745, 0.149, 0.0015)):
        flat_box(part, face + up * cy_ + n * 0.0009, (right, up, n), (hx, hy, 0.0005), look(PLAIN, (0.08, 0.12, 0.3)),
                 faces=(True, True, True, True, True, False))
    for cx_ in (0.1495, -0.1495):
        flat_box(part, face + right * cx_ + n * 0.0009, (right, up, n), (0.0015, 0.0745, 0.0005), look(PLAIN, (0.08, 0.12, 0.3)),
                 faces=(True, True, True, True, True, False))
    face = face + n * 0.0004

    def stamp(s, x0, y0, h, adv_, w, lk_, raise_):
        """Raised characters: each run of lit pixels in a row is one small block."""
        px, py = w / 5.0, h / 7.0
        for k, chr_ in enumerate(s):
            rows = FONT_5X7.get(chr_, FONT_5X7[" "])
            for ri, row in enumerate(rows):
                ci = 0
                while ci < 5:
                    if row[ci] != "1":
                        ci += 1
                        continue
                    cj = ci
                    while cj < 5 and row[cj] == "1":
                        cj += 1
                    cx = x0 + k * adv_ + (0.5 * (ci + cj)) * px
                    cy = y0 - (ri + 0.5) * py
                    centre = face + right * cx + up * cy + n * (0.5 * raise_)
                    flat_box(part, centre, (right, up, n), (0.5 * (cj - ci) * px, 0.5 * py, 0.5 * raise_), lk_,
                             faces=(True, True, True, True, True, False))
                    ci = cj

    stamp(text, -0.5 * adv * len(text) + 0.5 * (adv - cw), 0.035, ch, adv, cw, look(PLAIN, (0.06, 0.08, 0.22)), 0.0012)
    stamp(band_text, -0.5 * 0.016 * len(band_text), 0.069, 0.017, 0.016, 0.011, look(PLAIN, (0.92, 0.92, 0.9)), 0.0005)


def add_badges(part, surf, design, style):
    """The maker's emblem on the nose and the tail (a chrome oval ring on a black base with the
    maker's initial raised in chrome), and the model's name in chrome letters on the tail."""
    d = design.d
    W = design.W
    initial = next((ch for ch in d["make"].upper() if ch in FONT_5X7 and ch != " "), "R")
    for end, y in ((1, d["noseHeight"] - 0.11), (-1, d["deckHeight"] - 0.09)):
        c, n = surf.hit(np.array([0.0, y, end * 4.0]), np.array([0.0, 0.0, -end]))
        if c is None:
            continue
        right = norm(np.cross(np.array([0.0, 1.0, 0.0]), n))
        up = norm(np.cross(n, right))
        rx, ry = 0.045, 0.033
        base = c + n * 0.004
        # The black base, an oval plate.
        ring_pts = [base + right * rx * math.cos(a) + up * ry * math.sin(a) for a in np.linspace(0, 2 * math.pi, 41)[:-1]]
        start = part.count()
        centre_v = part.vertex(base + n * 0.002, n, look(PLAIN, (0.015, 0.015, 0.02)))
        rim_v = [part.vertex(p + n * 0.002, n, look(PLAIN, (0.015, 0.015, 0.02))) for p in ring_pts]
        for k in range(len(rim_v)):
            part.tri(centre_v, rim_v[k], rim_v[(k + 1) % len(rim_v)])
        _orient_range(part, start)
        # The chrome ring round it, and the initial.
        tube(part, [p + n * 0.003 for p in ring_pts] + [ring_pts[0] + n * 0.003], 0.0035, L_CHROME, sides=8, caps=False)
        stamp_text(part, base + n * 0.002, right, up, n, initial, 0.040, 0.0035, L_CHROME)
    # The model's name across the tail, on the right as you look at it.
    name = d["model"].upper()
    y = d["deckHeight"] - 0.13
    x = -0.42 * W
    c, n = surf.hit(np.array([x, y, -4.0]), np.array([0.0, 0.0, 1.0]))
    if c is not None and abs(n[2]) > 0.4:
        right = norm(np.cross(np.array([0.0, 1.0, 0.0]), n))
        up = norm(np.cross(n, right))
        stamp_text(part, c + n * 0.0005, right, up, n, name, 0.022, 0.003, L_CHROME, align=0.0)


def side_point(surf, x_sign, y, z):
    p, n = surf.hit(np.array([x_sign * 3.0, y, z]), np.array([-x_sign, 0.0, 0.0]))
    return p, n


def add_handles(part, surf, design):
    d = design.d
    zs = [d["doorMiddleZ"] - 0.12]
    if not d["twoDoors"]:
        zs.append(d["doorRearZ"] - 0.11)
    else:
        zs = [d["doorMiddleZ"] - 0.16]
    for z in zs:
        y = 0.5 * (d["beltFront"] + d["beltRear"]) - 0.085
        for sx in (1.0, -1.0):
            p, n = side_point(surf, sx, y, z)
            if p is None:
                continue
            # A recess (dark pocket) and the handle bar proud of it.
            B = np.column_stack([np.array([0, 0, 1.0]), np.array([0, 1.0, 0]), n])
            superquadric(part, p - n * 0.002, (0.07, 0.022, 0.006), look(PLAIN, (0.05, 0.05, 0.05)), basis=B,
                         e1=0.3, e2=0.3, nu=16, nv=6)
            superquadric(part, p + n * 0.012, (0.075, 0.014, 0.01),
                         L_CHROME if d["chromeTrim"] else look(PAINT, (0.9, 0.9, 0.9)), basis=B, e1=0.4, e2=0.4,
                         nu=16, nv=8)


def add_mirrors(part, surf, design):
    d = design.d
    z = d["windshieldZ"] - 0.1
    sec = design.at(z)
    belt = sec[2]
    for sx in (1.0, -1.0):
        p, n = side_point(surf, sx, belt - 0.02, z)
        if p is None:
            continue
        x0 = p[0]
        # Stalk from the door's window corner, then the housing (painted, rounded) with the glass at its back.
        tube(part, [p + np.array([0, 0.0, 0.0]), np.array([x0 + sx * 0.05, belt + 0.06, z - 0.01])], 0.014,
             look(PLAIN, (0.03, 0.03, 0.03)), sides=8)
        c = np.array([x0 + sx * 0.1, belt + 0.1, z - 0.02])
        superquadric(part, c, (0.085, 0.06, 0.055), L_PAINT, e1=0.45, e2=0.5, nu=24, nv=12,
                     cut=lambda q: q[2] < -0.045)
        # The glass, set in the housing's open back.
        superquadric(part, c + np.array([0, 0, -0.032]), (0.077, 0.052, 0.004), look(METAL, (0.8, 0.82, 0.85), 0.02),
                     e1=0.35, e2=0.35, nu=20, nv=6)
        superquadric(part, c + np.array([0, -0.055, -0.01]), (0.05, 0.004, 0.012), lamp_look(3), e1=0.5, e2=0.5,
                     nu=12, nv=4)  # indicator repeater under the housing


def add_wipers(part, design):
    d = design.d
    z = d["windshieldZ"] + 0.015
    y = d["cowlHeight"] + 0.012
    for x0, length in ((0.42, 0.62), (-0.12, 0.66)):
        a = math.radians(10)
        p0 = np.array([x0, y, z])
        p1 = p0 + np.array([-math.cos(a) * length, 0.02, -0.03])
        tube(part, [p0, p1], 0.006, L_TRIM, sides=6)


def wheel_bump(d, front):
    """How far (m) a wheel can rise from rest: the game's suspension (Vehicle.cpp) from the
    design's travel and spring rate (see check_wheels.travel_of)."""
    import check_wheels
    return check_wheels.travel_of(d, front)[0]


def add_arch_liners(part, design, fine):
    """Black wheel wells: a drum over each wheel, inside the arch, as deep as the wheel can rise
    (a real wheelhouse runs well up inside the fender: the tyre at full bump still clears it by
    the same gap it shows under the arch at rest)."""
    d = design.d
    R = d["archRadius"] - 0.01
    W = design.W
    n = 28 if fine else 10
    for az, front in ((d["frontAxleZ"], True), (d["rearAxleZ"], False)):
        rise = wheel_bump(d, front)
        for sx in (1.0, -1.0):
            x0, x1 = sx * (W - 0.36), sx * (W - 0.02)
            pos = np.zeros((2, n + 1, 3))
            nrm = np.zeros_like(pos)
            for k in range(n + 1):
                a = math.pi * k / n
                yz = np.array([d["wheelRadius"] + (R + rise) * math.sin(a), az + R * math.cos(a)])
                for r, x in enumerate((x0, x1)):
                    pos[r, k] = (x, yz[0], yz[1])
                    nrm[r, k] = (0, -math.sin(a), -math.cos(a))
            add_grid(part, pos, nrm, [[look(PLAIN, TYRE_WELL)] * n])
            add_grid(part, pos, -nrm, [[look(PLAIN, TYRE_WELL)] * n], flip=True)


def add_exhaust(part, design):
    d = design.d
    if d["electric"]:
        return
    z = -design.L * 0.5 + 0.06
    y = d["bumperRear"] - 0.02
    xs = [0.45] if d["style"] in ("hatchback", "pickup", "suv") else [0.5, -0.5]
    if d["style"] == "muscle":
        xs = [0.55, 0.45, -0.45, -0.55]
    for x in xs:
        tube(part, [np.array([x, y, z + 0.15]), np.array([x, y, z - 0.01])], 0.038, L_CHROME, sides=16)
        tube(part, [np.array([x, y, z - 0.005]), np.array([x, y, z + 0.05])], 0.03, look(PLAIN, (0.01, 0.01, 0.01)),
             sides=16, caps=True)


def add_extras(part, surf, design, style):
    d = design.d
    W = design.W
    if style["spoiler"] and d["trunkLid"]:
        z = -design.L * 0.5 + 0.12
        y = d["tailHeight"] + 0.035
        superquadric(part, (0, y + 0.035, z), (W * 0.82, 0.012, 0.09), L_PAINT, e1=0.2, e2=0.4, nu=32, nv=6)
        for sx in (0.62, -0.62):
            superquadric(part, (sx, y, z + 0.01), (0.02, 0.04, 0.05), L_PAINT, e1=0.4, e2=0.4, nu=10, nv=6)
    if style["hoodScoop"]:
        z = d["windshieldZ"] + 0.55
        sec = design.at(z)
        superquadric(part, (0, sec[3] + 0.01, z), (0.25, 0.035, 0.3), L_PAINT, e1=0.35, e2=0.35, nu=24, nv=10,
                     cut=lambda q: q[1] < -0.02)
        box(part, (-0.2, sec[3] + 0.005, z + 0.27), (0.2, sec[3] + 0.035, z + 0.3), look(PLAIN, (0.005, 0.005, 0.005)))
    if style["roofRails"]:
        for sx in (1.0, -1.0):
            pts = []
            for k in range(11):
                z = d["roofBackZ"] - 0.1 + (d["roofFrontZ"] + 0.08 - (d["roofBackZ"] - 0.1)) * k / 10
                sec = design.at(z)
                pts.append(np.array([sx * sec[5] * 0.88, sec[3] + 0.035, z]))
            tube(part, pts, 0.014, look(METAL, (0.12, 0.12, 0.13), 0.3), sides=8)
    # Antenna fin on the roof.
    z = d["roofBackZ"] + 0.06
    sec = design.at(z)
    superquadric(part, (0, sec[3] + 0.025, z), (0.025, 0.03, 0.08), L_PAINT, e1=0.6, e2=0.6, nu=12, nv=8,
                 cut=lambda q: q[1] < -0.025)


def _side_x(surf, y, z, side):
    p, _ = surf.hit(np.array([side * 3.0, y, z]), np.array([-side, 0.0, 0.0]))
    return None if p is None else float(p[0])


L_STEEL = look(PLAIN, (0.032, 0.032, 0.034))           # textured black powder coat
L_SHACKLE = look(PAINT, (0.62, 0.04, 0.03))            # red D-rings
L_WINCH_ROPE = look(PLAIN, (0.22, 0.2, 0.17))          # synthetic rope on the drum


def add_offroad(part, surf, design, style):
    """An off-roader's kit (style "offroad"): black fender flares over the arches, a steel winch
    bumper with red shackles, a rear steel bumper, rock sliders under the doors, an LED light bar
    over the windscreen, a sport bar in the bed."""
    kit = style.get("offroad")
    if not kit:
        return
    d = design.d
    W = design.W
    L = design.L
    # --- Fender flares: a wide black lip following each arch, standing out from the body.
    flare = kit.get("flares", 0.0)
    if flare > 0.0:
        R = d["archRadius"]
        for az in (d["frontAxleZ"], d["rearAxleZ"]):
            for side in (1.0, -1.0):
                n = 22
                for k in range(n):
                    a0, a1 = math.pi * (0.02 + 0.96 * k / n), math.pi * (0.02 + 0.96 * (k + 1) / n)
                    am = 0.5 * (a0 + a1)
                    rad = np.array([0.0, math.sin(am), math.cos(am)])
                    tan = np.array([0.0, math.cos(am), -math.sin(am)])
                    c = np.array([0.0, d["wheelRadius"], az]) + rad * (R + 0.045)
                    x = _side_x(surf, c[1], c[2], side)
                    if x is None:
                        x = side * W
                    seg = R * (a1 - a0) * 0.5 + 0.004
                    B = np.column_stack([np.array([1.0, 0.0, 0.0]), rad, tan])
                    # the lip: out past the body, rounded over by a second thinner step
                    flat_box(part, (x + side * (flare * 0.5 - 0.01), c[1], c[2]), B, (flare * 0.5 + 0.01, 0.05, seg), L_CLAD)
                    flat_box(part, (x + side * (flare - 0.005), c[1] - rad[1] * 0.06, c[2] - rad[2] * 0.06), B,
                             (0.008, 0.02, seg), L_CLAD)
                    # bolts along the flare every few segments
                    if k % 4 == 2:
                        bp = np.array([x + side * (flare + 0.005), c[1] + rad[1] * 0.02, c[2] + rad[2] * 0.02])
                        superquadric(part, bp, (0.006, 0.006, 0.006), look(METAL, (0.3, 0.3, 0.32), 0.4), e1=0.6, e2=0.6, nu=6, nv=4)
    # --- Front winch bumper.
    if kit.get("winchBumper"):
        zf = L * 0.5 + 0.02
        y0, y1 = d["bumperFront"] - 0.2, d["bumperFront"] + 0.08
        hw = W * 0.96
        X = np.array([1.0, 0.0, 0.0]); Y = np.array([0.0, 1.0, 0.0]); Z = np.array([0.0, 0.0, 1.0])
        B = np.column_stack([X, Y, Z])
        flat_box(part, (0.0, 0.5 * (y0 + y1), zf), B, (hw, 0.5 * (y1 - y0), 0.09), L_STEEL)
        # plate bumper faces: a top plate raked back, a skid plate tucked up under the nose (approach angle)
        for (yy, ang, depth) in ((y1, 0.35, 0.11), (y0, -0.62, 0.16)):
            Yt = np.array([0.0, math.cos(ang), -math.sin(ang)])
            Zt = np.array([0.0, math.sin(ang), math.cos(ang)])
            Bt = np.column_stack([X, Yt, Zt])
            off = depth * 0.5 * (1 if ang > 0 else -1)
            flat_box(part, (0.0, yy + off * 0.4, zf - 0.03 + (0.0 if ang > 0 else -0.04)), Bt, (hw - 0.06, 0.006, depth), L_STEEL)
        # a centre hoop over the winch: two uprights and a bent tube, welded to the top plate
        hoop_y = y1 + 0.27
        hp = [np.array([-0.34, y1, zf + 0.02]), np.array([-0.32, hoop_y - 0.05, zf + 0.0]),
              np.array([-0.26, hoop_y, zf - 0.02]), np.array([0.26, hoop_y, zf - 0.02]),
              np.array([0.32, hoop_y - 0.05, zf + 0.0]), np.array([0.34, y1, zf + 0.02])]
        tube(part, hp, 0.022, L_STEEL, sides=12)
        # angled wings swept back at the ends
        for side in (1.0, -1.0):
            wing = norm(np.array([side * 0.55, 0.0, -1.0]))
            Bw = np.column_stack([np.cross(Y, wing) * side, Y, wing])
            flat_box(part, (side * (hw + 0.04), 0.5 * (y0 + y1) + 0.05, zf - 0.12), Bw, (0.05, 0.5 * (y1 - y0) - 0.06, 0.14), L_STEEL)
            # D-ring shackles on tabs
            tab = np.array([side * 0.42, y1 - 0.06, zf + 0.1])
            flat_box(part, tab, B, (0.012, 0.045, 0.03), L_STEEL)
            pts = [tab + np.array([0.0, 0.05 * math.cos(t), 0.04 + 0.045 * math.sin(t)]) for t in np.linspace(-math.pi * 0.5, math.pi * 1.5, 13)]
            tube(part, pts, 0.011, L_SHACKLE, sides=8, caps=False)
            # skid lights: small round LED pods in the bumper face
            lp = np.array([side * 0.62, 0.5 * (y0 + y1), zf + 0.092])
            tube(part, [lp, lp + Z * 0.025], 0.045, L_STEEL, sides=16)
            tube(part, [lp + Z * 0.024, lp + Z * 0.028], 0.038, lamp_look(0), sides=16)
        # the winch: a drum across the recess in the middle, the fairlead plate and the hook
        cy = 0.5 * (y0 + y1)
        flat_box(part, (0.0, cy, zf + 0.02), B, (0.27, 0.085, 0.085), look(PLAIN, (0.01, 0.01, 0.011)))  # recess
        tube(part, [np.array([-0.24, cy, zf + 0.03]), np.array([0.24, cy, zf + 0.03])], 0.06, L_STEEL, sides=18)
        tube(part, [np.array([-0.15, cy, zf + 0.03]), np.array([0.15, cy, zf + 0.03])], 0.066, L_WINCH_ROPE, sides=18)
        flat_box(part, (0.0, cy, zf + 0.1), B, (0.13, 0.05, 0.008), look(METAL, (0.62, 0.63, 0.65), 0.3))  # hawse fairlead
        hook = [np.array([0.0, cy + 0.03 * math.cos(t), zf + 0.13 + 0.03 * math.sin(t)]) for t in np.linspace(0.3, 5.5, 10)]
        tube(part, hook, 0.008, L_SHACKLE, sides=8)
    # --- Rear steel bumper.
    if kit.get("rearBumper"):
        zr = -L * 0.5 - 0.02
        y = d["bumperRear"] - 0.06
        B = np.eye(3)
        flat_box(part, (0.0, y, zr), B, (W * 0.95, 0.09, 0.07), L_STEEL)
        flat_box(part, (0.0, y + 0.095, zr + 0.01), B, (W * 0.9, 0.006, 0.06), look(PLAIN, (0.02, 0.02, 0.022)))  # step pad
        flat_box(part, (0.0, y - 0.04, zr - 0.09), B, (0.05, 0.05, 0.05), L_STEEL)  # hitch receiver
        for side in (1.0, -1.0):
            tab = np.array([side * 0.55, y - 0.05, zr - 0.08])
            pts = [tab + np.array([0.0, 0.045 * math.cos(t), -0.04 * math.sin(t)]) for t in np.linspace(-math.pi * 0.5, math.pi * 1.5, 13)]
            tube(part, pts, 0.01, L_SHACKLE, sides=8, caps=False)
    # --- Rock sliders: a steel tube under each door on three legs.
    if kit.get("rockSliders"):
        z0 = d["frontAxleZ"] - d["archRadius"] - 0.08
        z1 = d["rearAxleZ"] + d["archRadius"] + 0.08
        y = d["clearance"] + 0.05
        for side in (1.0, -1.0):
            x = _side_x(surf, d["clearance"] + 0.14, 0.5 * (z0 + z1), side)
            x = (x if x is not None else side * W) + side * 0.05
            tube(part, [np.array([x, y, z0]), np.array([x, y, z1])], 0.035, L_STEEL, sides=12)
            tube(part, [np.array([x - side * 0.03, y + 0.045, z0]), np.array([x - side * 0.03, y + 0.045, z1])], 0.02, L_STEEL, sides=10)
            for z in np.linspace(z0 + 0.15, z1 - 0.15, 3):
                tube(part, [np.array([x, y, z]), np.array([x - side * 0.2, y + 0.06, z])], 0.022, L_STEEL, sides=8)
    # --- LED light bar over the windscreen: a housing on two brackets, a row of cells behind a lens.
    if kit.get("lightBar"):
        z = d["roofFrontZ"] - 0.06
        sec = design.at(z)
        y = sec[3] + 0.07
        span = min(sec[5] * 0.95, 0.7)
        B = np.eye(3)
        flat_box(part, (0.0, y, z), B, (span, 0.045, 0.05), L_STEEL)
        flat_box(part, (0.0, y, z + 0.051), B, (span - 0.01, 0.034, 0.002), L_LENS)
        n = 20
        for k in range(n):
            xc = -span + 0.02 + (2 * span - 0.04) * (k + 0.5) / n
            superquadric(part, (xc, y, z + 0.044), (0.024, 0.026, 0.005), L_REFLECTOR, e1=0.5, e2=0.5, nu=8, nv=4)
            superquadric(part, (xc, y, z + 0.048), (0.009, 0.009, 0.003), lamp_look(0), e1=0.6, e2=0.6, nu=8, nv=4)
        for side in (1.0, -1.0):
            p0 = np.array([side * (span - 0.08), y - 0.04, z])
            p1 = np.array([side * (span - 0.06), sec[3] + 0.005, z - 0.12])
            tube(part, [p0, p1], 0.012, L_STEEL, sides=8)
    # --- Sport bar in the bed: a hoop just behind the cab with two braces.
    if kit.get("sportBar") and d["bed"]:
        zb = d["backlightZ"] - 0.25
        sec = design.at(zb)
        y0 = sec[2] - 0.02
        y1 = y0 + 0.42
        hw = W * 0.78
        hoop = [np.array([-hw, y0, zb]), np.array([-hw, y1 - 0.08, zb]), np.array([-hw + 0.08, y1, zb]),
                np.array([hw - 0.08, y1, zb]), np.array([hw, y1 - 0.08, zb]), np.array([hw, y0, zb])]
        tube(part, hoop, 0.035, L_STEEL, sides=14)
        for side in (1.0, -1.0):
            tube(part, [np.array([side * hw, y1 - 0.1, zb]), np.array([side * hw, y0, zb - 0.55])], 0.028, L_STEEL, sides=12)
        # two round lamps on top of the hoop, aimed forward
        for side in (1.0, -1.0):
            lp = np.array([side * 0.35, y1 + 0.07, zb])
            tube(part, [lp - np.array([0, 0, 0.04]), lp + np.array([0, 0, 0.03])], 0.06, L_STEEL, sides=16)
            tube(part, [lp + np.array([0, 0, 0.029]), lp + np.array([0, 0, 0.034])], 0.052, lamp_look(0), sides=16)


def add_aero(part, surf, design, style):
    """A supercar's aero (style "aero"): a carbon splitter with end plates and canards, intakes
    ahead of the rear wheels with slats, engine-cover louvres, a diffuser with strakes, a wing on
    swan-neck struts, hexagonal exhaust tips."""
    aero = style.get("aero")
    if not aero:
        return
    d = design.d
    W, L = design.W, design.L
    carbon = look(METAL, (0.05, 0.05, 0.056), 0.22)
    black = look(PLAIN, (0.012, 0.012, 0.014))
    zf, zr = L * 0.5, -L * 0.5
    # --- The splitter: a carbon blade under the nose, end plates, two canards a side.
    if aero.get("splitter", True):
        y = d["bumperFront"] - 0.015
        nose = _face_z(surf, 0.0, y + 0.03) or zf - 0.02
        hw = W * 0.44
        pts = []
        for x in np.linspace(-hw, hw, 21):
            zz = _face_z(surf, x, y + 0.03)
            pts.append((x, zz if zz is not None else nose - 0.1))
        for (x0, z0), (x1, z1) in zip(pts[:-1], pts[1:]):
            zc = 0.5 * (z0 + z1)
            flat_box(part, (0.5 * (x0 + x1), y, zc - 0.07 + 0.045), np.eye(3), (0.5 * (x1 - x0) + 0.002, 0.006, 0.075), carbon)
        for sx in (1.0, -1.0):
            x = sx * hw
            zz = _face_z(surf, x * 0.98, y + 0.04) or nose - 0.1
            flat_box(part, (x, y + 0.04, zz - 0.02), np.eye(3), (0.005, 0.045, 0.09), carbon)  # the end plate
            for k, (yy, ln) in enumerate(((y + 0.09, 0.1), (y + 0.15, 0.08))):                # canards
                xc = sx * (W * 0.47 - 0.02 * k)
                zc = _face_z(surf, xc * 0.97, yy) or zz
                ang = norm(np.array([0.0, 0.25, 1.0]))
                B = np.column_stack([np.array([1.0, 0.0, 0.0]), norm(np.cross(ang, [1.0, 0.0, 0.0])), ang])
                flat_box(part, (xc, yy, zc - 0.03), B, (ln * 0.5, 0.004, 0.045), carbon)
    # --- Side intakes ahead of the rear wheels: a black mouth, slats, a carbon lip.
    if aero.get("sideIntakes", True):
        rear_axle = d.get("rearAxleZ", zr + 1.0)
        z0, z1 = rear_axle + d["wheelRadius"] + 0.12, rear_axle + d["wheelRadius"] + 0.72
        for side in (1.0, -1.0):
            ys = np.linspace(aero.get("intakeLow", 0.34), aero.get("intakeHigh", 0.68), 7)
            for yy in ys:
                xs = [(_side_x(surf, yy, z, side), z) for z in np.linspace(z0, z1, 9)]
                xs = [(x, z) for x, z in xs if x is not None]
                if len(xs) < 2:
                    continue
                for (xa, za), (xb, zb) in zip(xs[:-1], xs[1:]):
                    xm = 0.5 * (xa + xb) - side * 0.006
                    flat_box(part, (xm, yy, 0.5 * (za + zb)), np.eye(3), (0.004, 0.0035, 0.5 * (zb - za) + 0.001), L_TRIM)  # slats
            # The dark mouth behind the slats, and the carbon lip along its front edge.
            for z in np.linspace(z0, z1, 9)[:-1]:
                zm = z + 0.5 * (z1 - z0) / 8
                ym = 0.5 * (ys[0] + ys[-1])
                hy = 0.5 * (ys[-1] - ys[0]) + 0.02
                x = _side_x(surf, ym, zm, side)
                if x is not None:
                    flat_box(part, (x - side * 0.012, ym, zm), np.eye(3), (0.002, hy, 0.5 * (z1 - z0) / 8 + 0.002), black)
            xl = _side_x(surf, ym, z1, side)
            if xl is not None:
                flat_box(part, (xl + side * 0.004, ym, z1), np.eye(3), (0.008, hy + 0.01, 0.012), carbon)
    # --- Louvres in the engine cover.
    if aero.get("louvres", True):
        zb = d["backlightZ"] if "backlightZ" in d else zr + 1.4
        for k in range(7):
            z = zb - 0.12 - k * 0.07
            for x in (-0.22, 0.22):
                p, _ = surf.hit(np.array([x, 3.0, z]), np.array([0.0, -1.0, 0.0]))
                if p is None:
                    continue
                flat_box(part, (x, p[1] - 0.004, z), np.eye(3), (0.17, 0.006, 0.012), black)
                flat_box(part, (x, p[1] + 0.003, z + 0.016), np.eye(3), (0.17, 0.003, 0.009), carbon)
    # --- The diffuser: a carbon plate rising to the tail, strakes between the channels.
    if aero.get("diffuser", True):
        y = d["bumperRear"] - 0.02
        hw = W * 0.38
        flat_box(part, (0.0, y, zr + 0.2), np.eye(3), (hw, 0.005, 0.2), carbon)
        for x in np.linspace(-hw, hw, 7):
            flat_box(part, (x, y + 0.035, zr + 0.17), np.eye(3), (0.004, 0.035, 0.18), carbon)  # strakes above the plate
    # --- The wing: on two swan necks from the engine cover, end plates, a gurney flap.
    wing = aero.get("wing")
    if wing:
        z = zr + wing.get("back", 0.28)
        p, _ = surf.hit(np.array([0.3, 3.0, z]), np.array([0.0, -1.0, 0.0]))
        deck = p[1] if p is not None else d["tailHeight"]
        y = deck + wing.get("height", 0.26)
        span = W * wing.get("span", 0.46)
        chord = wing.get("chord", 0.26)
        tilt = math.radians(wing.get("angle", 9.0))
        ax = norm(np.array([0.0, -math.sin(tilt), math.cos(tilt)]))   # along the chord, nose down
        up = norm(np.cross(ax, np.array([1.0, 0.0, 0.0])))
        if up[1] < 0:
            up = -up
        B = np.column_stack([np.array([1.0, 0.0, 0.0]), up, ax])
        flat_box(part, (0.0, y, z), B, (span, 0.012, chord * 0.5), carbon)  # the main plane
        flat_box(part, (0.0, y + 0.018, z - chord * 0.48), B, (span, 0.012, 0.004), carbon)  # the gurney flap
        for sx in (1.0, -1.0):
            flat_box(part, (sx * (span + 0.004), y, z), np.eye(3), (0.005, 0.07, chord * 0.62), carbon)  # end plates
            neck = [(sx * span * 0.45, deck - 0.01, z + 0.12), (sx * span * 0.45, y - 0.02, z + 0.1),
                    (sx * span * 0.45, y + 0.035, z - 0.02)]
            tube(part, neck, 0.012, carbon, sides=8)
    # --- Exhaust: hexagonal tips up high in the tail.
    hexes = aero.get("hexExhaust", 0)
    for k in range(hexes):
        x = (k - (hexes - 1) * 0.5) * 0.11
        y = aero.get("exhaustY", 0.52)
        zz = _face_z(surf, x, y, -1)
        if zz is None:
            continue
        ring_pts = [np.array([x + 0.045 * math.cos(a), y + 0.045 * math.sin(a), zz - 0.01])
                    for a in np.linspace(0, 2 * math.pi, 7)]
        tube(part, ring_pts, 0.006, look(METAL, (0.75, 0.76, 0.78), 0.18), sides=6, caps=False)
        flat_box(part, (x, y, zz + 0.02), np.eye(3), (0.04, 0.04, 0.003), black)


# ---------------------------------------------------------------------------
# The cabin

# --- The cockpit in detail ---------------------------------------------------------------------
# What you see through the glass and the open door: a dashboard built from a real side profile
# (soft top, a decor strip, the knee bolster), an instrument cluster under its hood with real dials
# (ticks, numbers, needles, chrome bezels) and a centre display, round metal air vents with vanes,
# an infotainment screen and a climate panel, a leather wheel with button pads and stalks, a
# console with the selector and cupholders, pedals, mats, the mirror and visors, door cards with
# speakers, pulls and window switches, and seat belts. Displays are LAMP kind 4: black glass that
# lights in its own colours while the ignition is on.

def display_look(col):
    return look(LAMP, col, 4.0)


def frame_facing(n):
    """(right, up, n) for a surface facing n, `right` level (along the car's x)."""
    n = norm(np.asarray(n, float))
    right = norm(np.cross(np.array([0.0, 1.0, 0.0]), n))
    if np.linalg.norm(right) < 0.5:
        right = np.array([1.0, 0.0, 0.0])
    up = norm(np.cross(n, right))
    return right, up, n


def disc(part, c, n, r, lk, sides=24, rim=None):
    """A flat disc facing n."""
    right, up, n = frame_facing(n)
    c = np.asarray(c, float)
    start = part.count()
    cv = part.vertex(c, n, lk)
    vs = [part.vertex(c + (right * math.cos(a) + up * math.sin(a)) * r, n, lk)
          for a in np.linspace(0, 2 * math.pi, sides + 1)[:-1]]
    for k in range(sides):
        part.tri(cv, vs[k], vs[(k + 1) % sides])
    _orient_range(part, start)


def ring(part, c, n, r, thick, lk, sides=28, tube_sides=6):
    right, up, n = frame_facing(n)
    c = np.asarray(c, float)
    pts = [c + (right * math.cos(a) + up * math.sin(a)) * r for a in np.linspace(0, 2 * math.pi, sides + 1)]
    tube(part, pts, thick, lk, sides=tube_sides, caps=False)


def cup(part, c, n, r, depth, lk_wall, lk_floor, sides=24):
    """A round recess going back from c (its mouth) along -n: a wall and a floor."""
    n = norm(np.asarray(n, float))
    c = np.asarray(c, float)
    tube(part, [c + n * 0.0005, c - n * depth], r, lk_wall, sides=sides, caps=False)
    disc(part, c - n * depth, n, r, lk_floor, sides)


def extrude_profile(part, profile, halfwidth, lk_of, smooth=True):
    """A part across the car's width from a side profile [(z, y)]: each profile point runs from
    -halfwidth(z) to +halfwidth(z). lk_of(k) -> the look of the band from point k to k + 1."""
    n = len(profile)
    nrm = []
    for k in range(n):
        z0, y0 = profile[max(k - 1, 0)]
        z1, y1 = profile[min(k + 1, n - 1)]
        t = norm(np.array([0.0, y1 - y0, z1 - z0]))
        nrm.append(norm(np.array([0.0, -t[2], t[1]])))  # the tangent turned to face up and back
    start = part.count()
    for k in range(n - 1):
        lk = lk_of(k)
        if lk is None:
            continue
        (za, ya), (zb, yb) = profile[k], profile[k + 1]
        wa, wb = halfwidth(za), halfwidth(zb)
        na, nb = (nrm[k], nrm[k + 1]) if smooth else (nrm[k], nrm[k])
        q = [part.vertex((-wa, ya, za), na, lk), part.vertex((wa, ya, za), na, lk),
             part.vertex((wb, yb, zb), nb, lk), part.vertex((-wb, yb, zb), nb, lk)]
        part.tri(q[0], q[1], q[2])
        part.tri(q[0], q[2], q[3])
    # End caps (flat, at each side).
    for s in (1.0, -1.0):
        pts = [np.array((s * halfwidth(z), y, z)) for z, y in profile]
        c = np.mean(pts, axis=0)
        cv = part.vertex(c, (s, 0.0, 0.0), lk_of(0))
        vs = [part.vertex(p, (s, 0.0, 0.0), lk_of(0)) for p in pts]
        for k in range(len(vs) - 1):
            part.tri(cv, vs[k], vs[k + 1])
    _orient_range(part, start)


def dial(part, c, n, r, labels, sweep_deg, needle_at, face_col, lk_ring):
    """An analogue gauge: a recessed dark face that glows, ticks round it, numbers, a needle."""
    right, up, n = frame_facing(n)
    c = np.asarray(c, float)
    cup(part, c + n * 0.002, n, r * 1.04, 0.018, look(PLAIN, (0.01, 0.01, 0.012)), display_look(face_col))
    face = c - n * 0.016
    ring(part, c + n * 0.002, n, r * 1.07, 0.0035, lk_ring, sides=36)
    a0 = math.radians(90 + sweep_deg / 2)  # the first number, lower left, clockwise round
    span = math.radians(sweep_deg)
    ticks = (len(labels) - 1) * 5
    tick_lk = display_look((0.55, 0.57, 0.6))
    for k in range(ticks + 1):
        a = a0 - span * k / ticks
        major = k % 5 == 0
        ln = r * (0.16 if major else 0.08)
        p = face + n * 0.0008 + (right * math.cos(a) + up * math.sin(a)) * (r * 0.93 - 0.5 * ln)
        along = right * math.cos(a) + up * math.sin(a)
        across = np.cross(n, along)
        flat_box(part, p, (along, across, n), (0.5 * ln, 0.0012 if major else 0.0007, 0.0005), tick_lk,
                 faces=(True, True, True, True, True, False))
        if major:
            lab = labels[k // 5]
            q = face + n * 0.0008 + along * (r * 0.62)
            stamp_text(part, q, right, up, n, lab, r * 0.15, 0.0005, tick_lk)
    # The needle (orange), from its hub to past the ticks, and the hub cap.
    a = a0 - span * needle_at
    along = right * math.cos(a) + up * math.sin(a)
    across = np.cross(n, along)
    flat_box(part, face + n * 0.004 + along * (r * 0.38), (along, across, n), (r * 0.5, 0.0014, 0.0008),
             display_look((0.9, 0.28, 0.04)), faces=(True, True, True, True, True, False))
    disc(part, face + n * 0.0055, n, r * 0.1, look(PLAIN, (0.02, 0.02, 0.022)), 16)


def vent(part, c, n, r, lk_bezel):
    """A round metal air vent: a turned bezel, a deep barrel, horizontal vanes, a centre knob."""
    right, up, n = frame_facing(n)
    c = np.asarray(c, float)
    ring(part, c + n * 0.003, n, r, 0.0055, lk_bezel, sides=32, tube_sides=8)
    ring(part, c, n, r * 0.86, 0.0022, lk_bezel, sides=32)
    cup(part, c, n, r * 0.92, 0.04, look(PLAIN, (0.012, 0.012, 0.014)), look(PLAIN, (0.005, 0.005, 0.006)))
    vane = look(METAL, (0.16, 0.16, 0.17), 0.4)
    for k in range(-2, 3):
        yk = k * r * 0.32
        w = math.sqrt(max(r * r * 0.8 - yk * yk, 0.0))
        flat_box(part, c - n * 0.012 + up * yk, (right, up, n), (w, 0.0012, 0.009), vane)
    flat_box(part, c - n * 0.006, (right, up, n), (0.0015, r * 0.8, 0.004), vane)  # the spine
    superquadric(part, c + n * 0.002, (0.0085, 0.0085, 0.008), lk_bezel, basis=np.column_stack([right, up, n]), e1=0.6,
                 e2=0.6, nu=12, nv=6)


def add_cockpit(part, design, style, trim, fine):
    d = design.d
    W = design.W
    stitch = tuple(min(1.0, 0.25 + 1.6 * v) for v in trim)
    dark = (0.05, 0.05, 0.053)  # black plastic: real ones sit ~sRGB 55-60, not darker
    L_T = look(PLAIN, trim)
    L_D = look(PLAIN, dark)
    L_SOFT = look(PLAIN, tuple(0.8 * v + 0.01 for v in dark))
    L_STITCH = look(PLAIN, stitch)
    decor_col = style.get("decor", "alu")
    L_DECOR = {"alu": look(METAL, (0.55, 0.56, 0.58), 0.32), "carbon": look(METAL, (0.06, 0.06, 0.065), 0.22),
               "wood": look(PLAIN, (0.22, 0.11, 0.05)), "piano": look(METAL, (0.015, 0.015, 0.017), 0.05)}.get(
        decor_col, look(METAL, (0.55, 0.56, 0.58), 0.32))
    L_BRIGHT = look(METAL, (0.78, 0.79, 0.81), 0.12)  # satin chrome: bezels, handles
    sw = np.array(d["steeringWheel"], float)
    wz = sw[2]
    cowl = d["cowlHeight"]
    zWB = d["windshieldZ"]
    hipY, seatZ = d["hipY"], d["seatZ"]
    floorY = hipY - 0.30
    face_z = wz + 0.14  # the dash's face, a hand's span ahead of the wheel

    def hw(z):
        return max(0.3, float(design.at(z)[0]) - 0.07)

    # --- The dashboard, from its side profile ---
    prof = [(zWB + 0.03, cowl - 0.035), (face_z + 0.16, cowl - 0.02), (face_z + 0.05, cowl - 0.03),
            (face_z + 0.012, cowl - 0.05), (face_z, cowl - 0.075),           # the soft top's rolled lip
            (face_z - 0.004, cowl - 0.11), (face_z - 0.004, cowl - 0.135),    # the decor strip
            (face_z + 0.004, cowl - 0.15), (face_z + 0.02, hipY + 0.12),      # the lower face
            (face_z + 0.07, hipY + 0.0), (face_z + 0.16, floorY + 0.12), (zWB, floorY + 0.1)]
    # Two-tone like a real car's: a dark top (no glare in the windscreen), the trim colour low down.
    L_TOP = look(PLAIN, (0.04, 0.04, 0.042))
    bands = {0: L_TOP, 1: L_TOP, 2: L_TOP, 3: L_TOP, 4: L_SOFT, 5: L_DECOR, 6: L_SOFT, 7: L_T, 8: L_T, 9: L_D, 10: L_D}
    extrude_profile(part, prof, hw, lambda k: bands.get(k, L_D))
    # The firewall and the footwell floor (carpet) ahead of the seats, so nothing shows through.
    carpet_lk = look(PLAIN, (0.03, 0.03, 0.032))
    fw_z = face_z + 0.2
    flat_box(part, (0.0, 0.5 * (floorY + cowl - 0.04), fw_z), np.eye(3), (hw(fw_z), 0.5 * (cowl - 0.04 - floorY), 0.004),
             carpet_lk, faces=(False, False, False, False, False, True))
    zf0 = (d["backlightZ"] + 0.3) if d["rearRow"] else seatZ - 0.45
    flat_box(part, (0.0, floorY, 0.5 * (zf0 + fw_z)), np.eye(3), (hw(seatZ), 0.004, 0.5 * (fw_z - zf0)), carpet_lk,
             faces=(False, False, True, False, False, False))
    # The transmission tunnel down the middle.
    superquadric(part, (0.0, floorY + 0.02, 0.5 * (zf0 + fw_z)), (0.12, 0.09, 0.5 * (fw_z - zf0)), carpet_lk, e1=0.3,
                 e2=0.6, nu=16, nv=8)
    # Stitching along the soft top's lip: short dashes of thread.
    z_l, y_l = face_z + 0.006, cowl - 0.062
    x = -hw(z_l) + 0.04
    while x < hw(z_l) - 0.04:
        tube(part, [(x, y_l, z_l - 0.001), (x + 0.006, y_l, z_l - 0.001)], 0.0007, L_STITCH, sides=4, caps=False)
        x += 0.01
    # The glovebox's shut line on the passenger side.
    gx = -0.42
    for y_ in (cowl - 0.155, hipY + 0.11):
        flat_box(part, (gx, y_, face_z + 0.004 + (0.016 if y_ < cowl - 0.2 else 0.0)), np.eye(3), (0.18, 0.0012, 0.003),
                 look(PLAIN, (0.008, 0.008, 0.009)))

    # --- The instrument cluster: a hood over two dials and a display between them ---
    cx, cy = sw[0], cowl - 0.085
    n_cl = norm(np.array([0.0, 0.28, -1.0]))
    cl_z = face_z - 0.045  # the cluster stands out of the dash face, under its hood
    superquadric(part, (cx, cowl - 0.03, cl_z + 0.005), (0.2, 0.045, 0.07), L_T, e1=0.45, e2=0.35, nu=24, nv=10,
                 cut=lambda q: q[2] < 0.0 and q[1] < 0.02)
    superquadric(part, (cx, cy, cl_z + 0.05), (0.19, 0.065, 0.03), look(PLAIN, (0.012, 0.012, 0.014)), e1=0.3, e2=0.3,
                 nu=20, nv=8)
    sporty = d["style"] in ("muscle", "coupe")
    speed = ["0", "20", "40", "60", "80", "100", "120", "140", "160"] if not sporty else \
        ["0", "40", "80", "120", "160", "200"]
    revs = ["0", "1", "2", "3", "4", "5", "6", "7", "8"]
    face_col = (0.015, 0.02, 0.03)
    dial(part, (cx + 0.085, cy, cl_z), n_cl, 0.052, revs, 250, 0.1, face_col, L_BRIGHT)
    dial(part, (cx - 0.085, cy, cl_z), n_cl, 0.052, speed, 250, 0.0, face_col, L_BRIGHT)
    # The trip display between them: lit text and a fuel bar.
    right, up, nn = frame_facing(n_cl)
    c_disp = np.array([cx, cy, cl_z - 0.012])
    flat_box(part, c_disp, (right, up, nn), (0.028, 0.038, 0.002), display_look((0.01, 0.015, 0.025)))
    stamp_text(part, c_disp + nn * 0.0025 + up * 0.018, right, up, nn, "D", 0.012, 0.0005, display_look((0.6, 0.62, 0.65)))
    stamp_text(part, c_disp + nn * 0.0025 - up * 0.002, right, up, nn, "21.4", 0.007, 0.0005, display_look((0.45, 0.47, 0.5)))
    for k in range(6):
        flat_box(part, c_disp + nn * 0.0025 - up * 0.024 + right * (-0.017 + 0.007 * k), (right, up, nn),
                 (0.0028, 0.002, 0.0005), display_look((0.1, 0.45, 0.65) if k < 4 else (0.04, 0.05, 0.06)))

    # --- Vents, screen and climate panel ---
    n_face = norm(np.array([0.0, 0.08, -1.0]))
    for x in (hw(face_z) - 0.11, -(hw(face_z) - 0.11), 0.17, -0.17):
        vent(part, (x, cowl - 0.115, face_z - 0.006), n_face, 0.04, L_BRIGHT)
    # The infotainment screen, standing proud in a glossy frame.
    n_scr = norm(np.array([0.0, 0.18, -1.0]))
    right, up, nn = frame_facing(n_scr)
    c_scr = np.array([0.0, cowl - 0.11, face_z - 0.03])
    flat_box(part, c_scr, (right, up, nn), (0.122, 0.074, 0.008), look(METAL, (0.012, 0.012, 0.014), 0.05))
    flat_box(part, c_scr + nn * 0.0085, (right, up, nn), (0.112, 0.064, 0.0006), display_look((0.006, 0.01, 0.02)))
    sc = c_scr + nn * 0.0095
    flat_box(part, sc + up * 0.056, (right, up, nn), (0.108, 0.004, 0.0004), display_look((0.05, 0.06, 0.08)))  # status bar
    tiles = [(0.9, 0.35, 0.1), (0.15, 0.55, 0.95), (0.2, 0.8, 0.45), (0.85, 0.75, 0.2), (0.7, 0.3, 0.8), (0.4, 0.45, 0.5)]
    for k, col in enumerate(tiles):
        tx = -0.07 + 0.07 * (k % 3)
        ty = 0.022 - 0.04 * (k // 3)
        flat_box(part, sc + right * tx + up * ty, (right, up, nn), (0.028, 0.016, 0.0004),
                 display_look(tuple(0.08 + 0.1 * v for v in col)))
        disc(part, sc + right * tx + up * (ty + 0.004) + nn * 0.0005, nn, 0.006, display_look(tuple(0.5 * v for v in col)), 12)
    for k in range(7):  # the dock along the bottom
        disc(part, sc + right * (-0.075 + 0.025 * k) - up * 0.052 + nn * 0.0004, nn, 0.0055,
             display_look((0.35, 0.36, 0.4) if k else (0.6, 0.62, 0.66)), 12)
    # The climate panel below: two big knobs, a row of buttons, the hazard switch.
    n_cs = norm(np.array([0.0, 0.45, -1.0]))
    right, up, nn = frame_facing(n_cs)
    c_cs = np.array([0.0, cowl - 0.24, face_z + 0.03])
    flat_box(part, c_cs, (right, up, nn), (0.13, 0.05, 0.006), look(METAL, (0.02, 0.02, 0.022), 0.15))
    for sx in (-0.085, 0.085):
        kc = c_cs + right * sx + nn * 0.006
        tube(part, [kc, kc + nn * 0.016], 0.024, L_BRIGHT, sides=24)
        disc(part, kc + nn * 0.0162, nn, 0.021, look(PLAIN, (0.02, 0.02, 0.022)), 24)
        stamp_text(part, kc + nn * 0.0165, right, up, nn, "72" if sx < 0 else "70", 0.009, 0.0004, display_look((0.5, 0.52, 0.55)))
    for k in range(5):
        bc = c_cs + right * (-0.036 + 0.018 * k) + up * 0.018 + nn * 0.006
        flat_box(part, bc, (right, up, nn), (0.007, 0.006, 0.0025), look(PLAIN, (0.05, 0.05, 0.055)))
        flat_box(part, bc + nn * 0.0026, (right, up, nn), (0.003, 0.0008, 0.0003), display_look((0.4, 0.42, 0.45)))
    hz = c_cs - up * 0.022 + nn * 0.006
    flat_box(part, hz, (right, up, nn), (0.012, 0.008, 0.003), look(PLAIN, (0.05, 0.05, 0.055)))
    stamp_text(part, hz + nn * 0.0032, right, up, nn, "-", 0.012, 0.0004, look(PLAIN, (0.6, 0.05, 0.03)))

    # --- The console: selector, cupholders, the armrest, the start button ---
    cz0, cz1 = seatZ - 0.2, face_z + 0.06
    superquadric(part, (0.0, hipY - 0.02, 0.5 * (cz0 + cz1)), (0.11, 0.23, 0.5 * (cz1 - cz0)), L_D, e1=0.2, e2=0.25, nu=20,
                 nv=10)
    top_y = hipY + 0.12
    flat_box(part, (0.0, top_y, 0.5 * (cz0 + cz1) + 0.05), np.eye(3), (0.095, 0.004, 0.5 * (cz1 - cz0) - 0.07), L_DECOR,
             faces=(True, True, True, False, True, True))
    for k, z_ in enumerate((seatZ + 0.3, seatZ + 0.39)):
        cup(part, (0.0, top_y + 0.0045, z_), (0.0, 1.0, 0.0), 0.037, 0.07, look(PLAIN, (0.012, 0.012, 0.013)), L_D)
        ring(part, (0.0, top_y + 0.0045, z_), (0.0, 1.0, 0.0), 0.039, 0.0025, L_BRIGHT, sides=28)
    # The selector: a leather boot and a knob.
    sel = np.array([0.0, top_y + 0.004, seatZ + 0.5])
    superquadric(part, sel + np.array([0.0, 0.02, 0.0]), (0.04, 0.025, 0.05), L_T, e1=0.8, e2=0.6, nu=14, nv=8)
    tube(part, [sel + np.array([0.0, 0.03, 0.0]), sel + np.array([0.0, 0.06, -0.008])], 0.011, L_T, sides=10)
    superquadric(part, sel + np.array([0.0, 0.072, -0.01]), (0.022, 0.022, 0.03), L_T, e1=0.6, e2=0.7, nu=14, nv=8)
    flat_box(part, sel + np.array([0.0, 0.0935, -0.01]), np.eye(3), (0.012, 0.0015, 0.016), L_BRIGHT)
    for k, ch in enumerate("PRND"):
        stamp_text(part, sel + np.array([0.035, 0.0005, 0.03 - 0.016 * k]), np.array([-1.0, 0, 0]), np.array([0, 0, -1.0]),
                   np.array([0, 1.0, 0]), ch, 0.009, 0.0004, display_look((0.5, 0.52, 0.55) if ch != "D" else (0.9, 0.3, 0.05)))
    # The armrest lid with a contrast seam.
    superquadric(part, (0.0, top_y + 0.07, seatZ - 0.06), (0.085, 0.032, 0.15), L_T, e1=0.35, e2=0.35, nu=16, nv=8)
    tube(part, [(0.0, top_y + 0.103, seatZ - 0.2), (0.0, top_y + 0.103, seatZ + 0.08)], 0.0008, L_STITCH, sides=4)
    # The start button, right of the wheel.
    sb = np.array([sw[0] - 0.2, cowl - 0.17, face_z - 0.004])
    ring(part, sb, n_face, 0.013, 0.0022, L_BRIGHT, sides=20)
    disc(part, sb + n_face * 0.001, n_face, 0.012, look(PLAIN, (0.35, 0.02, 0.02)), 20)

    # --- The steering wheel ---
    axis = norm(np.array([0.0, 0.42, -1.0]))  # toward the driver
    rgt = np.array([1.0, 0.0, 0.0])
    upW = norm(np.cross(rgt, axis))  # up the wheel's face
    B = np.column_stack([rgt, upW, axis])
    rim_pts = [sw + (rgt * math.cos(a) + upW * math.sin(a)) * 0.183 for a in np.linspace(0, 2 * math.pi, 49)]
    tube(part, rim_pts, 0.0185, look(PLAIN, (0.03, 0.028, 0.028)), sides=14, caps=False)  # black leather, any trim
    for a in np.linspace(0.25 * math.pi, 0.75 * math.pi, 14):  # stitching across the top of the rim
        p = sw + (rgt * math.cos(a) + upW * math.sin(a)) * 0.183 + axis * 0.0186
        t = -rgt * math.sin(a) + upW * math.cos(a)
        tube(part, [p - t * 0.003, p + t * 0.003], 0.0008, L_STITCH, sides=4)
    # Three spokes with brushed inserts, button pads on the side spokes.
    for a, w in ((0.0, 0.03), (math.pi, 0.03), (-math.pi / 2, 0.022)):
        out_ = rgt * math.cos(a) + upW * math.sin(a)
        across = np.cross(axis, out_)
        flat_box(part, sw + out_ * 0.12 + axis * 0.012, (out_, across, axis), (0.065, w, 0.009), look(PLAIN, (0.03, 0.03, 0.032)))
        flat_box(part, sw + out_ * 0.12 + axis * 0.0215, (out_, across, axis), (0.05, w * 0.35, 0.0006), L_DECOR)
        if abs(a + math.pi / 2) > 0.1:
            for i in range(2):
                for j in range(2):
                    bc = sw + out_ * (0.085 + 0.022 * i) + across * (-0.012 + 0.024 * j) + axis * 0.0215
                    disc(part, bc, axis, 0.0075, look(PLAIN, (0.012, 0.012, 0.014)), 14)
                    disc(part, bc + axis * 0.0006, axis, 0.002, display_look((0.4, 0.42, 0.45)), 8)
    superquadric(part, sw + axis * 0.02, (0.07, 0.06, 0.028), look(PLAIN, (0.035, 0.035, 0.038)), basis=B, e1=0.6, e2=0.6,
                 nu=20, nv=10)  # the airbag
    initial = next((ch for ch in d["make"].upper() if ch in FONT_5X7 and ch != " "), "R")
    ring(part, sw + axis * 0.049, axis, 0.017, 0.0022, L_BRIGHT, sides=24)
    stamp_text(part, sw + axis * 0.047, rgt, upW, axis, initial, 0.018, 0.002, L_BRIGHT)
    # The column shroud and the stalks (indicators left, wipers right), paddles on sporty cars.
    tube(part, [sw - axis * 0.035, sw - axis * 0.2], [0.042, 0.05], L_D, sides=14)
    for s in (1.0, -1.0):
        base = sw - axis * 0.06 + rgt * s * 0.04 - upW * 0.005
        tube(part, [base, base + rgt * s * 0.1 - upW * 0.01], [0.007, 0.006], L_D, sides=8)
        superquadric(part, base + rgt * s * 0.105 - upW * 0.01, (0.012, 0.009, 0.009), L_D, e1=0.6, e2=0.6, nu=10, nv=6)
        if sporty:
            flat_box(part, sw - axis * 0.03 + rgt * s * 0.11 + upW * 0.03, (rgt, upW, axis), (0.022, 0.035, 0.003), L_BRIGHT)

    # --- Pedals, a dead pedal, floor mats ---
    pz = seatZ + 0.86
    pedal_face = look(METAL, (0.6, 0.61, 0.63), 0.25)
    for x, w, h in ((sw[0] + 0.1, 0.025, 0.07), (sw[0] - 0.02, 0.045, 0.04)):
        ang = norm(np.array([0.0, 0.6, -1.0]))
        right, up, nn = frame_facing(ang)
        c = np.array([x, floorY + 0.1, pz])
        flat_box(part, c, (right, up, nn), (w, h, 0.005), pedal_face)
        for k in range(3):
            flat_box(part, c + nn * 0.0055 + up * (-h * 0.6 + h * 0.6 * k), (right, up, nn), (w * 0.85, 0.004, 0.0015),
                     look(PLAIN, (0.02, 0.02, 0.022)))
        tube(part, [c + up * h * 0.5 - nn * 0.006, c + np.array([0.0, 0.28, 0.12])], 0.007, L_D, sides=6)
    flat_box(part, (sw[0] + 0.24, floorY + 0.12, pz - 0.04), frame_facing((0.0, 0.7, -1.0)), (0.04, 0.09, 0.006), pedal_face)
    mat = look(PLAIN, (0.05, 0.05, 0.052))
    binding = look(PLAIN, (0.02, 0.02, 0.022))
    for x in (0.37, -0.37):
        flat_box(part, (x, floorY + 0.012, seatZ + 0.58), np.eye(3), (0.2, 0.003, 0.25), mat, faces=(True, True, True, False, True, True))
        for z_ in (seatZ + 0.33, seatZ + 0.83):
            flat_box(part, (x, floorY + 0.014, z_), np.eye(3), (0.2, 0.0035, 0.006), binding)

    # --- The mirror, visors and the dome light under the headliner ---
    # (Behind the windscreen header and under the roof as it is there: a supercar's roof is low and
    # starts far back, so a saloon's numbers would put the mirror and visors through it.)
    zr = min(zWB - 0.25, d["roofFrontZ"] - 0.03)
    roofY = min(d["roofHeight"], float(design.at(zr)[3])) - 0.07
    mc = np.array([0.0, roofY - 0.08, zr - 0.02])
    tube(part, [np.array([0.0, roofY, zr + 0.01]), mc + np.array([0.0, 0.02, 0.0])], 0.008, L_D, sides=8)
    mB = np.column_stack([np.array([1.0, 0, 0]), np.array([0, 1.0, 0]), norm(np.array([0.0, 0.0, -1.0]))])
    superquadric(part, mc, (0.13, 0.034, 0.018), L_D, basis=mB, e1=0.35, e2=0.4, nu=20, nv=8)
    flat_box(part, mc - np.array([0.0, 0.0, 0.0185]), np.eye(3), (0.12, 0.028, 0.0008), look(CARGLASS, (0.02, 0.02, 0.02)))
    for s in (1.0, -1.0):
        superquadric(part, (s * 0.35, roofY - 0.012, zr - 0.06), (0.16, 0.009, 0.08), look(PLAIN, (0.4, 0.39, 0.36)), e1=0.3,
                     e2=0.3, nu=16, nv=6)
    flat_box(part, (0.0, roofY - 0.006, zr - 0.2), np.eye(3), (0.06, 0.006, 0.035), look(PLAIN, (0.3, 0.3, 0.29)))
    for s in (1.0, -1.0):
        flat_box(part, (s * 0.025, roofY - 0.0125, zr - 0.2), np.eye(3), (0.018, 0.0008, 0.022), display_look((0.3, 0.29, 0.25)))

    # --- Door cards: a speaker grille, the pull, the window switches, a pocket ---
    zs = [(seatZ + 0.05, 0.55)]
    if d["rearRow"] and not d["twoDoors"]:
        zs.append((seatZ - 0.85, 0.4))
    for sx in (1.0, -1.0):
        for k, (zc, half) in enumerate(zs):
            sec = design.at(zc)
            x = sx * (sec[0] - 0.1)
            inward = np.array([-sx, 0.0, 0.0])
            sp = np.array([x - sx * 0.003, floorY + 0.2, zc + half * 0.45])
            disc(part, sp, inward, 0.075 if k == 0 else 0.06, look(PLAIN, (0.012, 0.012, 0.013)), 32)
            for rr_ in (0.075, 0.045, 0.02):
                ring(part, sp + inward * 0.002, inward, rr_ * (1.0 if k == 0 else 0.8), 0.0014, L_BRIGHT if rr_ > 0.07 else
                     look(PLAIN, (0.03, 0.03, 0.032)), sides=32, tube_sides=4)
            # The pocket below, and a decor strip across the card.
            flat_box(part, (x - sx * 0.01, floorY + 0.09, zc), np.eye(3), (0.022, 0.06, half * 0.7), L_D)
            flat_box(part, (x - sx * 0.004, hipY + 0.22, zc), np.eye(3), (0.003, 0.008, half * 0.85), L_DECOR)
            # The pull handle: a satin lever in a dark recess, ahead of the armrest.
            hz_ = zc + half * 0.62
            flat_box(part, (x - sx * 0.002, hipY + 0.25, hz_), np.eye(3), (0.004, 0.018, 0.045), look(PLAIN, (0.01, 0.01, 0.011)))
            flat_box(part, (x - sx * 0.008, hipY + 0.25, hz_), np.eye(3), (0.004, 0.009, 0.038), L_BRIGHT)
            # Window switches on the armrest's front.
            for j in range(4 if (k == 0 and sx > 0) else 1):
                sz_ = zc + half * 0.3 - 0.028 * j
                flat_box(part, (x - sx * 0.055, hipY + 0.155, sz_), np.eye(3), (0.012, 0.006, 0.011), look(PLAIN, (0.02, 0.02, 0.022)))
    # Seat belts: the strap from the B-pillar down to the seat, the buckle by the seat.
    for sx in (1.0, -1.0):
        top = np.array([sx * (float(design.at(seatZ - 0.25)[0]) - 0.12), min(d["roofHeight"], float(design.at(seatZ - 0.27)[3])) - 0.28,
                        seatZ - 0.27])
        bottom = np.array([sx * (float(design.at(seatZ - 0.1)[0]) - 0.1), hipY - 0.02, seatZ - 0.12])
        tube(part, [top, 0.5 * (top + bottom) + np.array([-sx * 0.02, 0.0, 0.03]), bottom], 0.0028, look(PLAIN, (0.05, 0.05, 0.055)),
             sides=4, caps=False)
        flat_box(part, top, np.eye(3), (0.012, 0.025, 0.02), L_D)
        bk = np.array([sx * 0.15, hipY + 0.05, seatZ - 0.08])
        flat_box(part, bk, np.eye(3), (0.012, 0.035, 0.016), L_D)
        flat_box(part, bk + np.array([0.0, 0.035, 0.0]), np.eye(3), (0.01, 0.008, 0.014), look(PLAIN, (0.4, 0.03, 0.02)))


TRIMS = {"dark": (0.052, 0.052, 0.056), "grey": (0.14, 0.14, 0.15), "tan": (0.36, 0.27, 0.18), "red": (0.30, 0.05, 0.04)}


def add_cabin(part, design, style, body_lowres, fine):
    """The cabin seen through the glass. Its plain surfaces carry uv.y = -1 so the game's road
    dirt (caked mud on dark plastic) stays on the outside of the car."""
    n0 = part.count()
    _add_cabin(part, design, style, body_lowres, fine)
    for i in range(n0, part.count()):
        if part.m[i] == PLAIN:
            part.uv[i] = (part.uv[i][0], -1.0)


def _add_cabin(part, design, style, body_lowres, fine):
    d = design.d
    W = design.W
    trim = TRIMS.get(style["interior"], TRIMS["dark"])
    dark = (0.05, 0.05, 0.053)  # black plastic: real ones sit ~sRGB 55-60, not darker
    headliner = (0.42, 0.41, 0.38)
    carpet = (0.04, 0.04, 0.042)
    L_T = look(PLAIN, trim)
    L_D = look(PLAIN, dark)

    # Lining: the low-res shell, 3 cm in, facing in, with holes at the glass.
    b = body_lowres
    S, R = b.pos.shape[0], b.ring
    lo = -design.L if d["style"] in ("suv", "hatchback") else d["backlightZ"] - 0.04
    hi = d["windshieldZ"] + 0.1
    looks = [[None] * R for _ in range(S - 1)]
    for i in range(S - 1):
        if b.z[i + 1] < lo or b.z[i] > hi:
            continue
        for j in range(R):
            lk = b.look(i, j)
            if lk == L_GLASS:
                continue
            sg = b.seg[j]
            col = carpet if sg <= SEG_SILL else (headliner if sg == SEG_TOP else trim)
            looks[i][j] = look(PLAIN, col)
    add_grid(part, b.pos - b.nrm * 0.03, b.nrm, looks, closed_u=True, flip=True)

    hipY, seatZ = d["hipY"], d["seatZ"]
    floorY = hipY - 0.30
    nu = 20 if fine else 10
    nv = 10 if fine else 5

    def seat(x, z, half_w, headrest, bench=False):
        # Cushion with raised side bolsters.
        superquadric(part, (x, hipY - 0.06, z + 0.12), (half_w, 0.06, 0.26), L_T, e1=0.35, e2=0.3, nu=nu, nv=nv)
        if not bench:
            for s in (1.0, -1.0):
                superquadric(part, (x + s * (half_w - 0.035), hipY - 0.02, z + 0.1), (0.045, 0.05, 0.24), L_T,
                             e1=0.5, e2=0.5, nu=nu // 2, nv=nv // 2 + 2)
        superquadric(part, (x, floorY + 0.06, z + 0.12), (half_w * 0.8, 0.08, 0.18), L_D, e1=0.2, e2=0.2, nu=8, nv=4)
        # Back, reclined 16 degrees, bolstered.
        a = math.radians(16)
        up = np.array([0, math.cos(a), -math.sin(a)])
        fwd = np.array([0, math.sin(a), math.cos(a)])
        B = np.column_stack([np.array([1.0, 0, 0]), up, fwd])
        base = np.array([x, hipY - 0.02, z - 0.16])
        superquadric(part, base + up * 0.31, (half_w * 0.94, 0.31, 0.065), L_T, basis=B, e1=0.3, e2=0.35, nu=nu,
                     nv=nv)
        if not bench:
            for s in (1.0, -1.0):
                superquadric(part, base + up * 0.26 + np.array([s * (half_w - 0.04), 0, 0]) + fwd * 0.04,
                             (0.05, 0.24, 0.06), L_T, basis=B, e1=0.5, e2=0.5, nu=nu // 2, nv=nv // 2 + 2)
        if fine and not bench:
            # Pleated, perforated centre panels between the bolsters, with contrast stitching.
            seam = look(PLAIN, tuple(min(1.0, 0.25 + 1.6 * v) for v in trim))
            groove = look(PLAIN, tuple(0.55 * v for v in trim))
            for k in range(5):
                zk = z + 0.12 - 0.16 + 0.08 * k
                flat_box(part, (x, hipY + 0.0005, zk), np.eye(3), (half_w - 0.085, 0.0012, 0.0025), groove)
            for s_ in (1.0, -1.0):
                tube(part, [(x + s_ * (half_w - 0.08), hipY + 0.001, z - 0.1), (x + s_ * (half_w - 0.08), hipY + 0.001, z + 0.33)],
                     0.0009, seam, sides=4)
            for k in range(5):
                c_ = base + up * (0.14 + 0.085 * k) + fwd * 0.0655
                flat_box(part, c_, (np.array([1.0, 0, 0]), up, fwd), (half_w - 0.1, 0.0025, 0.0012), groove)
            for s_ in (1.0, -1.0):
                tube(part, [base + up * 0.06 + fwd * 0.066 + np.array([s_ * (half_w - 0.095), 0, 0]),
                            base + up * 0.56 + fwd * 0.066 + np.array([s_ * (half_w - 0.095), 0, 0])], 0.0009, seam, sides=4)
            # The rails it slides on, and the recline lever.
            for s_ in (1.0, -1.0):
                box(part, (x + s_ * 0.17 - 0.015, floorY, z - 0.1), (x + s_ * 0.17 + 0.015, floorY + 0.025, z + 0.4),
                    look(METAL, (0.25, 0.25, 0.26), 0.5))
            side = 1.0 if x > 0 else -1.0
            box(part, (x + side * (half_w + 0.005), hipY - 0.07, z - 0.12), (x + side * (half_w + 0.02), hipY - 0.04, z + 0.05), L_D)
        if headrest:
            superquadric(part, base + up * 0.7, (half_w * 0.52, 0.08, 0.05), L_T, basis=B, e1=0.5, e2=0.5, nu=nu,
                         nv=nv // 2 + 2)
            if fine:
                for s in (1.0, -1.0):
                    tube(part, [base + up * 0.6 + np.array([s * 0.06, 0, 0]), base + up * 0.66 + np.array([s * 0.06, 0, 0])],
                         0.006, L_CHROME, sides=6, caps=False)

    seat(0.37, seatZ, 0.25, True)
    seat(-0.37, seatZ, 0.25, True)
    if d["rearRow"]:
        rz = seatZ - 0.88
        seat(0.0, rz, 0.68, d["style"] != "coupe", bench=True)
        if d["style"] != "coupe":
            for x in (0.4, -0.4):
                base = np.array([x, hipY + 0.02, rz - 0.2])
                superquadric(part, base + np.array([0, 0.66, -0.17]), (0.12, 0.075, 0.045), L_T, e1=0.5, e2=0.5,
                             nu=12, nv=6)
    if d["trunkLid"]:
        zb = d["backlightZ"]
        box(part, (-W + 0.12, d["deckHeight"] - 0.06, zb - 0.02), (W - 0.12, d["deckHeight"] - 0.035, zb + 0.35), L_D)

    if fine:
        add_cockpit(part, design, style, trim, fine)
        return
    # (The middle distance) Dashboard: a soft slab under the windscreen, the binnacle, a screen, vents.
    zWB = d["windshieldZ"]
    y = d["cowlHeight"] - 0.12
    superquadric(part, (0, y, zWB - 0.1), (W - 0.06, 0.13, 0.24), L_D, e1=0.35, e2=0.25, nu=32 if fine else 12,
                 nv=nv)
    superquadric(part, (0, y + 0.115, zWB - 0.18), (W - 0.1, 0.03, 0.2), L_T, e1=0.3, e2=0.2, nu=24 if fine else 10,
                 nv=6)  # the soft top, in the trim colour
    superquadric(part, (0.37, y + 0.12, zWB - 0.27), (0.18, 0.055, 0.09), L_D, e1=0.5, e2=0.4, nu=nu, nv=nv,
                 cut=lambda q: q[2] < -0.05 and q[1] < 0.02)
    if fine:
        # Two dials behind the wheel (dark faces, white needles, a chrome ring).
        for dx in (0.07, -0.07):
            c = np.array([0.37 + dx, y + 0.1, zWB - 0.33])
            fwd = norm(np.array([0, 0.25, 1.0]))
            B = np.column_stack([np.array([1.0, 0, 0]), np.cross(fwd, np.array([1.0, 0, 0])), fwd])
            superquadric(part, c, (0.055, 0.055, 0.004), look(PLAIN, (0.04, 0.04, 0.044)), basis=B, e1=1, e2=1, nu=20,
                         nv=4)
            tube(part, [c + B[:, 0] * 0.055 * math.cos(k * math.pi / 10) + B[:, 1] * 0.055 * math.sin(k * math.pi / 10)
                        - fwd * 0.004 for k in range(21)], 0.003, L_CHROME, sides=5, caps=False)
            box(part, c - fwd * 0.006 + np.array([-0.002, -0.004, 0]), c - fwd * 0.008 + np.array([0.035, 0.004, 0]),
                look(PLAIN, (0.9, 0.35, 0.1)))
        # The screen in the middle of the dash, and vents.
        c = np.array([0.0, y + 0.13, zWB - 0.3])
        box(part, c - np.array([0.13, 0.065, 0.008]), c + np.array([0.13, 0.065, 0.0]), look(CARGLASS, (0.01, 0.012, 0.016)))
        for x in (-W + 0.22, -0.2, 0.2, W - 0.22):
            box(part, (x - 0.06, y - 0.02, zWB - 0.345), (x + 0.06, y + 0.025, zWB - 0.33), look(PLAIN, (0.04, 0.04, 0.04)))
            box(part, (x - 0.062, y - 0.022, zWB - 0.34), (x + 0.062, y - 0.016, zWB - 0.325), L_CHROME)
    # Centre console with the shifter and the armrest.
    box(part, (-0.11, floorY, seatZ - 0.15), (0.11, hipY + 0.04, zWB - 0.3), L_D)
    superquadric(part, (0, hipY + 0.08, seatZ - 0.05), (0.1, 0.035, 0.16), L_T, e1=0.4, e2=0.4, nu=12, nv=6)
    box(part, (-0.15, floorY, zWB - 0.45), (0.15, d["cowlHeight"] - 0.25, zWB - 0.25), L_D)
    tube(part, [np.array([0.0, hipY + 0.04, seatZ + 0.38]), np.array([0.0, hipY + 0.12, seatZ + 0.36])], 0.008,
         L_CHROME, sides=8)
    superquadric(part, (0.0, hipY + 0.14, seatZ + 0.355), (0.022, 0.03, 0.022), L_D, e1=0.8, e2=0.8, nu=10, nv=6)
    # Door cards: an armrest and a pull along each door, inside the lining.
    for sx in (1.0, -1.0):
        zs = [(seatZ - 0.05, 0.5)]
        if d["rearRow"] and not d["twoDoors"]:
            zs.append((seatZ - 0.9, 0.4))
        for zc, half in zs:
            sec = design.at(zc)
            x = sx * (sec[0] - 0.11)
            superquadric(part, (x, hipY + 0.12, zc), (0.045, 0.03, half * 0.6), L_T, e1=0.4, e2=0.4, nu=12, nv=6)
            if fine:
                box(part, (x - 0.015, hipY + 0.2, zc + half * 0.25), (x + 0.015, hipY + 0.215, zc + half * 0.45), L_CHROME)
    # Pedals.
    if fine:
        for x, w in ((0.47, 0.03), (0.32, 0.05)):
            box(part, (x - w, floorY + 0.06, seatZ + 0.86), (x + w, floorY + 0.14, seatZ + 0.87), L_D)

    # Steering wheel: a rim (a ring of tube), three spokes, a hub, the column.
    c = np.array(d["steeringWheel"], float)
    axis = norm(np.array([0.0, 0.42, -1.0]))  # toward the driver
    right = np.array([1.0, 0, 0])
    upW = norm(np.cross(axis, right))
    rim = []
    for k in range(37 if fine else 13):
        a = 2 * math.pi * k / (36 if fine else 12)
        rim.append(c + (right * math.cos(a) + upW * math.sin(a)) * 0.185)
    tube(part, rim, 0.017, look(PLAIN, (0.045, 0.045, 0.048)), sides=10 if fine else 5, caps=False)
    for a in (0.0, math.pi, -math.pi / 2):
        tube(part, [c, c + (right * math.cos(a) + upW * math.sin(a)) * 0.175], 0.012, look(PLAIN, (0.05, 0.05, 0.055)),
             sides=6)
    B = np.column_stack([right, upW, axis])
    superquadric(part, c + axis * 0.01, (0.065, 0.055, 0.03), look(PLAIN, (0.045, 0.045, 0.05)), basis=B, e1=0.6,
                 e2=0.6, nu=16, nv=8)
    tube(part, [c - axis * 0.02, c - axis * 0.32], [0.03, 0.045], L_D, sides=10)


# ---------------------------------------------------------------------------
# Baking and writing

def to_blender(part, name):
    P, N, C, M, UV, T = part.arrays()
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(P))
    me.vertices.foreach_set("co", P.reshape(-1))
    me.loops.add(len(T) * 3)
    me.loops.foreach_set("vertex_index", T.reshape(-1).astype(np.int32))
    me.polygons.add(len(T))
    me.polygons.foreach_set("loop_start", np.arange(0, len(T) * 3, 3, dtype=np.int32))
    me.polygons.foreach_set("loop_total", np.full(len(T), 3, np.int32))
    me.update(calc_edges=True)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def bake_ao(part, occluders, samples, distance=0.6):
    """Cycles ambient occlusion per vertex (0..1), with the other parts casting too."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.world = scene.world or bpy.data.worlds.new("World")
    scene.world.light_settings.distance = distance
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    ob = to_blender(part, "bake")
    others = [to_blender(o, "occ%d" % k) for k, o in enumerate(occluders)]
    me = ob.data
    attr = me.color_attributes.new("AO", "FLOAT_COLOR", "POINT")
    me.color_attributes.active_color = attr
    mat = bpy.data.materials.new("bake")
    mat.use_nodes = True
    me.materials.append(mat)
    for o in [ob] + others:
        o.select_set(o is ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
    ao = np.zeros(len(me.vertices) * 4, np.float32)
    attr.data.foreach_get("color", ao)
    ao = ao.reshape(-1, 4)[:, 0]
    for o in [ob] + others:
        bpy.data.objects.remove(o, do_unlink=True)
    return ao


CABIN_FLOOR = 0.046  # linear luminance; x0.7 shading stays above the PBR range check's 0.0319


def apply_ao(part, ao, strength=1.0):
    P, N, C, M, UV, T = part.arrays()
    out = []
    for k in range(len(part.c)):
        a = 1.0 - strength * (1.0 - float(ao[k]))
        if part.m[k] == LAMP:
            a = 1.0
        elif part.uv[k][1] == -1.0:
            # The cabin: the bake counts the roof, doors and glass round it as occluders, and the
            # game shades the inside again with its own shadows and light. Keep only the contact
            # shading, or the albedo ends far below any real trim (the PBR range check's red).
            a = 0.7 + 0.3 * a
            # and nothing in there darker than real black plastic or cloth (~sRGB 60): stitching,
            # seams and grain painted darker read through the game's own shadowing instead.
            c = part.c[k]
            y = 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]
            if 0.0 < y < CABIN_FLOOR:
                lift = CABIN_FLOOR / y
                out.append((c[0] * lift * a, c[1] * lift * a, c[2] * lift * a))
                continue
        elif part.m[k] in (METAL, CARGLASS):
            a = 0.35 + 0.65 * a
            if tuple(part.c[k]) in STACK_COLOURS or tuple(part.c[k]) in LAMP_INNER_COLOURS:
                a = 0.6 + 0.4 * a
        c = part.c[k]
        out.append((c[0] * a, c[1] * a, c[2] * a))
    part.c = out


def transfer_ao(part, source, source_ao):
    """Ambient occlusion onto a lower LOD from the nearest point of the detailed body."""
    P, _, _, _, _, T = source.arrays()
    tree = BVHTree.FromPolygons([tuple(p) for p in P], [tuple(t) for t in T])
    ao = np.ones(part.count(), np.float32)
    for k, p in enumerate(part.p):
        loc, _, idx, _ = tree.find_nearest(Vector(p), 0.1)
        if loc is None:
            continue
        a, b, c = T[idx]
        ao[k] = (source_ao[a] + source_ao[b] + source_ao[c]) / 3.0
    return ao


def write_pack(path, meshes):
    """RLCARPK2: per mesh its name, counts and a zlib block of arrays (see CarModels.cpp readPackMesh)."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"RLCARPK2")
        f.write(struct.pack("<I", len(meshes)))
        for name, part in meshes:
            P, N, C, M, UV, T = part.arrays()
            # Zero-area triangles (where a ring closes to a point at the nose and tail, or a strip
            # folds flat) cost the GPU and shade nothing: drop them.
            if len(T):
                tri = np.asarray(T, np.int64).reshape(-1, 3)
                area2 = np.linalg.norm(np.cross(P[tri[:, 1]] - P[tri[:, 0]], P[tri[:, 2]] - P[tri[:, 0]]), axis=1)
                T = tri[area2 >= 1e-12].reshape(-1)
            raw = b"".join([
                P.astype("<f4").tobytes(),
                np.round(np.clip(norm(N), -1, 1) * 32767).astype("<i2").tobytes(),
                np.round(np.clip(C, 0, 1) * 65535).astype("<u2").tobytes(),
                M.astype("<u2").tobytes(),
                UV.astype("<f4").tobytes(),
                T.astype("<u4").tobytes(),
            ])
            packed = zlib.compress(raw, 9)
            nb = name.encode()
            f.write(struct.pack("<I", len(nb)))
            f.write(nb)
            f.write(struct.pack("<III", len(P), T.size, len(packed)))
            f.write(packed)


# ---------------------------------------------------------------------------

LOD0 = dict(step=0.02, counts=[4, 3, 3, 8, 8, 4, 12, 14])
LOD1 = dict(step=0.04, counts=[2, 1, 1, 4, 4, 2, 6, 7])
LOD2 = dict(step=0.24, counts=[1, 1, 1, 1, 1, 1, 2, 2])


def build(design_path, out_root, samples, style_path=None):
    with open(design_path) as f:
        d = json.load(f)
    design = Design(d)
    if style_path is None:
        style_path = os.path.join(HERE, "styles", d["slug"] + ".json")
    style = style_for(d, style_path)
    print("Building", d["make"], d["model"], "(%s)" % d["style"])

    # --- LOD0 ---
    shell = Body(design, style, LOD0["step"], LOD0["counts"], fine=True)
    body = Part("body")
    glass = Part("glass")
    shell.emit(body, glass)
    whole = Part("whole")  # the shell with its windows in, for laying parts on
    whole.extend(body)
    whole.extend(glass)
    surf = Surface(whole)
    print("  cut %d triangles out of the grille and intake openings" % cut_openings(body, design, style))
    print("  cut %d triangles out of the headlamps" % cut_lamps(body, surf, design, style))
    details = Part("details")
    lenses = Part("lenses")
    add_front_end(details, surf, design, style, True)
    add_headlights(details, surf, design, style, lenses, True)
    add_lamps(details, surf, design, style, -1, lenses, True)
    add_grille(details, surf, design, style)
    if style["plateFront"]:
        add_plate(details, surf, design, 1, d["bumperFront"] + 0.17)
    add_plate(details, surf, design, -1, d["beltRear"] - 0.3 if not d["bed"] else d["bumperRear"] + 0.16)
    add_badges(details, surf, design, style)
    add_handles(details, surf, design)
    add_mirrors(details, surf, design)
    add_wipers(details, design)
    add_arch_liners(details, design, True)
    add_exhaust(details, design)
    add_extras(details, surf, design, style)
    add_aero(details, surf, design, style)
    add_offroad(details, surf, design, style)
    cabin_shell = Body(design, style, LOD1["step"], LOD1["counts"], fine=False)
    cabin = Part("cabin")
    add_cabin(cabin, design, style, cabin_shell, True)
    body.extend(details)
    body.extend(cabin)
    print("  body %d triangles, glass %d" % (len(body.tris), len(glass.tris)))
    body.fix_winding()
    glass.fix_winding()
    ao = bake_ao(body, [glass], samples)
    print("  ambient occlusion: mean %.2f, 5%% %.2f" % (float(np.mean(ao)), float(np.percentile(ao, 5))))
    raw_body = Part("raw")
    raw_body.extend(body)
    apply_ao(body, ao)
    glass.extend(lenses)  # after the bake: the clear lenses mustn't shade the lamps' insides

    # --- LOD1: the shell coarser, the lamps and grille laid again, a simple cabin ---
    mid_shell = Body(design, style, LOD1["step"], LOD1["counts"], fine=False)
    mid = Part("mid")
    mid_glass = Part("midglass")
    mid_shell.emit(mid, mid_glass)
    mwhole = Part("mwhole")
    mwhole.extend(mid)
    mwhole.extend(mid_glass)
    msurf = Surface(mwhole)
    cut_openings(mid, design, style)
    cut_lamps(mid, msurf, design, style, levels=1)
    md = Part("middetails")
    add_front_end(md, msurf, design, style, False)
    add_headlights(md, msurf, design, style, mid_glass, False)
    add_lamps(md, msurf, design, style, -1, mid_glass, False)
    add_grille(md, msurf, design, style)
    add_plate(md, msurf, design, -1, d["beltRear"] - 0.3 if not d["bed"] else d["bumperRear"] + 0.16)
    add_mirrors(md, msurf, design)
    add_arch_liners(md, design, False)
    add_cabin(md, design, style, mid_shell, False)
    mid.extend(md)
    apply_ao(mid, transfer_ao(mid, raw_body, ao))

    # --- LOD2: far, glass opaque in the shell ---
    far_shell = Body(design, style, LOD2["step"], LOD2["counts"], fine=False)
    far = Part("far")
    far_shell.emit(far, None)
    fsurf = Surface(far)
    fd = Part("fardetails")
    lowstyle = merged(style, {})
    add_mirrors(fd, fsurf, design)
    far.extend(fd)
    apply_ao(far, transfer_ao(far, raw_body, ao), 0.7)

    for p in (body, glass, mid, far):
        p.fix_winding()
    print("  mid %d triangles, far %d" % (len(mid.tris), len(far.tris)))
    out = os.path.join(out_root, d["slug"], d["slug"] + ".carpack")
    # The mid body draws with the near glass (main.cpp): the glass mesh stays the detailed one.
    write_pack(out, [("body", body), ("glass", glass), ("mid", mid), ("far", far)])
    print("  wrote", os.path.relpath(out, REPO), "(%.1f MB)" % (os.path.getsize(out) / 1e6))
    # Read the file back and check it as the game will use it (check_pack.py).
    import check_pack
    fails, _ = check_pack.check_pack(out)
    for f in fails:
        print("  CHECK FAILED:", f)
    if fails:
        raise SystemExit("the built pack failed its read-back check")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("designs", nargs="+")
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "cars"))
    ap.add_argument("--samples", type=int, default=48)
    ap.add_argument("--style")
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    for p in a.designs:
        build(p, a.out, a.samples, a.style)


if __name__ == "__main__":
    main()
