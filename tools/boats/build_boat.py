"""Builds one of Redline's boats in Blender and writes its boat pack.

    python tools/boats/build_boat.py tools/boats/designs/big-shoulders-25.json
        [--out assets/boats] [--samples 32]

Runs in headless Blender (the `bpy` module from PyPI: pip install bpy, or Blender's own Python).
The game never needs Blender: the pack it writes is committed as
assets/boats/<slug>/<slug>.boatpack and read by game/src/water/BoatMeshes.cpp (boatMeshes). A boat
without a pack keeps the one the game builds in code.

What goes in:
  tools/boats/designs/<slug>.json   the game's own numbers for the boat
                                    (RedlineBoatChecks export tools/boats/designs [slug]): the hull's
                                    stations (the same lines the physics floats), the cockpit sole,
                                    the waterline at rest, the deck blocks the player collides with,
                                    the helm and the engine pivot. The model follows them, so what you
                                    see is what you stand on and what floats.

What comes out (hull frame: +Z forward, +X the boat's port side, y = 0 the keel at the transom):
  hull    the hull with spray strakes, reversed chines, keel and boot stripe, rubrail with a steel
          insert, gunwale cap, cockpit liner with toe kicks and bolsters, the sole with hatches,
          and every fitting aboard (console, helm, leaning post, T-top, rails, cleats, lights).
          Ambient occlusion is baked into the vertex colours by Cycles.
  engine  what the helm turns, about the engine pivot (an outboard: cowling, midsection, gearcase,
          propeller).

Every boat is drawn from original measurements and designs: no real boat is copied.
"""

import argparse
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)

from meshkit import (EMISSIVE, METAL, PAINT, PLAIN, CARGLASS, Part, add_grid, bake_ao, box, cup, disc, look, norm,  # noqa: E402
                     ring, smoothstep, superquadric, tube, write_pack, _orient_range)

# ---------------------------------------------------------------------------
# Looks

STEEL = look(METAL, (0.80, 0.81, 0.83), 0.08)        # polished 316 stainless
BRUSHED = look(METAL, (0.62, 0.63, 0.65), 0.45)
ALU_WHITE = look(PAINT, (0.90, 0.90, 0.88))           # powder-coated aluminium tube
RUBBER = look(PLAIN, (0.035, 0.035, 0.038))
VINYL_BLACK = look(PLAIN, (0.045, 0.045, 0.05))
GROOVE = look(PLAIN, (0.10, 0.10, 0.10))
SEAM = look(PLAIN, (0.62, 0.61, 0.57))
DASH = look(PLAIN, (0.05, 0.05, 0.055))
SCREEN_OFF = look(CARGLASS, (0.02, 0.025, 0.03))
SCREEN_ON = look(EMISSIVE, (0.05, 0.11, 0.17))         # chartplotter glow (dim)
SCREEN_MAP = look(EMISSIVE, (0.10, 0.16, 0.10))
GAUGE_FACE = look(PLAIN, (0.03, 0.03, 0.035))
NEEDLE = look(EMISSIVE, (0.9, 0.35, 0.1))
SCREEN_GLASS = look(CARGLASS, (0.12, 0.13, 0.14))      # tinted acrylic windscreen
UPHOLSTERY = look(PLAIN, (0.90, 0.89, 0.84))
UPHOLSTERY_ACCENT = look(PLAIN, (0.16, 0.20, 0.27))
COOLER = look(PLAIN, (0.86, 0.86, 0.84))
COOLER_LATCH = look(PLAIN, (0.05, 0.05, 0.055))
RED_LIGHT = look(EMISSIVE, (1.0, 0.08, 0.06))
GREEN_LIGHT = look(EMISSIVE, (0.08, 1.0, 0.3))
WHITE_LIGHT = look(EMISSIVE, (1.0, 0.97, 0.88))
LED = look(EMISSIVE, (0.75, 0.78, 0.82))
ANTENNA = look(PAINT, (0.95, 0.95, 0.94))
ANODE = look(METAL, (0.55, 0.56, 0.55), 0.7)
PROP = look(METAL, (0.74, 0.75, 0.77), 0.15)
DRAIN = look(PLAIN, (0.02, 0.02, 0.02))


def paint(col):
    return look(PAINT, col)


def plain(col):
    return look(PLAIN, col)


# ---------------------------------------------------------------------------
# The hull's lines (the game's numbers)

class Lines:
    """Stations from the design: z, chine, sheer, keelY, chineY, sheerY, sole at t in 0..1."""

    def __init__(self, d):
        a = np.array(d["stations"], float)
        self.t = a[:, 0]
        self.cols = a[:, 1:]
        self.length = d["length"]

    def at(self, t):
        t = float(np.clip(t, 0.0, 1.0))
        row = np.array([np.interp(t, self.t, self.cols[:, k]) for k in range(self.cols.shape[1])])
        z, chine, sheer, keel, chineY, sheerY, sole = row
        return dict(t=t, z=z, chine=chine, sheer=sheer, keelY=keel, chineY=chineY, sheerY=sheerY, sole=sole)

    def t_at(self, z):
        return float(np.clip((z + self.length * 0.5) / self.length, 0.0, 1.0))


def half_width(s, y):
    """As HullModel::halfWidthAt: keel -> chine (straight), chine -> topside bulge -> gunwale."""
    sideX = s["chine"] + (s["sheer"] - s["chine"]) * 0.62
    sideY = s["chineY"] + (s["sheerY"] - s["chineY"]) * 0.5
    pts = [(0.0, s["keelY"]), (s["chine"], s["chineY"]), (sideX, sideY), (s["sheer"], s["sheerY"])]
    if y <= pts[0][1]:
        return 0.0
    for i in range(3):
        if y <= pts[i + 1][1]:
            k = (y - pts[i][1]) / max(pts[i + 1][1] - pts[i][1], 1e-5)
            return pts[i][0] + (pts[i + 1][0] - pts[i][0]) * k
    return s["sheer"]


def inner(s, y, liner):
    return max(half_width(s, y) - liner, 0.0)


# ---------------------------------------------------------------------------
# Slicing a grid surface at level heights (crisp paint lines)

def grid_triangles(pos, nrm):
    rows, cols = pos.shape[0], pos.shape[1]
    P = pos.reshape(-1, 3)
    N = nrm.reshape(-1, 3)
    T = []
    for i in range(rows - 1):
        for j in range(cols - 1):
            a, b, c, d = i * cols + j, (i + 1) * cols + j, (i + 1) * cols + j + 1, i * cols + j + 1
            T.append((a, b, c))
            T.append((a, c, d))
    return P, N, np.array(T, np.int64)


def slice_levels(P, N, T, levels):
    """Splits triangles crossing any y = level so each lies within one band."""
    P = [np.asarray(p, float) for p in P]
    N = [np.asarray(n, float) for n in N]
    tris = [tuple(t) for t in T]
    for lv in levels:
        out = []
        cache = {}

        def cut(a, b):
            key = (min(a, b), max(a, b))
            v = cache.get(key)
            if v is None:
                ya, yb = P[a][1], P[b][1]
                k = (lv - ya) / (yb - ya)
                P.append(P[a] + (P[b] - P[a]) * k)
                N.append(norm(N[a] + (N[b] - N[a]) * k))
                v = len(P) - 1
                cache[key] = v
            return v

        for (a, b, c) in tris:
            ys = [P[a][1] - lv, P[b][1] - lv, P[c][1] - lv]
            above = [y > 1e-6 for y in ys]
            below = [y < -1e-6 for y in ys]
            if not any(above) or not any(below):
                out.append((a, b, c))
                continue
            vs = [a, b, c]
            # rotate so vs[0] is the lone vertex on its side
            for r in range(3):
                s0 = above[r]
                if (above[(r + 1) % 3] != s0 or below[(r + 1) % 3] == below[r]) and \
                        (above[(r + 2) % 3] != s0 or below[(r + 2) % 3] == below[r]):
                    pass
            # find lone vertex: side differs from both others
            side = [1 if above[k] else (-1 if below[k] else 0) for k in range(3)]
            lone = None
            for r in range(3):
                o1, o2 = side[(r + 1) % 3], side[(r + 2) % 3]
                if side[r] != 0 and o1 != side[r] and o2 != side[r]:
                    lone = r
                    break
            if lone is None:
                out.append((a, b, c))
                continue
            v0, v1, v2 = vs[lone], vs[(lone + 1) % 3], vs[(lone + 2) % 3]
            s1, s2 = side[(lone + 1) % 3], side[(lone + 2) % 3]
            if s1 == 0:
                m2 = cut(v0, v2)
                out += [(v0, v1, m2), (v1, v2, m2)]
            elif s2 == 0:
                m1 = cut(v0, v1)
                out += [(v0, m1, v2), (m1, v1, v2)]
            else:
                m1, m2 = cut(v0, v1), cut(v0, v2)
                out += [(v0, m1, m2), (m1, v1, v2), (m1, v2, m2)]
        tris = out
    return np.array(P), np.array(N), np.array(tris, np.int64)


def emit(part, P, N, T, look_of):
    """Triangles into a part, each with the look of its centre (vertices shared within a look)."""
    cache = {}
    start = part.count()
    for (a, b, c) in T:
        lk = look_of((P[a] + P[b] + P[c]) / 3.0)
        if lk is None:
            continue
        ids = []
        for v in (a, b, c):
            key = (v, lk)
            k = cache.get(key)
            if k is None:
                k = part.vertex(P[v], N[v], lk)
                cache[key] = k
            ids.append(k)
        part.tri(*ids)
    _orient_range(part, start)


def grid_normals(pos, outward):
    """Smooth normals of a [rows, cols] grid, turned to face `outward(p)`."""
    du = np.gradient(pos, axis=1)
    dv = np.gradient(pos, axis=0)
    n = norm(np.cross(du, dv))
    for i in range(pos.shape[0]):
        for j in range(pos.shape[1]):
            if np.dot(n[i, j], outward(pos[i, j])) < 0.0:
                n[i, j] = -n[i, j]
    return n


# ---------------------------------------------------------------------------
# The boat

