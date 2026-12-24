"""Solid sculpting in code: the shapes, how they join, and the mesh they make.

A sculpt is a list of ops worked out at every point of a grid (numba, all
cores): each adds, carves or trims one simple solid and says how softly it
melts into what is there already. Units are millimetres; X is the
character's left, Y up, Z forward. Ops are written for the left half and
mirrored; the asymmetry every real person has is bent in afterwards (warp).
"""
import math

import numba as nb
import numpy as np

ADD, CARVE, TRIM = 0, 1, 2            # join, cut away, keep only what is inside
ELLIPSOID, CURVE, PLANE = 0, 1, 2
FOLD = 1.2                            # mm: how softly the two halves meet at the middle


def rot(rx=0.0, ry=0.0, rz=0.0):
    """Turn by degrees about x, then y, then z."""
    a, b, c = (math.radians(v) for v in (rx, ry, rz))
    X = np.array([[1, 0, 0], [0, math.cos(a), -math.sin(a)], [0, math.sin(a), math.cos(a)]])
    Y = np.array([[math.cos(b), 0, math.sin(b)], [0, 1, 0], [-math.sin(b), 0, math.cos(b)]])
    Z = np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])
    return Z @ Y @ X


def spline(points, n):
    """Catmull-Rom through the points, n samples a span (any number of columns)."""
    P = np.asarray(points, float)
    if len(P) < 3:
        t = np.linspace(0, 1, n + 1)[:, None]
        return P[0] * (1 - t) + P[-1] * t
    Q = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]])
    out = []
    for i in range(1, len(Q) - 2):
        a, b, c, d = Q[i - 1 : i + 3]
        t = np.linspace(0, 1, n, endpoint=False)[:, None]
        out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t**2 + (3 * b - a - 3 * c + d) * t**3))
    out.append(P[-1:])
    return np.vstack(out)


class Sculpt:
    def __init__(self):
        self.kind, self.mode, self.k, self.mat, self.par, self.pool = [], [], [], [], [], [np.zeros((1, 4))]
        self.size = 1
        self.origin = np.zeros(3)      # added to every position (the head is drawn round its own eyes)

    def _op(self, kind, mode, k, mat, par):
        self.kind.append(kind); self.mode.append(mode); self.k.append(k)
        self.mat.append(np.asarray(mat, float)); self.par.append((list(par) + [0.0] * 8)[:8])

    def ball(self, at, radii, k=4.0, turn=(0, 0, 0), mode=ADD):
        radii = np.broadcast_to(np.asarray(radii, float), 3)
        R = (turn if isinstance(turn, np.ndarray) else rot(*turn)).T
        self._op(ELLIPSOID, mode, k, np.hstack([R, (-R @ (np.asarray(at, float) + self.origin))[:, None]]), radii)

    def tube(self, pts, k=4.0, mode=ADD, flat=None, smooth=20):
        """A tube along points (x, y, z, radius). flat=(direction, f): squashed
        so that it is f times as thick along that direction."""
        C = spline(pts, smooth)
        C[:, :3] += self.origin
        M = np.eye(3)
        if flat is not None:
            d = np.asarray(flat[0], float); d /= np.linalg.norm(d)
            M = np.eye(3) + (1.0 / flat[1] - 1.0) * np.outer(d, d)
        C = np.column_stack([C[:, :3] @ M.T, C[:, 3]])
        mid = (C[:, :3].min(0) + C[:, :3].max(0)) / 2
        reach = np.max(np.linalg.norm(C[:, :3] - mid, axis=1) + C[:, 3])     # a ball round it all, to skip far points
        self._op(CURVE, mode, k, np.hstack([M, np.zeros((3, 1))]), [self.size, len(C), 1.0 if flat is None else min(1.0, flat[1]), *mid, reach])
        self.pool.append(C); self.size += len(C)

    def plane(self, at, normal, k=4.0, mode=TRIM):
        n = np.asarray(normal, float); n /= np.linalg.norm(n)
        self._op(PLANE, mode, k, np.zeros((3, 4)), [*n, -float(n @ (np.asarray(at, float) + self.origin))])

    def packed(self):
        return (np.array(self.kind, np.int64), np.array(self.mode, np.int64), np.array(self.k, float),
                np.array(self.mat, float).reshape(-1, 3, 4), np.array(self.par, float).reshape(-1, 8), np.vstack(self.pool))


