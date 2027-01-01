"""Mesh helpers for the period cars: grids, sweeps, mouldings and the smooth curves bodies are drawn with.

Everything is in the car's frame (+Z forward, +X the car's left, y = 0 the ground), in metres.
"""

import math

import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from scipy.interpolate import PchipInterpolator

# Material ids (engine/include/redline/Mesh.h)
PLAIN, PAINT, METAL, GLASS, LAMP = 0, 11, 12, 13, 14


def look(material, colour, u=0.0, v=0.0):
    return (material, tuple(float(c) for c in colour), (float(u), float(v)))


BODY = look(PAINT, (1.0, 1.0, 1.0))       # the car's own colour (each car in the street has its own)
CHROME = look(METAL, (0.86, 0.87, 0.89), 0.05)
STAINLESS = look(METAL, (0.74, 0.74, 0.74), 0.16)
IRON = look(METAL, (0.20, 0.17, 0.15), 0.7)
RUBBER = look(PLAIN, (0.022, 0.022, 0.024))
GAP = look(PLAIN, (0.012, 0.012, 0.013))
UNDER = look(PLAIN, (0.045, 0.042, 0.04))
DARK = look(PLAIN, (0.014, 0.014, 0.015))
PANE = look(GLASS, (0.02, 0.022, 0.021))


def tone(colour):
    """A second paint colour: the same enamel as the body, but this colour on every car (uv.x = 2)."""
    return look(PAINT, colour, 2.0)


def lamp(kind, shade=1.0):
    return look(LAMP, (shade, shade, shade), kind)


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def smoothstep(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def curve(points):
    """A smooth line through (x, y) points that never overshoots them; flat past its ends."""
    p = np.array(sorted(points), float)
    if len(p) == 1:
        return lambda x: np.full_like(np.asarray(x, float), p[0, 1])
    f = PchipInterpolator(p[:, 0], p[:, 1])
    return lambda x: f(np.clip(x, p[0, 0], p[-1, 0]))


def smooth_path(points, n, closed_ends=False):
    """n points along a smooth curve through 2D or 3D points, evenly spaced by length."""
    P = np.asarray(points, float)
    d = np.concatenate([[0.0], np.cumsum(np.maximum(np.linalg.norm(np.diff(P, axis=0), axis=1), 1e-6))])
    if len(P) == 2:
        dense = P[0] + (P[1] - P[0]) * np.linspace(0, 1, 200)[:, None]
    else:
        dense = PchipInterpolator(d, P)(np.linspace(0, d[-1], 400))
    c = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(dense, axis=0), axis=1))])
    want = np.linspace(0, c[-1], n)
    return np.stack([np.interp(want, c, dense[:, k]) for k in range(P.shape[1])], axis=1)


class Mesh:
    """Triangles with per-vertex position, normal, colour, material and uv, kept as arrays."""

    def __init__(self):
        self.chunks = []
        self.count = 0

    def add(self, P, N, T, lk):
        """lk: one look for all the vertices, or a list of one per vertex."""
        P = np.asarray(P, float).reshape(-1, 3)
        N = unit(np.asarray(N, float).reshape(-1, 3))
        T = np.asarray(T, np.int64).reshape(-1, 3)
        if len(T) == 0:
            return
        # Every triangle faces the way its corners' normals point.
        fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
        area = np.linalg.norm(fn, axis=1)
        T = T[area > 1e-12]
        fn = fn[area > 1e-12]
        flip = np.einsum("ij,ij->i", fn, N[T].sum(axis=1)) < 0.0
        T = np.where(flip[:, None], T[:, [0, 2, 1]], T)
        if isinstance(lk, tuple):
            C = np.tile(np.array(lk[1]), (len(P), 1))
            M = np.full(len(P), lk[0], np.int32)
            U = np.tile(np.array(lk[2]), (len(P), 1))
        else:
            C = np.array([l[1] for l in lk])
            M = np.array([l[0] for l in lk], np.int32)
            U = np.array([l[2] for l in lk])
        self.chunks.append((P, N, C, M, U, T + self.count))
        self.count += len(P)

    def extend(self, other):
        for P, N, C, M, U, T in other.chunks:
            self.chunks.append((P, N, C, M, U, T + self.count))
        self.count += other.count

    def mirrored(self):
        """The same thing on the car's other side."""
        out = Mesh()
        f = np.array([-1.0, 1.0, 1.0])
        for P, N, C, M, U, T in self.chunks:
            out.chunks.append((P * f, N * f, C, M, U, T[:, [0, 2, 1]]))
        out.count = self.count
        return out

    def both_sides(self, other):
        self.extend(other)
        self.extend(other.mirrored())

    def arrays(self):
        if not self.chunks:
            z = np.zeros((0, 3))
            return z, z, z, np.zeros(0, np.int32), np.zeros((0, 2)), np.zeros((0, 3), np.int64)
        return tuple(np.concatenate([c[k] for c in self.chunks]) for k in range(6))

    def triangles(self):
        return sum(len(c[5]) for c in self.chunks)

    def compact(self):
        """Drops corners no triangle uses."""
        P, N, C, M, U, T = self.arrays()
        used, inverse = np.unique(T.reshape(-1), return_inverse=True)
        self.chunks = [(P[used], N[used], C[used], M[used], U[used], inverse.reshape(-1, 3))]
        self.count = len(used)


