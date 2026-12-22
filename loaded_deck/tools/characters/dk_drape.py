"""Sews pieces together, drapes them with Blender's cloth over the body and the
clothes under them, and makes sure no layer ends up inside another."""

import numpy as np
import bpy
import mathutils
from mathutils.bvhtree import BVHTree


def quads(p, base=0):
    r, c = p.P.shape[:2]
    idx = base + np.arange(r * c).reshape(r, c)
    a = [idx[:-1, :-1], idx[1:, :-1], idx[1:, 1:], idx[:-1, 1:]]
    F = np.stack(a if not p.flip else a[::-1], -1)
    return F[p.ok]


class Sewn:
    """Pieces welded where their points meet."""

    def __init__(self, pieces, tol=4e-4):
        self.pieces = pieces
        P = np.vstack([p.P.reshape(-1, 3) for p in pieces])
        off = np.cumsum([0] + [p.P.shape[0] * p.P.shape[1] for p in pieces])
        F = np.vstack([quads(p, o) for p, o in zip(pieces, off)])
        used = np.zeros(len(P), bool); used[F] = True
        # Weld by position on the pieces' borders only.
        border = np.zeros(len(P), bool)
        for p, o in zip(pieces, off):
            r, c = p.P.shape[:2]
            m = np.ones((r, c), bool); m[1:-1, 1:-1] = False
            border[o:off[len(off) - 1]][:r * c] |= m.ravel()
        root = np.arange(len(P))
        cells = {}
        for i in np.nonzero(border)[0]:
            k = tuple(np.floor(P[i] / (tol * 4)).astype(int))
            hit = None
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for dz in (-1, 0, 1):
                        for q in cells.get((k[0] + dx, k[1] + dy, k[2] + dz), ()):
                            if hit is None and np.abs(P[q] - P[i]).max() < tol:
                                hit = q
            if hit is None:
                cells.setdefault(k, []).append(i)
            else:
                root[i] = hit
        uniq, inv = np.unique(root, return_inverse=True)
        self.id = inv
        self.P = P[uniq]
        self.F = inv[F]
        # A quad that lost a corner is kept as a triangle by Blender; drop the empty ones.
        self.used = np.zeros(len(uniq), bool); self.used[self.F] = True
        self.off = off

    def gather(self, per_piece):
        """Welded values from one array per piece (first writer wins, max for pins)."""
        a = np.concatenate([np.asarray(x, float).reshape(-1, *np.asarray(x).shape[2:]) for x in per_piece])
        out = np.full((len(self.P),) + a.shape[1:], -1e9)
        np.maximum.at(out, self.id, a)
        return out

    def mean(self, per_piece):
        a = np.concatenate([np.asarray(x, float).reshape(-1, *np.asarray(x).shape[2:]) for x in per_piece])
        out = np.zeros((len(self.P),) + a.shape[1:]); n = np.zeros(len(self.P))
        np.add.at(out, self.id, a); np.add.at(n, self.id, 1)
        return out / n.reshape((-1,) + (1,) * (a.ndim - 1))

    def scatter(self, V=None):
        V = self.P if V is None else V
        for p, o in zip(self.pieces, self.off):
            r, c = p.P.shape[:2]
            p.P = V[self.id[o:o + r * c]].reshape(r, c, 3)

    def tris(self):
        F = self.F
        T = np.vstack([F[:, [0, 1, 2]], F[:, [0, 2, 3]]])
        return T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]

    def normals(self, V=None):
        V = self.P if V is None else V
        return vertex_normals(V, self.tris())

    def edges(self):
        F = self.F
        e = np.sort(np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 3]], F[:, [3, 0]]]), 1)
        e = e[e[:, 0] != e[:, 1]]
        return np.unique(e, axis=0)

    def smooth(self, V, n=1, w=0.5, keep=None):
        e = self.edges()
        for _ in range(n):
            a = np.zeros_like(V); k = np.zeros(len(V))
            np.add.at(a, e[:, 0], V[e[:, 1]]); np.add.at(a, e[:, 1], V[e[:, 0]])
            np.add.at(k, e[:, 0], 1); np.add.at(k, e[:, 1], 1)
            m = a / np.maximum(k, 1)[:, None]
            ww = np.full(len(V), w) if keep is None else w * (1 - keep)
            V = V + (m - V) * (ww * (k > 0))[:, None]
        return V


def round_opening(sewn, where, rings=0.045, n=14):
    """Takes the corners off an open edge (an armhole) of a pattern before it is hung."""
    F, V = sewn.F, sewn.P
    e = np.sort(np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 3]], F[:, [3, 0]]]), 1)
    e = e[e[:, 0] != e[:, 1]]
    u, k = np.unique(e, axis=0, return_counts=True)
    b = u[k == 1]
    b = b[where(V[b[:, 0]]) & where(V[b[:, 1]])]
    ids = np.unique(b)
    start = V.copy()
    for _ in range(n):
        a, c = np.zeros_like(V), np.zeros(len(V))
        np.add.at(a, b[:, 0], V[b[:, 1]]); np.add.at(a, b[:, 1], V[b[:, 0]]); np.add.at(c, b.ravel(), 1)
        m = c > 1
        V = V.copy(); V[m] += 0.5 * (a[m] / c[m][:, None] - V[m])
    d = np.linalg.norm(start[:, None] - start[ids][None], axis=2).min(1)
    keep = np.clip(d / rings, 0, 1); keep[ids] = 1
    V = sewn.smooth(V, 10, 0.5, keep)
    sewn.scatter(V); sewn.P = V