@nb.njit(fastmath=True, inline="always")
def _join(a, b, k):                    # smooth union (cubic), exact outside the blend
    if k <= 1e-6:
        return min(a, b)
    h = max(k - abs(a - b), 0.0) / k
    return min(a, b) - h * h * h * k * (1.0 / 6.0)


@nb.njit(parallel=True, fastmath=True)
def evaluate(d, ox, oy, oz, h, warp, kind, mode, k, mat, par, pool):
    """Works the ops into d (nx, ny, nz), which already holds the base solid."""
    nx, ny, nz = d.shape
    for i in nb.prange(nx):
        for j in range(ny):
            for l in range(nz):
                v = d[i, j, l]
                x, y, z = ox + i * h, oy + j * h, oz + l * h
                x = math.sqrt(x * x + FOLD * FOLD)
                for n in range(len(kind)):
                    if kind[n] == PLANE:
                        s = par[n, 0] * x + par[n, 1] * y + par[n, 2] * z + par[n, 3]
                    else:
                        m = mat[n]
                        px = m[0, 0] * x + m[0, 1] * y + m[0, 2] * z + m[0, 3]
                        py = m[1, 0] * x + m[1, 1] * y + m[1, 2] * z + m[1, 3]
                        pz = m[2, 0] * x + m[2, 1] * y + m[2, 2] * z + m[2, 3]
                        if kind[n] == ELLIPSOID:
                            a, b, c = par[n, 0], par[n, 1], par[n, 2]
                            k0 = math.sqrt((px / a) ** 2 + (py / b) ** 2 + (pz / c) ** 2)
                            k1 = math.sqrt((px / (a * a)) ** 2 + (py / (b * b)) ** 2 + (pz / (c * c)) ** 2)
                            s = -min(a, b, c) if k1 < 1e-9 else k0 * (k0 - 1.0) / k1
                        else:
                            s = 1e9
                            far = (math.sqrt((px - par[n, 3]) ** 2 + (py - par[n, 4]) ** 2 + (pz - par[n, 5]) ** 2) - par[n, 6]) * par[n, 2]
                            if far > (v if mode[n] == ADD else -v) + k[n]:
                                continue
                            st = int(par[n, 0])
                            for q in range(st, st + int(par[n, 1]) - 1):
                                ax, ay, az = pool[q, 0], pool[q, 1], pool[q, 2]
                                bx, by, bz = pool[q + 1, 0] - ax, pool[q + 1, 1] - ay, pool[q + 1, 2] - az
                                gx, gy, gz = px - ax, py - ay, pz - az
                                t = (gx * bx + gy * by + gz * bz) / (bx * bx + by * by + bz * bz + 1e-12)
                                t = min(1.0, max(0.0, t))
                                r = pool[q, 3] + t * (pool[q + 1, 3] - pool[q, 3])
                                s = min(s, math.sqrt((gx - t * bx) ** 2 + (gy - t * by) ** 2 + (gz - t * bz) ** 2) - r)
                            s *= par[n, 2]
                    if mode[n] == ADD:
                        v = _join(v, s, k[n])
                    elif mode[n] == CARVE:
                        v = -_join(-v, s, k[n])
                    else:
                        v = -_join(-v, -s, k[n])
                d[i, j, l] = v
    return d


def grid(lo, hi, h):
    n = [int(math.ceil((b - a) / h)) + 1 for a, b in zip(lo, hi)]
    return np.zeros(n, np.float32), [np.float32(a) + np.arange(m, dtype=np.float32) * h for a, m in zip(lo, n)]


def as_distance(F, h):
    """Turns any inside/outside function into near-true distance around its surface."""
    g = np.gradient(F, h)
    return (F / np.maximum(np.sqrt(g[0] ** 2 + g[1] ** 2 + g[2] ** 2), 1e-4)).astype(np.float32)


def surface(d, lo, h):
    """The zero surface as (vertices, triangles), facing out."""
    from skimage.measure import marching_cubes
    v, f, _n, _val = marching_cubes(d, 0.0, spacing=(h, h, h))
    return v + np.asarray(lo, float), f.astype(np.int32)