class Boat:
    def __init__(self, d, fine=True):
        self.d = d
        self.L = Lines(d)
        self.fine = fine
        self.hull = Part("hull")
        self.engine = Part("engine")
        self.wl = d["waterline"]
        self.liner = d["liner"]
        self.gel = paint(d["hullColour"])
        self.stripe = paint(d["stripeColour"])
        self.bottom = plain(d["bottomColour"])
        self.deck = plain(np.array(d["deckColour"]) * 0.97)
        self.nonskid = plain(np.array(d["deckColour"]) * 0.90)
        self.pivot = np.array(d["enginePivot"], float)

    def st(self, t):
        return self.L.at(t)

    def stations(self, t0, t1, per_m=10):
        n = max(8, int((t1 - t0) * self.L.length * per_m))
        return [t0 + (t1 - t0) * k / n for k in range(n + 1)]

    # --- the outside of the hull -------------------------------------------------

    def profile(self, s, side):
        """One side's section from the keel up, as crease-separated runs of (x, y).
        Spray strakes on the bottom (fading out forward), a reversed chine flat, the topsides."""
        t = s["t"]
        keel = np.array([0.0, s["keelY"]])
        chine = np.array([s["chine"], s["chineY"]])
        sideX = s["chine"] + (s["sheer"] - s["chine"]) * 0.62
        sideY = s["chineY"] + (s["sheerY"] - s["chineY"]) * 0.5
        bulge = np.array([sideX, sideY])
        sheer = np.array([s["sheer"], s["sheerY"]])
        fade = float(np.clip((0.82 - t) / 0.2, 0.0, 1.0)) * float(np.clip(t / 0.02 + 0.3, 0.0, 1.0))
        runs = []
        # The bottom: keel to chine, split by the strakes.
        bottom = [keel]
        for u in (0.36, 0.68):
            p = keel + (chine - keel) * u
            w = 0.032 * fade + 1e-4
            # the strake: a flat underside sticking out, then a steep face back up to the bottom
            q = p + np.array([w, 0.0])
            ub = u + w / max(chine[0] - keel[0], 1e-3)
            r = keel + (chine - keel) * min(ub, 0.99)
            bottom.append(p)
            runs.append(bottom)
            runs.append([p, q])
            runs.append([q, r])
            bottom = [r]
        bottom.append(chine)
        runs.append(bottom)
        # The reversed chine: a flat turned slightly down, then the topsides.
        cw = 0.055 * float(np.clip((0.9 - t) / 0.25, 0.0, 1.0)) + 1e-4
        flat = chine + np.array([cw, -0.008])
        runs.append([chine, flat])
        lift = np.array([chine[0] + cw, chine[1] + 0.03])
        runs.append([flat, lift])
        top = [lift]
        for k in range(1, 7):
            u = k / 6.0
            # a smooth curve through the bulge (quadratic Bezier with the bulge as the control)
            p = (1 - u) ** 2 * lift + 2 * (1 - u) * u * bulge + u * u * sheer
            top.append(p)
        runs.append(top)
        return runs

    def add_skin(self):
        ts = self.stations(0.0, 1.0, 14 if self.fine else 4)
        stripe_lo = self.wl + 0.03
        stripe_hi = stripe_lo + 0.13
        sheer_lo = None
        profiles = [self.profile(self.st(t), 1) for t in ts]
        nruns = len(profiles[0])
        centre = lambda p: np.array([p[0], p[1] - 0.6, 0.0])
        allP, allN, allT = [], [], []
        base = 0
        for side in (1.0, -1.0):
            for r in range(nruns):
                npts = len(profiles[0][r])
                if npts < 2:
                    continue
                # resample each run to a few points along its length
                m = max(npts, 2 if npts == 2 else npts * 2)
                pos = np.zeros((len(ts), m, 3))
                for i, t in enumerate(ts):
                    pts = np.array(profiles[i][r])
                    seg = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
                    total = max(seg[-1], 1e-6)
                    for j in range(m):
                        u = total * j / (m - 1)
                        x = np.interp(u, seg, pts[:, 0])
                        y = np.interp(u, seg, pts[:, 1])
                        pos[i, j] = (side * x, y, self.st(t)["z"])
                def outward(p, side=side):
                    st = self.st(self.L.t_at(p[2]))
                    return np.array([p[0] + side * 0.02, p[1] - 0.5 * (st["keelY"] + st["sheerY"]), 0.0])
                nrm = grid_normals(pos, outward)
                P, N, T = grid_triangles(pos, nrm)
                allP.append(P)
                allN.append(N)
                allT.append(T + base)
                base += len(P)
        P = np.concatenate(allP)
        N = np.concatenate(allN)
        T = np.concatenate(allT)
        top = max(self.st(t)["sheerY"] for t in ts)
        sheer_lo = self.st(0.0)["sheerY"] - 0.16
        P, N, T = slice_levels(P, N, T, [stripe_lo, stripe_hi])

        def look_of(c):
            if c[1] < stripe_lo:
                return self.bottom
            if c[1] < stripe_hi:
                return self.stripe
            return self.gel
        emit(self.hull, P, N, T, look_of)
        self.add_transom(stripe_lo, stripe_hi)
        self.add_keel_strip()

    def add_transom(self, stripe_lo, stripe_hi):
        s = self.st(0.0)
        runs = self.profile(s, 1)
        pts = []
        for r in runs:
            for p in r:
                if not pts or np.linalg.norm(np.array(p) - pts[-1]) > 1e-5:
                    pts.append(np.array(p))
        poly = [(p[0], p[1]) for p in pts]
        poly_full = [(-x, y) for x, y in reversed(poly)] + poly[1:]
        P = [np.array([x, y, s["z"]]) for x, y in poly_full]
        c = np.array([0.0, (s["keelY"] + s["sheerY"]) * 0.5, s["z"]])
        P.append(c)
        ci = len(P) - 1
        T = [(ci, k, k + 1) for k in range(len(poly_full) - 1)]
        T.append((ci, len(poly_full) - 1, 0))
        N = [np.array([0.0, 0.0, -1.0])] * len(P)
        P, N, T = slice_levels(np.array(P), np.array(N), np.array(T), [stripe_lo, stripe_hi])

        def look_of(cc):
            if cc[1] < stripe_lo:
                return self.bottom
            if cc[1] < stripe_hi:
                return self.stripe
            return self.gel
        emit(self.hull, P, N, T, look_of)
        # Drain plug, trim tabs and the transducer on the transom.
        disc(self.hull, (0.35, s["keelY"] + 0.12, s["z"] - 0.004), (0, 0, -1), 0.025, BRUSHED, 12)
        for sx in (1.0, -1.0):
            x = sx * (s["chine"] * 0.62)
            y = s["keelY"] + (s["chineY"] - s["keelY"]) * 0.62 + 0.01
            box(self.hull, (x - 0.16, y - 0.008, s["z"] - 0.22), (x + 0.16, y + 0.004, s["z"]), BRUSHED)
            tube(self.hull, [(x, y + 0.006, s["z"] - 0.12), (x, y + 0.16, s["z"] - 0.015)], 0.012, BRUSHED, 8)
        box(self.hull, (-0.62, s["keelY"] + 0.08, s["z"] - 0.14), (-0.5, s["keelY"] + 0.14, s["z"]), VINYL_BLACK)

    def add_keel_strip(self):
        pts = []
        for t in self.stations(0.0, 1.0, 6):
            s = self.st(t)
            pts.append((0.0, s["keelY"] - 0.012, s["z"]))
        tube(self.hull, pts, 0.022, self.bottom, 6)

    # --- the gunwale, rubrail and cockpit -----------------------------------------

    def add_gunwale(self):
        ts = self.stations(0.0, 0.995, 12 if self.fine else 4)
        liner = self.liner
        for side in (1.0, -1.0):
            # The cap: inner edge, flat, rounded outer roll down to the rubrail.
            rows = []
            for t in ts:
                s = self.st(t)
                xi = inner(s, s["sheerY"], liner)
                xo = s["sheer"]
                y = s["sheerY"]
                ring_pts = [(xi - 0.012, y - 0.02), (xi, y), (xi + 0.02, y + 0.012)]
                for k in range(5):
                    a = k / 4.0
                    ring_pts.append((xi + 0.02 + (xo - 0.03 - xi - 0.02) * a, y + 0.012 + 0.006 * math.sin(math.pi * a)))
                for k in range(1, 5):
                    a = math.pi * 0.5 * k / 4.0
                    ring_pts.append((xo - 0.03 + 0.03 * math.sin(a), y + 0.012 - 0.03 * (1 - math.cos(a))))
                rows.append([(side * x, yy, s["z"]) for x, yy in ring_pts])
            pos = np.array(rows)
            nrm = grid_normals(pos, lambda p: np.array([0.0, 1.0, 0.0]))
            looks = [[self.gel] * (pos.shape[1] - 1) for _ in range(pos.shape[0] - 1)]
            add_grid(self.hull, pos, nrm, looks)
            # The rubrail: a D-section of black vinyl with a polished steel insert along its face.
            rail, insert = [], []
            for t in ts:
                s = self.st(t)
                rail.append((side * (s["sheer"] + 0.012), s["sheerY"] - 0.035, s["z"]))
                insert.append((side * (s["sheer"] + 0.040), s["sheerY"] - 0.035, s["z"]))
            tube(self.hull, rail, 0.036, VINYL_BLACK, 10)
            tube(self.hull, insert, 0.011, STEEL, 8)
        # Rubrail round the transom corners and along the transom top.
        s0 = self.st(0.0)
        tube(self.hull, [(s0["sheer"] + 0.012, s0["sheerY"] - 0.035, s0["z"]),
                         (s0["sheer"] - 0.1, s0["sheerY"] - 0.035, s0["z"] - 0.012),
                         (-s0["sheer"] + 0.1, s0["sheerY"] - 0.035, s0["z"] - 0.012),
                         (-s0["sheer"] - 0.012, s0["sheerY"] - 0.035, s0["z"])], 0.03, VINYL_BLACK, 10)
        # The stem: a steel rub strip on the bow.
        pts = []
        for t in np.linspace(0.9, 1.0, 10):
            s = self.st(t)
            pts.append((0.0, s["sheerY"] - 0.02 - 0.3 * (1 - (t - 0.9) / 0.1) * 0.0, s["z"] + 0.012))
        s1 = self.st(1.0)
        tube(self.hull, [(0.0, s1["keelY"] + 0.05, s1["z"] + 0.01), (0.0, s1["sheerY"] - 0.04, s1["z"] + 0.014)], 0.012, STEEL, 8)

    def add_cockpit(self):
        """Liner walls with a toe kick, the sole, the transom's inner face, bolsters, scuppers."""
        d = self.d
        liner = self.liner
        t0, t1 = d["cockpit"]
        ts = self.stations(t0, min(t1, 0.985), 12 if self.fine else 4)
        for side in (1.0, -1.0):
            rows = []
            for t in ts:
                s = self.st(t)
                y0, y1 = s["sole"], s["sheerY"]
                pts = []
                kick = 0.11
                # toe kick: a recess along the foot of the wall
                xk = inner(s, y0 + kick, liner)
                pts.append((inner(s, y0, liner) + 0.06, y0))
                pts.append((xk + 0.06, y0 + kick))
                pts.append((xk, y0 + kick + 0.012))
                for k in range(1, 9):
                    y = y0 + kick + 0.012 + (y1 - 0.02 - y0 - kick - 0.012) * k / 8.0
                    pts.append((inner(s, y, liner), y))
                pts.append((inner(s, y1, liner) - 0.012, y1 - 0.02))
                rows.append([(side * x, y, s["z"]) for x, y in pts])
            pos = np.array(rows)
            nrm = grid_normals(pos, lambda p: np.array([-p[0], 0.0, 0.0]))
            looks = [[self.deck if j < 2 else self.gel for j in range(pos.shape[1] - 1)] for _ in range(pos.shape[0] - 1)]
            add_grid(self.hull, pos, nrm, looks)
        # The sole, crowned slightly to its drains, with hatch gutters.
        rows = []
        for t in ts:
            s = self.st(t)
            y = s["sole"]
            x = inner(s, y, liner) + 0.06
            rows.append([(-x + 2 * x * k / 10.0, y + 0.006 * math.sin(math.pi * k / 10.0), s["z"]) for k in range(11)])
        pos = np.array(rows)
        nrm = np.zeros_like(pos)
        nrm[..., 1] = 1.0
        looks = [[self.nonskid] * 10 for _ in range(pos.shape[0] - 1)]
        add_grid(self.hull, pos, nrm, looks)
        # The transom's inside: a face with a fold-down bench.
        s = self.st(t0)
        z = s["z"] + liner
        y0, y1 = s["sole"], s["sheerY"]
        xs = inner(s, y1, liner)
        P = np.array([[-inner(s, y0, liner), y0, z], [inner(s, y0, liner), y0, z], [xs, y1, z], [-xs, y1, z]])
        quad(self.hull, P, (0, 0, 1), self.gel)
        cap = np.array([[-s["sheer"], y1, s["z"]], [s["sheer"], y1, s["z"]], [xs, y1, z], [-xs, y1, z]])
        quad(self.hull, cap, (0, 1, 0), self.gel)
        # fold-down bench, stowed up against the transom
        box(self.hull, (-0.62, y0 + 0.36, z), (0.62, y0 + 0.74, z + 0.07), UPHOLSTERY)
        for sx in (-0.6, 0.6):
            box(self.hull, (sx - 0.02, y0 + 0.3, z), (sx + 0.02, y0 + 0.36, z + 0.05), STEEL)
        # Scuppers each side at the transom (the self-bailing cockpit drains), with flapper valves.
        for sx in (1.0, -1.0):
            x = sx * (inner(s, y0 + 0.05, liner) - 0.05)
            disc(self.hull, (x, y0 + 0.04, z + 0.003), (0, 0, 1), 0.035, DRAIN, 14)
            ring(self.hull, (x, y0 + 0.04, z + 0.004), (0, 0, 1), 0.04, 0.006, STEEL, 16, 6)
        # Padded coaming bolsters along the aft cockpit walls, stitched in panels.
        for side in (1.0, -1.0):
            bolster = Part("b")
            for t in self.stations(0.04, 0.42, 10)[:-1]:
                pass
            ta, tb = 0.04, 0.42
            ts2 = self.stations(ta, tb, 10)
            rows = []
            for t in ts2:
                s2 = self.st(t)
                ylo, yhi = s2["sheerY"] - 0.36, s2["sheerY"] - 0.07
                pts = []
                for k in range(7):
                    a = math.pi * k / 6.0
                    y = ylo + (yhi - ylo) * (1 - math.cos(a)) * 0.5
                    x = inner(s2, y, liner) - 0.045 * math.sin(a)
                    pts.append((side * x, y, s2["z"]))
                rows.append(pts)
            pos = np.array(rows)
            nrm = grid_normals(pos, lambda p: np.array([-p[0], 0.0, 0.0]))
            looks = [[UPHOLSTERY] * (pos.shape[1] - 1) for _ in range(pos.shape[0] - 1)]
            add_grid(self.hull, pos, nrm, looks)
            for t in np.linspace(ta + 0.06, tb - 0.04, 4):
                s2 = self.st(t)
                seam = []
                for k in range(7):
                    a = math.pi * k / 6.0
                    y = s2["sheerY"] - 0.36 + 0.29 * (1 - math.cos(a)) * 0.5
                    seam.append((side * (inner(s2, y, liner) - 0.047 * math.sin(a)), y, s2["z"]))
                tube(self.hull, seam, 0.003, SEAM, 4, caps=False)

    # --- fittings ---------------------------------------------------------------------

    def cleat(self, t, side, size=1.0):
        s = self.st(t)
        x = side * (s["sheer"] - 0.07)
        y = s["sheerY"] + 0.012
        z = s["z"]
        h = 0.045 * size
        # base pad and two horns
        superquadric(self.hull, (x, y + 0.008, z), (0.022 * size, 0.008, 0.05 * size), STEEL, e1=0.5, e2=0.5, nu=12, nv=4)
        for dz in (-1.0, 1.0):
            tube(self.hull, [(x, y + 0.01, z + dz * 0.025 * size), (x, y + h * 0.8, z + dz * 0.04 * size),
                             (x, y + h, z + dz * 0.1 * size)], [0.012 * size, 0.011 * size, 0.006 * size], STEEL, 8)
        tube(self.hull, [(x, y + h * 0.85, z - 0.06 * size), (x, y + h * 0.9, z + 0.06 * size)], 0.012 * size, STEEL, 8)

    def rod_holder_flush(self, t, side, rake=0.25):
        s = self.st(t)
        xi = inner(s, s["sheerY"], self.liner)
        x = side * (xi + 0.045)
        c = np.array([x, s["sheerY"] + 0.016, s["z"]])
        n = norm(np.array([-side * 0.12, 1.0, -rake]))
        ring(self.hull, c, n, 0.026, 0.006, STEEL, 18, 6)
        cup(self.hull, c, n, 0.021, 0.12, DRAIN, DRAIN, 14)

    def bow_rail(self, t0, t1, height=0.62, posts=6):
        port, stbd = [], []
        ts = list(np.linspace(t0, t1, 24))
        for t in ts:
            s = self.st(t)
            x = max(inner(s, s["sheerY"], 0.04), 0.05)
            port.append((x, s["sheerY"] + height, s["z"]))
            stbd.append((-x, s["sheerY"] + height, s["z"]))
        # join across the bow in a smooth bend
        s1 = self.st(t1)
        tip = (0.0, s1["sheerY"] + height, s1["z"] + 0.05)
        path = port + [tip] + list(reversed(stbd))
        tube(self.hull, path, 0.0165, STEEL, 10)
        for k in range(posts):
            t = t0 + (t1 - t0) * k / (posts - 1) * 0.92
            s = self.st(t)
            x = max(inner(s, s["sheerY"], 0.04), 0.05)
            for sx in (1.0, -1.0):
                tube(self.hull, [(sx * x, s["sheerY"] + 0.015, s["z"]), (sx * x, s["sheerY"] + height, s["z"])], 0.014, STEEL, 8)
                superquadric(self.hull, (sx * x, s["sheerY"] + 0.02, s["z"]), (0.035, 0.01, 0.035), STEEL, e1=0.6, e2=1.0, nu=12, nv=4)
        # a mid rail on the forward half
        mid_p, mid_s = [], []
        for t in np.linspace(t0, t1 - 0.02, 16):
            s = self.st(t)
            x = max(inner(s, s["sheerY"], 0.04), 0.05)
            mid_p.append((x, s["sheerY"] + height * 0.5, s["z"]))
            mid_s.append((-x, s["sheerY"] + height * 0.5, s["z"]))
        tube(self.hull, mid_p, 0.011, STEEL, 8)
        tube(self.hull, mid_s, 0.011, STEEL, 8)

    def nav_lights(self, t=0.975):
        s = self.st(t)
        y = s["sheerY"] + 0.02
        # a combination bow light: a steel body, red to port, green to starboard
        superquadric(self.hull, (0.0, y + 0.03, s["z"]), (0.05, 0.03, 0.06), STEEL, e1=0.5, e2=0.5, nu=14, nv=6)
        superquadric(self.hull, (0.035, y + 0.035, s["z"] + 0.01), (0.018, 0.022, 0.04), RED_LIGHT, e1=0.5, e2=0.5, nu=10, nv=6)
        superquadric(self.hull, (-0.035, y + 0.035, s["z"] + 0.01), (0.018, 0.022, 0.04), GREEN_LIGHT, e1=0.5, e2=0.5, nu=10, nv=6)
        # the all-round white light on a pole, starboard aft corner
        a = self.st(0.025)
        base = np.array([-(inner(a, a["sheerY"], self.liner) + 0.05), a["sheerY"] + 0.015, a["z"]])
        ring(self.hull, base, (0, 1, 0), 0.03, 0.008, STEEL, 16, 6)
        tube(self.hull, [base, base + (0, 1.05, 0)], 0.012, STEEL, 8)
        superquadric(self.hull, base + (0, 1.08, 0), (0.03, 0.035, 0.03), WHITE_LIGHT, e1=1.0, e2=1.0, nu=12, nv=8)
        disc(self.hull, base + (0, 1.116, 0), (0, 1, 0), 0.032, BRUSHED, 12)

    def anchor_locker(self):
        """The bow: an anchor locker lid on the foredeck, the roller and the anchor itself, stowed."""
        s = self.st(0.93)
        y = s["sheerY"] + 0.014
        # bow roller casting on the stem
        s1 = self.st(0.995)
        superquadric(self.hull, (0.0, s1["sheerY"] + 0.04, s1["z"] - 0.1), (0.04, 0.03, 0.22), STEEL, e1=0.4, e2=0.4, nu=14, nv=6)
        tube(self.hull, [(-0.03, s1["sheerY"] + 0.05, s1["z"] + 0.08), (0.03, s1["sheerY"] + 0.05, s1["z"] + 0.08)], 0.028, RUBBER, 12)
        # the anchor's shank lying in the roller, the flukes hanging off the bow
        tube(self.hull, [(0.0, s1["sheerY"] + 0.075, s1["z"] - 0.35), (0.0, s1["sheerY"] + 0.09, s1["z"] + 0.1)], 0.012, STEEL, 8)
        tip = np.array([0.0, s1["sheerY"] - 0.05, s1["z"] + 0.16])
        for sx in (1.0, -1.0):
            P = np.array([[0.0, s1["sheerY"] + 0.09, s1["z"] + 0.1], [sx * 0.14, s1["sheerY"] - 0.02, s1["z"] + 0.09],
                          tip, [0.0, s1["sheerY"] + 0.02, s1["z"] + 0.12]])
            quad(self.hull, P, (sx, 0.2, 0.6), STEEL, both=True)
        # chain running aft to the windlass pipe
        prev = None
        for k in range(10):
            a = k / 9.0
            p = np.array([0.0, s1["sheerY"] + 0.07, s1["z"] - 0.35 - 0.3 * a])
            ring(self.hull, p, (0, 0, 1) if k % 2 else (1, 0, 0), 0.016, 0.004, BRUSHED, 10, 4)
        # the locker lid: a recessed gutter outline and a flush pull
        sw = min(inner(s, s["sheerY"], self.liner) * 0.4, inner(s, s["sole"] + 0.02, self.liner) - 0.02)
        z0, z1 = s["z"] - 0.25, s["z"] + 0.15
        sole = s["sole"]
        hatch(self.hull, (-sw, sole, z0), (sw, sole, z1), self.nonskid)

    def hatches(self):
        """Fish boxes in the sole and the in-floor storage aft."""
        d = self.d
        for (ta, tb, w) in ((0.66, 0.80, 0.42), (0.16, 0.30, 0.45)):
            sa, sb = self.st(ta), self.st(tb)
            y = max(sa["sole"], sb["sole"])
            w = min(w, inner(sa, y + 0.02, self.liner) - 0.03, inner(sb, y + 0.02, self.liner) - 0.03)
            hatch(self.hull, (-w, y, sa["z"]), (w, y, sb["z"]), self.nonskid)

    def console(self, z0, z1, w, y0, height):
        """A centre console: rounded fibreglass body, dash with screens, helm, throttle, windscreen and grab rail."""
        hull = self.hull
        cz = 0.5 * (z0 + z1)
        top = y0 + height
        # the body: a rounded box, its front (forward) face leaning back
        superquadric(hull, (0.0, y0 + height * 0.5, cz), (w, height * 0.5, (z1 - z0) * 0.5), self.gel, e1=0.12, e2=0.22, nu=28, nv=10)
        # toe kick round the base
        box(hull, (-w + 0.03, y0, z0 + 0.03), (w - 0.03, y0 + 0.08, z1 - 0.03), self.deck)
        # the dash: an angled panel facing the helm (aft and up)
        dz0, dz1 = z0 - 0.01, z0 + 0.26
        dy0, dy1 = top - 0.04, top + 0.26
        dn = norm(np.array([0.0, dz1 - dz0, -(dy1 - dy0)]))
        dn = dn if dn[2] < 0 else -dn
        P = np.array([[-w + 0.02, dy0, dz0], [w - 0.02, dy0, dz0], [w - 0.02, dy1, dz1], [-w + 0.02, dy1, dz1]])
        quad(hull, P, dn, DASH)
        # the console's top behind the dash, filled up to the dash's top edge
        box(hull, (-w, top - 0.02, z0 + 0.24), (w, top + 0.28, z1), self.gel)
        # the panel's eyebrow (glare shield)
        box(hull, (-w, dy1, dz1 - 0.04), (w, dy1 + 0.04, dz1 + 0.06), self.gel)

        def on_dash(u, v, off=0.004):
            """A point on the dash: u across (-1..1), v up it (0..1)."""
            p = np.array([u * (w - 0.04), dy0 + (dy1 - dy0) * v, dz0 + (dz1 - dz0) * v]) + dn * off
            return p
        right = np.array([1.0, 0.0, 0.0])
        up = norm(np.array([0.0, dy1 - dy0, dz1 - dz0]))
        # two chartplotter screens in a flush bezel
        for u, lk in ((-0.42, SCREEN_ON), (0.42, SCREEN_MAP)):
            c = on_dash(u, 0.55)
            panel(hull, c, right, up, dn, 0.17, 0.115, DASH, 0.006)
            panel(hull, c + dn * 0.007, right, up, dn, 0.155, 0.1, lk, 0.0)
            # chart lines on the map screen: a lit track and a few contours
            if lk is SCREEN_MAP:
                for k in range(4):
                    a = c + dn * 0.0075 + up * (-0.07 + 0.045 * k) + right * (-0.13)
                    tube(hull, [a, a + right * 0.12 + up * 0.02 * (k % 2), a + right * 0.26], 0.0015, look(EMISSIVE, (0.25, 0.3, 0.12)), 4, caps=False)
                tube(hull, [c + dn * 0.008 - right * 0.1 - up * 0.07, c + dn * 0.008 + up * 0.02, c + dn * 0.008 + right * 0.09 + up * 0.06],
                     0.0022, look(EMISSIVE, (0.9, 0.25, 0.15)), 4, caps=False)
        # engine gauges across the bottom of the dash
        for k, u in enumerate((-0.6, -0.2, 0.2, 0.6)):
            c = on_dash(u, 0.16)
            disc(hull, c, dn, 0.032, GAUGE_FACE, 20)
            ring(hull, c, dn, 0.034, 0.004, STEEL, 20, 6)
            a = math.radians(-120 + 70 * k)
            tube(hull, [c + dn * 0.002, c + dn * 0.002 + (right * math.cos(a) + up * math.sin(a)) * 0.026], 0.0016, NEEDLE, 4, caps=False)
        # switch panel (rocker switches with lit tips)
        for k in range(8):
            c = on_dash(-0.7 + 0.2 * k, 0.88)
            box(hull, c - right * 0.012 - up * 0.02, c + right * 0.012 + up * 0.02 + dn * 0.012, VINYL_BLACK)
            box(hull, c - right * 0.008 + up * 0.008 + dn * 0.012, c + right * 0.008 + up * 0.016 + dn * 0.014, look(EMISSIVE, (0.2, 0.5, 0.9)))
        # compass on the eyebrow
        cpos = np.array([0.0, dy1 + 0.06, dz1 + 0.06])
        superquadric(hull, cpos, (0.06, 0.03, 0.06), VINYL_BLACK, e1=1.0, e2=1.0, nu=16, nv=6)
        superquadric(hull, cpos + (0, 0.025, 0), (0.05, 0.035, 0.05), SCREEN_GLASS, e1=1.0, e2=1.0, nu=16, nv=8)
        # the wheel: a steel rim, five spokes, a hub and a spinner knob, on a tilt helm
        axis = norm(np.array([0.0, 0.55, -1.0]))  # the wheel faces the helmsman, tilted back
        hub = on_dash(0.0, 0.4, 0.0) + axis * 0.12
        tube(hull, [on_dash(0.0, 0.4, 0.0), hub], 0.03, VINYL_BLACK, 12)
        rim_r = 0.19
        ring(hull, hub + axis * 0.03, axis, rim_r, 0.013, STEEL, 40, 8)
        ru, rv = frame_of(axis)
        for k in range(5):
            a = 2 * math.pi * k / 5 + 0.3
            tube(hull, [hub + axis * 0.01, hub + axis * 0.03 + (ru * math.cos(a) + rv * math.sin(a)) * rim_r], 0.008, STEEL, 6)
        superquadric(hull, hub + axis * 0.015, (0.035, 0.035, 0.035), STEEL, basis=np.column_stack([ru, rv, axis]), e1=1.0, e2=1.0, nu=14, nv=8)
        knob = hub + axis * 0.03 + ru * rim_r
        tube(hull, [knob, knob + axis * 0.07], 0.015, VINYL_BLACK, 10)
        # throttle and shift binnacle on the starboard side of the dash, lever forward of neutral
        tb = on_dash(-0.72, 0.38, 0.03)
        superquadric(hull, tb, (0.05, 0.06, 0.05), VINYL_BLACK, e1=0.4, e2=0.4, nu=14, nv=8)
        lever_top = tb + up * 0.16 + dn * 0.05
        tube(hull, [tb + up * 0.02, lever_top], 0.012, BRUSHED, 8)
        tube(hull, [lever_top - right * 0.06, lever_top + right * 0.02], 0.016, VINYL_BLACK, 10)
        # the windscreen: tinted acrylic wrapping the dash, framed in steel, with a grab rail across its top
        sy0 = top + 0.27
        sy1 = sy0 + 0.3
        zs0 = z0 + 0.3
        zs1 = zs0 - 0.2
        pts_lo, pts_hi = [], []
        for k in range(13):
            a = -1.0 + 2.0 * k / 12.0
            x = a * (w + 0.02)
            wrap = (abs(a) ** 3) * 0.22
            pts_lo.append((x, sy0, zs0 + wrap))
            pts_hi.append((x * 0.96, sy1, zs1 + wrap))
        pos = np.array([pts_lo, pts_hi])
        nrm = np.array([[norm(np.array([0.0, 0.3, -1.0]))] * 13] * 2)
        for both in (False, True):
            add_grid(hull, pos, nrm, [[SCREEN_GLASS] * 12], flip=both)
        tube(hull, pts_lo, 0.01, BRUSHED, 6)
        rail = [(p[0], p[1] + 0.05, p[2]) for p in pts_hi]
        tube(hull, rail, 0.0145, STEEL, 10)
        for k in (0, 6, 12):
            tube(hull, [pts_hi[k], rail[k]], 0.011, STEEL, 6)
        # grab rails down each side of the console
        for sx in (1.0, -1.0):
            tube(hull, [(sx * (w + 0.05), y0 + 0.55, z0 + 0.2), (sx * (w + 0.05), y0 + 0.75, z0 + 0.25), (sx * (w + 0.05), y0 + 0.78, z1 - 0.3),
                        (sx * (w + 0.05), y0 + 0.6, z1 - 0.25)], 0.0145, STEEL, 10)
            for zz in (z0 + 0.2, z1 - 0.25):
                tube(hull, [(sx * (w + 0.05), y0 + 0.58, zz), (sx * w, y0 + 0.58, zz)], 0.012, STEEL, 6)
            # side vents
            for k in range(4):
                box(hull, (sx * w - 0.006, y0 + 0.42 + 0.03 * k, z1 - 0.45), (sx * w + 0.006 * sx, y0 + 0.435 + 0.03 * k, z1 - 0.2), VINYL_BLACK)
        # the console door on its port side (head and storage inside), with a steel latch
        box(hull, (w - 0.005, y0 + 0.14, z0 + 0.45), (w + 0.012, y0 + 0.86, z1 - 0.1), self.gel)
        box(hull, (w + 0.01, y0 + 0.48, z1 - 0.2), (w + 0.03, y0 + 0.52, z1 - 0.14), STEEL)
        # VHF radio and a speaker pair in the console's face, below the dash
        panel(hull, np.array([0.0, y0 + 0.6, z0 - 0.002]), right, np.array([0, 1.0, 0]), np.array([0, 0, -1.0]), 0.1, 0.035, VINYL_BLACK, 0.01)
        panel(hull, np.array([0.03, y0 + 0.6, z0 - 0.013]), right, np.array([0, 1.0, 0]), np.array([0, 0, -1.0]), 0.04, 0.015, look(EMISSIVE, (0.6, 0.35, 0.1)), 0.0)
        for sx in (-0.25, 0.25):
            c = np.array([sx, y0 + 0.35, z0 - 0.002])
            disc(hull, c, (0, 0, -1), 0.07, VINYL_BLACK, 22)
            ring(hull, c, (0, 0, -1), 0.074, 0.006, BRUSHED, 22, 6)
            superquadric(hull, c + (0, 0, -0.01), (0.025, 0.025, 0.01), BRUSHED, e1=1, e2=1, nu=10, nv=6)
        return dict(dash=on_dash)

    def leaning_post(self, z0, z1, w, y0):
        """Leaning post: powder-coated frame, bolster with a flip-up seat, backrest, rod holders, the cooler under it."""
        hull = self.hull
        top = y0 + 0.62
        # the frame: four legs, a footrest bar, top rails
        legs = [(sx * (w - 0.04), zz) for sx in (1, -1) for zz in (z0 + 0.04, z1 - 0.04)]
        for (x, z) in legs:
            tube(hull, [(x, y0, z), (x, top, z)], 0.024, ALU_WHITE, 10)
            superquadric(hull, (x, y0 + 0.008, z), (0.05, 0.008, 0.05), ALU_WHITE, e1=0.5, e2=1.0, nu=12, nv=4)
        tube(hull, [(w - 0.04, y0 + 0.2, z1 + 0.06), (-w + 0.04, y0 + 0.2, z1 + 0.06)], 0.018, STEEL, 8)
        for sx in (1, -1):
            tube(hull, [(sx * (w - 0.04), y0 + 0.2, z1 - 0.04), (sx * (w - 0.04), y0 + 0.2, z1 + 0.06)], 0.016, STEEL, 6)
            tube(hull, [(sx * (w - 0.04), top, z0 + 0.04), (sx * (w - 0.04), top, z1 - 0.04)], 0.024, ALU_WHITE, 10)
        # the cooler (our own design: rounded box, rubber latches, rope handles)
        cz0, cz1 = z0 + 0.06, z1 - 0.05
        superquadric(hull, (0.0, y0 + 0.21, 0.5 * (cz0 + cz1)), (w - 0.1, 0.2, 0.5 * (cz1 - cz0)), COOLER, e1=0.2, e2=0.2, nu=20, nv=8)
        box(hull, (-w + 0.1, y0 + 0.4, cz0), (w - 0.1, y0 + 0.44, cz1), COOLER)
        for sx in (-0.18, 0.18):
            box(hull, (sx - 0.025, y0 + 0.32, cz1 - 0.005), (sx + 0.025, y0 + 0.43, cz1 + 0.02), COOLER_LATCH)
        for sx in (1, -1):
            tube(hull, [(sx * (w - 0.1), y0 + 0.3, 0.5 * (cz0 + cz1) - 0.08), (sx * (w - 0.06), y0 + 0.27, 0.5 * (cz0 + cz1)),
                        (sx * (w - 0.1), y0 + 0.3, 0.5 * (cz0 + cz1) + 0.08)], 0.008, look(PLAIN, (0.15, 0.17, 0.2)), 6)
        # the bolster: a padded seat (flipped down) and the backrest, piped in an accent colour
        superquadric(hull, (0.0, top + 0.06, 0.5 * (z0 + z1) + 0.03), (w, 0.06, 0.5 * (z1 - z0) + 0.02), UPHOLSTERY, e1=0.35, e2=0.25, nu=20, nv=8)
        superquadric(hull, (0.0, top + 0.3, z0 + 0.06), (w, 0.2, 0.06), UPHOLSTERY, e1=0.35, e2=0.25, nu=20, nv=8)
        for yy in (top + 0.115, top + 0.49):
            tube(hull, [(-w + 0.04, yy, z0 + 0.12 if yy < top + 0.3 else z0 + 0.06), (w - 0.04, yy, z0 + 0.12 if yy < top + 0.3 else z0 + 0.06)],
                 0.007, UPHOLSTERY_ACCENT, 6)
        # four rod holders across the back, raked aft
        for k in range(4):
            x = -0.36 + 0.24 * k
            base = np.array([x, top + 0.3, z0 - 0.02])
            d = norm(np.array([0.0, 1.0, -0.45]))
            tube(hull, [base - d * 0.16, base + d * 0.12], 0.024, STEEL, 12, caps=False)
            ring(hull, base + d * 0.12, d, 0.026, 0.005, STEEL, 14, 6)
        return top

    def forward_seat(self, z0, z1, w, y0, top):
        """The forward console seat: cushion and backrest against the console, grab handles, a cooler base."""
        hull = self.hull
        box(hull, (-w, y0, z0 + 0.02), (w, top - 0.1, z1), self.gel)
        superquadric(hull, (0.0, top - 0.05, 0.5 * (z0 + z1) + 0.02), (w + 0.01, 0.05, 0.5 * (z1 - z0)), UPHOLSTERY, e1=0.3, e2=0.25, nu=20, nv=8)
        superquadric(hull, (0.0, top + 0.25, z0 - 0.02), (w - 0.03, 0.26, 0.04), UPHOLSTERY, e1=0.35, e2=0.25, nu=20, nv=8)
        for sx in (1, -1):
            tube(hull, [(sx * (w + 0.03), top - 0.05, z0 + 0.1), (sx * (w + 0.05), top + 0.1, z0 + 0.2), (sx * (w + 0.05), top + 0.1, z1 - 0.15),
                        (sx * (w + 0.03), top - 0.05, z1 - 0.05)], 0.014, STEEL, 10)
        tube(hull, [(-w + 0.06, top - 0.1, z1 + 0.001), (w - 0.06, top - 0.1, z1 + 0.001)], 0.006, UPHOLSTERY_ACCENT, 6)
        box(hull, (-0.06, y0 + 0.2, z1), (0.06, y0 + 0.24, z1 + 0.02), STEEL)

    def t_top(self, legs, top_y, x_half, z0, z1):
        """A T-top: welded aluminium legs and braces, a moulded hardtop with LED spreaders, rocket launchers and antennas."""
        hull = self.hull
        for (x, y, z) in legs:
            tube(hull, [(x, y, z), (x * 1.02, top_y - 0.1, z), ((x / abs(x)) * x_half * 0.82, top_y - 0.02, z)], 0.026, ALU_WHITE, 12)
            superquadric(hull, (x, y + 0.01, z), (0.045, 0.012, 0.045), ALU_WHITE, e1=0.5, e2=1.0, nu=12, nv=4)
        # braces fore and aft along each side
        fs = [l for l in legs if l[0] > 0]
        for sx in (1, -1):
            ls = sorted([l for l in legs if (l[0] > 0) == (sx > 0)], key=lambda l: l[2])
            if len(ls) >= 2:
                tube(hull, [(sx * x_half * 0.82, top_y - 0.02, ls[0][2]), (sx * x_half * 0.82, top_y - 0.02, ls[-1][2])], 0.022, ALU_WHITE, 10)
                tube(hull, [(ls[0][0], top_y - 0.45, ls[0][2]), (ls[-1][0], top_y - 0.45, ls[-1][2])], 0.018, ALU_WHITE, 10)
        # the hardtop: a thin rounded slab, white on top, grey underneath
        cz = 0.5 * (z0 + z1)
        superquadric(hull, (0.0, top_y + 0.04, cz), (x_half, 0.05, 0.5 * (z1 - z0)), self.gel, e1=0.25, e2=0.18, nu=30, nv=8)
        box(hull, (-x_half + 0.06, top_y - 0.02, z0 + 0.06), (x_half - 0.06, top_y + 0.0, z1 - 0.06), plain((0.6, 0.6, 0.58)))
        # LED spreader lights and dome lights under it
        for sx in (1, -1):
            for zz in (z0 + 0.2, z1 - 0.2):
                superquadric(hull, (sx * (x_half - 0.2), top_y - 0.025, zz), (0.05, 0.01, 0.025), LED, e1=0.5, e2=0.5, nu=10, nv=4)
        for zz in (cz - 0.3, cz + 0.3):
            disc(hull, (0.0, top_y - 0.024, zz), (0, -1, 0), 0.04, LED, 14)
        # an electronics box hung under the top: radio, speakers
        box(hull, (-0.3, top_y - 0.17, cz - 0.15), (0.3, top_y - 0.02, cz + 0.2), self.gel)
        for sx in (-0.18, 0.18):
            disc(hull, (sx, top_y - 0.172, cz + 0.02), (0, -1, 0), 0.055, VINYL_BLACK, 18)
        # rocket launcher rod holders along the aft edge
        for k in range(5):
            x = -0.6 + 0.3 * k
            base = np.array([x, top_y + 0.09, z0 + 0.06])
            d = norm(np.array([0.0, 1.0, -0.35]))
            tube(hull, [base, base + d * 0.24], 0.024, ALU_WHITE, 12, caps=False)
            ring(hull, base + d * 0.24, d, 0.026, 0.005, ALU_WHITE, 14, 6)
        # VHF and GPS antennas
        for sx, h in ((0.75, 2.4), (-0.75, 1.2)):
            base = np.array([sx, top_y + 0.09, z1 - 0.3])
            superquadric(hull, base, (0.03, 0.03, 0.03), STEEL, e1=1, e2=1, nu=10, nv=6)
            tube(hull, [base, base + (0, h, 0)], [0.012, 0.005], ANTENNA, 6)
        superquadric(hull, (0.0, top_y + 0.14, z1 - 0.45), (0.07, 0.05, 0.07), ANTENNA, e1=1, e2=1, nu=14, nv=8)

    # --- the outboard (engine mesh, about the pivot) ----------------------------------

    def outboard(self, mount, scale, colour):
        """A big four-stroke outboard (our own design): cowl with a parting line and intake slots, lower cowl,
        midsection, steering bracket, trim rams, anti-ventilation plate, gearcase, skeg and a three-blade prop."""
        e = self.engine
        p = self.pivot
        prop = np.array(self.d["propeller"], float)
        base = np.array(mount, float) - p
        cowl = base + np.array([0.0, 0.42, -0.34]) * scale
        cowl_lk = paint(colour)
        # the top cowl: long, flat-topped, its back sloping down; the front (toward the boat) taller
        superquadric(e, cowl, np.array([0.28, 0.34, 0.44]) * scale, cowl_lk, e1=0.32, e2=0.38, nu=36, nv=16)
        superquadric(e, cowl + np.array([0.0, 0.08, 0.18]) * scale, np.array([0.26, 0.3, 0.24]) * scale, cowl_lk, e1=0.32, e2=0.4, nu=28, nv=12)
        # the parting line between the top cowl and lower cowl: a polished trim band
        ring_c = cowl + np.array([0.0, -0.2, 0.0]) * scale
        pts = []
        for k in range(41):
            a = 2 * math.pi * k / 40
            ca, sa = math.cos(a), math.sin(a)
            pts.append(ring_c + np.array([np.sign(ca) * abs(ca) ** 0.38 * 0.283, 0.0, np.sign(sa) * abs(sa) ** 0.38 * 0.445]) * scale)
        tube(e, pts, 0.007 * scale, STEEL, 6, caps=False)
        # lower cowl, satin black, tucking in toward the midsection
        superquadric(e, cowl + np.array([0.0, -0.33, 0.02]) * scale, np.array([0.25, 0.13, 0.4]) * scale, plain((0.05, 0.05, 0.055)),
                     e1=0.45, e2=0.45, nu=32, nv=8)
        # an air intake: a recessed slotted grille on the top of the cowl's back
        gz = cowl[2] - 0.3 * scale
        gy = cowl[1] + 0.27 * scale
        box(e, (-0.13 * scale, gy, gz - 0.1 * scale), (0.13 * scale, gy + 0.05 * scale, gz + 0.06 * scale), VINYL_BLACK)
        for k in range(6):
            x = (-0.105 + 0.042 * k) * scale
            box(e, (x - 0.006 * scale, gy + 0.05 * scale, gz - 0.09 * scale), (x + 0.006 * scale, gy + 0.058 * scale, gz + 0.05 * scale), cowl_lk)
        # the maker's sweep graphic low along each side (Stockyard's own, no text)
        for sx in (1, -1):
            pts = []
            for k in range(11):
                a = k / 10.0
                pts.append(cowl + np.array([sx * 0.284, -0.15 + 0.1 * a * a, -0.4 + 0.8 * a]) * scale)
            tube(e, pts, 0.01 * scale, look(PAINT, (0.72, 0.09, 0.07)), 6, caps=False)
            pts2 = [p + np.array([0.0, 0.03, 0.0]) * scale for p in pts[3:]]
            tube(e, pts2, 0.005 * scale, look(PAINT, (0.85, 0.86, 0.88)), 6, caps=False)
        # midsection down to the anti-ventilation plate
        mid_top = cowl + np.array([0.0, -0.44, 0.05]) * scale
        av_y = prop[1] + 0.28 * scale - p[1]
        superquadric(e, (0.0, 0.5 * (mid_top[1] + av_y), mid_top[2]), np.array([0.085, 0.5 * (mid_top[1] - av_y) / scale, 0.17]) * scale,
                     plain((0.06, 0.06, 0.065)), e1=0.6, e2=0.5, nu=20, nv=10)
        # transom bracket and steering arm, trim rams
        box(e, base + np.array([-0.2, -0.38, -0.06]) * scale, base + np.array([0.2, 0.12, 0.08]) * scale, BRUSHED)
        for sx in (1, -1):
            tube(e, [base + np.array([sx * 0.15, -0.3, 0.0]) * scale, base + np.array([sx * 0.13, -0.05, -0.25]) * scale], 0.03 * scale, STEEL, 10)
        tube(e, [base + np.array([0.0, 0.05, 0.04]) * scale, base + np.array([0.0, 0.05, 0.35]) * scale], 0.02 * scale, STEEL, 8)
        # anti-ventilation plate
        plate_z = mid_top[2] - 0.08 * scale
        superquadric(e, (0.0, av_y, plate_z), np.array([0.2, 0.012, 0.32]) * scale, plain((0.07, 0.07, 0.075)), e1=0.3, e2=0.6, nu=20, nv=4)
        # gearcase torpedo and skeg
        pr = prop - p
        torpedo_lk = plain((0.065, 0.065, 0.07))
        superquadric(e, (pr[0], pr[1], pr[2] + 0.28 * scale), np.array([0.075, 0.075, 0.34]) * scale, torpedo_lk, e1=1.0, e2=1.0, nu=20, nv=10)
        superquadric(e, (pr[0], 0.5 * (pr[1] + av_y), pr[2] + 0.3 * scale), np.array([0.04, 0.5 * (av_y - pr[1]) / scale, 0.22]) * scale,
                     torpedo_lk, e1=0.8, e2=0.6, nu=16, nv=8)
        P = np.array([[pr[0], pr[1] - 0.05 * scale, pr[2] + 0.4 * scale], [pr[0], pr[1] - 0.05 * scale, pr[2] + 0.1 * scale],
                      [pr[0], pr[1] - 0.3 * scale, pr[2] + 0.05 * scale], [pr[0], pr[1] - 0.28 * scale, pr[2] + 0.2 * scale]])
        quad(e, P, (1, 0, 0), torpedo_lk, both=True)
        superquadric(e, (pr[0] + 0.0, pr[1] - 0.12 * scale, pr[2] + 0.42 * scale), np.array([0.02, 0.03, 0.05]) * scale, ANODE, e1=1, e2=1, nu=8, nv=6)
        # the propeller: hub, three cupped blades, a cone
        hubc = np.array([pr[0], pr[1], pr[2] - 0.08 * scale])
        superquadric(e, hubc, np.array([0.05, 0.05, 0.1]) * scale, PROP, e1=1, e2=1, nu=16, nv=8)
        superquadric(e, hubc + np.array([0, 0, -0.1]) * scale, np.array([0.04, 0.04, 0.05]) * scale, PROP, e1=1, e2=1, nu=14, nv=6)
        R = 0.19 * scale
        for b in range(3):
            a0 = 2 * math.pi * b / 3
            rows = []
            for i in range(6):
                r = 0.045 * scale + (R - 0.045 * scale) * i / 5
                chord = (0.5 + 0.6 * math.sin(math.pi * min(i / 5 * 0.9 + 0.1, 1.0))) * 0.11 * scale
                row = []
                for j in range(5):
                    c = (j / 4.0 - 0.5) * chord / r
                    a = a0 + c
                    pitch = 0.09 * scale * (j / 4.0 - 0.5) * (1.0 + 0.2 * i / 5)
                    row.append(hubc + np.array([math.cos(a) * r, math.sin(a) * r, pitch]))
                rows.append(row)
            pos = np.array(rows)
            nrm = grid_normals(pos, lambda q: np.array([0.0, 0.0, -1.0]))
            add_grid(e, pos, nrm, [[PROP] * 4 for _ in range(5)])
            add_grid(e, pos, nrm, [[PROP] * 4 for _ in range(5)], flip=True)
        # hoses and rigging tube into the transom
        tube(e, [cowl + np.array([0.0, -0.3, 0.42]) * scale, base + np.array([0.0, 0.15, 0.35]) * scale], 0.035 * scale,
             VINYL_BLACK, 10)


