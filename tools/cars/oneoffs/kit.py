"""Mesh kit for the Blender-built cars: plain numpy geometry, no asset files. (Shared with the time car, tools/cars/aeon.)

Car space everywhere: +X the car's left, +Y up, +Z forward, metres, y = 0 the ground.
A Part is one finished mesh: positions, normals, sRGB colours, engine material ids, uv
parameters and triangles (the carpack's arrays). Surf is a skin that can be cut by any
function of position, which is how panel gaps, windows, arches and vents are made: the cut
is exact and the smooth normals of the uncut skin are kept, so reflections run clean across.
"""
import numpy as np
from scipy.interpolate import PchipInterpolator, CubicSpline

PLAIN, EMIT, PAINT, METAL, GLASS, LAMP = 0, 6, 11, 12, 13, 14


def look(mat, col, u=0.0, v=0.0):
    return (mat, tuple(float(c) for c in col), float(u), float(v))


def pch(xs, ys):
    """Monotone curve through points, given in any order of x; flat outside."""
    o = np.argsort(xs); xs = np.asarray(xs, float)[o]; ys = np.asarray(ys, float)[o]
    f = PchipInterpolator(xs, ys)
    return lambda x: f(np.clip(x, xs[0], xs[-1]))


def smooth_spline(xs, ys):
    o = np.argsort(xs); xs = np.asarray(xs, float)[o]; ys = np.asarray(ys, float)[o]
    f = CubicSpline(xs, ys, bc_type="natural")
    return lambda x: f(np.clip(x, xs[0], xs[-1]))


def unit(v, axis=-1):
    v = np.asarray(v, float)
    n = np.linalg.norm(v, axis=axis, keepdims=True)
    return v / np.where(n < 1e-12, 1.0, n)


def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def catmull(pts, per=8, closed=False):
    """A smooth curve through points."""
    p = np.asarray(pts, float)
    n = len(p)
    if closed:
        t = np.arange(n + 1); f = CubicSpline(t, np.vstack([p, p[:1]]), bc_type="periodic")
        return f(np.linspace(0, n, n * per, endpoint=False))
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1) ** 0.5)]
    f = PchipInterpolator(d, p) if n < 4 else CubicSpline(d, p, bc_type="natural")
    return f(np.linspace(0, d[-1], (n - 1) * per + 1))


def fillet(poly, r, n=6):
    """Rounds a polygon's corners. r: one radius, or one per corner."""
    p = np.asarray(poly, float); m = len(p); out = []
    rs = np.broadcast_to(np.asarray(r, float), (m,))
    for i in range(m):
        a, b, c = p[i - 1], p[i], p[(i + 1) % m]
        u, v = a - b, c - b
        lu, lv = np.linalg.norm(u), np.linalg.norm(v)
        u, v = u / lu, v / lv
        ang = np.arccos(np.clip(u @ v, -1, 1))
        if rs[i] <= 0 or ang > np.pi - 0.02:
            out.append(b); continue
        t = min(rs[i] / np.tan(ang / 2), 0.49 * lu, 0.49 * lv)
        s, e = b + u * t, b + v * t
        for k in np.linspace(0, 1, n + 1):
            out.append((1 - k) ** 2 * s + 2 * k * (1 - k) * b + k * k * e)
    return np.array(out)


def sd_poly(p, poly):
    """Signed distance to a polygon (negative inside), 2D."""
    p = np.asarray(p, float); v = np.asarray(poly, float); w = np.roll(v, -1, 0)
    d = np.full(len(p), 1e9); inside = np.zeros(len(p), bool)
    for a, b in zip(v, w):
        e = b - a; q = p - a
        t = np.clip((q @ e) / max(e @ e, 1e-18), 0, 1)
        d = np.minimum(d, np.linalg.norm(q - t[:, None] * e, axis=1))
        c = (a[1] > p[:, 1]) != (b[1] > p[:, 1])
        if abs(b[1] - a[1]) > 1e-12:
            inside ^= c & (p[:, 0] < (b[0] - a[0]) * (p[:, 1] - a[1]) / (b[1] - a[1]) + a[0])
    return np.where(inside, -d, d)


