"""Pressed-steel bodies for the Tokyo vehicles.

A body is a `Tub`: the plan outline of one half of the vehicle (from the middle of the
nose, round the +X side, to the middle of the tail) at several heights, joined into one
smooth surface that turns over a shoulder at the top. Every point on it has two metric
coordinates, u (along the outline) and v (height, then round the shoulder), so window
openings, wheel arches and door gaps are drawn as flat outlines and `skin` cuts them.
`Cap` is a bonnet, boot lid or roof: a smooth sheet stretched inside a tub's top edge.

Game frame: +Z the nose, +X the vehicle's left, +Y up, metres.
"""
import math

import numpy as np
from mathutils import Vector
from mathutils.geometry import delaunay_2d_cdt

from tv_geo import ISLE, Part, fillet, outward
from tv_geo import box as round_box


# --- Curves -------------------------------------------------------------------------

def pchip(x, y, q):
    """Smooth interpolation that never overshoots. y may have extra axes."""
    x, y, q = np.asarray(x, float), np.asarray(y, float), np.asarray(q, float)
    if len(x) == 1:
        return np.repeat(y[:1], q.size, axis=0).reshape(q.shape + y.shape[1:])
    h = np.diff(x)
    hs = h.reshape((-1,) + (1,) * (y.ndim - 1))
    d = np.diff(y, axis=0) / hs
    m = np.zeros_like(y)
    m[0], m[-1] = d[0], d[-1]
    if len(x) > 2:
        w1, w2 = 2 * hs[1:] + hs[:-1], hs[1:] + 2 * hs[:-1]
        ok = d[:-1] * d[1:] > 0
        a, b = np.where(ok, d[:-1], 1.0), np.where(ok, d[1:], 1.0)
        m[1:-1] = np.where(ok, (w1 + w2) / (w1 / a + w2 / b), 0.0)
    f = q.ravel()
    i = np.clip(np.searchsorted(x, f) - 1, 0, len(x) - 2)
    t = np.clip((f - x[i]) / h[i], 0.0, 1.0)
    sh = (-1,) + (1,) * (y.ndim - 1)
    t, H = t.reshape(sh), h[i].reshape(sh)
    r = ((1 + 2 * t) * (1 - t) ** 2 * y[i] + t * (1 - t) ** 2 * H * m[i] + t * t * (3 - 2 * t) * y[i + 1] + t * t * (t - 1) * H * m[i + 1])
    return r.reshape(q.shape + y.shape[1:])


def curve(*pts):
    """A smooth function through (x, y) points."""
    p = sorted(pts)
    x, y = [a[0] for a in p], [a[1] for a in p]
    return lambda q: pchip(x, y, q)


def step(x, a, b):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bump(x, c, w):
    """A soft ridge of half-width w round c."""
    return np.exp(-((np.asarray(x, float) - c) / w) ** 2)


SEG = (14, 12, 70, 12, 14)  # samples: nose, corner, side, corner, tail


def outline(zf, zr, wf, wm, wr, rf=0.15, rr=0.15, bow_f=0.05, bow_r=0.05, zm=None, k=0.55):
    """Half a plan view: nose at (0, zf), tail at (0, zr), half-widths at the front, middle and rear."""
    zm = (zf + zr) / 2 if zm is None else zm
    zs, ze = zf - bow_f - rf, zr + bow_r + rr
    side = lambda z: pchip([ze, zm, zs], [wr, wm, wf], np.asarray(z, float))
    out = []

    def end(z0, sgn, w, r, bow, zside, wside):
        xc = w - r
        n = SEG[0]
        x = np.linspace(0, xc, n + 1)
        a = np.column_stack([x, z0 - sgn * bow * (x / w) ** 2])
        sl = -sgn * bow * 2 * xc / w ** 2
        p0, p3 = a[-1], np.array([wside, zside])
        p1 = p0 + np.array([1.0, sl]) * k * (p3[0] - p0[0])
        p2 = p3 + np.array([0.0, sgn]) * k * abs(p0[1] - p3[1])
        t = np.linspace(0, 1, SEG[1] + 1)[1:, None]
        c = (1 - t) ** 3 * p0 + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t * t * p2 + t ** 3 * p3
        return np.vstack([a, c])
    f = end(zf, 1, wf, rf, bow_f, zs, float(side(zs)))
    b = end(zr, -1, wr, rr, bow_r, ze, float(side(ze)))[::-1]
    z = np.linspace(zs, ze, SEG[2] + 1)[1:-1]
    out = np.vstack([f, np.column_stack([side(z), z]), b])
    return out


