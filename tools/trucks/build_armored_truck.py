"""Builds the Lockjaw armored truck (GemProject G2) as a Redline car pack, in Blender, headless:

    /path/to/python-with-bpy tools/trucks/build_armored_truck.py [--samples 48] [--out assets/cars]

The truck is vvslov's own armored cash truck from his Unity GemProject (UnityTruck/Assets/Truck/
Models/Armored/*.json, copied to tools/trucks/source/): a medium-duty conventional cab with a steel
cash body, rear doors on hinges, gun ports, a roof light bar. Unity is left-handed (+x right); the
game's car frame is right-handed (+x left, +y up, +z forward, origin at the middle of the body's
length on the ground), so x is mirrored and every triangle turned round.

On top of vvslov's mesh this adds what a real cash-in-transit truck has and the Unity build left
to decals or empty space: the operator's livery (Lockjaw Armored Transport, an invented company)
as raised vinyl lettering, the fleet number on the doors, the rear and the roof (read from police
helicopters), DOT number, warnings on the rear doors; a full cab (two seats, dash and gauges,
wheel, gear selector, radio, the partition with its ballistic port); and the cargo hold (steel
shelving, the floor safe the crew cannot open, a fold-down jump seat, coin-bag tie rails, the
dome light). The rear doors and the wheels are separate meshes so the game can swing and spin
them.

Writes assets/cars/internationale-strongbox/internationale-strongbox.carpack (RLCARPK2, read by
CarModels.cpp loadCarPack + loadCarPackParts):

    body, glass, mid, far      the truck with its doors shut out of it (as every car pack)
    door_l, door_r             each rear door in its hinge's frame (hinge axis along +y at 0)
    door_l_glass, door_r_glass their small armoured windows
    door_l_far, door_r_far     lighter doors for the far body
    wheel, wheel_far           one wheel, axle along x, outer face toward +x, centred at 0
"""
import argparse
import math
import os
import struct
import sys
import zlib
import json

import numpy as np

try:
    import bpy
    from mathutils import Vector
except ImportError:  # pragma: no cover
    sys.exit("build_armored_truck.py needs Blender's Python (pip install bpy)")

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
SRC = os.path.join(HERE, "source")
SLUG = "internationale-strongbox"

# Material ids (engine/include/redline/Mesh.h)
PLAIN, PAINT, METAL, CARGLASS, LAMP = 0, 11, 12, 13, 14

# The car frame: Unity z + this puts the origin at the middle of the body's length.
Z_SHIFT = 0.07
HINGE_X, HINGE_Y, HINGE_Z = 1.36, 0.86, -3.44 + Z_SHIFT
WHEELS = [(1.08, 0.55, 2.55 + Z_SHIFT), (-1.08, 0.55, 2.55 + Z_SHIFT),
          (1.20, 0.55, -2.00 + Z_SHIFT), (-1.20, 0.55, -2.00 + Z_SHIFT)]


def srgb(c):
    return tuple(float(x) for x in c)


# Looks: (material, sRGB colour, uv.x). Colours as the game's vertices carry them (sRGB).
LOOKS = []
LOOK_IDS = {}


def look(name, mat, col, uvx=0.0):
    LOOK_IDS[name] = len(LOOKS)
    LOOKS.append((mat, srgb(col), float(uvx)))
    return LOOK_IDS[name]


L_PAINT = look("paint", PAINT, (1, 1, 1), 0.0)            # the fleet's charcoal comes from the instance
L_TRIM = look("trim", PLAIN, (0.05, 0.05, 0.06))
L_CHROME = look("chrome", METAL, (0.86, 0.87, 0.89), 0.06)
L_GOLD = look("gold", METAL, (0.86, 0.69, 0.38), 0.28)
L_AMBER = look("amber", LAMP, (1, 1, 1), 3.0)
L_SEAM = look("seam", PLAIN, (0.03, 0.035, 0.04))
L_FLOOR = look("floor", METAL, (0.60, 0.61, 0.64), 0.55)   # aluminium tread plate
L_GLASS = look("glass", CARGLASS, (0.02, 0.02, 0.02))
L_MIRROR = look("mirror", METAL, (0.9, 0.9, 0.92), 0.02)
L_GRILLE = look("grille", PLAIN, (0.03, 0.03, 0.032))
L_HEAD = look("head", LAMP, (1, 1, 1), 0.0)
L_TAIL = look("tail", LAMP, (1, 1, 1), 1.0)
L_REVERSE = look("reverse", LAMP, (1, 1, 1), 2.0)
L_INTERIOR = look("interior", PLAIN, (0.62, 0.63, 0.64))         # the hold's walls: light grey enamel
L_CAB_TRIM = look("cab_trim", PLAIN, (0.16, 0.16, 0.17))
L_TYRE = look("tyre", PLAIN, (0.035, 0.035, 0.037))
L_RIM = look("rim", METAL, (0.80, 0.81, 0.83), 0.12)
# Added parts
L_VINYL_GOLD = look("vinyl_gold", PLAIN, (0.80, 0.62, 0.30))     # reflective gold vinyl
L_VINYL_WHITE = look("vinyl_white", PLAIN, (0.90, 0.90, 0.88))
L_VINYL_RED = look("vinyl_red", PLAIN, (0.62, 0.06, 0.05))
L_VINYL_BLACK = look("vinyl_black", PLAIN, (0.02, 0.02, 0.022))
L_SEAT = look("seat", PLAIN, (0.07, 0.07, 0.075))                # black vinyl seats
L_SEAT_SEAM = look("seat_seam", PLAIN, (0.035, 0.035, 0.038))
L_DASH = look("dash", PLAIN, (0.06, 0.06, 0.065))
L_DASH_GREY = look("dash_grey", PLAIN, (0.14, 0.14, 0.15))
L_GAUGE_FACE = look("gauge_face", PLAIN, (0.015, 0.015, 0.017))
L_GAUGE_MARK = look("gauge_mark", PLAIN, (0.85, 0.85, 0.82))
L_NEEDLE = look("needle", PLAIN, (0.9, 0.25, 0.05))
L_DISPLAY = look("display", LAMP, (0.05, 0.22, 0.28), 4.0)        # radio / MDT screens (lit when driven)
L_STEEL = look("steel", METAL, (0.55, 0.56, 0.58), 0.45)          # shelving, safe body
L_STEEL_DARK = look("steel_dark", METAL, (0.22, 0.23, 0.24), 0.5)
L_SAFE = look("safe", PLAIN, (0.20, 0.22, 0.24))
L_RUBBER = look("rubber", PLAIN, (0.02, 0.02, 0.02))
L_DOME = look("dome", PLAIN, (0.92, 0.92, 0.86))
L_CARPET = look("carpet", PLAIN, (0.045, 0.045, 0.05))
L_BELT = look("belt", PLAIN, (0.03, 0.03, 0.035))
L_YELLOW = look("yellow", PLAIN, (0.85, 0.65, 0.05))              # safety yellow (jump seat strap, grab handles)