def sd_line(p, pts):
    """Signed distance to an open polyline: positive on its left side."""
    p = np.asarray(p, float); v = np.asarray(pts, float)
    best = np.full(len(p), 1e9); sg = np.ones(len(p))
    for i in range(len(v) - 1):
        a, e = v[i], v[i + 1] - v[i]
        lo = -1e9 if i == 0 else 0.0; hi = 1e9 if i == len(v) - 2 else 1.0
        q = p - a
        t = np.clip((q @ e) / (e @ e), lo, hi)
        r = q - t[:, None] * e
        d = np.linalg.norm(r, axis=1)
        s = np.sign(e[0] * q[:, 1] - e[1] * q[:, 0])
        m = d < best - 1e-12
        best = np.where(m, d, best); sg = np.where(m, s, sg)
    return best * np.where(sg == 0, 1, sg)


def face_normals(P, T):
    return np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])


def autosmooth(P, T, crease=35.0):
    """Splits vertices at hard edges. Returns new P, N, T and which old vertex each came from."""
    P = np.asarray(P, float); T = np.asarray(T, int)
    fn = face_normals(P, T)
    keep = np.linalg.norm(fn, axis=1) > 1e-13
    T, fn = T[keep], fn[keep]
    if len(T) == 0:
        return P[:0], P[:0], T, np.zeros(0, int)
    fu = unit(fn)
    _, vid = np.unique(np.round(P * 2e5).astype(np.int64), axis=0, return_inverse=True)
    vid = vid.ravel()
    cv = vid[T].ravel(); cf = np.repeat(np.arange(len(T)), 3)
    order = np.argsort(cv, kind="stable")
    sv = cv[order]
    start = np.r_[0, np.flatnonzero(np.diff(sv)) + 1]; cnt = np.diff(np.r_[start, len(sv)])
    grp = np.repeat(np.arange(len(start)), cnt)
    rep = cnt[grp]
    a = np.repeat(np.arange(len(sv)), rep)
    off = np.arange(len(a)) - np.repeat(np.r_[0, np.cumsum(rep)[:-1]], rep)
    b = np.repeat(start[grp], rep) + off
    fa, fb = cf[order[a]], cf[order[b]]
    ok = np.einsum("ij,ij->i", fu[fa], fu[fb]) > np.cos(np.radians(crease))
    N = np.zeros((len(sv), 3))
    for k in range(3):
        N[:, k] = np.bincount(a[ok], weights=fn[fb[ok], k], minlength=len(sv))
    N = unit(N)
    CN = np.zeros_like(N); CN[order] = N
    key = np.c_[T.ravel(), np.round(CN * 500).astype(np.int64)]
    _, idx, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    old = T.ravel()[idx]
    return P[old], CN[idx], inv.reshape(-1, 3), old


class Part:
    def __init__(self, name=""):
        self.name = name; self.ch = []

    def raw(self, P, N, T, lk, col=None, uv=None):
        P = np.asarray(P, float)
        n = len(P)
        if n == 0 or len(T) == 0:
            return self
        C = np.tile(lk[1], (n, 1)) if col is None else np.asarray(col, float)
        U = np.tile((lk[2], lk[3]), (n, 1)) if uv is None else np.asarray(uv, float)
        self.ch.append((P, unit(N), C, np.full(n, lk[0], np.int32), U, np.asarray(T, np.int64)))
        return self

    def add(self, P, T, lk, crease=35.0, col=None, closed=False):
        P = np.asarray(P, float); T = np.asarray(T, int)
        if closed:
            c = P.mean(0)
            if np.einsum("ij,ij->i", face_normals(P, T), P[T[:, 0]] - c).sum() < 0:
                T = T[:, ::-1]
        p, n, t, old = autosmooth(P, T, crease)
        return self.raw(p, n, t, lk, None if col is None else np.asarray(col)[old])

    def ext(self, *others):
        for o in others:
            self.ch += o.ch
        return self

    def arrays(self):
        if not self.ch:
            return [np.zeros((0, 3))] * 3 + [np.zeros(0, int), np.zeros((0, 2)), np.zeros((0, 3), int)]
        off = 0; T = []
        for c in self.ch:
            T.append(c[5] + off); off += len(c[0])
        return [np.concatenate([c[k] for c in self.ch]) for k in range(5)] + [np.concatenate(T)]

    def tris(self):
        return sum(len(c[5]) for c in self.ch)

    def moved(self, R=None, t=(0, 0, 0)):
        R = np.eye(3) if R is None else np.asarray(R, float)
        flip = np.linalg.det(R) < 0
        o = Part(self.name)
        for P, N, C, M, U, T in self.ch:
            o.ch.append((P @ R.T + np.asarray(t, float), N @ R.T, C, M, U, T[:, ::-1] if flip else T))
        return o

    def mirrored(self):
        return self.moved(np.diag([-1.0, 1, 1]))

    def both(self):
        """This plus its mirror image."""
        m = self.mirrored()
        self.ch += m.ch
        return self