class Tub:
    """levels: [(y, outline)]. top: height of the finished top edge, a number or a function of z.
    r: shoulder radius; turn: how far the shoulder turns over (degrees, 90 = flat).
    relief(x, y, z): pushes the surface out along the plan normal (creases, swages)."""

    def __init__(self, levels, top, r=0.05, turn=80, relief=None, ref=None):
        levels = sorted(levels, key=lambda q: q[0])
        self.y = np.array([q[0] for q in levels], float)
        self.o = np.array([q[1] for q in levels], float)
        self.yy = np.linspace(self.y[0], self.y[-1], 120)
        self.tab = pchip(self.y, self.o, self.yy)
        mid = pchip(self.y, self.o, np.array([ref if ref is not None else self.y.mean()]))[0]
        self.u = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(mid, axis=0), axis=1))])
        s = np.cumsum((0,) + SEG)
        self.knots = [float(self.u[i]) for i in s]  # nose, corner start, side start, side end, corner end, tail
        self.L = float(self.u[-1])
        self.relief = relief
        self.r, self.turn = r, math.radians(turn)
        z = mid[:, 1]
        t = top(z) if callable(top) else np.full(len(z), float(top))
        rr = r(z) if callable(r) else np.full(len(z), float(r))
        self._r = rr
        self._top = t
        # How far the wall already leans in where the shoulder starts.
        y0 = t - rr
        a, b = self._plan(self.u, y0 - 0.02), self._plan(self.u, y0)
        n = self._pn(self.u, y0)
        inw = -((b - a) * n).sum(axis=1)
        self._lean = np.clip(np.arctan2(inw, 0.02), 0.0, self.turn - 0.1)
        self._yf = t - rr * (math.sin(self.turn) - np.sin(self._lean))
        self._vt = self._yf + rr * (self.turn - self._lean)

    def _plan(self, u, y):
        u, y = np.broadcast_arrays(np.asarray(u, float), np.asarray(y, float))
        i = np.clip(np.searchsorted(self.u, u) - 1, 0, len(self.u) - 2)
        t = (u - self.u[i]) / (self.u[i + 1] - self.u[i])
        q = np.clip((y - self.yy[0]) / (self.yy[-1] - self.yy[0]), 0, 1) * (len(self.yy) - 1)
        j = np.clip(q.astype(int), 0, len(self.yy) - 2)
        s = (q - j)[..., None]
        t = t[..., None]
        T = self.tab
        return (T[j, i] * (1 - t) + T[j, i + 1] * t) * (1 - s) + (T[j + 1, i] * (1 - t) + T[j + 1, i + 1] * t) * s

    def _pn(self, u, y):
        e = 0.006
        d = self._plan(np.minimum(np.asarray(u) + e, self.L), y) - self._plan(np.maximum(np.asarray(u) - e, 0), y)
        n = np.stack([-d[..., 1], d[..., 0]], axis=-1)
        return n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-12)

    def vtop(self, u):
        return np.interp(u, self.u, self._vt)

    def vfil(self, u):
        return np.interp(u, self.u, self._yf)

    def fn(self, u, v):
        u, v = np.broadcast_arrays(np.asarray(u, float), np.asarray(v, float))
        yf, r, lean = (np.interp(u, self.u, q) for q in (self._yf, self._r, self._lean))
        y = np.minimum(v, yf)
        p, n = self._plan(u, y), self._pn(u, y)
        n = np.where((u < 1e-6)[..., None], [0.0, 1.0], np.where((u > self.L - 1e-6)[..., None], [0.0, -1.0], n))
        a = np.clip((v - yf) / np.maximum(r, 1e-6) + lean, lean, self.turn)
        inn = np.where(v > yf, r * (np.cos(lean) - np.cos(a)), 0.0)
        up = np.where(v > yf, r * (np.sin(a) - np.sin(lean)), 0.0)
        off = -inn
        if self.relief:
            off = off + self.relief(p[..., 0], y + up, p[..., 1])
        p = p + n * off[..., None]
        return np.stack([p[..., 0], y + up, p[..., 1]], axis=-1)

    # Finding the surface under a point of the side, front or rear view.
    def uz(self, z, y):
        us = np.linspace(0, self.L, 700)
        return float(np.interp(-z, -self._plan(us, np.full(700, float(y)))[:, 1], us))

    def ux(self, x, y, rear=False):
        us = np.linspace(self.knots[3], self.L, 400)[::-1] if rear else np.linspace(0, self.knots[2], 400)
        return float(np.interp(x, self._plan(us, np.full(400, float(y)))[:, 0], us))

    def side(self, pts):
        """Side-view (z, y) points to (u, v)."""
        return [(self.uz(z, y), y) for z, y in pts]

    def front(self, pts, rear=False):
        return [(self.ux(x, y, rear), y) for x, y in pts]

    def spot(self, u, v, lift=0.0):
        """A 4x4 frame on the surface: +Y out of it, +Z up along it."""
        p, n = self.fn(np.array([u]), np.array([v]))[0], normals(self.fn, np.array([u]), np.array([v]))[0]
        up = np.array([0, 1.0, 0]) - n * n[1]
        up /= np.linalg.norm(up)
        m = np.eye(4)
        m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = np.cross(n, up), n, up, p + n * lift
        return m

    def columns(self, du=0.10, bend=9.0):
        """Good places for vertex columns: close together where the outline bends."""
        us = np.linspace(0, self.L, 1200)
        best = np.zeros(1199)
        for y in np.linspace(self.yy[0], self.yy[-1], 5):
            d = np.diff(self._plan(us, np.full(1200, y)), axis=0)
            a = np.unwrap(np.arctan2(d[:, 1], d[:, 0]))
            best = np.maximum(best, np.abs(np.gradient(a)))
        w = np.maximum(best / math.radians(bend), (us[1] - us[0]) / du)
        c = np.concatenate([[0], np.cumsum(w)])
        n = max(2, int(round(c[-1])))
        return np.interp(np.linspace(0, c[-1], n + 1), c, us)

    def shell_loop(self, bottom, us, u0=None, u1=None, vmax=None):
        """The outline of the whole skin between two columns, from `bottom` (height, or function of z) to the top."""
        u0, u1 = 0.0 if u0 is None else u0, self.L if u1 is None else u1
        uu = np.array([u0] + [u for u in us if u0 + 0.004 < u < u1 - 0.004] + [u1])
        zz = self._plan(uu, np.full(len(uu), self.y[0]))[:, 1]
        vb = bottom(zz) if callable(bottom) else np.full(len(uu), float(bottom))
        vt = self.vtop(uu) if vmax is None else np.minimum(self.vtop(uu), vmax)
        return [(a, b) for a, b in zip(uu, vb)] + [(a, b) for a, b in zip(uu[::-1], vt[::-1])]

    def lattice(self, us, vs, nr=4):
        """Interior points: heights `vs` on the wall and nr rows round the shoulder."""
        out = []
        for u in us:
            f, t = float(self.vfil(u)), float(self.vtop(u))
            out += [(u, v) for v in vs if v < f - 0.012]
            out += [(u, f + (t - f) * i / nr) for i in range(nr)]
        return out