def frame_of(n):
    n = norm(np.asarray(n, float))
    a = np.array([0.0, 1.0, 0.0]) if abs(n[1]) < 0.9 else np.array([1.0, 0.0, 0.0])
    u = norm(np.cross(a, n))
    v = np.cross(n, u)
    return u, v


def quad(part, P, n, lk, both=False):
    n = norm(np.asarray(n, float))
    for sgn in ((1.0, -1.0) if both else (1.0,)):
        start = part.count()
        ids = [part.vertex(p, n * sgn, lk) for p in P]
        part.tri(ids[0], ids[1], ids[2])
        part.tri(ids[0], ids[2], ids[3])
        _orient_range(part, start)


def panel(part, c, right, up, n, hw, hh, lk, depth):
    """A flat rectangle on a surface (raised by `depth` as a thin box when > 0)."""
    c = np.asarray(c, float)
    right, up, n = np.asarray(right, float), np.asarray(up, float), np.asarray(n, float)
    P = [c - right * hw - up * hh, c + right * hw - up * hh, c + right * hw + up * hh, c - right * hw + up * hh]
    if depth <= 0.0:
        quad(part, P, n, lk)
        return
    top = [p + n * depth for p in P]
    quad(part, top, n, lk)
    for k in range(4):
        a, b = P[k], P[(k + 1) % 4]
        quad(part, [a, b, top[(k + 1) % 4], top[k]], norm((a + b) * 0.5 - c), lk)