def rot(axis, deg):
    a = unit(axis); t = np.radians(deg); K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * K @ K


def basis(axis, hint=(0, 1, 0)):
    """Columns u, v, w with w = axis."""
    w = unit(axis); h = np.asarray(hint, float)
    if abs(unit(h) @ w) > 0.95:
        h = np.array([0, 0, 1.0]) if abs(w[2]) < 0.9 else np.array([1.0, 0, 0])
    u = unit(np.cross(h, w)); v = np.cross(w, u)
    return np.stack([u, v, w], 1)


# --- primitives (each adds to a Part) ---

def ring_tris(m, n, closed=True):
    """Triangles between m rings of n points."""
    k = n if closed else n - 1
    i = np.arange(m - 1)[:, None]; j = np.arange(k)[None]
    a = i * n + j; b = i * n + (j + 1) % n; c = a + n; d = b + n
    return np.concatenate([np.stack([a, b, d], -1).reshape(-1, 3), np.stack([a, d, c], -1).reshape(-1, 3)])


def ear(poly):
    """Triangulates a simple 2D polygon (counter-clockwise result)."""
    from mathutils.geometry import tessellate_polygon
    from mathutils import Vector
    p = np.asarray(poly, float)
    t = np.array(tessellate_polygon([[Vector((x, y, 0)) for x, y in p]]))
    if len(t) == 0:
        return np.zeros((0, 3), int)
    a = np.cross(np.c_[p[t[:, 1]] - p[t[:, 0]], np.zeros(len(t))], np.c_[p[t[:, 2]] - p[t[:, 0]], np.zeros(len(t))])[:, 2]
    t[a < 0] = t[a < 0][:, ::-1]
    return t


def area2(p):
    x, y = p[:, 0], p[:, 1]
    return 0.5 * np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y)


def inset(poly, d):
    p = np.asarray(poly, float)
    if area2(p) < 0:
        p = p[::-1]
    e = unit(np.roll(p, -1, 0) - p); n = np.stack([-e[:, 1], e[:, 0]], 1); m = np.roll(n, 1, 0)
    b = unit(n + m); c = np.clip(np.einsum("ij,ij->i", b, n), 0.35, 1)
    return p + b * (d / c)[:, None]


def prism(part, poly, o, u, v, depth, lk, bevel=0.0, crease=30, col=None, back=True):
    """A 2D outline (in the u, v plane at o) pushed out along u x v by depth, edges chamfered."""
    p = np.asarray(poly, float)
    if area2(p) < 0:
        p = p[::-1]
    u, v = unit(u), unit(v); w = np.cross(u, v); o = np.asarray(o, float)
    if depth < 0:   # pushed the other way: start from the far face instead, so the skin still faces out
        o, depth = o + w * depth, -depth
    n = len(p)
    lay = []
    if bevel > 0:
        q = inset(p, bevel)
        if back:
            lay.append((q, 0.0))
        lay += [(p, bevel if back else 0.0), (p, depth - bevel), (q, depth)]
    else:
        lay = [(p, 0.0), (p, depth)]
    P = np.concatenate([o + a[:, :1] * u + a[:, 1:] * v + h * w for a, h in lay])
    T = ring_tris(len(lay), n)
    t = ear(lay[0][0]); t2 = ear(lay[-1][0])
    caps = [t2 + (len(lay) - 1) * n] + ([t[:, ::-1]] if back else [])
    part.add(P, np.concatenate([T] + caps), lk, crease)
    return part


def box(part, c, half, lk, B=None, bevel=0.0):
    h = np.asarray(half, float); B = np.eye(3) if B is None else B
    b = min(bevel, 0.45 * h.min())
    c = np.asarray(c, float)
    poly = [(-h[0], -h[1]), (h[0], -h[1]), (h[0], h[1]), (-h[0], h[1])]
    if b > 0:
        poly = [(-h[0] + b, -h[1]), (h[0] - b, -h[1]), (h[0], -h[1] + b), (h[0], h[1] - b), (h[0] - b, h[1]), (-h[0] + b, h[1]),
                (-h[0], h[1] - b), (-h[0], -h[1] + b)]
    return prism(part, poly, c - B[:, 2] * h[2], B[:, 0], B[:, 1], 2 * h[2], lk, b)


