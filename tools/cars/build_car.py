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
  far    ~5k triangles past 32 m, the glass opaque.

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
        P = np.array([
            [0.0, bottom],
            [W * 0.86, bottom],
            [W * 0.948, bottom + min(0.03, h * 0.12)],
            [W * 0.972, bottom + min(0.085, h * 0.26)],
            [W * 0.998, bottom + h * (0.26 + 0.5 * (cl - 0.26) * 0.9)],
            [W * 1.0, bottom + h * cl],
            [W * 0.982, shoulder],
            [roofHalf, top - crown],
            [0.0, top],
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


class Body:
    """The shell as a grid of stations x ring points, with per-quad looks."""

    def __init__(self, design, style, step, counts, fine):
        self.dz = design
        self.style = style
        self.fine = fine
        d = design.d
        self.d = d
        self.prof = Profile(design, style, counts)
        gap = 0.0035 if fine else 0.0
        self.seams = [d["doorFrontZ"], d["doorMiddleZ"]] + ([] if d["twoDoors"] else [d["doorRearZ"]])
        self.lids = [d["hoodRearZ"]] + ([d["trunkFrontZ"]] if d["trunkLid"] or d["style"] in ("hatchback", "suv") else [])
        feats = []
        if fine:
            for z in self.seams + self.lids:
                feats += [z - 0.012, z - gap, z - 0.0018, z + 0.0018, z + gap, z + 0.012]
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
        self.pos = pos
        self.base = pos.copy()
        self.nrm = self.normals(pos)
        if fine:
            self.cut_gaps()
            self.nrm = self.normals(self.pos)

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
        depth, roll = 0.0055, 0.0006
        S, R = self.pos.shape[0], self.ring
        hs = self.style["hoodSeam"]
        door_lo, door_hi = d["doorRearZ"] - 0.004, d["doorFrontZ"] + 0.004
        for i in range(S):
            z = self.z[i]
            for j in range(R):
                push = 0.0
                if self.in_door_band(j, i):
                    for sz in self.seams:
                        dz = abs(z - sz)
                        if dz < 0.0019:
                            push = max(push, depth)
                        elif dz < 0.0121 and dz > 0.003:
                            push = max(push, roll * (1 - (dz - 0.0035) / 0.0086))
                # Door bottoms along the rocker.
                if self.seg[j] == SEG_LOWER and door_lo < z < door_hi:
                    if 0.0 < self.u[j] < 0.006:
                        push = max(push, depth)
                if self.seg[j] == SEG_TOP and self.secs[i][4] < 0.5:
                    for lz in self.lids:
                        dz = abs(z - lz)
                        if dz < 0.0019:
                            push = max(push, depth)
                        elif 0.003 < dz < 0.0121:
                            push = max(push, roll)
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
            pushed = min(self.pushed[i, j], self.pushed[i + 1, j], self.pushed[i, jj], self.pushed[i + 1, jj])
            if pushed > 0.004:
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


def add_headlights(part, surf, design, style):
    d = design.d
    W = design.W
    sh = style["head"]
    beltY = d["noseHeight"]  # lamps hang from the nose's top edge
    f = outline(sh, W, beltY, 1)
    nproj = sh.get("projectors", 2)
    drl = sh.get("drl", "brow")

    def lk(r, a):
        if r > 0.9:
            return L_CHROME if r < 0.95 else L_HOUSING  # bezel, then the housing's lip
        x = math.cos(a) * r
        y = math.sin(a) * r
        # LED daytime strip.
        if drl == "brow" and y > 0.45 and r > 0.55:
            return lamp_look(0)
        if drl == "ring" and 0.7 < r < 0.84:
            return lamp_look(0)
        if drl == "c" and 0.68 < r < 0.82 and x > -0.2:
            return lamp_look(0)
        # Projector eyes along the lamp.
        for k in range(nproj):
            px = -0.55 + 1.1 * (k + 0.5) / nproj if nproj > 1 else 0.0
            if (x - px) ** 2 / 0.09 + (y + 0.05) ** 2 / 0.25 < 0.22:
                return lamp_look(0)
            if (x - px) ** 2 / 0.09 + (y + 0.05) ** 2 / 0.25 < 0.36:
                return L_CHROME
        if y < -0.62 and x > 0.3:
            return lamp_look(3)  # the amber indicator along the outer bottom
        return look(METAL, (0.55, 0.56, 0.6), 0.25)  # the reflector housing behind the lens

    # Everything sits proud of the paint (the shell has no holes): the bezel 10 mm out, the
    # lamp's insides 4-6 mm lower, so the bezel reads as the lamp's deep edge.
    def depth(r, a):
        return 0.0 if r > 0.9 else 0.0055 + 0.0015 * (1 - r)

    for side in (1.0, -1.0):
        lay_patch(part, surf, f, lk, 1, rings=14, around=72, lift=0.010, side=side, depth=depth)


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
        lay_patch(part, surf, f, lk, 1, rings=40, around=160, lift=0.012, depth=depth)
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

    lay_patch(part, surf, f2, lk2, 1, rings=14, around=128, lift=0.009,
              depth=lambda r, a: 0.0 if r > 0.9 else (0.0075 if lk2(r, a)[0] == PLAIN else 0.004))
    if style["fogs"]:
        for side in (1.0, -1.0):
            fs = {"x": it["rx"] * 0.92 + 0.08, "y": beltY - (d["bumperFront"] + it["y"]), "rx": 0.055, "ry": 0.022, "p": 2.5}
            fo = outline(fs, W, beltY, 1)
            lay_patch(part, surf, fo, lambda r, a: lamp_look(0) if r < 0.75 else L_TRIM, 1, rings=5, around=32,
                      lift=0.0025, side=side)


def add_plate(part, surf, design, end, y, seed=7):
    """A Kaskaw plate (30 x 15 cm): white, the state band in blue across the top, seven stamped
    characters (a 5 x 7 dot pattern each, from the seed)."""
    shape = {"x": 0.0, "y": 0.0, "rx": 0.153 / design.W, "ry": 0.076, "p": 16.0}
    f = outline(shape, design.W, y, end)
    rng = np.random.default_rng(seed)
    glyphs = rng.random((7, 7, 5)) < 0.45

    def lk(r, a):
        if r > 0.96:
            return L_TRIM
        x, yy = f(r, a)
        yy -= y
        if yy > 0.045:
            return look(PLAIN, PLATE_BAND)
        if -0.045 < yy < 0.03 and abs(x) < 0.126:
            cell = int((x + 0.126) / 0.036)
            cx = (x + 0.126) / 0.036 - cell
            col = int(cx * 6.0) - 0
            row = int((0.03 - yy) / 0.075 * 7)
            if 0 <= col < 5 and 0 <= row < 7 and 0 <= cell < 7 and glyphs[cell, row, col]:
                return look(PLAIN, (0.08, 0.08, 0.1))
        return look(PLAIN, PLATE)

    lay_patch(part, surf, f, lk, end, rings=24, around=160, lift=0.006)


def add_badges(part, surf, design, style):
    """The maker's roundel on the nose and the tail: a chrome ring around a dark disc."""
    d = design.d
    for end, y in ((1, d["noseHeight"] - 0.11), (-1, d["deckHeight"] - 0.09)):
        shape = {"x": 0.0, "y": 0.0, "rx": 0.045 / design.W, "ry": 0.034, "p": 2.0}
        f = outline(shape, design.W, y, end)
        lay_patch(part, surf, f, lambda r, a: L_CHROME if r > 0.72 or abs(math.sin(a) * r) < 0.12 else
                  look(PLAIN, (0.02, 0.03, 0.08)), end, rings=6, around=40, lift=0.0055)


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


def add_arch_liners(part, design, fine):
    """Black wheel wells: a half drum over each wheel, inside the arch."""
    d = design.d
    R = d["archRadius"] - 0.01
    W = design.W
    n = 28 if fine else 10
    for az in (d["frontAxleZ"], d["rearAxleZ"]):
        for sx in (1.0, -1.0):
            x0, x1 = sx * (W - 0.36), sx * (W - 0.02)
            pos = np.zeros((2, n + 1, 3))
            nrm = np.zeros_like(pos)
            for k in range(n + 1):
                a = math.pi * k / n
                yz = np.array([d["wheelRadius"] + R * math.sin(a), az + R * math.cos(a)])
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


# ---------------------------------------------------------------------------
# The cabin

TRIMS = {"dark": (0.04, 0.04, 0.044), "grey": (0.14, 0.14, 0.15), "tan": (0.36, 0.27, 0.18), "red": (0.30, 0.05, 0.04)}


def add_cabin(part, design, style, body_lowres, fine):
    d = design.d
    W = design.W
    trim = TRIMS.get(style["interior"], TRIMS["dark"])
    dark = (0.03, 0.03, 0.033)
    headliner = (0.42, 0.41, 0.38)
    carpet = (0.025, 0.025, 0.027)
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

    # Dashboard: a soft slab under the windscreen, the instrument binnacle, a screen, vents.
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
            superquadric(part, c, (0.055, 0.055, 0.004), look(PLAIN, (0.01, 0.01, 0.012)), basis=B, e1=1, e2=1, nu=20,
                         nv=4)
            tube(part, [c + B[:, 0] * 0.055 * math.cos(k * math.pi / 10) + B[:, 1] * 0.055 * math.sin(k * math.pi / 10)
                        - fwd * 0.004 for k in range(21)], 0.003, L_CHROME, sides=5, caps=False)
            box(part, c - fwd * 0.006 + np.array([-0.002, -0.004, 0]), c - fwd * 0.008 + np.array([0.035, 0.004, 0]),
                look(PLAIN, (0.9, 0.35, 0.1)))
        # The screen in the middle of the dash, and vents.
        c = np.array([0.0, y + 0.13, zWB - 0.3])
        box(part, c - np.array([0.13, 0.065, 0.008]), c + np.array([0.13, 0.065, 0.0]), look(CARGLASS, (0.01, 0.012, 0.016)))
        for x in (-W + 0.22, -0.2, 0.2, W - 0.22):
            box(part, (x - 0.06, y - 0.02, zWB - 0.345), (x + 0.06, y + 0.025, zWB - 0.33), look(PLAIN, (0.01, 0.01, 0.01)))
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
    tube(part, rim, 0.017, look(PLAIN, (0.03, 0.03, 0.032)), sides=10 if fine else 5, caps=False)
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


def apply_ao(part, ao, strength=1.0):
    P, N, C, M, UV, T = part.arrays()
    out = []
    for k in range(len(part.c)):
        a = 1.0 - strength * (1.0 - float(ao[k]))
        if part.m[k] == LAMP:
            a = 1.0
        elif part.m[k] in (METAL, CARGLASS):
            a = 0.35 + 0.65 * a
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
LOD2 = dict(step=0.11, counts=[1, 1, 1, 2, 2, 1, 3, 3])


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
    details = Part("details")
    add_headlights(details, surf, design, style)
    add_taillights(details, surf, design, style)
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

    # --- LOD1: the shell coarser, the lamps and grille laid again, a simple cabin ---
    mid_shell = Body(design, style, LOD1["step"], LOD1["counts"], fine=False)
    mid = Part("mid")
    mid_glass = Part("midglass")
    mid_shell.emit(mid, mid_glass)
    mwhole = Part("mwhole")
    mwhole.extend(mid)
    mwhole.extend(mid_glass)
    msurf = Surface(mwhole)
    md = Part("middetails")
    add_headlights(md, msurf, design, style)
    add_taillights(md, msurf, design, style)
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