def hatch(part, lo, hi, lk):
    """A hatch in the sole: a dark gutter round the lid, the lid itself and a flush steel pull."""
    x0, y, z0 = lo
    x1, _, z1 = hi
    g = 0.018
    y += 0.008
    for (a, b) in (((x0, z0), (x1, z0 + g)), ((x0, z1 - g), (x1, z1)), ((x0, z0), (x0 + g, z1)), ((x1 - g, z0), (x1, z1))):
        quad(part, [(a[0], y, a[1]), (b[0], y, a[1]), (b[0], y, b[1]), (a[0], y, b[1])], (0, 1, 0), GROOVE)
    quad(part, [(x0 + g, y + 0.002, z0 + g), (x1 - g, y + 0.002, z0 + g), (x1 - g, y + 0.002, z1 - g), (x0 + g, y + 0.002, z1 - g)], (0, 1, 0), lk)
    cz = 0.5 * (z0 + z1)
    superquadric(part, (0.0, y + 0.004, z1 - 0.07), (0.05, 0.003, 0.025), STEEL, e1=0.4, e2=0.4, nu=12, nv=4)
    for xx in (x0 + 0.12, x1 - 0.12):
        box(part, (xx - 0.03, y + 0.002, z0 + 0.004), (xx + 0.03, y + 0.008, z0 + 0.03), STEEL)