UNITY_LOOK = {
    "body": L_PAINT, "trim": L_TRIM, "chrome": L_CHROME, "gold": L_GOLD, "amber": L_AMBER, "seam": L_SEAM,
    "floor": L_FLOOR, "glass": L_GLASS, "mirror": L_MIRROR, "grille": L_GRILLE, "interior": L_INTERIOR,
    "tire": L_TYRE, "rim": L_RIM, "light_red": L_TAIL, "light_white": L_HEAD, "logo": None,
}


# ---------------------------------------------------------------------------
# A mesh in arrays

class Part:
    def __init__(self):
        self.P, self.N, self.L, self.T = [], [], [], []
        self.n = 0
        self.C = None  # per-vertex AO (set by the bake)

    def add(self, P, N, L, T):
        P = np.asarray(P, np.float64).reshape(-1, 3)
        N = np.asarray(N, np.float64).reshape(-1, 3)
        L = np.broadcast_to(np.asarray(L, np.int32), (len(P),)).copy()
        T = np.asarray(T, np.int64).reshape(-1, 3) + self.n
        self.P.append(P)
        self.N.append(N)
        self.L.append(L)
        self.T.append(T)
        self.n += len(P)

    def extend(self, other):
        a = other.arrays()
        self.add(a[0], a[1], a[2], a[3] - 0)

    def arrays(self):
        if not self.P:
            return np.zeros((0, 3)), np.zeros((0, 3)), np.zeros(0, np.int32), np.zeros((0, 3), np.int64)
        return np.concatenate(self.P), np.concatenate(self.N), np.concatenate(self.L), np.concatenate(self.T)

    def transformed(self, M):
        P, N, L, T = self.arrays()
        out = Part()
        R = M[:3, :3]
        Pn = P @ R.T + M[:3, 3]
        Nn = N @ np.linalg.inv(R)
        Nn /= np.maximum(np.linalg.norm(Nn, axis=1, keepdims=True), 1e-9)
        if np.linalg.det(R) < 0:
            T = T[:, ::-1]
        out.add(Pn, Nn, L, T)
        return out


def refined(part, cell=0.4):
    """The same surface with big triangles cut into a barycentric grid, so the per-vertex AO
    bake has samples inside the hold's wide wall and roof panels (four corner samples, each
    jammed into a corner, made them black). Points on a split edge lie exactly on it."""
    P, N, L, T = part.arrays()
    tri = P[T]
    # by area, so the long thin slivers of lettering and cylinders stay as they are
    area = 0.5 * np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1)
    k_all = np.where(area > 0.12, np.ceil(np.sqrt(2 * area) / cell), 1).astype(int)
    out = Part()
    keep = k_all <= 1
    if keep.any():
        used = np.unique(T[keep])
        remap = np.full(len(P), -1, np.int64)
        remap[used] = np.arange(len(used))
        out.add(P[used], N[used], L[used], remap[T[keep]])
    for i in np.where(~keep)[0]:
        k = int(k_all[i])
        a, b, c = T[i]
        idx = {}
        pts, nrm = [], []
        for u in range(k + 1):
            for v in range(k + 1 - u):
                w = k - u - v
                idx[(u, v)] = len(pts)
                pts.append((w * P[a] + u * P[b] + v * P[c]) / k)
                nrm.append(unit(w * N[a] + u * N[b] + v * N[c]))
        tris = []
        for u in range(k):
            for v in range(k - u):
                tris.append((idx[(u, v)], idx[(u + 1, v)], idx[(u, v + 1)]))
                if u + v < k - 1:
                    tris.append((idx[(u + 1, v)], idx[(u + 1, v + 1)], idx[(u, v + 1)]))
        out.add(pts, nrm, L[a], tris)
    return out


def hold_skin(part):
    """The Unity body paints the hold's inner skins (the roof's underside, the bulkhead) in body
    colour, which the fleet's charcoal would turn black: inward faces inside the hold are enamel."""
    P, N, L, T = part.arrays()
    inside = (np.abs(P[:, 0]) < 1.385) & (P[:, 1] > 0.86) & (P[:, 1] < 3.19) & (P[:, 2] > -3.42) & (P[:, 2] < 0.6)
    inward = np.einsum("ij,ij->i", N, P - np.array([0.0, 2.0, -1.4])) < 0
    sel = inside & inward & (L == L_PAINT)
    for k, arr in enumerate(part.L):
        lo = sum(len(a) for a in part.L[:k])
        arr[sel[lo:lo + len(arr)]] = L_INTERIOR
    print("  hold skin: %d vertices to enamel" % int(sel.sum()))


def unit(v):
    v = np.asarray(v, np.float64)
    return v / max(np.linalg.norm(v), 1e-12)


def mat_rt(rx=0.0, ry=0.0, rz=0.0, t=(0, 0, 0), s=(1, 1, 1)):
    """Rotation (degrees, applied x then y then z), then translation; scale first."""
    cx, sx = math.cos(math.radians(rx)), math.sin(math.radians(rx))
    cy, sy = math.cos(math.radians(ry)), math.sin(math.radians(ry))
    cz, sz = math.cos(math.radians(rz)), math.sin(math.radians(rz))
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    M = np.eye(4)
    M[:3, :3] = Rz @ Ry @ Rx @ np.diag(s)
    M[:3, 3] = t
    return M


# ---------------------------------------------------------------------------
# Primitives (car frame, metres)

def box(part, c, h, lk, M=None, bevel=0.0):
    """An axis box (centre, half sizes), flat-shaded; `bevel` chamfers the vertical edges."""
    c = np.asarray(c, float)
    h = np.asarray(h, float)
    sub = Part()
    faces = [((1, 0, 0), (0, 1, 0), (0, 0, 1)), ((-1, 0, 0), (0, 1, 0), (0, 0, -1)),
             ((0, 1, 0), (0, 0, 1), (1, 0, 0)), ((0, -1, 0), (0, 0, -1), (1, 0, 0)),
             ((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0))]
    for n, u, v in faces:
        n, u, v = np.array(n, float), np.array(u, float), np.array(v, float)
        # u x v must equal n for counter-clockwise outward faces
        if np.dot(np.cross(u, v), n) < 0:
            u = -u
        o = n * h
        hu, hv = np.abs(u) @ h, np.abs(v) @ h
        P = [o - u * hu - v * hv, o + u * hu - v * hv, o + u * hu + v * hv, o - u * hu + v * hv]
        sub.add(np.array(P) + c, [n] * 4, lk, [[0, 1, 2], [0, 2, 3]])
    if M is not None:
        sub = sub.transformed(M)
    part.extend(sub)


def cylinder(part, p0, p1, r, lk, seg=16, caps=True, r1=None, lk_cap=None, smooth=True):
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    r1 = r if r1 is None else r1
    a = unit(p1 - p0)
    t = unit(np.cross(a, [0, 1, 0] if abs(a[1]) < 0.9 else [1, 0, 0]))
    b = np.cross(a, t)
    P, N, T = [], [], []
    slope = (r - r1) / max(np.linalg.norm(p1 - p0), 1e-9)
    for i in range(seg + 1):
        ang = 2 * math.pi * i / seg
        d = t * math.cos(ang) + b * math.sin(ang)
        n = unit(d + a * slope)
        P += [p0 + d * r, p1 + d * r1]
        N += [n, n]
    for i in range(seg):
        k = i * 2
        T += [[k, k + 2, k + 1], [k + 1, k + 2, k + 3]]
    part.add(P, N, lk, T)
    if caps:
        for p, rr, n in ((p0, r, -a), (p1, r1, a)):
            P, T = [p], []
            for i in range(seg):
                ang = 2 * math.pi * i / seg
                P.append(p + (t * math.cos(ang) + b * math.sin(ang)) * rr)
            for i in range(seg):
                j = 1 + i
                k = 1 + (i + 1) % seg
                T.append([0, j, k] if np.dot(n, a) > 0 else [0, k, j])
            part.add(P, [n] * len(P), lk if lk_cap is None else lk_cap, T)