def vertex_normals(V, T):
    n = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
    out = np.zeros_like(V)
    for k in range(3):
        np.add.at(out, T[:, k], n)
    return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)


def bvh(V, T):
    return BVHTree.FromPolygons([tuple(v) for v in V], [tuple(int(i) for i in t) for t in T])


def clearance(P, tree, limit=0.06):
    """Signed distance outside a surface, and the way out."""
    d = np.full(len(P), limit); n = np.zeros_like(P)
    for i, p in enumerate(P):
        loc, nor, _k, dist = tree.find_nearest(mathutils.Vector(p), limit)
        if loc is None:
            continue
        v = p - np.array(loc); nn = np.array(nor)
        if dist > 1e-4 and abs(v @ nn) < 0.6 * dist:
            continue                                   # past the layer's own edge: nothing under here
        s = 1.0 if v @ nn >= 0 else -1.0
        d[i] = s * dist
        n[i] = nn
    return d, n


def settle(sewn, V, layers, rounds=6, keep=None, smooth=0.35):
    """Pushes the cloth out of every layer under it (tree, gap, which points it
    concerns), points and the middles of its faces both, smoothing as it goes."""
    F = sewn.F
    for r in range(rounds):
        moved = np.zeros(len(V))
        for tree, gap, who in layers:
            ids = np.nonzero(who)[0]
            fids = np.nonzero(who[F].all(1))[0]
            d = np.full(len(V), 1.0); n = np.zeros_like(V)
            d[ids], n[ids] = clearance(V[ids], tree)
            m = d < gap
            V = V + n * (np.where(m, gap - d, 0))[:, None]
            moved[m] = 1
            d = np.full(len(F), 1.0); n = np.zeros((len(F), 3))
            d[fids], n[fids] = clearance(V[F[fids]].mean(1), tree)
            m = d < gap
            if m.any():
                push = np.zeros_like(V); k = np.zeros(len(V))
                for q in range(4):
                    np.add.at(push, F[m, q], n[m] * (gap - d[m])[:, None]); np.add.at(k, F[m, q], 1)
                V = V + push / np.maximum(k, 1)[:, None]
                moved[k > 0] = 1
        if r < rounds - 2 and smooth:                  # only round where the cloth was pushed
            e = sewn.edges()
            for _ in range(2):
                w = moved.copy(); np.maximum.at(w, e[:, 0], moved[e[:, 1]] * 0.6); np.maximum.at(w, e[:, 1], moved[e[:, 0]] * 0.6); moved = w
            V = sewn.smooth(V, 1, smooth, 1 - moved * (1 - (0 if keep is None else keep)))
    return V


def solid(name, V, T, thickness, friction=6.0):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in V], [], [tuple(int(i) for i in t) for t in T])
    me.update()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.modifiers.new("col", "COLLISION")
    ob.collision.thickness_outer = thickness
    ob.collision.thickness_inner = 0.01
    ob.collision.cloth_friction = friction
    ob.collision.damping = 0.5
    return ob


def drape(sewn, pin, rest, colliders, frames=45, mass=0.25, stiff=20, bend=2.0, shear=None, quality=10, gravity=1.0, gap=0.004,
          self_hit=False, pressure=0.0):
    """pin: 0 free .. 1 held (per welded point). rest: the cloth's own shape."""
    sc = bpy.context.scene
    for o in list(sc.objects):
        bpy.data.objects.remove(o)
    sc.gravity = (0, -9.81 * gravity, 0)
    for k, (V, T, th) in enumerate(colliders):
        solid("collider%d" % k, V, T, th)
    me = bpy.data.meshes.new("cloth")
    me.from_pydata([tuple(v) for v in sewn.P], [], [tuple(dict.fromkeys(int(i) for i in f)) for f in sewn.F])
    me.update()
    ob = bpy.data.objects.new("cloth", me)
    sc.collection.objects.link(ob)
    ob.shape_key_add(name="Basis")
    key = ob.shape_key_add(name="rest")
    key.data.foreach_set("co", np.asarray(rest, np.float32).ravel())
    key.value = 0.0
    vg = ob.vertex_groups.new(name="pin")
    for i, w in enumerate(pin):
        if w > 0.001:
            vg.add([i], float(min(w, 1)), "REPLACE")
    cl = ob.modifiers.new("cloth", "CLOTH")
    s = cl.settings
    s.quality = quality; s.mass = mass
    s.tension_stiffness = s.compression_stiffness = stiff
    s.shear_stiffness = stiff * 0.4 if shear is None else shear
    s.bending_stiffness = bend
    s.tension_damping = s.compression_damping = 8
    s.air_damping = 2.0
    s.vertex_group_mass = "pin"; s.pin_stiffness = 1.0
    s.rest_shape_key = key
    c = cl.collision_settings
    c.distance_min = gap; c.collision_quality = 4
    c.use_self_collision = self_hit; c.self_distance_min = 0.003
    cl.point_cache.frame_start = 1; cl.point_cache.frame_end = frames
    sc.frame_start, sc.frame_end = 1, frames
    for f in range(1, frames + 1):
        sc.frame_set(f)
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    V = np.zeros(len(ev.vertices) * 3, np.float32); ev.vertices.foreach_get("co", V)
    V = V.reshape(-1, 3).astype(float)
    move = np.linalg.norm(V - sewn.P, axis=1)
    print("  draped: moved %.4f median, %.4f most; %d points" % (np.median(move), move.max(), len(V)), flush=True)
    return V