def relax(V, F, rounds=6):
    """Takes out the grid's stair steps without shrinking (Taubin)."""
    import scipy.sparse as sp
    n = len(V)
    e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
    A = sp.coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (n, n)).tocsr()
    A = ((A + A.T) > 0).astype(float)
    W = sp.diags(1.0 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
    for _ in range(rounds):
        V = V + 0.5 * (W @ V - V)
        V = V - 0.53 * (W @ V - V)
    return V


def normals(V, F):
    n = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    N = np.zeros_like(V)
    for c in range(3):
        for a in range(3):
            N[:, a] += np.bincount(F[:, c], n[:, a], len(V))
    return N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)


class Skin:
    """Detail worked into a finished surface along its normals: creases and
    ridges follow curves dropped onto it, so nothing tunnels under."""

    def __init__(self, V, F):
        from scipy.spatial import cKDTree
        self.V, self.F, self.N, self.tree = V, F, normals(V, F), cKDTree(V)
        self.N = relax(self.N, F, 25)                       # broad directions: a cut pushes straight in
        self.N /= np.linalg.norm(self.N, axis=1, keepdims=True)
        self.move = np.zeros(len(V))

    def line(self, pts, sharp=1.0, both=True, side=None):
        """pts: (x, y, z, half width, depth) with depth + in, - out (a ridge).
        sharp 1 = a soft valley, below 1 a cut with a narrow floor."""
        for sg in ((1, -1) if both else (1,)):
            C = spline(np.asarray(pts, float) * [sg, 1, 1, 1, 1], 14)
            hit = self.tree.query(C[:, :3])[1]
            C[:, :3] = self.V[hit]
            for c in range(3):                              # the drop is jumpy: smooth it along the line
                p = np.pad(C[:, c], 3, mode="edge")
                C[:, c] = np.convolve(p, np.ones(7) / 7, "valid")
            wide = C[:, 3].max() * 3.2
            near = np.unique(np.concatenate(self.tree.query_ball_point(C[:, :3], wide)).astype(int))
            P = self.V[near]
            best = np.full(len(near), 1e9); val = np.zeros(len(near))
            for a, b in zip(C[:-1], C[1:]):
                e = b[:3] - a[:3]
                t = np.clip((P - a[:3]) @ e / (e @ e + 1e-9), 0, 1)
                r = np.linalg.norm(P - a[:3] - t[:, None] * e, axis=1)
                w = a[3] + t * (b[3] - a[3]); d = a[4] + t * (b[4] - a[4])
                hitb = r < best
                best = np.where(hitb, r, best)
                val = np.where(hitb, d * np.exp(-((r / w) ** (2 * sharp))), val)
            m = self.move[near]
            self.move[near] = np.where(np.abs(val) > 0, m - val, m)

    def dab(self, at, radius, amount, both=True):
        """A soft push: + out, - in."""
        for sg in ((1, -1) if both and abs(at[0]) > 0.01 else (1,)):
            r2 = np.sum((self.V - np.asarray(at, float) * [sg, 1, 1]) ** 2, 1) / radius ** 2
            self.move += amount * np.exp(-r2)

    def done(self):
        return self.V + self.N * self.move[:, None]


def sewn(V, N, head, body, eyes, at, reach=13.0):
    """Where the head is sewn to the body the band's few long triangles lean, and on the slope of a shoulder their
    smooth normals ended up 15 to 50 degrees off the skin's own. The skin's light takes red from the smooth normal and
    blue from the painted one, so that patch glowed red. Near the join the normals come from the sculpts instead."""
    from scipy.spatial import cKDTree
    m = np.abs(V[:, 1] - at) < reach; g = np.zeros((m.sum(), 3)); total = np.zeros((m.sum(), 1))
    for v, f in (head, body):
        v = v + [0, eyes, 0]; n = normals(v, f); k = np.abs(v[:, 1] - at) < reach + 12
        d, i = cKDTree(v[k]).query(V[m], k=6); w = 1 / (d + 0.3) ** 2; g += (n[k][i] * w[..., None]).sum(1); total += w.sum(1, keepdims=True)
    t = np.clip((reach - np.abs(V[m, 1] - at)) / (reach * 0.4), 0, 1)[:, None]; g = N[m] * (1 - t) + g / total * t
    N = np.array(N); N[m] = g / np.linalg.norm(g, axis=1, keepdims=True)
    return N