def torus(part, c, axis, R, r, lk, seg=32, sides=10, arc=2 * math.pi, start=0.0, ref=None):
    c = np.asarray(c, float)
    a = unit(axis)
    t = unit(ref) if ref is not None else unit(np.cross(a, [0, 1, 0] if abs(a[1]) < 0.9 else [1, 0, 0]))
    t = unit(t - a * np.dot(t, a))
    b = np.cross(a, t)
    P, N, T = [], [], []
    full = arc >= 2 * math.pi - 1e-6
    rings = seg if full else seg + 1
    for i in range(rings):
        u = start + arc * i / seg
        d = t * math.cos(u) + b * math.sin(u)
        for j in range(sides):
            v = 2 * math.pi * j / sides
            n = d * math.cos(v) + a * math.sin(v)
            P.append(c + d * R + n * r)
            N.append(n)
    for i in range(seg):
        i2 = (i + 1) % rings
        for j in range(sides):
            j2 = (j + 1) % sides
            p00, p01, p10, p11 = i * sides + j, i * sides + j2, i2 * sides + j, i2 * sides + j2
            T += [[p00, p10, p11], [p00, p11, p01]]
    part.add(P, N, lk, T)


def disc(part, c, n, r, lk, seg=24):
    c, n = np.asarray(c, float), unit(n)
    t = unit(np.cross(n, [0, 1, 0] if abs(n[1]) < 0.9 else [1, 0, 0]))
    b = np.cross(n, t)
    P = [c] + [c + (t * math.cos(2 * math.pi * i / seg) + b * math.sin(2 * math.pi * i / seg)) * r for i in range(seg)]
    T = [[0, 1 + i, 1 + (i + 1) % seg] for i in range(seg)]
    part.add(P, [n] * len(P), lk, T)


def quad(part, corners, lk):
    """Four corners counter-clockwise seen from the front."""
    P = np.asarray(corners, float)
    n = unit(np.cross(P[1] - P[0], P[2] - P[0]))
    part.add(P, [n] * 4, lk, [[0, 1, 2], [0, 2, 3]])


# ---------------------------------------------------------------------------
# vvslov's meshes

def load_unity(name, origin=(0.0, 0.0, 0.0), drop=("logo",), shift_z=True, mirror=True):
    """One of the Unity JSON meshes, mirrored into the car frame. Returns {material: Part}."""
    with open(os.path.join(SRC, name)) as f:
        d = json.load(f)
    V = np.array(d["v"], float).reshape(-1, 3)
    N = np.array(d["n"], float).reshape(-1, 3)
    if mirror:
        V[:, 0] *= -1.0
        N[:, 0] *= -1.0
    V += np.asarray(origin, float)
    if shift_z:
        V[:, 2] += Z_SHIFT
    out = {}
    for s in d["subs"]:
        if s["mat"] in drop:
            continue
        T = np.array(s["tris"], np.int64).reshape(-1, 3)
        if mirror:
            T = T[:, ::-1]  # mirrored: turn every triangle round
        used = np.unique(T)
        remap = np.full(len(V), -1, np.int64)
        remap[used] = np.arange(len(used))
        p = out.setdefault(s["mat"], Part())
        p.add(V[used], N[used], 0, remap[T])
    return out


def split_lamps(parts):
    """light_white is the headlamps in front, the reversing lamps behind (and the cargo
    dome lamp inside, which stays a plain white lens)."""
    out = Part()
    lw = parts.get("light_white")
    if lw is None:
        return out
    P, N, L, T = lw.arrays()
    zc = P[T].mean(axis=1)[:, 2]
    for sel, lk in ((zc > 3.0, L_HEAD), (zc < -3.3, L_REVERSE), ((zc >= -3.3) & (zc <= 3.0), L_DOME)):
        if sel.any():
            TT = T[sel]
            used = np.unique(TT)
            remap = np.full(len(P), -1, np.int64)
            remap[used] = np.arange(len(used))
            out.add(P[used], N[used], lk, remap[TT])
    return out


def unity_to_part(parts, glass_out=None):
    body = Part()
    for name, p in parts.items():
        if name == "light_white":
            continue
        lk = UNITY_LOOK[name]
        P, N, L, T = p.arrays()
        if name == "glass":
            if glass_out is not None:
                glass_out.add(P, N, L_GLASS, T)
            continue
        if name == "amber":
            # The marker lamps (cab roof, sides) are lenses; the amber beacons on the light bar too.
            pass
        body.add(P, N, lk, T)
    body.extend(split_lamps(parts))
    return body


# ---------------------------------------------------------------------------
# Lettering: Blender text turned into thin raised vinyl

FONT_URLS = {
    "archivo": "https://raw.githubusercontent.com/google/fonts/main/ofl/archivoblack/ArchivoBlack-Regular.ttf",
    "barlow": "https://raw.githubusercontent.com/google/fonts/ff5f6bca9517e1875f133deba6cc680c1212a936/ofl/barlow/Barlow-SemiBold.ttf",
    "barlowb": "https://raw.githubusercontent.com/google/fonts/main/ofl/barlow/Barlow-ExtraBold.ttf",
}
CACHE = os.path.join(REPO, "out", "fontcache")
_FONTS = {}


def font(key):
    if key in _FONTS:
        return _FONTS[key]
    path = os.path.join(CACHE, key + ".ttf")
    if not os.path.exists(path):
        import urllib.request
        os.makedirs(CACHE, exist_ok=True)
        urllib.request.urlretrieve(FONT_URLS[key], path)
    _FONTS[key] = bpy.data.fonts.load(path)
    return _FONTS[key]