def lathe(part, prof, o, axis, lk, n=24, crease=30, hint=(0, 1, 0), a0=0.0, a1=360.0, col=None):
    """Turns a profile [(radius, distance along the axis)] round an axis (outside on the left going up)."""
    pr = np.asarray(prof, float); B = basis(axis, hint); full = abs(a1 - a0) >= 359.9
    m = n if full else n + 1
    a = np.radians(a0 + (a1 - a0) * np.arange(m) / n)
    ring = np.outer(np.cos(a), B[:, 0]) + np.outer(np.sin(a), B[:, 1])
    P = (np.asarray(o, float) + pr[:, None, 1:] * B[:, 2] + pr[:, None, :1] * ring[None]).reshape(-1, 3)
    T = ring_tris(len(pr), m, full)
    C = None if col is None else np.repeat(np.asarray(col, float), m, 0)
    return part.add(P, T, lk, crease, C)


def cyl(part, a, b, r, lk, n=16, r2=None, bevel=0.0, caps=True, crease=30):
    a, b = np.asarray(a, float), np.asarray(b, float); L = np.linalg.norm(b - a); r2 = r if r2 is None else r2
    v = min(bevel, 0.4 * min(r, r2), 0.4 * L)
    pr = ([(0, 0)] if caps else []) + ([(r - v, 0), (r, v), (r2, L - v), (r2 - v, L)] if v > 0 else [(r, 0), (r2, L)]) + ([(0, L)] if caps else [])
    return lathe(part, pr, a, b - a, lk, n, crease)


def frames(pts, closed=False):
    p = np.asarray(pts, float); n = len(p)
    if closed:
        t = unit(np.roll(p, -1, 0) - np.roll(p, 1, 0))
    else:
        t = unit(np.gradient(p, axis=0))
    u = np.zeros_like(p); h = np.array([0, 1.0, 0])
    if abs(t[0] @ h) > 0.9:
        h = np.array([1.0, 0, 0])
    u[0] = unit(np.cross(h, t[0]))
    for i in range(1, n):
        x = u[i - 1] - t[i] * (u[i - 1] @ t[i]); u[i] = unit(x)
    if closed:  # spread the leftover twist
        x = u[-1] - t[0] * (u[-1] @ t[0]); x = unit(x)
        a = np.arctan2(np.cross(u[0], x) @ t[0], u[0] @ x)
        for i in range(n):
            u[i] = rot(t[i], -np.degrees(a) * i / n) @ u[i]
    return t, u, np.cross(t, u)


def tube(part, pts, r, lk, n=10, closed=False, caps=True, crease=40, flat=1.0, col=None):
    """A pipe along points; r one radius or one per point; flat squashes it."""
    p = np.asarray(pts, float); t, u, v = frames(p, closed)
    r = np.broadcast_to(np.asarray(r, float), (len(p),))
    a = 2 * np.pi * np.arange(n) / n
    P = p[:, None] + r[:, None, None] * (np.cos(a)[None, :, None] * u[:, None] + flat * np.sin(a)[None, :, None] * v[:, None])
    m = len(p); P = P.reshape(-1, 3)
    T = ring_tris(m, n)
    if closed:
        j = np.arange(n); k = (j + 1) % n; b = (m - 1) * n
        T = np.concatenate([T, np.stack([b + j, b + k, k], 1), np.stack([b + j, k, j], 1)])
    elif caps:
        q = len(P); P = np.vstack([P, p[:1], p[-1:]]); j = np.arange(n); k = (j + 1) % n; b = (m - 1) * n
        T = np.concatenate([T, np.stack([np.full(n, q), k, j], 1), np.stack([np.full(n, q + 1), b + j, b + k], 1)])
    return part.add(P, T, lk, crease)


def loft(part, rings, lk, closed=True, cap0=False, cap1=False, crease=35, flip=False):
    """A skin over rings of equal point counts."""
    R = np.asarray(rings, float); m, n, _ = R.shape; P = R.reshape(-1, 3); T = ring_tris(m, n, closed)
    ex = []
    for on, i in ((cap0, 0), (cap1, m - 1)):
        if on:
            c = len(P); P = np.vstack([P, R[i].mean(0)]); j = np.arange(n) + i * n; k = np.roll(j, -1)
            ex.append(np.stack([np.full(n, c), k, j], 1) if i == 0 else np.stack([np.full(n, c), j, k], 1))
    T = np.concatenate([T] + ex)
    return part.add(P, T[:, ::-1] if flip else T, lk, crease)