def grid_normals(P, closed=False):
    """Normals of a grid of points [rows, cols, 3] (which way round is up to the caller)."""
    if closed:
        du = np.roll(P, -1, axis=1) - np.roll(P, 1, axis=1)
    else:
        du = np.gradient(P, axis=1)
    dv = np.gradient(P, axis=0)
    n = np.cross(du, dv)
    ln = np.linalg.norm(n, axis=-1, keepdims=True)
    # Where the grid pinches to a point, borrow the row beside it.
    bad = ln[..., 0] < 1e-12
    n = n / np.maximum(ln, 1e-12)
    for i in (0, P.shape[0] - 1):
        j = 1 if i == 0 else P.shape[0] - 2
        n[i][bad[i]] = n[j][bad[i]]
    return n


def grid(mesh, P, N, lk, keep=None, closed=False):
    """A grid of quads. lk: one look, or [rows-1][cols-1] indices into the list `keep[1]`... see quads()."""
    quads(mesh, P, N, None, [lk], keep, closed)


def quads(mesh, P, N, which, looks, keep=None, closed=False):
    """A grid of quads, each with its own look: which[r, c] indexes `looks`; keep[r, c] False leaves a hole."""
    R, C = P.shape[:2]
    qc = C if closed else C - 1
    r, c = np.meshgrid(np.arange(R - 1), np.arange(qc), indexing="ij")
    c1 = (c + 1) % C
    a, b, d, e = r * C + c, (r + 1) * C + c, (r + 1) * C + c1, r * C + c1
    if which is None:
        which = np.zeros((R - 1, qc), int)
    if keep is None:
        keep = np.ones((R - 1, qc), bool)
    for k, lk in enumerate(looks):
        m = keep & (which == k)
        if not m.any():
            continue
        T = np.concatenate([np.stack([a[m], b[m], d[m]], 1), np.stack([a[m], d[m], e[m]], 1)])
        used, inv = np.unique(T.reshape(-1), return_inverse=True)
        mesh.add(P.reshape(-1, 3)[used], N.reshape(-1, 3)[used], inv.reshape(-1, 3), lk)


def sweep(mesh, path, normals, profile, lk, closed_profile=False, cap=True, scale=None):
    """A cross-section run along a path. profile: (across, out) points; `normals` point out of the surface
    the path lies on. scale: per path point, how big the section is there (tapered ends)."""
    P = np.asarray(path, float)
    N = unit(normals)
    T = unit(np.gradient(P, axis=0))
    W = unit(np.cross(N, T))
    N = unit(np.cross(T, W))
    pr = np.asarray(profile, float)
    k = np.ones(len(P)) if scale is None else np.asarray(scale, float)
    G = P[:, None] + W[:, None] * (pr[None, :, 0:1] * k[:, None, None]) + N[:, None] * (pr[None, :, 1:2] * k[:, None, None])
    n = grid_normals(G, closed_profile)
    mid = G.mean(axis=1, keepdims=True)
    if np.einsum("ijk,ijk->ij", n, G - mid).sum() < 0:
        n = -n
    quads(mesh, G, n, None, [lk], None, closed_profile)
    if cap:
        for i, s in ((0, -1.0), (len(P) - 1, 1.0)):
            if k[i] < 0.05:
                continue
            ring = G[i]
            pts = np.vstack([ring.mean(axis=0), ring])
            m = len(ring)
            tri = [(0, 1 + j, 1 + (j + 1) % m) for j in range(m)]
            mesh.add(pts, np.tile(T[i] * s, (m + 1, 1)), tri, lk)


def half_round(width, height, n=6):
    a = np.linspace(0.0, math.pi, n)
    return np.stack([np.cos(a) * width * 0.5, np.sin(a) * height], 1)


def tube(mesh, path, radius, lk, sides=8, cap=True):
    P = np.asarray(path, float)
    T = unit(np.gradient(P, axis=0))
    ref = np.array([0.0, 1.0, 0.0]) if np.abs(T[:, 1]).max() < 0.95 else np.array([0.31, 0.17, 0.93])
    a = 2 * math.pi * np.arange(sides) / sides
    r = np.broadcast_to(np.asarray(radius, float), (len(P),))
    U = unit(np.cross(T, ref))
    V = np.cross(T, U)
    dirs = U[:, None] * np.cos(a)[None, :, None] + V[:, None] * np.sin(a)[None, :, None]
    G = P[:, None] + dirs * r[:, None, None]
    quads(mesh, G, dirs, None, [lk], None, True)
    if cap:
        for i, s in ((0, -1.0), (len(P) - 1, 1.0)):
            pts = np.vstack([P[i], G[i]])
            mesh.add(pts, np.tile(T[i] * s, (sides + 1, 1)), [(0, 1 + j, 1 + (j + 1) % sides) for j in range(sides)], lk)