def text_mesh(s, fkey, cap, depth=0.0015, align="CENTER", spacing=1.0):
    """A string as triangles in its own plane: x along the line, y up, z out of the surface
    (0 = on the surface, `depth` = the vinyl's face). Scaled so capitals are `cap` tall."""
    cu = bpy.data.curves.new("t", "FONT")
    cu.body = s
    cu.font = font(fkey)
    cu.size = 1.0
    cu.align_x = align
    cu.space_character = spacing
    cu.extrude = 0.5
    cu.resolution_u = 4
    ob = bpy.data.objects.new("t", cu)
    bpy.context.scene.collection.objects.link(ob)
    dg = bpy.context.evaluated_depsgraph_get()
    me = ob.evaluated_get(dg).to_mesh()
    me.calc_loop_triangles()
    V = np.array([v.co[:] for v in me.vertices], float)
    tris = np.array([t.vertices[:] for t in me.loop_triangles], np.int64)
    ob.evaluated_get(dg).to_mesh_clear()
    bpy.data.objects.remove(ob, do_unlink=True)
    bpy.data.curves.remove(cu)
    # Capital height: measured on an "H" once per font.
    capk = "cap_" + fkey
    if capk not in _FONTS:
        cu2 = bpy.data.curves.new("h", "FONT")
        cu2.body = "H"
        cu2.font = font(fkey)
        ob2 = bpy.data.objects.new("h", cu2)
        bpy.context.scene.collection.objects.link(ob2)
        dg = bpy.context.evaluated_depsgraph_get()
        m2 = ob2.evaluated_get(dg).to_mesh()
        _FONTS[capk] = max(v.co.y for v in m2.vertices) - min(v.co.y for v in m2.vertices)
        ob2.evaluated_get(dg).to_mesh_clear()
        bpy.data.objects.remove(ob2, do_unlink=True)
    k = cap / _FONTS[capk]
    V[:, 0] *= k
    V[:, 1] *= k
    V[:, 2] = (V[:, 2] + 0.5) / 1.0 * depth  # extrude -0.5..0.5 -> 0..depth
    return V, tris


def stick(part, V, tris, lk, origin, right, up, out):
    """Lays text (from text_mesh) on a surface: origin = the text's anchor on the surface."""
    o, r, u, n = (np.asarray(x, float) for x in (origin, right, up, out))
    P = o + np.outer(V[:, 0], r) + np.outer(V[:, 1], u) + np.outer(V[:, 2], n)
    flip = np.dot(np.cross(r, u), n) < 0
    sub = Part()
    T = tris[:, ::-1] if flip else tris
    # flat shading: every triangle its own corners
    PP = P[T].reshape(-1, 3)
    nn = np.cross(PP[1::3] - PP[0::3], PP[2::3] - PP[0::3])
    nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-12)
    NN = np.repeat(nn, 3, axis=0)
    sub.add(PP, NN, lk, np.arange(len(PP)).reshape(-1, 3))
    part.extend(sub)


def label(part, s, fkey, cap, lk, origin, right, up, out, depth=0.0015, align="CENTER", spacing=1.0):
    V, T = text_mesh(s, fkey, cap, depth, align, spacing)
    stick(part, V, T, lk, origin, right, up, out)
    return (V[:, 0].min(), V[:, 0].max()) if len(V) else (0.0, 0.0)


# ---------------------------------------------------------------------------
# Livery: Lockjaw Armored Transport (invented), fleet number 214

FLEET = "214"
DOT = "USDOT 3184720"


def padlock_emblem(part, c, right, up, out, size):
    """Lockjaw's mark: a padlock whose shackle is a set of jaws (two rows of teeth) in a
    gold ring, laid flat on the panel. `size` = the ring's outer diameter."""
    c, r, u, n = (np.asarray(x, float) for x in (c, right, up, out))
    R = size * 0.5
    # the ring: a flat band (two thin tori read as a printed outline)
    for rr, w, lk in ((R * 0.97, R * 0.035, L_VINYL_GOLD), (R * 0.86, R * 0.012, L_VINYL_GOLD)):
        torus(part, c + n * 0.0008, n, rr, w, lk, seg=64, sides=6, ref=r)
    # body of the lock: a rounded slab
    bw, bh = R * 0.62, R * 0.48
    bc = c - u * R * 0.18
    M = np.eye(4)
    M[:3, 0], M[:3, 1], M[:3, 2] = r, u, n
    M[:3, 3] = bc + n * 0.0025
    box(part, (0, 0, 0), (bw * 0.5, bh * 0.5, 0.0025), L_VINYL_GOLD, M)
    # keyhole
    disc(part, bc + u * bh * 0.08 + n * 0.0051, n, R * 0.07, L_VINYL_BLACK, 20)
    quad(part, [bc - r * R * 0.03 - u * bh * 0.28 + n * 0.0051, bc + r * R * 0.03 - u * bh * 0.28 + n * 0.0051,
                bc + r * R * 0.03 + u * bh * 0.08 + n * 0.0051, bc - r * R * 0.03 + u * bh * 0.08 + n * 0.0051], L_VINYL_BLACK)
    # shackle: a half torus over the body, opened like jaws, with teeth
    sc = bc + u * bh * 0.5
    torus(part, sc + n * 0.002, n, R * 0.24, R * 0.055, L_VINYL_GOLD, seg=24, sides=6, arc=math.pi * 0.86,
          start=math.pi * 0.07, ref=r)
    for k in range(7):
        a = math.pi * (0.16 + 0.68 * k / 6.0)
        d = r * math.cos(a) + u * math.sin(a)
        tip = sc + d * R * 0.135
        base = sc + d * R * 0.19
        side = np.cross(n, d) * R * 0.028
        P = [base - side + n * 0.0026, base + side + n * 0.0026, tip + n * 0.0026]
        part.add(P, [n] * 3, L_VINYL_WHITE, [[0, 1, 2] if np.dot(np.cross(P[1] - P[0], P[2] - P[0]), n) > 0 else [0, 2, 1]])


def add_livery(body, door_l, door_r):
    for side in (1, -1):
        x = side * 1.4565  # the box side's skin (measured on vvslov's panel: 1.453..1.46)
        out = np.array([side, 0, 0], float)
        right = np.array([0, 0, -side], float)  # text runs toward the back on the left (+x) side
        up = np.array([0, 1, 0], float)
        zc = -1.45 + Z_SHIFT
        # the emblem, ahead of the name
        padlock_emblem(body, (x, 2.2, zc + side * 0.0 + (1.15 if side > 0 else 1.15) * 1), right, up, out, 0.78)
        # name and line
        label(body, "LOCKJAW", "archivo", 0.30, L_VINYL_GOLD, (x, 2.28, zc - 0.65 * 1), right, up, out, spacing=1.08)
        label(body, "ARMORED TRANSPORT", "barlowb", 0.085, L_VINYL_WHITE, (x, 2.08, zc - 0.65), right, up, out, spacing=1.25)
        label(body, "SHY TOWN  \u2022  CROOK COUNTY  \u2022  SINCE 1931", "barlow", 0.045, L_VINYL_GOLD,
              (x, 1.96, zc - 0.65), right, up, out, spacing=1.15)
        # fleet number at the back corner of the box, low
        label(body, FLEET, "archivo", 0.16, L_VINYL_WHITE, (x, 1.20, -3.05 + Z_SHIFT + (0.0)), right, up, out)
        # cab door: fleet number and the DOT number
        xc = side * 1.236
        label(body, FLEET, "archivo", 0.11, L_VINYL_GOLD, (xc, 1.55, 1.55 + Z_SHIFT), right, up, out)
        label(body, DOT, "barlow", 0.032, L_VINYL_WHITE, (xc, 1.43, 1.55 + Z_SHIFT), right, up, out)
        label(body, "GVWR 26,000 LB", "barlow", 0.026, L_VINYL_WHITE, (xc, 1.385, 1.55 + Z_SHIFT), right, up, out)
    # roof: the fleet number, big, read from a helicopter (nose up the page from above: faces +y)
    label(body, FLEET, "archivo", 0.9, L_VINYL_WHITE, (0.0, 3.2725, -1.45 + Z_SHIFT), (1, 0, 0), (0, 0, -1), (0, 1, 0),
          depth=0.001)
    # Rear doors (in hinge frames). The outside of a door faces -z; door_l hangs on the +x hinge.
    for door, s in ((door_l, 1), (door_r, -1)):
        out = np.array([0, 0, -1], float)
        right = np.array([-1, 0, 0], float)  # seen from behind, -x is to the viewer's right
        up = np.array([0, 1, 0], float)
        cx = -s * 0.68
        zf = -0.0335
        if s > 0:
            label(door, "LOCKJAW", "archivo", 0.12, L_VINYL_GOLD, (cx, 1.55, zf), right, up, out, spacing=1.05)
            label(door, FLEET, "archivo", 0.10, L_VINYL_WHITE, (cx, 1.33, zf), right, up, out)
        else:
            label(door, "STAY BACK 100 FT", "barlowb", 0.058, L_VINYL_RED, (cx, 1.58, zf), right, up, out)
            label(door, "CREW CANNOT OPEN", "barlowb", 0.038, L_VINYL_WHITE, (cx, 1.46, zf), right, up, out)
            label(door, "THE CARGO SAFE", "barlowb", 0.038, L_VINYL_WHITE, (cx, 1.40, zf), right, up, out)
            label(door, "HOW'S MY DRIVING? DON'T ASK.", "barlow", 0.024, L_VINYL_GOLD, (cx, 1.31, zf), right, up, out)