def ball(part, c, r, lk, nu=20, nv=12, e=1.0, B=None, lo=-90, hi=90):
    """An ellipsoid, or a rounded block when e < 1."""
    r = np.broadcast_to(np.asarray(r, float), (3,)); B = np.eye(3) if B is None else B
    a = 2 * np.pi * np.arange(nu) / nu; b = np.radians(np.linspace(lo, hi, nv + 1))
    pw = lambda x: np.sign(x) * np.abs(x) ** e
    X = pw(np.cos(b))[:, None] * pw(np.cos(a)); Y = np.repeat(pw(np.sin(b))[:, None], nu, 1); Z = -pw(np.cos(b))[:, None] * pw(np.sin(a))
    P = np.stack([X * r[0], Y * r[1], Z * r[2]], -1).reshape(-1, 3) @ B.T + np.asarray(c, float)
    return part.add(P, ring_tris(nv + 1, nu), lk, 50)


def torus(part, c, axis, R, r, lk, n=32, m=10):
    B = basis(axis); a = 2 * np.pi * np.arange(n) / n
    return tube(part, np.asarray(c, float) + R * (np.outer(np.cos(a), B[:, 0]) + np.outer(np.sin(a), B[:, 1])), r, lk, m, closed=True)


def bolt(part, c, axis, r, lk, h=None, socket=True):
    """A cap-head bolt with a hex socket."""
    h = r * 0.9 if h is None else h
    dark = look(PLAIN, (0.02, 0.02, 0.022))
    lathe(part, [(r, 0), (r, h * 0.8), (r * 0.85, h), (0, h)], c, axis, lk, 10)
    if socket:
        lathe(part, [(r * 0.5, 0), (r * 0.5, 0.0004), (0, 0.0004)], np.asarray(c) + unit(axis) * h, axis, dark, 6)
    return part


_font = {}


def text(part, s, size, o, right, up, lk, depth=0.0006, align="CENTER", bold=0.0):
    """Raised lettering, from Blender's own font."""
    import bpy
    cu = bpy.data.curves.new("t", "FONT"); cu.body = s; cu.size = size; cu.align_x = align; cu.align_y = "CENTER"
    cu.resolution_u = 2; cu.extrude = 0; cu.offset = bold * size   # bold: every stroke thickened by this share of the letter size
    ob = bpy.data.objects.new("t", cu); bpy.context.scene.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    me.calc_loop_triangles()
    P = np.zeros(len(me.vertices) * 3); me.vertices.foreach_get("co", P); P = P.reshape(-1, 3)
    T = np.zeros(len(me.loop_triangles) * 3, int); me.loop_triangles.foreach_get("vertices", T); T = T.reshape(-1, 3)
    bpy.data.objects.remove(ob); bpy.data.meshes.remove(me); bpy.data.curves.remove(cu)
    if len(T) == 0:
        return part
    right, up = unit(right), unit(up); n = np.cross(right, up)
    Q = np.asarray(o, float) + P[:, :1] * right + P[:, 1:2] * up + depth * n
    f = face_normals(Q, T) @ n
    T[f < 0] = T[f < 0][:, ::-1]
    return part.raw(Q, np.tile(n, (len(Q), 1)), T, lk)


# --- cuttable skins ---