# --- Cutting skins ---------------------------------------------------------------------

def inside(p, poly):
    p, q = np.asarray(p, float), np.asarray(poly, float)
    r = np.roll(q, -1, axis=0)
    x, y = p[:, 0:1], p[:, 1:2]
    c = ((q[:, 1] > y) != (r[:, 1] > y))
    with np.errstate(divide="ignore", invalid="ignore"):
        xx = (r[:, 0] - q[:, 0]) * (y - q[:, 1]) / (r[:, 1] - q[:, 1]) + q[:, 0]
    return ((c & (x < xx)).sum(axis=1) % 2) == 1


def seg_dist(p, a, b):
    p, a, b = np.asarray(p, float)[:, None], np.asarray(a, float)[None], np.asarray(b, float)[None]
    d = b - a
    t = np.clip(((p - a) * d).sum(-1) / np.maximum((d * d).sum(-1), 1e-18), 0, 1)
    return np.linalg.norm(p - a - d * t[..., None], axis=-1).min(axis=1)


def thin(pts, stepmax, closed):
    out = []
    m = len(pts)
    for i in range(m if closed else m - 1):
        a, b = np.array(pts[i], float), np.array(pts[(i + 1) % m], float)
        d = np.linalg.norm(b - a)
        if d < 1e-7:
            continue
        k = max(1, int(math.ceil(d / stepmax)))
        out += [tuple(a + (b - a) * j / k) for j in range(k)]
    if not closed:
        out.append(tuple(pts[-1]))
    return out