# ---------------------------------------------------------------------------
# Boats

def big_shoulders(b):
    """Big Shoulders 25 (Stockyard Marine): a 25 ft centre console with a T-top and a 300 hp outboard."""
    d = b.d
    y0 = d["deckY"]
    b.add_skin()
    b.add_gunwale()
    b.add_cockpit()
    # the furniture sits exactly in the deck blocks the player collides with
    con, post, seat = d["blocks"]
    cw = con[1][0]
    b.console(con[0][2], con[1][2], cw, y0, 0.98)
    pw = post[1][0]
    top = b.leaning_post(post[0][2], post[1][2], pw, y0)
    b.forward_seat(seat[0][2], seat[1][2], seat[1][0], y0, seat[1][1])
    # T-top legs on the console's sides and the leaning post's sides
    legs = [(cw + 0.035, y0 + 0.75, con[1][2] - 0.25), (-(cw + 0.035), y0 + 0.75, con[1][2] - 0.25),
            (pw + 0.03, y0 + 0.62, post[0][2] + 0.2), (-(pw + 0.03), y0 + 0.62, post[0][2] + 0.2)]
    b.t_top(legs, y0 + 2.12, 0.88, -1.0, 1.15)
    b.bow_rail(0.56, 0.985)
    b.nav_lights()
    b.anchor_locker()
    b.hatches()
    for t in (0.08, 0.5, 0.9):
        for side in (1.0, -1.0):
            b.cleat(t, side, 1.1 if t != 0.5 else 0.8)
    for t in (0.1, 0.17, 0.24, 0.31):
        for side in (1.0, -1.0):
            b.rod_holder_flush(t, side)
    # boarding ladder (folded) on the starboard transom corner, and a fuel fill on the port gunwale
    s0 = b.st(0.0)
    lx = -(s0["sheer"] - 0.25)
    for sx in (-0.1, 0.1):
        tube(b.hull, [(lx + sx, s0["sheerY"] + 0.01, s0["z"] + 0.05), (lx + sx, s0["sheerY"] + 0.06, s0["z"] - 0.05),
                      (lx + sx, s0["sheerY"] - 0.5, s0["z"] - 0.08)], 0.013, STEEL, 8)
    for k in range(3):
        y = s0["sheerY"] - 0.1 - 0.17 * k
        box(b.hull, (lx - 0.11, y - 0.012, s0["z"] - 0.11), (lx + 0.11, y + 0.012, s0["z"] - 0.05), STEEL)
    sf = b.st(0.2)
    xf = sf["sheer"] * 0.86
    ring(b.hull, (xf, sf["sheerY"] + 0.014, sf["z"]), (0, 1, 0), 0.03, 0.006, STEEL, 16, 6)
    disc(b.hull, (xf, sf["sheerY"] + 0.016, sf["z"]), (0, 1, 0), 0.027, BRUSHED, 16)
    # the outboard (engine mesh)
    s0 = b.st(0.0)
    mount = (0.0, s0["sheerY"] - 0.15, s0["z"] - 0.12)
    b.outboard(mount, 1.0, (0.06, 0.065, 0.07))