# ---------------------------------------------------------------------------
# Cab and cargo hold

def seat(part, x, z, hip_y, facing=1.0):
    """A truck seat on an air-ride pedestal: cushion, backrest with side bolsters, headrest,
    stitched pleats, armrest on the aisle side, belt."""
    f = facing
    box(part, (x, hip_y - 0.33, z), (0.13, 0.17, 0.14), L_STEEL_DARK)                     # pedestal / air bag
    box(part, (x, hip_y - 0.12, z), (0.25, 0.05, 0.25), L_SEAT, bevel=0.02)                # cushion
    for k in (-1, 0, 1):
        box(part, (x + k * 0.085, hip_y - 0.068, z + 0.01 * f), (0.004, 0.002, 0.22), L_SEAT_SEAM)
    # backrest leaning back 14 degrees
    M = mat_rt(rx=-14.0 * f, t=(x, hip_y + 0.24, z - 0.26 * f))
    box(part, (0, 0, 0), (0.25, 0.33, 0.06), L_SEAT, M)
    for k in (-1, 1):
        box(part, (k * 0.23, 0.0, 0.03 * f), (0.035, 0.30, 0.05), L_SEAT, M)              # bolsters
    for k in (-1, 0, 1):
        box(part, (k * 0.075, 0.02, 0.061 * f), (0.003, 0.27, 0.002), L_SEAT_SEAM, M)
    Mh = mat_rt(rx=-14.0 * f, t=(x, hip_y + 0.66, z - 0.36 * f))
    box(part, (0, 0, 0), (0.15, 0.09, 0.05), L_SEAT, Mh)
    for k in (-1, 1):
        cylinder(part, (x + k * 0.08, hip_y + 0.55, z - 0.33 * f), (x + k * 0.08, hip_y + 0.6, z - 0.345 * f), 0.007,
                 L_CHROME, 8)
    # belt across from the B-pillar side
    sx = 1.0 if x > 0 else -1.0
    a = np.array([x + sx * 0.24, hip_y + 0.62, z - 0.2 * f])
    b = np.array([x - sx * 0.16, hip_y - 0.02, z + 0.12 * f])
    cylinder(part, a, b, 0.018, L_BELT, 4, caps=False)


def steering_wheel(part, c, tilt_deg):
    """A 450 mm truck wheel, four spokes, on its column, tilted back like a bus's."""
    c = np.asarray(c, float)
    ax = np.array([0.0, math.sin(math.radians(tilt_deg)), -math.cos(math.radians(tilt_deg))])
    ax = -ax  # the wheel faces the driver (toward -z, up)
    torus(part, c, ax, 0.225, 0.017, L_DASH, seg=40, sides=8)
    hub = c
    disc(part, hub + ax * 0.03, ax, 0.065, L_DASH_GREY, 20)
    cylinder(part, hub, hub + ax * 0.03, 0.065, L_DASH, 20, caps=False)
    t = unit(np.cross(ax, [1, 0, 0]))
    b = np.cross(ax, t)
    for a in (0.0, math.pi * 0.5, math.pi, math.pi * 1.5):
        d = t * math.cos(a + 0.3) + b * math.sin(a + 0.3)
        cylinder(part, hub + d * 0.06, hub + d * 0.215, 0.012, L_DASH, 6)
    # column down into the dash
    cylinder(part, hub - ax * 0.0, hub - ax * 0.42, 0.04, L_DASH, 12)


def gauge(part, c, n, r, needle_deg):
    c, n = np.asarray(c, float), unit(n)
    disc(part, c, n, r, L_GAUGE_FACE, 28)
    torus(part, c + n * 0.002, n, r, 0.004, L_CHROME, seg=28, sides=6)
    t = unit(np.cross(n, [0, 1, 0]))
    u = np.cross(t, n)
    for k in range(11):
        a = math.radians(225 - 27 * k)
        d = t * math.cos(a) + u * math.sin(a)
        p0 = c + d * r * 0.78 + n * 0.0015
        p1 = c + d * r * 0.92 + n * 0.0015
        w = np.cross(n, d) * 0.0018
        quad(part, [p0 - w, p1 - w, p1 + w, p0 + w], L_GAUGE_MARK)
    a = math.radians(needle_deg)
    d = t * math.cos(a) + u * math.sin(a)
    w = np.cross(n, d) * 0.0025
    p0, p1 = c + n * 0.003 - d * r * 0.12, c + n * 0.003 + d * r * 0.8
    quad(part, [p0 - w, p1 - w * 0.3, p1 + w * 0.3, p0 + w], L_NEEDLE)
    disc(part, c + n * 0.004, n, r * 0.09, L_DASH, 12)