def shifted(pl, d, closed):
    p = np.array(pl, float)
    n = len(p)
    out = []
    for i in range(n):
        a = p[i] - p[i - 1] if (i > 0 or closed) else p[1] - p[0]
        b = p[(i + 1) % n] - p[i] if (i < n - 1 or closed) else p[-1] - p[-2]
        a, b = a / max(np.linalg.norm(a), 1e-12), b / max(np.linalg.norm(b), 1e-12)
        na, nb = np.array([-a[1], a[0]]), np.array([-b[1], b[0]])
        m = na + nb
        out.append(tuple(p[i] + m * d * 2 / max(float(m @ m), 1.0)))
    return out


def normals(fn, u, v, e=0.003):
    pu = fn(u + e, v) - fn(u - e, v)
    pv = fn(u, v + e) - fn(u, v - e)
    n = np.cross(pu, pv)
    return n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-12)


def skin(fn, loop, mat, holes=(), grooves=(), pts=(), lines=(), w=0.007, depth=0.010, clear=0.02, off=0.0, flip=False, dens=1.0,
         seg=0.07, uv=None):
    """Triangulates the flat outline `loop` (minus `holes`), presses `grooves` (polylines) into it
    and lifts it onto the surface fn(u, v). off: moves the sheet along its normal."""
    V, E, walls = [], [], []

    def add(poly, closed, step=seg):
        poly = thin(poly, step, closed)
        b = len(V)
        V.extend(poly)
        m = len(poly)
        for i in range(m if closed else m - 1):
            E.append((b + i, b + (i + 1) % m))
            walls.append((poly[i], poly[(i + 1) % m]))
        return poly
    L = add(loop, True)
    H = [add(h, True) for h in holes]
    mids = []
    for g in grooves:
        cl = math.dist(g[0], g[-1]) < 1e-6
        g = list(g[:-1]) if cl else list(g)
        g = thin(g, seg, cl)
        for d in (-w / 2, 0.0, w / 2):
            q = add(shifted(g, d, cl) if d else g, cl, 9.0)
            if d == 0:
                mids += [(q[i], q[(i + 1) % len(q)]) for i in range(len(q) if cl else len(q) - 1)]
    for g in lines:
        add(g, False)
    P = np.array(list(pts), float).reshape(-1, 2)
    if len(P):
        ok = inside(P, L)
        for h in H:
            ok &= ~inside(P, h)
        P = P[ok]
        if len(P):
            P = P[seg_dist(P, [a for a, _ in walls], [b for _, b in walls]) > clear]
    allv = [Vector(q) for q in V] + [Vector(q) for q in P]
    cv, _, cf = delaunay_2d_cdt(allv, E, [], 0, 1e-5)[:3]
    q = np.array([tuple(a) for a in cv], float)
    f = np.array([tuple(t) for t in cf], int)
    c = q[f].mean(axis=1)
    ok = inside(c, L)
    for h in H:
        ok &= ~inside(c, h)
    f = f[ok]
    ar = (q[f[:, 1], 0] - q[f[:, 0], 0]) * (q[f[:, 2], 1] - q[f[:, 0], 1]) - (q[f[:, 2], 0] - q[f[:, 0], 0]) * (q[f[:, 1], 1] - q[f[:, 0], 1])
    f = f[np.abs(ar) > 1e-9]
    ar = ar[np.abs(ar) > 1e-9]
    f[ar < 0] = f[ar < 0][:, ::-1]
    p = fn(q[:, 0], q[:, 1])
    lift = np.full(len(q), float(off))
    if mids:
        d = seg_dist(q, [a for a, _ in mids], [b for _, b in mids])
        lift -= depth * np.clip(1 - d / (w / 2 * 0.98), 0, 1)
    if np.abs(lift).max() > 0:
        nn = normals(fn, q[:, 0], q[:, 1])
        nn[nn[:, 1] < -0.5] *= -1  # a shoulder turned over a tight corner folds slightly: its normals must not
        p = p + nn * lift[:, None]
    if flip:
        f = f[:, ::-1]
    used = np.unique(f)
    remap = np.full(len(q), -1)
    remap[used] = np.arange(len(used))
    t = uv(q) if uv else q
    return Part(p[used], remap[f].tolist(), [[tuple(t[k]) for k in tri] for tri in f], mat, dens)