def frame_at(axis, up=(0.0, 1.0, 0.0)):
    """Right, up and out unit vectors for something facing along `axis`."""
    out = unit(axis)
    right = unit(np.cross(np.asarray(up, float), out)) if abs(out[1]) < 0.98 else np.array([1.0, 0.0, 0.0])
    return right, np.cross(out, right), out


def turned(mesh, centre, axis, profile, lk, sides=32, squash=(1.0, 1.0), up=(0.0, 1.0, 0.0), stripes=None, closed_back=False):
    """A lathe-turned part: profile (radius, along the axis) points. squash: across and up, for ovals.
    closed_back: the profile starts at the axis behind and runs forward round the outside (a lamp's shell).
    stripes: (count, shade): pressed flutes, as vertical darker lines (a lamp's lens)."""
    right, upv, out = frame_at(axis, up)
    pr = np.asarray(profile, float)
    a = 2 * math.pi * np.arange(sides) / sides
    ring = right[None] * (np.cos(a) * squash[0])[:, None] + upv[None] * (np.sin(a) * squash[1])[:, None]
    G = np.asarray(centre, float) + pr[:, None, 0:1] * ring[None] + pr[:, None, 1:2] * out[None, None]
    # Normals from the profile's own slope.
    d = np.gradient(pr, axis=0)
    nr, na = d[:, 1], -d[:, 0]
    ln = np.maximum(np.hypot(nr, na), 1e-9)
    n = ring[None] * (nr / ln)[:, None, None] + out[None, None] * (na / ln)[:, None, None]
    if not closed_back and (na.sum() < 0 or (abs(na.sum()) < 1e-9 and nr.sum() < 0)):
        n = -n
    quads(mesh, G, n, None, [lk], None, True)


def block(mesh, centre, half, lk, basis=None, round_=0.25, nu=16, nv=8):
    """A rounded box: a superellipsoid, squarer the smaller `round_`."""
    B = np.eye(3) if basis is None else np.stack(basis, axis=1)
    v = np.linspace(-math.pi / 2, math.pi / 2, nv + 1)[:, None]
    u = np.linspace(-math.pi, math.pi, nu, endpoint=False)[None]
    # Offset so that flat faces get corners, not edges through their middles.
    u = u + math.pi / nu

    def p(x, e):
        return np.sign(x) * np.abs(x) ** e

    e = round_
    h = np.asarray(half, float)
    L = np.stack([p(np.cos(v), e) * p(np.cos(u), e), np.broadcast_to(p(np.sin(v), e), (nv + 1, nu)),
                  p(np.cos(v), e) * p(np.sin(u), e)], -1) * h
    N = np.stack([p(np.cos(v), 2 - e) * p(np.cos(u), 2 - e), np.broadcast_to(p(np.sin(v), 2 - e), (nv + 1, nu)),
                  p(np.cos(v), 2 - e) * p(np.sin(u), 2 - e)], -1) / h
    quads(mesh, np.asarray(centre, float) + L @ B.T, unit(N @ B.T), None, [lk], None, True)


def plate_box(mesh, centre, axes, half, lk):
    """A box with flat faces and sharp edges."""
    c = np.asarray(centre, float)
    A = [np.asarray(a, float) for a in axes]
    for i in range(3):
        for s in (1.0, -1.0):
            n = A[i] * s
            u, v = A[(i + 1) % 3] * half[(i + 1) % 3], A[(i + 2) % 3] * half[(i + 2) % 3]
            f = c + n * half[i]
            mesh.add([f - u - v, f + u - v, f + u + v, f - u + v], [n] * 4, [(0, 1, 2), (0, 2, 3)], lk)


class Skin:
    """A finished surface that trim is laid on: rays find where."""

    def __init__(self, mesh):
        P, N, _, _, _, T = mesh.arrays()
        self.tree = BVHTree.FromPolygons([tuple(p) for p in P], [tuple(int(i) for i in t) for t in T])
        self.N, self.T, self.P = N, T, P

    def hit(self, origin, direction):
        """Where a ray lands and the smooth normal there, or (None, None)."""
        loc, fn, k, _ = self.tree.ray_cast(Vector(origin), Vector(direction))
        if loc is None:
            return None, None
        loc = np.array(loc)
        a, b, c = self.P[self.T[k]]
        # Barycentric blend of the corners' normals.
        v0, v1, v2 = b - a, c - a, loc - a
        d00, d01, d11, d20, d21 = v0 @ v0, v0 @ v1, v1 @ v1, v2 @ v0, v2 @ v1
        den = max(d00 * d11 - d01 * d01, 1e-18)
        v, w = (d11 * d20 - d01 * d21) / den, (d00 * d21 - d01 * d20) / den
        n = unit((1 - v - w) * self.N[self.T[k][0]] + v * self.N[self.T[k][1]] + w * self.N[self.T[k][2]])
        if n @ np.asarray(direction, float) > 0:
            n = -n
        return loc, n

    def lay(self, origins, direction):
        """Many rays: the points that landed and their normals."""
        P, N = [], []
        for o in origins:
            p, n = self.hit(o, direction)
            if p is not None:
                P.append(p)
                N.append(n)
        return np.array(P).reshape(-1, 3), np.array(N).reshape(-1, 3)