def add_cab(part):
    Z = Z_SHIFT
    floor_y = 0.95
    # floor mat and engine doghouse between the seats
    box(part, (0, floor_y, 1.45 + Z), (1.18, 0.012, 0.95), L_CARPET)
    box(part, (0, floor_y + 0.2, 2.05 + Z), (0.32, 0.2, 0.42), L_DASH, bevel=0.03)
    # dash: a wide shelf under the screen, the cluster hood in front of the driver
    dz = 2.33 + Z
    box(part, (0, 1.62, dz), (1.18, 0.2, 0.14), L_DASH)
    box(part, (0, 1.835, dz - 0.03), (1.18, 0.015, 0.17), L_DASH_GREY)        # top of the dash
    box(part, (0.55, 1.88, dz - 0.10), (0.30, 0.05, 0.06), L_DASH)               # cluster hood
    face_n = unit([0, 0.25, -1])
    for gx, gr, ang in ((0.70, 0.06, 140), (0.55, 0.075, 70), (0.40, 0.06, 200)):
        gauge(part, (gx, 1.76, dz - 0.145), face_n, gr, ang)
    for k, gx in enumerate((0.33, 0.29, 0.77, 0.81)):
        gauge(part, (gx, 1.665, dz - 0.143), face_n, 0.022, 160 + 30 * k)
    # centre stack: radio, the mobile data terminal (the dispatch screen), switches
    box(part, (-0.02, 1.62, dz - 0.15), (0.16, 0.11, 0.012), L_DASH_GREY)
    quad(part, [(-0.12, 1.66, dz - 0.163), (0.08, 1.66, dz - 0.163), (0.08, 1.71, dz - 0.163), (-0.12, 1.71, dz - 0.163)][::-1],
         L_DISPLAY)
    for k in range(6):
        box(part, (-0.12 + k * 0.04, 1.57, dz - 0.165), (0.012, 0.008, 0.006), L_GAUGE_MARK)
    M = mat_rt(rx=-30.0, t=(-0.32, 1.93, dz - 0.18))
    box(part, (0, 0, 0), (0.15, 0.10, 0.015), L_DASH, M)                          # MDT on its arm
    quad(part, [p for p in ((M @ np.array([x, y, -0.016, 1]))[:3] for x, y in ((0.13, -0.085), (-0.13, -0.085), (-0.13, 0.085), (0.13, 0.085)))],
         L_DISPLAY)
    cylinder(part, (-0.32, 1.84, dz - 0.15), (-0.32, 1.91, dz - 0.17), 0.012, L_STEEL_DARK, 8)
    # gear selector (push buttons on an Allison pad) beside the driver
    box(part, (0.20, 1.50, dz - 0.16), (0.04, 0.05, 0.01), L_DASH_GREY)
    for k, y in enumerate((1.53, 1.50, 1.47)):
        box(part, (0.20, y, dz - 0.171), (0.022, 0.009, 0.004), L_GAUGE_MARK if k else L_NEEDLE)
    # steering wheel and pedals (driver on +x)
    steering_wheel(part, (0.55, 1.83, 1.98 + Z), 38.0)
    for px, w in ((0.42, 0.05), (0.62, 0.035)):
        M = mat_rt(rx=-35.0, t=(px, 1.10, 2.30 + Z))
        box(part, (0, 0, 0), (w, 0.07, 0.01), L_RUBBER, M)
    # seats
    for sx in (0.55, -0.55):
        seat(part, sx, 1.36 + Z, 1.55)
    # the partition behind the seats: steel, a ballistic port and the pass-through hatch
    pz = 0.52 + Z
    box(part, (0, 1.95, pz), (1.2, 0.95, 0.025), L_INTERIOR)
    box(part, (0, 2.25, pz + 0.028), (0.22, 0.12, 0.004), L_STEEL_DARK)
    quad(part, [(0.18, 2.16, pz + 0.033), (-0.18, 2.16, pz + 0.033), (-0.18, 2.34, pz + 0.033), (0.18, 2.34, pz + 0.033)], L_GLASS)
    box(part, (-0.75, 1.35, pz + 0.03), (0.22, 0.22, 0.006), L_STEEL)             # pass-through hatch
    cylinder(part, (-0.62, 1.35, pz + 0.036), (-0.62, 1.35, pz + 0.06), 0.012, L_CHROME, 8)
    # radio handset clipped to the dash, a fire extinguisher by the passenger seat
    box(part, (0.12, 1.86, dz - 0.25), (0.03, 0.05, 0.015), L_DASH)
    cylinder(part, (-0.98, 1.0, 1.7 + Z), (-0.98, 1.42, 1.7 + Z), 0.06, L_VINYL_RED, 14)
    cylinder(part, (-0.98, 1.42, 1.7 + Z), (-0.98, 1.47, 1.7 + Z), 0.025, L_STEEL_DARK, 8)
    # sun visors and a dome lamp
    for sx in (0.55, -0.55):
        M = mat_rt(rx=12.0, t=(sx, 2.66, 2.18 + Z))
        box(part, (0, 0, 0), (0.22, 0.012, 0.09), L_DASH_GREY, M)
    box(part, (0, 2.735, 1.4 + Z), (0.12, 0.01, 0.06), L_DOME)
    # door cards (the cab's own skin is one-sided): vinyl panel, armrest, speaker, handle, lock
    for sx in (1.0, -1.0):
        x = sx * 1.205
        n = np.array([-sx, 0.0, 0.0])
        box(part, (x, 1.42, 1.50 + Z), (0.012, 0.46, 0.80), L_CAB_TRIM)
        box(part, (x - sx * 0.04, 1.52, 1.45 + Z), (0.04, 0.03, 0.30), L_DASH)            # armrest
        disc(part, (x - sx * 0.014, 1.12, 1.85 + Z), n, 0.075, L_DASH, 24)                 # speaker grille
        torus(part, (x - sx * 0.014, 1.12, 1.85 + Z), n, 0.075, 0.006, L_DASH_GREY, 24, 6)
        box(part, (x - sx * 0.02, 1.62, 1.95 + Z), (0.015, 0.012, 0.06), L_CHROME)       # door pull
        cylinder(part, (x, 1.72, 1.10 + Z), (x - sx * 0.03, 1.72, 1.10 + Z), 0.01, L_CHROME, 6)  # lock knob
    # headliner and the cab's back wall (dark trim) on the partition's front
    box(part, (0, 2.745, 1.45 + Z), (1.2, 0.01, 0.85), L_CAB_TRIM)
    box(part, (0, 1.95, 0.52 + Z + 0.027), (1.19, 0.94, 0.002), L_CAB_TRIM)
    # grab handles by the doors (safety yellow)
    for sx in (1.16, -1.16):
        cylinder(part, (sx, 1.65, 1.95 + Z), (sx, 2.25, 2.05 + Z), 0.014, L_YELLOW, 8)