def ring3(fn, loop, off=0.0, seg=0.05, closed=True):
    """A flat outline lifted onto a surface: (points, normals)."""
    q = np.array(thin(loop, seg, closed), float)
    n = normals(fn, q[:, 0], q[:, 1])
    return fn(q[:, 0], q[:, 1]) + n * off, n


def reveal(fn, loop, d0, d1, mat, seg=0.05, dens=1.0):
    """The cut edge of an opening, from depth d0 to d1 below the surface, seen from inside the hole.
    The outline runs counter-clockwise in (u, v)."""
    from tv_geo import area2
    if area2(loop) < 0:
        loop = loop[::-1]
    p, n = ring3(fn, loop, 0.0, seg)
    a, b = p - n * d0, p - n * d1
    return strip(a, b, mat, True, dens)


def strip(a, b, mat, closed=False, dens=1.0, flip=False):
    """Faces between two rows of points, facing (along the row) x (from a to b)."""
    m = len(a)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(np.vstack([a, a[:1]]), axis=0), axis=1))])
    f, uv = [], []
    for i in range(m if closed else m - 1):
        j = (i + 1) % m
        h0, h1 = np.linalg.norm(b[i] - a[i]), np.linalg.norm(b[j] - a[j])
        q, w = (i, j, m + j, m + i), ((s[i], 0), (s[i + 1], 0), (s[i + 1], h1), (s[i], h0))
        f.append(q[::-1] if flip else q)
        uv.append(w[::-1] if flip else w)
    return Part(np.vstack([a, b]), f, uv, mat, dens)