# ---------------------------------------------------------------------------
# Jet skis (Boats B2)

MAT_BLACK = look(PLAIN, (0.05, 0.052, 0.055))          # foot-well mats (EVA foam)
MAT_GROOVE = look(PLAIN, (0.025, 0.026, 0.028))
SEAT_BLACK = look(PLAIN, (0.04, 0.04, 0.045))          # marine vinyl
SEAT_GREY = look(PLAIN, (0.22, 0.23, 0.24))
GRIP = look(PLAIN, (0.03, 0.03, 0.03))
TRIM_GREY = look(PLAIN, (0.30, 0.31, 0.33))            # moulded plastic trim
PUMP_GREY = look(METAL, (0.42, 0.43, 0.45), 0.5)       # cast aluminium pump and nozzle
SHADOW = look(PLAIN, (0.015, 0.015, 0.017))


def jet_deck(b, accent, well_t=(0.06, 0.12, 0.50, 0.58), spine=0.50, crown=0.22, hood_t=0.52):
    """A sit-down jet ski's top deck, lofted station by station over the hull: the swim platform at
    the stern, the foot wells either side of the seat's spine, the hood rising to the bars and
    running down to the bow. Returns the deck height function y(x, t) for placing things on it."""
    d = b.d
    floor = d["deckY"]

    def rim(t):
        return b.st(t)["sheerY"]

    def hood(t):
        # the hood's crown above the sheer: up to the handlebar pod, then down to the bow
        return crown * smoothstep(hood_t - 0.02, hood_t + 0.10, t) * (1.0 - smoothstep(hood_t + 0.12, 1.0, t)) ** 0.8 + 0.03 * smoothstep(0.85, 1.0, t)

    def y_of(u, t):
        """u: -1..1 across the deck (fraction of the sheer half width)."""
        s = b.st(t)
        S = max(s["sheer"], 1e-3)
        a = abs(u)
        y_rim = rim(t) + 0.025
        well = smoothstep(well_t[0], well_t[1], t) * (1.0 - smoothstep(well_t[2], well_t[3], t))
        spine_w = (spine + 0.06 * smoothstep(0.3, 0.55, t)) if spine > 0 else -1.0
        x = a * S
        # the foot well: a floor between the seat's spine and the gunwale, radiused walls both sides
        spine_top = 0.80 + 0.04 * smoothstep(0.3, 0.55, t)
        t_in = smoothstep(spine_w * 0.5 - 0.02, spine_w * 0.5 + 0.05, x)
        t_out = smoothstep(S - 0.09, S - 0.035, x)
        y_well = spine_top * (1.0 - t_in) + (floor * (1.0 - t_out) + y_rim * t_out) * t_in
        y_flat = y_rim + 0.01 * (1.0 - a * a)
        y_hood = y_rim + hood(t) * (1.0 - a ** 2.2) ** 0.55
        k = smoothstep(hood_t, hood_t + 0.08, t)
        return float(y_flat * (1 - well) + y_well * well) * (1 - k) + float(y_hood) * k

    rows_t = np.concatenate([np.linspace(0.0, 0.08, 6), np.linspace(0.085, 0.6, 70), np.linspace(0.605, 0.995, 46)])
    us = np.concatenate([np.linspace(-1.0, -0.6, 10), np.linspace(-0.58, 0.58, 40), np.linspace(0.6, 1.0, 10)])
    pos = np.zeros((len(rows_t), len(us), 3))
    for i, t in enumerate(rows_t):
        s = b.st(t)
        S = s["sheer"]
        for j, u in enumerate(us):
            pos[i, j] = (u * S, y_of(u, t), s["z"])
    nrm = grid_normals(pos, lambda p: np.array([0.0, 1.0, 0.0]))
    looks = []
    for i in range(len(rows_t) - 1):
        row = []
        t = 0.5 * (rows_t[i] + rows_t[i + 1])
        for j in range(len(us) - 1):
            u = 0.5 * (us[j] + us[j + 1])
            y = 0.25 * (pos[i, j, 1] + pos[i + 1, j, 1] + pos[i, j + 1, 1] + pos[i + 1, j + 1, 1])
            in_well = well_t[0] + 0.025 < t < well_t[3] - 0.01 and y < d["deckY"] + 0.03
            on_platform = t < 0.075 and abs(u) < 0.86
            if in_well or on_platform:
                # EVA mat with grooves every 6 cm
                zz = 0.5 * (pos[i, j, 2] + pos[i + 1, j, 2])
                row.append(MAT_GROOVE if (int(zz / 0.06) % 3 == 0) else MAT_BLACK)
            elif hood_t + 0.08 < t < 0.9 and 0.45 < abs(u) < 0.62:
                row.append(accent)  # the hood's side graphics
            else:
                row.append(b.gel)
        looks.append(row)
    add_grid(b.hull, pos, nrm, looks)
    # Close the gap between the deck's edge and the hull's sheer: a rolled lip all round.
    for side in (1.0, -1.0):
        pts = []
        for t in np.linspace(0.0, 0.995, 60):
            sx = b.st(t)
            pts.append((side * (sx["sheer"] + 0.004), sx["sheerY"] + 0.006, sx["z"]))
        tube(b.hull, pts, 0.022, TRIM_GREY, 8)
    return y_of