def add_hold(part):
    """The cash compartment: shelving, safe, jump seat, tie rails, dome light."""
    Z = Z_SHIFT
    fy = 0.885  # the floor's tread plate
    z0, z1 = -3.30 + Z, 0.40 + Z
    # shelving along the left (+x) wall: four uprights, three shelves with lips, cargo net hooks
    x_in, x_wall = 0.98, 1.36
    # (the uprights stand on the wheel well's top, 1.25 m, and are bolted to the roof rail)
    for z in np.linspace(-2.95 + Z, -0.35 + Z, 4):
        for x in (x_in, x_wall - 0.02):
            box(part, (x, 2.2, z), (0.018, 0.94, 0.018), L_STEEL)
    for y in (1.28, 1.82, 2.36):
        box(part, ((x_in + x_wall) * 0.5, y, (-0.35 - 2.95) * 0.5 + Z), ((x_wall - x_in) * 0.5, 0.012, 1.32), L_STEEL)
        box(part, (x_in - 0.005, y + 0.035, (-0.35 - 2.95) * 0.5 + Z), (0.006, 0.035, 1.32), L_STEEL)
    # right (-x) wall: the coin vault floor safe at the front, a fold-down jump seat, tie rails
    sz = -0.15 + Z
    box(part, (-0.95, fy + 0.45, sz), (0.36, 0.45, 0.30), L_SAFE)
    box(part, (-0.95, fy + 0.45, sz - 0.305), (0.30, 0.38, 0.008), L_STEEL_DARK)
    disc(part, (-0.95, fy + 0.62, sz - 0.315), (0, 0, -1), 0.06, L_STEEL, 32)
    torus(part, (-0.95, fy + 0.62, sz - 0.316), (0, 0, -1), 0.06, 0.006, L_CHROME, 32, 6)
    cylinder(part, (-0.82, fy + 0.42, sz - 0.31), (-0.82, fy + 0.42, sz - 0.36), 0.016, L_CHROME, 10)
    box(part, (-0.95, fy + 0.42, sz - 0.36), (0.09, 0.012, 0.012), L_CHROME)       # the handle
    # deposit slot on top (bags drop in, nobody on the crew has the combination)
    box(part, (-0.95, fy + 0.905, sz), (0.2, 0.006, 0.04), L_STEEL_DARK)
    # jump seat, folded down
    js = -1.0 + Z
    box(part, (-1.22, 1.45, js), (0.18, 0.03, 0.2), L_SEAT)
    box(part, (-1.33, 1.85, js), (0.03, 0.30, 0.2), L_SEAT)
    for k in (-1, 1):
        cylinder(part, (-1.36, 1.46, js + k * 0.18), (-1.06, 1.46, js + k * 0.18), 0.012, L_STEEL_DARK, 6)
    cylinder(part, (-1.32, 2.15, js - 0.18), (-1.12, 1.47, js + 0.15), 0.018, L_YELLOW, 4, caps=False)
    # tie rails (L-track) along both walls at floor and mid height
    for sx in (1.355, -1.355):
        for y in (fy + 0.10, 1.95):
            box(part, (sx, y, (z0 + z1) * 0.5), (0.012, 0.014, (z1 - z0) * 0.5), L_STEEL_DARK)
    # a dome light (lens) in the ceiling and a camera in the front corner
    box(part, (0, 3.155, -1.6 + Z), (0.22, 0.012, 0.07), L_DOME)
    box(part, (0.95, 3.0, 0.32 + Z), (0.04, 0.04, 0.06), L_DASH)
    disc(part, (0.95, 3.0, 0.26 + Z), (0, -0.4, -1), 0.018, L_GLASS, 12)


def add_exterior(part):
    Z = Z_SHIFT
    # roof: escape hatch with hinges and a grab bar, GPS / satellite dome, whip antenna base
    hz = -0.4 + Z
    box(part, (0, 3.285, hz), (0.36, 0.012, 0.36), L_STEEL_DARK)
    box(part, (0, 3.30, hz), (0.33, 0.006, 0.33), L_TRIM)
    for k in (-1, 1):
        cylinder(part, (k * 0.25, 3.30, hz - 0.36), (k * 0.25, 3.30, hz - 0.30), 0.018, L_CHROME, 8)
    cylinder(part, (0.6, 3.273, -2.9 + Z), (0.6, 3.31, -2.9 + Z), 0.11, L_VINYL_WHITE, 20, r1=0.09)
    disc(part, (0.6, 3.31, -2.9 + Z), (0, 1, 0), 0.09, L_VINYL_WHITE, 20)
    # side step and grab rail at the cab door (the crew climbs in a lot)
    for sx in (1.0, -1.0):
        box(part, (sx * 1.17, 0.52, 1.6 + Z), (0.13, 0.012, 0.22), L_FLOOR)
        for zz in (1.40, 1.80):
            cylinder(part, (sx * 1.17, 0.53, zz + Z), (sx * 1.17, 0.75, zz + Z), 0.014, L_STEEL_DARK, 6)
    # mud flaps behind the rear wheels
    for sx in (1.2, -1.2):
        box(part, (sx, 0.38, -2.62 + Z), (0.21, 0.24, 0.006), L_RUBBER)
        label(part, "LOCKJAW", "barlowb", 0.035, L_VINYL_GOLD, (sx, 0.42, -2.627 + Z), (1, 0, 0), (0, 1, 0), (0, 0, -1))


# ---------------------------------------------------------------------------
# Blender round trips: ambient occlusion, LODs