def rail(p, n, prof, mat, closed=False, dens=0.8):
    """Runs a closed profile of (sideways, outward) points along points p with surface normals n."""
    p, n = np.asarray(p, float), np.asarray(n, float)
    m, k = len(p), len(prof)
    v = []
    for i in range(m):
        a = p[(i + 1) % m] if (closed or i < m - 1) else p[i]
        b = p[i - 1] if (closed or i > 0) else p[i]
        t = (a - b) / max(np.linalg.norm(a - b), 1e-12)
        s = np.cross(t, n[i])
        s /= max(np.linalg.norm(s), 1e-12)
        v += [p[i] + s * x + n[i] * y for x, y in prof]
    per = np.concatenate([[0], np.cumsum([math.dist(prof[j], prof[(j + 1) % k]) for j in range(k)])])
    run = np.concatenate([[0], np.cumsum([np.linalg.norm(p[(i + 1) % m] - p[i]) for i in range(m)])])
    f, uv = [], []
    walls = k - 1 if isinstance(prof, Open) else k
    for i in range(m if closed else m - 1):
        i2 = (i + 1) % m
        for j in range(walls):
            j2 = (j + 1) % k
            f.append((i * k + j, i2 * k + j, i2 * k + j2, i * k + j2))
            uv.append(((run[i], per[j]), (run[i + 1], per[j]), (run[i + 1], per[j + 1]), (run[i], per[j + 1])))
    if not closed and walls == k:
        for e, b in ((1, 0), (2, (m - 1) * k)):
            f.append(tuple(b + j for j in (range(k) if e == 1 else range(k - 1, -1, -1))))
            uv.append([(ISLE * e + prof[j][0], prof[j][1]) for j in (range(k) if e == 1 else range(k - 1, -1, -1))])
    # Which way the walls face follows from the profile's own winding.
    from tv_geo import area2
    v = np.array(v)
    s = 0.0
    back = (n[0] + n[1 % m]) * 0.02  # an open strip shows its outer side
    for q in f[:walls]:
        nn = np.cross(v[q[1]] - v[q[0]], v[q[2]] - v[q[0]])
        s += float(nn @ (v[list(q)].mean(axis=0) - (v[:k].mean(axis=0) + v[k:2 * k].mean(axis=0)) / 2 + (back if walls < k else 0)))
    if s < 0:
        f, uv = [q[::-1] for q in f], [tuple(q)[::-1] for q in uv]
    return Part(v, f, uv, mat, dens)


class Open(list):
    """A profile whose back never shows: no faces there."""


def half_round(w, h, n=4, sink=0.0):
    """A bright-metal moulding's section. sink: how far its sides reach back (0: it lies on the panel)."""
    n = min(n, 3 if w > 0.03 else 2)
    p = [(w / 2 * math.cos(math.pi * i / n), h * math.sin(math.pi * i / n)) for i in range(n + 1)]
    return Open([(w / 2, -sink)] + p + [(-w / 2, -sink)] if sink else p)


def box(sx, sy, sz, mat, r=0.003, seg=2, cut=0.3, dens=1.0, at=(0, 0, 0)):
    """A block: sharp if r is tiny, chamfered (seg 1), or truly rounded (seg 2 and up)."""
    if seg > 1:
        return round_box(sx, sy, sz, mat, r, seg, cut, dens, at)
    h = np.array([sx, sy, sz]) / 2.0
    c = 0.0 if r < 0.0065 else min(r * 0.8, h.min() * 0.7)
    v, f, uv, n = [], [], [], 0
    look = {}

    def vert(p):
        k = tuple(np.round(p, 6))
        if k not in look:
            look[k] = len(v)
            v.append(np.array(p, float))
        return look[k]

    def face(ps, a, b):
        ps = [np.array(p, float) for p in ps]
        nn = np.cross(ps[1] - ps[0], ps[2] - ps[0])
        if float(nn @ (sum(ps) / len(ps))) < 0:
            ps = ps[::-1]
        f.append([vert(p) for p in ps])
        uv.append([(n * ISLE + p[a], p[b]) for p in ps])
    for ax in range(3):
        a, b = (ax + 1) % 3, (ax + 2) % 3
        for s in (1, -1):
            q = []
            for sa, sb in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
                p = np.zeros(3)
                p[ax], p[a], p[b] = s * h[ax], sa * (h[a] - c), sb * (h[b] - c)
                q.append(p)
            n += 1
            face(q, a, b)
    if c:
        for ax in range(3):  # edges along ax
            a, b = (ax + 1) % 3, (ax + 2) % 3
            for sa in (1, -1):
                for sb in (1, -1):
                    q = []
                    for s, first in ((1, True), (1, False), (-1, False), (-1, True)):
                        p = np.zeros(3)
                        p[ax] = s * (h[ax] - c)
                        p[a], p[b] = (sa * h[a], sb * (h[b] - c)) if first else (sa * (h[a] - c), sb * h[b])
                        q.append(p)
                    n += 1
                    face(q, ax, a)
        for sx_ in (1, -1):
            for sy_ in (1, -1):
                for sz_ in (1, -1):
                    s = np.array([sx_, sy_, sz_])
                    q = [s * (h - c) + s * c * np.eye(3)[i] for i in range(3)]
                    n += 1
                    face(q, 0, 1)
    return Part(np.array(v) + np.array(at, float), f, uv, mat, dens)


