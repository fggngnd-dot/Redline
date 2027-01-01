"""Shared mesh kit for Redline's offline model builders (boats; the same helpers as tools/cars/build_car.py).

Geometry is built in numpy as Parts (triangles with per-vertex position, normal, sRGB colour, material, uv),
Blender bakes ambient occlusion, and write_pack writes the RL*PK pack layout the game reads
(game/src/MeshPack.cpp: magic[8], count, then per mesh name + zlib arrays).
"""

import math
import os
import struct
import zlib

import numpy as np

try:
    import bpy
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
except ImportError:  # pragma: no cover
    bpy = None

# Material ids (engine/include/redline/Mesh.h)
PLAIN, EMISSIVE, PAINT, METAL, CARGLASS, LAMP = 0, 6, 11, 12, 13, 14


def look(mat, col, uvx=0.0, uvy=0.0):
    return (mat, tuple(float(c) for c in col), (float(uvx), float(uvy)))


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
    radii = np.maximum(np.abs(np.asarray(radii, float)), 1e-4)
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
    """Turn the triangles that use only vertices from start_vertex on to face along their normals."""
    if start_vertex >= len(part.p):
        return
    P = np.array(part.p[start_vertex:], float).reshape(-1, 3)
    N = np.array(part.n[start_vertex:], float).reshape(-1, 3)
    k0 = len(part.tris)
    while k0 > 0 and part.tris[k0 - 1][0] >= start_vertex:
        k0 -= 1
    if k0 == len(part.tris):
        return
    T = np.array(part.tris[k0:], np.int64) - start_vertex
    fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    flip = np.einsum("ij,ij->i", fn, N[T[:, 0]] + N[T[:, 1]] + N[T[:, 2]]) < 0.0
    for i in np.nonzero(flip)[0]:
        a, b, c = part.tris[k0 + i]
        part.tris[k0 + i] = (a, c, b)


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



def write_pack(path, meshes, magic=b"RLCARPK2"):
    """RLCARPK2 layout ("RLBOATP1" for boats): per mesh its name, counts and a zlib block of arrays (see CarModels.cpp readPackMesh)."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(magic)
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