class Surf:
    def __init__(self, P, N, T):
        self.P, self.N, self.T = np.asarray(P, float), unit(N), np.asarray(T, int)

    @staticmethod
    def grid(P, flip=False):
        """From a (rows, cols, 3) grid of points."""
        m, n, _ = P.shape
        du = np.gradient(P, axis=1); dv = np.gradient(P, axis=0)
        N = unit(np.cross(du, dv).reshape(-1, 3)); T = ring_tris(m, n, False)
        q = P.reshape(-1, 3)
        T = T[np.linalg.norm(face_normals(q, T), axis=1) > 1e-12]
        return Surf(q, -N if flip else N, T[:, ::-1] if flip else T)

    def cut(self, f):
        """Keeps the side where f(P) > 0."""
        d = f(self.P); s = d > 0; T = self.T; k = s[T].sum(1)
        keep = T[k == 3]; P, N = [self.P], [self.N]; nP = len(self.P)
        out = [keep]
        mix = T[(k == 1) | (k == 2)]
        if len(mix):
            odd = np.where(s[mix].sum(1) == 1, np.argmax(s[mix], 1), np.argmin(s[mix], 1))
            r = np.arange(len(mix)); a, b, c = mix[r, odd], mix[r, (odd + 1) % 3], mix[r, (odd + 2) % 3]
            e = np.sort(np.concatenate([np.c_[a, b], np.c_[a, c]]), 1)
            ue, inv = np.unique(e, axis=0, return_inverse=True); inv = inv.ravel()
            i, j = ue[:, 0], ue[:, 1]; lo, hi = np.zeros(len(ue)), np.ones(len(ue)); di, dj = d[i].copy(), d[j].copy()
            t = di / (di - dj)
            for _ in range(5):  # home in on the true crossing
                q = self.P[i] * (1 - t)[:, None] + self.P[j] * t[:, None]; v = f(q)
                same = (v > 0) == (di > 0)
                lo = np.where(same, t, lo); hi = np.where(same, hi, t); di = np.where(same, v, di); dj = np.where(same, dj, v)
                t = lo + (hi - lo) * np.clip(di / np.where(di == dj, 1, di - dj), 0.02, 0.98)
            P.append(self.P[i] * (1 - t)[:, None] + self.P[j] * t[:, None])
            N.append(unit(self.N[i] * (1 - t)[:, None] + self.N[j] * t[:, None]))
            ab = nP + inv[:len(mix)]; ac = nP + inv[len(mix):]
            one = s[a]
            out.append(np.stack([a, ab, ac], 1)[one]); two = ~one
            out += [np.stack([ab, b, c], 1)[two], np.stack([ab, c, ac], 1)[two]]
        P, N, T = np.concatenate(P), np.concatenate(N), np.concatenate(out)
        used = np.unique(T); m = np.full(len(P), -1); m[used] = np.arange(len(used))
        T = m[T]; s = Surf(P[used], N[used], T)
        return s.weld()

    def weld(self, tol=2e-5):
        if len(self.T) == 0:
            return self
        _, idx, inv = np.unique(np.round(self.P / tol).astype(np.int64), axis=0, return_index=True, return_inverse=True)
        T = inv.ravel()[self.T]
        T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
        return Surf(self.P[idx], self.N[idx], T)

    def border(self):
        """Directed border edges (material on the left)."""
        T = self.T; e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])
        n = len(self.P); k = e[:, 0] * n + e[:, 1]; r = e[:, 1] * n + e[:, 0]
        return e[~np.isin(k, r)]

    def hem(self, part, lk, depth=0.012, r=0.0018, lk_in=None, where=None, steps=3):
        """Rolls every open edge over and inward, like a folded panel edge."""
        e = self.border()
        if where is not None and len(e):
            m = where(self.P); e = e[m[e[:, 0]] & m[e[:, 1]]]
        if len(e) == 0:
            return part
        d = unit(self.P[e[:, 1]] - self.P[e[:, 0]]); nm = unit(self.N[e[:, 0]] + self.N[e[:, 1]])
        o = np.cross(d, nm)  # out of the material, in the skin
        O = np.zeros_like(self.P)
        for k in (0, 1):
            np.add.at(O, e[:, k], o)
        ids = np.unique(e); m = np.full(len(self.P), -1); m[ids] = np.arange(len(ids)); E = m[e]
        p, n, w = self.P[ids], self.N[ids], unit(O[ids])
        rows, nrm = [], []
        for a in np.linspace(0, np.pi / 2, steps):
            rows.append(p + w * r * np.sin(a) - n * r * (1 - np.cos(a))); nrm.append(n * np.cos(a) + w * np.sin(a))
        k = len(p)

        def strip(i, j, A):
            return np.concatenate([np.stack([E[:, 0] + i * k, E[:, 1] + j * k, E[:, 1] + i * k], 1)[:, [0, 1, 2]],
                                   np.stack([E[:, 0] + i * k, E[:, 0] + j * k, E[:, 1] + j * k], 1)])
        T = np.concatenate([strip(i, i + 1, 0) for i in range(steps - 1)])
        part.raw(np.concatenate(rows), np.concatenate(nrm), T, lk)
        a = rows[-1]; b = a - n * depth
        part.raw(np.concatenate([a, b]), np.concatenate([w, w]), strip(0, 1, 0), lk_in or lk)
        return part

    def put(self, part, lk, col=None):
        return part.raw(self.P, self.N, self.T, lk, col)

    def offset(self, d):
        return Surf(self.P + self.N * d, self.N, self.T)

    def back(self, part, lk, d=0.0):
        return part.raw(self.P + self.N * d, -self.N, self.T[:, ::-1], lk)