def jet_seat(b, y_of, z0, z1, tiers):
    """The saddle: stepped for driver and passengers, piped with an accent and a grab strap."""
    for (za, zb, top, w) in tiers:
        cz = 0.5 * (za + zb)
        t = b.L.t_at(cz)
        base = y_of(0.0, t)
        h = top - base
        superquadric(b.hull, (0.0, base + h * 0.5, cz), (w, h * 0.5 + 0.01, 0.5 * (zb - za)), SEAT_BLACK, e1=0.35, e2=0.45, nu=28, nv=12)
        # the side panels in grey, a piping line round the top
        for side in (1.0, -1.0):
            superquadric(b.hull, (side * (w - 0.012), base + h * 0.42, cz), (0.016, h * 0.36, 0.5 * (zb - za) * 0.92), SEAT_GREY, e1=0.3, e2=0.3, nu=16, nv=6)
        pts = [(w * 0.92 * math.sin(a), top - 0.012, cz + 0.5 * (zb - za) * 0.94 * math.cos(a)) for a in np.linspace(0, 2 * math.pi, 40)]
        tube(b.hull, pts, 0.006, b.stripe, 6, caps=False)
    # the passenger's grab strap across the seat
    za, zb, top, w = tiers[0]
    cz = 0.5 * (za + zb) + 0.06
    tube(b.hull, [(-w - 0.01, top - 0.05, cz), (-w * 0.6, top + 0.012, cz), (w * 0.6, top + 0.012, cz), (w + 0.01, top - 0.05, cz)], 0.012, SEAT_BLACK, 8)


def jet_bars(b, y_of, z, top_y, column=True):
    """The handlebar pod, bars, grips, throttle and brake levers, mirrors, the display and the key."""
    t = b.L.t_at(z)
    base = y_of(0.0, t)
    # the steering column's shroud and the pod on top
    if column:
        superquadric(b.hull, (0.0, (base + top_y) * 0.5, z - 0.02), (0.12, (top_y - base) * 0.5, 0.1), TRIM_GREY, e1=0.5, e2=0.5, nu=20, nv=8)
    superquadric(b.hull, (0.0, top_y + 0.01, z), (0.17, 0.05, 0.09), b.gel, e1=0.4, e2=0.4, nu=24, nv=8)
    # the display: a lit screen angled to the rider, with a visor
    panel(b.hull, (0.0, top_y + 0.05, z + 0.03), (1, 0, 0), norm((0, 0.4, 1.0)), norm((0, 1.0, -0.4)), 0.085, 0.035, SCREEN_ON, 0.0)
    panel(b.hull, (0.0, top_y + 0.06, z + 0.035), (1, 0, 0), norm((0, 0.4, 1.0)), norm((0, 1.0, -0.4)), 0.09, 0.04, SCREEN_GLASS, 0.004)
    box(b.hull, (-0.11, top_y + 0.07, z + 0.06), (0.11, top_y + 0.085, z + 0.11), b.gel)
    # the bars: swept back, rubber grips, bar-end weights
    bar = [(-0.40, top_y + 0.07, z - 0.12), (-0.22, top_y + 0.05, z - 0.04), (0.0, top_y + 0.04, z - 0.02),
           (0.22, top_y + 0.05, z - 0.04), (0.40, top_y + 0.07, z - 0.12)]
    tube(b.hull, bar, 0.014, BRUSHED, 10)
    for side in (1.0, -1.0):
        g0 = np.array((side * 0.27, top_y + 0.055, z - 0.06))
        g1 = np.array((side * 0.40, top_y + 0.07, z - 0.12))
        tube(b.hull, [g0, g1], 0.019, GRIP, 12)
        for k in range(1, 8):
            ring(b.hull, g0 + (g1 - g0) * k / 8.0, norm(g1 - g0), 0.02, 0.002, GRIP, 12, 4)
        disc(b.hull, g1 + norm(g1 - g0) * 0.002, norm(g1 - g0), 0.016, BRUSHED, 12)
        # levers: throttle trigger on the right, the reverse/brake lever on the left
        lever = [g0 + np.array((side * 0.02, -0.005, 0.03)), g0 + np.array((side * 0.09, -0.01, 0.06))]
        tube(b.hull, lever, 0.008, TRIM_GREY if side < 0 else VINYL_BLACK, 6)
        # mirror on a stalk
        m0 = np.array((side * 0.2, top_y + 0.02, z + 0.05))
        m1 = m0 + np.array((side * 0.12, 0.12, 0.03))
        tube(b.hull, [m0, m1], 0.008, VINYL_BLACK, 6)
        superquadric(b.hull, m1 + np.array((side * 0.03, 0.025, 0.0)), (0.065, 0.035, 0.015), VINYL_BLACK, e1=0.5, e2=0.5, nu=16, nv=6)
        panel(b.hull, m1 + np.array((side * 0.03, 0.025, -0.016)), (1, 0, 0), (0, 1, 0), (0, 0, -1), 0.056, 0.028, look(METAL, (0.85, 0.87, 0.9), 0.02), 0.0)
    # the safety lanyard's key on its post, coiled cord to the rider
    superquadric(b.hull, (0.06, top_y + 0.045, z - 0.06), (0.018, 0.012, 0.018), look(PAINT, (0.9, 0.2, 0.1)), e1=0.6, e2=0.6, nu=12, nv=6)
    coil = [(0.06 + 0.012 * math.cos(a), top_y + 0.04 - 0.004 * a, z - 0.08 - 0.008 * a + 0.012 * math.sin(a)) for a in np.linspace(0, 6 * math.pi, 60)]
    tube(b.hull, coil, 0.0025, look(PAINT, (0.9, 0.2, 0.1)), 5, caps=False)


def jet_hull_parts(b, y_of):
    """Below and behind: the intake grate, ride plate, sponsons, pump outlet, swim platform step,
    tow eye, bow eye, the hood's storage seam, and the stripe graphics down the sides."""
    d = b.d
    s0 = b.st(0.0)
    zi = d["propeller"][2]
    # intake grate: a slot in the bottom with bars running fore and aft
    for k in range(-3, 4):
        x = k * 0.028
        tube(b.hull, [(x, 0.004, zi - 0.28), (x, 0.004, zi + 0.28)], 0.006, PUMP_GREY, 6)
    quad(b.hull, [(-0.11, 0.0015, zi - 0.3), (0.11, 0.0015, zi - 0.3), (0.11, 0.0015, zi + 0.3), (-0.11, 0.0015, zi + 0.3)], (0, -1, 0), SHADOW)
    # ride plate under the transom, the pump housing coming out through the transom
    box(b.hull, (-0.17, -0.012, s0["z"] - 0.12), (0.17, 0.004, s0["z"] + 0.28), PUMP_GREY)
    pz = s0["z"] - 0.02
    tube(b.hull, [(0.0, 0.2, pz + 0.1), (0.0, 0.22, pz - 0.06)], 0.1, PUMP_GREY, 20)
    ring(b.hull, (0.0, 0.22, pz - 0.06), (0, 0, -1), 0.1, 0.012, PUMP_GREY, 20, 6)
    # sponsons: small fins on the chines near the stern (they bite in a turn)
    for side in (1.0, -1.0):
        st = b.st(0.12)
        pts = [(side * (st["chine"] + 0.03), st["chineY"] + 0.06, b.st(0.04)["z"]), (side * (st["chine"] + 0.06), st["chineY"] + 0.03, st["z"]),
               (side * (st["chine"] + 0.03), st["chineY"] + 0.06, b.st(0.22)["z"])]
        tube(b.hull, pts, 0.02, TRIM_GREY, 8)
        # the boot stripe graphic sweeping up the side
        sw = []
        for t in np.linspace(0.05, 0.92, 40):
            sx = b.st(t)
            y = sx["chineY"] + (sx["sheerY"] - sx["chineY"]) * (0.25 + 0.55 * smoothstep(0.1, 0.9, t))
            x = half_width(sx, y) + 0.006
            sw.append((side * x, y, sx["z"]))
        tube(b.hull, sw, 0.018, b.stripe, 6)
    # the reboarding step: a fold-down tread on the swim platform's edge
    box(b.hull, (-0.14, s0["sheerY"] - 0.18, s0["z"] - 0.04), (0.14, s0["sheerY"] - 0.16, s0["z"] + 0.02), TRIM_GREY)
    for x in (-0.12, 0.12):
        tube(b.hull, [(x, s0["sheerY"] + 0.01, s0["z"] + 0.02), (x, s0["sheerY"] - 0.17, s0["z"] - 0.01)], 0.01, BRUSHED, 6)
    # tow eye on the rear deck, the bow eye, cleats-cum-mooring points
    ring(b.hull, (0.0, y_of(0.0, 0.03) + 0.03, s0["z"] + 0.12), (0, 0, 1), 0.03, 0.007, STEEL, 16, 6)
    s1 = b.st(0.985)
    ring(b.hull, (0.0, s1["sheerY"] - 0.15, s1["z"] + 0.02), (1, 0, 0), 0.025, 0.006, STEEL, 16, 6)
    for side in (1.0, -1.0):
        for t in (0.05, 0.62):
            sx = b.st(t)
            superquadric(b.hull, (side * (sx["sheer"] - 0.03), sx["sheerY"] + 0.04, sx["z"]), (0.015, 0.012, 0.06), STEEL, e1=0.5, e2=0.5, nu=12, nv=6)
    # the hood's storage lid seam and its latch
    pts = []
    for a in np.linspace(0, 2 * math.pi, 60):
        u = 0.42 * math.cos(a)
        t = 0.80 + 0.11 * math.sin(a)
        pts.append((u * b.st(t)["sheer"], y_of(u, t) + 0.002, b.st(t)["z"]))
    tube(b.hull, pts, 0.004, SHADOW, 5, caps=False)
    # rear grab handle behind the seat (for the passenger and for climbing back on)
    t = 0.085
    y = y_of(0.0, t)
    z = b.st(t)["z"]
    tube(b.hull, [(-0.2, y, z + 0.02), (-0.2, y + 0.1, z - 0.02), (0.2, y + 0.1, z - 0.02), (0.2, y, z + 0.02)], 0.016, TRIM_GREY, 8)