def to_blender(part, name, ao=None):
    P, N, L, T = part.arrays()
    me = bpy.data.meshes.new(name)
    # Blender is z-up: swap into it so the world's AO "sky" is above (y -> z)
    PB = np.stack([P[:, 0], -P[:, 2], P[:, 1]], axis=1)
    me.vertices.add(len(PB))
    me.vertices.foreach_set("co", PB.astype(np.float32).ravel())
    me.loops.add(T.size)
    me.loops.foreach_set("vertex_index", T.astype(np.int32).ravel())
    me.polygons.add(len(T))
    me.polygons.foreach_set("loop_start", (np.arange(len(T)) * 3).astype(np.int32))
    me.polygons.foreach_set("loop_total", np.full(len(T), 3, np.int32))
    me.update()
    a = me.attributes.new("look", "INT", "FACE")
    a.data.foreach_set("value", L[T[:, 0]].astype(np.int32))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def bake_ao(part, occluders, samples):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.world = sc.world or bpy.data.worlds.new("World")
    sc.world.light_settings.distance = 0.8
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    ob = to_blender(part, "bake")
    others = [to_blender(o, "occ%d" % k) for k, o in enumerate(occluders)]
    me = ob.data
    attr = me.color_attributes.new("AO", "FLOAT_COLOR", "POINT")
    me.color_attributes.active_color = attr
    m = bpy.data.materials.new("bake")
    m.use_nodes = True
    me.materials.append(m)
    for o in [ob] + others:
        o.select_set(o is ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
    ao = np.zeros(len(me.vertices) * 4, np.float32)
    attr.data.foreach_get("color", ao)
    for o in [ob] + others:
        bpy.data.objects.remove(o, do_unlink=True)
    return ao.reshape(-1, 4)[:, 0]


def decimated(part, ratio, ao):
    """A lighter copy (Blender's collapse decimation), keeping each face's look and the AO."""
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    ob = to_blender(part, "lod")
    me = ob.data
    attr = me.color_attributes.new("AO", "FLOAT_COLOR", "POINT")
    cols = np.zeros((len(me.vertices), 4), np.float32)
    cols[:, :3] = ao[:, None]
    cols[:, 3] = 1
    attr.data.foreach_set("color", cols.ravel())
    # Weld split corners first so the collapse sees a connected surface; looks are per face.
    mod = ob.modifiers.new("weld", "WELD")
    mod.merge_threshold = 0.0005
    dm = ob.modifiers.new("dec", "DECIMATE")
    dm.ratio = ratio
    dm.use_collapse_triangulate = True
    dg = bpy.context.evaluated_depsgraph_get()
    em = ob.evaluated_get(dg).to_mesh()
    em.calc_loop_triangles()
    V = np.zeros(len(em.vertices) * 3, np.float32)
    em.vertices.foreach_get("co", V)
    V = V.reshape(-1, 3)
    V = np.stack([V[:, 0], V[:, 2], -V[:, 1]], axis=1)
    looks = np.zeros(len(em.polygons), np.int32)
    em.attributes["look"].data.foreach_get("value", looks)
    aoa = em.color_attributes.get("AO")
    vao = np.ones(len(em.vertices), np.float32)
    if aoa is not None and aoa.domain == "POINT":
        c = np.zeros(len(em.vertices) * 4, np.float32)
        aoa.data.foreach_get("color", c)
        vao = c.reshape(-1, 4)[:, 0]
    out = Part()
    PP, NN, LL, AA = [], [], [], []
    for t in em.loop_triangles:
        vi = list(t.vertices)
        p = V[vi]
        n = np.cross(p[1] - p[0], p[2] - p[0])
        ln = np.linalg.norm(n)
        if ln < 1e-12:
            continue
        PP.append(p)
        NN.append(np.repeat((n / ln)[None], 3, 0))
        LL.append(looks[t.polygon_index])
        AA.append(vao[vi])
    ob.evaluated_get(dg).to_mesh_clear()
    bpy.data.objects.remove(ob, do_unlink=True)
    PP = np.concatenate(PP).reshape(-1, 3)
    out.add(PP, np.concatenate(NN).reshape(-1, 3), np.repeat(np.array(LL, np.int32), 3), np.arange(len(PP)).reshape(-1, 3))
    out.C = np.concatenate(AA)
    return out


def shade(part, ao, strength=1.0):
    """Vertex colours = the look's colour darkened by the AO (lamps stay bright)."""
    P, N, L, T = part.arrays()
    cols = np.array([LOOKS[k][1] for k in L], np.float64)
    mats = np.array([LOOKS[k][0] for k in L], np.int32)
    # Inside (the cab and the hold) the AO is halved: it is a closed box and the game's own
    # ambient already dims it; full strength made the hold a black hole.
    # (the mask takes the wall skins themselves, x 1.36, and the roof's underside, y 3.17)
    inside = (np.abs(P[:, 0]) < 1.385) & (P[:, 1] > 0.86) & (P[:, 1] < 3.19) & (P[:, 2] > -3.42) & (P[:, 2] < 2.4)
    strength = np.where(inside, strength * 0.55, strength)
    a = 1.0 - strength * (1.0 - np.clip(ao, 0, 1))
    a = np.where(mats == LAMP, 1.0, a)
    a = np.where((mats == METAL) | (mats == CARGLASS), 0.35 + 0.65 * a, a)
    return cols * a[:, None]


# ---------------------------------------------------------------------------
# The pack (RLCARPK2, as tools/cars/build_car.py writes and CarModels.cpp reads)

def write_pack(path, meshes):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"RLCARPK2")
        f.write(struct.pack("<I", len(meshes)))
        for name, part, cols in meshes:
            P, N, L, T = part.arrays()
            M = np.array([LOOKS[k][0] for k in L], np.uint16)
            UV = np.zeros((len(P), 2), np.float32)
            UV[:, 0] = [LOOKS[k][2] for k in L]
            raw = b"".join([
                P.astype("<f4").tobytes(),
                np.round(np.clip(N, -1, 1) * 32767).astype("<i2").tobytes(),
                np.round(np.clip(cols, 0, 1) * 65535).astype("<u2").tobytes(),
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
            print("  %-14s %7d triangles" % (name, len(T)))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "cars"))
    ap.add_argument("--samples", type=int, default=48)
    a = ap.parse_args(argv)
    bpy.ops.wm.read_factory_settings(use_empty=True)

    print("Lockjaw armored truck (vvslov's GemProject truck)")
    glass = Part()
    body = unity_to_part(load_unity("truck_body.json"), glass)
    # Doors: each in its hinge frame (the JSON already is; mirrored like the rest, no z shift)
    door_l_glass, door_r_glass = Part(), Part()
    door_l = unity_to_part(load_unity("truck_door_L.json", shift_z=False), door_l_glass)
    door_r = unity_to_part(load_unity("truck_door_R.json", shift_z=False), door_r_glass)
    # The wheel keeps Unity's handedness: its outer face is +x there, as the game wants it.
    wheel = unity_to_part(load_unity("truck_wheel.json", shift_z=False, drop=(), mirror=False))

    add_livery(body, door_l, door_r)
    add_cab(body)
    add_hold(body)
    add_exterior(body)
    body = refined(body)
    hold_skin(body)

    # Where the doors sit when shut, and the wheels on their hubs, for the bake's shadows.
    # (Unity's door_L hangs on the left hinge, which is +x here after the mirror.)
    hinge_l = np.eye(4)
    hinge_l[:3, 3] = (HINGE_X, HINGE_Y, HINGE_Z)
    hinge_r = np.eye(4)
    hinge_r[:3, 3] = (-HINGE_X, HINGE_Y, HINGE_Z)
    doors_shut = Part()
    doors_shut.extend(door_l.transformed(hinge_l))
    doors_shut.extend(door_r.transformed(hinge_r))
    wheels_on = Part()
    for (x, y, z) in WHEELS:
        M = mat_rt(t=(x, y, z), s=(1 if x > 0 else -1, 1, 1))
        wheels_on.extend(wheel.transformed(M))

    print("  body %d triangles, doors %d + %d, wheel %d" % (len(body.arrays()[3]), len(door_l.arrays()[3]),
                                                            len(door_r.arrays()[3]), len(wheel.arrays()[3])))
    ao_body = bake_ao(body, [glass, doors_shut, wheels_on], a.samples)
    print("  ambient occlusion: mean %.2f" % float(ao_body.mean()))
    whole_l = Part()
    whole_l.extend(door_l)
    ao_dl = bake_ao(door_l, [door_l_glass], a.samples)
    ao_dr = bake_ao(door_r, [door_r_glass], a.samples)
    ao_w = bake_ao(wheel, [], a.samples)

    mid = decimated(body, 0.35, ao_body)
    far_src = Part()
    far_src.extend(body)
    far_src.extend(glass)
    far_ao = np.concatenate([ao_body, np.ones(glass.n)])
    far = decimated(far_src, 0.06, far_ao)
    dl_far = decimated(door_l, 0.2, ao_dl)
    dr_far = decimated(door_r, 0.2, ao_dr)
    w_far = decimated(wheel, 0.2, ao_w)

    out = os.path.join(a.out, SLUG, SLUG + ".carpack")
    ones = lambda p: np.ones(p.n)
    write_pack(out, [
        ("body", body, shade(body, ao_body)),
        ("glass", glass, shade(glass, ones(glass))),
        ("mid", mid, shade(mid, mid.C)),
        ("far", far, shade(far, far.C, 0.7)),
        ("door_l", door_l, shade(door_l, ao_dl)),
        ("door_r", door_r, shade(door_r, ao_dr)),
        ("door_l_glass", door_l_glass, shade(door_l_glass, ones(door_l_glass))),
        ("door_r_glass", door_r_glass, shade(door_r_glass, ones(door_r_glass))),
        ("door_l_far", dl_far, shade(dl_far, dl_far.C)),
        ("door_r_far", dr_far, shade(dr_far, dr_far.C)),
        ("wheel", wheel, shade(wheel, ao_w)),
        ("wheel_far", w_far, shade(w_far, w_far.C)),
    ])
    print("  wrote %s (%.1f MB)" % (os.path.relpath(out, REPO), os.path.getsize(out) / 1e6))


if __name__ == "__main__":
    main()