# --- Sheets stretched inside an edge ------------------------------------------------------

class Cap:
    """A smooth sheet through an edge (and extra height marks): bonnet, boot, roof."""

    def __init__(self, tub, us, extra=(), ring=0.05, drop=None):
        e = tub.fn(us, tub.vtop(us))
        self.edge = e
        k = math.tan(math.pi / 2 - tub.turn)
        pts = [tuple(q) for q in e]
        if ring:
            d = tub._pn(us, tub.vfil(us))
            for q, n in list(zip(e, d))[::2]:
                x = q[0] - n[0] * ring
                if x > 0:
                    pts.append((x, q[1] + ring * k * 0.85, q[2] - n[1] * ring))
        pts += [tuple(q) for q in extra]
        both = pts + [(-x, y, z) for x, y, z in pts if x > 1e-6]
        a = np.array(both)
        c, y = a[:, [0, 2]], a[:, 1]
        n = len(c)
        K = self._k(c, c)
        A = np.zeros((n + 3, n + 3))
        A[:n, :n] = K
        A[:n, n:] = np.column_stack([np.ones(n), c])
        A[n:, :n] = A[:n, n:].T
        sol = np.linalg.lstsq(A, np.concatenate([y, np.zeros(3)]), rcond=None)[0]
        self.c, self.w, self.p = c, sol[:n], sol[n:]
        self.relief = None

    @staticmethod
    def _k(a, b):
        r2 = ((a[:, None] - b[None]) ** 2).sum(-1)
        return 0.5 * r2 * np.log(np.maximum(r2, 1e-18))

    def y(self, x, z):
        q = np.column_stack([np.ravel(x), np.ravel(z)])
        h = self._k(q, self.c) @ self.w + self.p[0] + q @ self.p[1:]
        h = h.reshape(np.shape(x))
        return h if self.relief is None else h + self.relief(np.asarray(x), np.asarray(z))

    def fn(self, a, b):
        """Flat coordinates (x, -z), so the sheet faces up."""
        a, b = np.broadcast_arrays(np.asarray(a, float), np.asarray(b, float))
        return np.stack([a, self.y(a, -b), -b], axis=-1)

    def loop(self, z0=None, z1=None):
        """The half sheet's outline, optionally only between two z."""
        e = [(q[0], -q[2]) for q in self.edge]
        if z0 is not None:
            e = [q for q in e if -q[1] <= z0 + 1e-6]
        if z1 is not None:
            e = [q for q in e if -q[1] >= z1 - 1e-6]
        return e


def grid_pts(x0, x1, y0, y1, dx, dy):
    nx, ny = max(1, round((x1 - x0) / dx)), max(1, round((y1 - y0) / dy))
    return [(x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny) for i in range(nx + 1) for j in range(ny + 1)]


def rounded(pts, r, n=4):
    return fillet(pts, r, n, closed=True)


def solid(v, f, mat, dens=1.0):
    """Plain faces with flat-projected texture coordinates."""
    v = np.asarray(v, float)
    uv = []
    for i, q in enumerate(f):
        p = v[list(q)]
        n = np.cross(p[1] - p[0], p[2] - p[0])
        ax = int(np.argmax(np.abs(n)))
        a, b = [(1, 2), (0, 2), (0, 1)][ax]
        uv.append([(i * ISLE + k[a], k[b]) for k in p])
    f, uv = outward(v, f, uv)
    return Part(v, f, uv, mat, dens)