def jet_nozzle(b, scale=1.0):
    """The engine part for a jet: the steering nozzle and the reverse bucket, about the pivot."""
    e = b.engine
    tube(e, [(0.0, 0.0, 0.02), (0.0, 0.0, -0.16 * scale)], 0.075 * scale, PUMP_GREY, 20)
    ring(e, (0.0, 0.0, -0.16 * scale), (0, 0, -1), 0.062 * scale, 0.013, PUMP_GREY, 20, 6)
    disc(e, (0.0, 0.0, -0.15 * scale), (0, 0, -1), 0.055 * scale, SHADOW, 20)
    # the steering arms on top and the cable
    for side in (1.0, -1.0):
        tube(e, [(side * 0.075, 0.03, -0.02), (side * 0.11, 0.06, -0.05)], 0.008, PUMP_GREY, 6)
    # the reverse bucket, raised: a curved scoop hinged above the nozzle
    pts = np.zeros((7, 9, 3))
    for i, a in enumerate(np.linspace(0.0, 1.0, 7)):
        for j, w in enumerate(np.linspace(-1.0, 1.0, 9)):
            ang = math.pi * (0.15 + 0.55 * a)
            pts[i, j] = (w * 0.1 * scale, 0.07 * scale + 0.12 * scale * math.sin(ang), -0.08 * scale - 0.12 * scale * math.cos(ang) + 0.04)
    nrm = grid_normals(pts, lambda p: np.array([0.0, 0.3, -1.0]))
    add_grid(e, pts, nrm, [[TRIM_GREY] * 8 for _ in range(6)])
    add_grid(e, pts, -nrm, [[TRIM_GREY] * 8 for _ in range(6)], flip=True)


def jet_lines(b, hood_t=0.52):
    """A jet ski's plan and sections are finer than the game's box-sectioned hull numbers: the bow
    comes to a point from midships, the chines tuck in under a flared upper deck and the nose rises.
    The changes stay inside the game's hull, so buoyancy and the deck still match the model."""
    L = b.L
    for i, t in enumerate(L.t):
        z, chine, sheer, keel, chineY, sheerY, sole = L.cols[i]
        W = L.cols[np.argmin(abs(L.t - 0.45)), 2]
        u = max(t - 0.38, 0.0) / 0.62
        sheer_n = W * (1.0 - u ** 2.2) ** 0.62 if t < 0.999 else 0.0
        chine_n = min(chine, sheer_n * 0.74)
        # low gunwales either side of the foot wells, rising into the hood forward
        low = b.d["deckY"] + 0.15
        up = smoothstep(hood_t - 0.06, hood_t + 0.12, t)
        sheerY_n = low * (1.0 - up) + (sheerY + 0.06 * smoothstep(0.55, 1.0, t)) * up
        if t < 0.08:
            sheerY_n = low + 0.02
        L.cols[i] = (z, chine_n, sheer_n, keel, chineY, sheerY_n, sole)


def wave_weasel(b):
    """Wave Weasel (Lakeshore Powersports): a three-seat sit-down jet ski with a 230 hp jet."""
    jet_lines(b)
    b.add_skin()
    y_of = jet_deck(b, b.stripe)
    # seat tiers: driver, then the passengers stepped up behind
    jet_seat(b, y_of, -1.05, 0.15, [(-0.32, 0.16, 0.96, 0.225), (-1.0, -0.3, 1.0, 0.235)])
    jet_bars(b, y_of, 0.36, 1.08)
    jet_hull_parts(b, y_of)
    jet_nozzle(b)


def waverunaround_3(b):
    """WaveRunaround 3 (Yamahaha): the touring ski. A longer hood with a glovebox, a deeper saddle with a
    backrest for the driver, a fold-down boarding step, and a rear rack rail round the swim platform."""
    jet_lines(b)
    b.add_skin()
    y_of = jet_deck(b, b.stripe, well_t=(0.06, 0.12, 0.49, 0.57), crown=0.26, hood_t=0.51)
    jet_seat(b, y_of, -1.1, 0.12, [(-0.34, 0.12, 0.99, 0.235), (-1.06, -0.32, 1.03, 0.245)])
    # the driver's flip-up backrest between the tiers
    superquadric(b.hull, (0.0, 1.10, -0.37), (0.2, 0.08, 0.05), SEAT_BLACK, e1=0.4, e2=0.4, nu=20, nv=8)
    jet_bars(b, y_of, 0.38, 1.12)
    jet_hull_parts(b, y_of)
    # the stern rack: a rail round the swim platform, tie-down points
    s0 = b.st(0.0)
    for side in (1.0, -1.0):
        pts = []
        for t in np.linspace(0.005, 0.1, 10):
            sx = b.st(t)
            pts.append((side * (sx["sheer"] - 0.05), y_of(0.0, t) + 0.09, sx["z"]))
        tube(b.hull, pts, 0.013, BRUSHED, 8)
        tube(b.hull, [(side * (s0["sheer"] - 0.05), y_of(0.0, 0.005), s0["z"] + 0.02), (side * (s0["sheer"] - 0.05), y_of(0.0, 0.005) + 0.09, s0["z"] + 0.02)], 0.013, BRUSHED, 8)
    jet_nozzle(b, 1.08)


def stand_up(b):
    """Stand-Up (Kawasucky): the solo stand-up ski. A narrow hull, the rider's tray from the hood back to the
    stern, and the handlepole hinged on the bow, swinging up and down with the rider."""
    jet_lines(b, hood_t=0.46)
    b.add_skin()
    y_of = jet_deck(b, b.stripe, well_t=(0.02, 0.05, 0.42, 0.48), spine=0.0, crown=0.18, hood_t=0.46)
    jet_hull_parts(b, y_of)
    # the handlepole: a box-section arm from the hinge on the hood back to the bars
    hinge_t = 0.86
    sh = b.st(hinge_t)
    hz, hy = sh["z"], y_of(0.0, hinge_t) + 0.04
    bz, by = -0.02, 0.93
    for side in (1.0, -1.0):
        superquadric(b.hull, (side * 0.06, hy, hz), (0.02, 0.04, 0.04), PUMP_GREY, e1=0.5, e2=0.5, nu=12, nv=6)
    pole = [(0.0, hy + (by - hy) * a + 0.08 * math.sin(math.pi * a), hz + (bz - hz) * a) for a in np.linspace(0.0, 1.0, 16)]
    tube(b.hull, pole, 0.05, b.gel, 14)
    # the pole's chin pad and the spring that lifts it
    superquadric(b.hull, (0.0, by - 0.02, bz + 0.18), (0.07, 0.04, 0.1), SEAT_BLACK, e1=0.5, e2=0.5, nu=16, nv=6)
    tube(b.hull, [(0.0, hy + 0.02, hz - 0.08), (0.0, hy + 0.14, hz - 0.3)], 0.018, STEEL, 8)
    jet_bars(b, y_of, bz, by, column=False)
    # non-slip pads up the tray's walls where the feet brace
    for side in (1.0, -1.0):
        for t in np.linspace(0.06, 0.4, 6):
            sx = b.st(t)
            box(b.hull, (side * (sx["sheer"] - 0.07) - 0.01, b.d["deckY"] + 0.02, sx["z"] - 0.03), (side * (sx["sheer"] - 0.07) + 0.01, b.d["deckY"] + 0.1, sx["z"] + 0.03), MAT_GROOVE)
    jet_nozzle(b, 0.85)


BOATS = {"big-shoulders-25": big_shoulders, "wave-weasel": wave_weasel, "waverunaround-3": waverunaround_3, "stand-up": stand_up}


def build(design_path, out_root, samples, preview=None):
    with open(design_path) as f:
        d = json.load(f)
    slug = d["slug"]
    if slug not in BOATS:
        sys.exit("no Blender model for " + slug + " yet")
    b = Boat(d)
    BOATS[slug](b)
    for part in (b.hull, b.engine):
        part.fix_winding()
    print("%s: hull %d triangles, engine %d" % (d["name"], len(b.hull.tris), len(b.engine.tris)))
    if samples > 0:
        engine_in_hull = Part("engine_in_hull")
        engine_in_hull.extend(b.engine)
        engine_in_hull.p = [tuple(np.array(p) + b.pivot) for p in engine_in_hull.p]
        ao = bake_ao(b.hull, [engine_in_hull], samples, distance=0.8)
        shade(b.hull, ao)
        ao = bake_ao(engine_in_hull, [b.hull], samples, distance=0.4)
        shade(b.engine, ao)
    if preview:
        render_preview(b, preview)
    out = os.path.join(out_root, slug, slug + ".boatpack")
    write_pack(out, [("hull", b.hull), ("engine", b.engine)], magic=b"RLBOATP1")
    print("wrote", out, os.path.getsize(out), "bytes")


def render_preview(b, prefix):
    """Quick look renders (not the game's lighting): the hull and engine in their vertex colours."""
    import bpy
    from mathutils import Vector
    from meshkit import to_blender
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    eng = Part("e")
    eng.extend(b.engine)
    eng.p = [tuple(np.array(p) + b.pivot) for p in eng.p]
    for part, name in ((b.hull, "hull"), (eng, "engine")):
        ob = to_blender(part, name)
        me = ob.data
        attr = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
        C = np.array(part.c, np.float32)
        lin = np.where(C <= 0.04045, C / 12.92, ((C + 0.055) / 1.055) ** 2.4)
        rgba = np.concatenate([lin, np.ones((len(C), 1), np.float32)], axis=1)
        attr.data.foreach_set("color", rgba.reshape(-1))
        me.color_attributes.active_color = attr
        # game frame (x port, y up, z fore) -> Blender (x, -z, y)
        ob.rotation_euler = (math.pi / 2, 0.0, 0.0)
    mat = bpy.data.materials.new("vc")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    attr_node = nt.nodes.new("ShaderNodeAttribute")
    attr_node.attribute_name = "Col"
    nt.links.new(attr_node.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.45
    for ob in bpy.data.objects:
        ob.data.materials.append(mat)
        for poly in ob.data.polygons:
            poly.use_smooth = True
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.render.resolution_x, scene.render.resolution_y = 1100, 700
    scene.world = scene.world or bpy.data.worlds.new("W")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.65, 0.8, 1.0)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (0.7, 0.2, 0.9)
    scene.collection.objects.link(sun)
    scene.view_settings.view_transform = "Standard"
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.lens = 35
    views = {"quarter": ((6.5, -7.5, 4.2), (0, 0.3, 1.0)), "helm": ((1.4, 2.8, 2.5), (0, -0.4, 1.4)),
             "stern": ((-3.0, 8.0, 2.0), (0, 3.6, 1.0)), "top": ((0.01, 0.0, 11.0), (0, 0, 0)),
             "dash": ((0.15, 1.0, 2.0), (0, -0.2, 1.7)), "bow": ((3.0, -7.0, 1.4), (0, -3.0, 0.9))}
    k = max(b.L.length / 7.75, 0.42)  # framed for a 25 footer; smaller boats come in closer
    for name, (eye, at) in views.items():
        eye, at = tuple(c * k for c in eye), tuple(c * k for c in at)
        cam.location = Vector(eye)
        cam.rotation_euler = (Vector(at) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = "%s_%s.png" % (prefix, name)
        bpy.ops.render.render(write_still=True)


def shade(part, ao, strength=0.85):
    out = []
    for k in range(len(part.c)):
        a = 1.0 - strength * (1.0 - float(ao[k]))
        if part.m[k] == EMISSIVE:
            a = 1.0
        elif part.m[k] in (METAL, CARGLASS):
            a = 0.4 + 0.6 * a
        c = part.c[k]
        out.append((c[0] * a, c[1] * a, c[2] * a))
    part.c = out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("design")
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "boats"))
    ap.add_argument("--samples", type=int, default=32, help="Cycles AO samples (0: no bake)")
    ap.add_argument("--preview", help="also render previews to PREFIX_<view>.png (Workbench, vertex colours)")
    args = ap.parse_args()
    build(args.design, args.out, args.samples, args.preview)


if __name__ == "__main__":
    main()
