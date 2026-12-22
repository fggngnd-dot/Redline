"""Shapes for the Fathom Club kit.

Everything is modelled in the GAME's frame, in metres: +X starboard/right, +Y up,
+Z toward the player. It is only turned to Blender's Z-up at the last moment
(`to_blender`), and turned straight back by the glTF writer.

A prop is a list of `Part`s. Every part carries metric texture coordinates (one
unit = one metre), so a whole prop unwraps at one even texel density. Repeated
pieces (screws, frets, legs) are `dup()`s: they share their original's patch of
the texture instead of using up more of it.
"""
import math

import numpy as np
from mathutils import Vector
from mathutils.geometry import tessellate_polygon

TAU = math.tau
PI = math.pi
ISLE = 50.0  # texture islands of one part sit this far apart in u


def rad(d):
    return d * PI / 180.0


def to_blender(v):
    v = np.asarray(v, dtype=np.float64)
    return np.stack([v[:, 0], -v[:, 2], v[:, 1]], axis=1)


# --- Matrices (4x4, game frame) ---------------------------------------------------

def T(x=0, y=0, z=0):
    m = np.eye(4)
    m[:3, 3] = (x, y, z)
    return m


def R(axis, deg):
    c, s = math.cos(rad(deg)), math.sin(rad(deg))
    m = np.eye(4)
    if axis == "x":
        m[1:3, 1:3] = [[c, -s], [s, c]]
    elif axis == "y":
        m[0, 0], m[0, 2], m[2, 0], m[2, 2] = c, s, -s, c
    else:
        m[:2, :2] = [[c, -s], [s, c]]
    return m


def S(x, y=None, z=None):
    y = x if y is None else y
    z = x if z is None else z
    return np.diag([x, y, z, 1.0])


def frame(o, y, x=None):
    """Places a thing modelled along +Y so its +Y points along `y`, at `o`."""
    y = np.array(y, float) / np.linalg.norm(y)
    h = np.array(x, float) if x is not None else (np.array([1.0, 0, 0]) if abs(y[0]) < 0.9 else np.array([0, 0, 1.0]))
    x = h - y * (h @ y)
    x /= np.linalg.norm(x)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x, y, np.cross(x, y), o
    return m


# --- Parts ------------------------------------------------------------------------

_uid = [0]


class Part:
    def __init__(self, v, f, uv, mat, dens=1.0):
        self.v = np.asarray(v, dtype=np.float64)
        self.f = [tuple(q) for q in f]
        self.uv = [tuple(tuple(c) for c in q) for q in uv]
        self.mat = mat
        self.dens = dens
        _uid[0] += 1
        self.src = _uid[0]
        self.is_dup = False
        self.flip = False  # wound the other way round from its original (mirrored)

    def copy(self):
        p = Part.__new__(Part)
        p.__dict__.update(self.__dict__)
        return p

    def at(self, m):
        """This very part, placed by a matrix (keeps its texture)."""
        p = self.copy()
        p.v = self.v @ m[:3, :3].T + m[:3, 3]
        if np.linalg.det(m[:3, :3]) < 0:
            p.f = [q[::-1] for q in self.f]
            p.uv = [q[::-1] for q in self.uv]
            p.flip = not self.flip
        return p

    def move(self, x=0, y=0, z=0):
        return self.at(T(x, y, z))

    def dup(self, m):
        """Another copy that shares this part's texture."""
        p = self.at(m)
        p.is_dup = True
        return p


def flat(items):
    out = []
    for i in items if isinstance(items, (list, tuple)) else [items]:
        if isinstance(i, Part):
            out.append(i)
        elif i is not None:
            out += flat(i)
    return out


def place(items, *ms):
    m = np.eye(4)
    for q in ms:
        m = m @ q
    return [p.at(m) for p in flat(items)]


def dups(items, *ms):
    m = np.eye(4)
    for q in ms:
        m = m @ q
    return [p.dup(m) for p in flat(items)]


def spread(items, mats):
    """The first copy owns the texture, the rest share it."""
    items = flat(items)
    out = place(items, mats[0])
    for m in mats[1:]:
        out += dups(items, m)
    return out


def ring_of(items, n, start=0.0):
    return spread(items, [R("y", -(start + 360.0 * i / n)) for i in range(n)])


def mirror_x(items):
    """The items and their reflection in x = 0 (sharing texture)."""
    return flat(items) + dups(items, S(-1, 1, 1))


def volume(v, f):
    s = 0.0
    for q in f:
        for i in range(1, len(q) - 1):
            s += float(np.dot(v[q[0]], np.cross(v[q[i]], v[q[i + 1]])))
    return s


def outward(v, f, uv):
    v = np.asarray(v, float)
    if volume(v - (v.min(axis=0) + v.max(axis=0)) / 2, f) < 0:
        return [tuple(q[::-1]) for q in f], [tuple(q[::-1]) for q in uv]
    return f, uv


# --- 2D outlines ------------------------------------------------------------------

def arc(cx, cy, r, a0, a1, n=8, ry=None):
    ry = r if ry is None else ry
    return [(cx + r * math.cos(rad(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(rad(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def rrect(w, h, r, n=5, cx=0.0, cy=0.0):
    r = min(r, w / 2 - 1e-5, h / 2 - 1e-5)
    a, b = w / 2 - r, h / 2 - r
    return arc(cx + a, cy + b, r, 0, 90, n) + arc(cx - a, cy + b, r, 90, 180, n) + arc(cx - a, cy - b, r, 180, 270, n) + arc(cx + a, cy - b, r, 270, 360, n)


def circle(r, n=32, cx=0.0, cy=0.0):
    return [(cx + r * math.cos(TAU * i / n), cy + r * math.sin(TAU * i / n)) for i in range(n)]


def fillet(pts, r, n=4, closed=False):
    """Rounds the corners of a polyline (2D or 3D). `r`: one radius, or one per point."""
    m = len(pts)
    rs = r if hasattr(r, "__len__") else [r] * m
    out = []
    for i, p in enumerate(pts):
        b = np.array(p, float)
        if (not closed and i in (0, m - 1)) or rs[i] <= 0:
            out.append(tuple(b))
            continue
        a, c = np.array(pts[i - 1], float), np.array(pts[(i + 1) % m], float)
        u, w = a - b, c - b
        lu, lw = np.linalg.norm(u), np.linalg.norm(w)
        if lu < 1e-9 or lw < 1e-9:
            out.append(tuple(b))
            continue
        u, w = u / lu, w / lw
        half = math.acos(max(-1.0, min(1.0, float(u @ w)))) / 2
        if half > PI / 2 - 0.02 or half < 0.02:
            out.append(tuple(b))
            continue
        d = min(rs[i] / math.tan(half), lu * 0.49, lw * 0.49)
        rr = d * math.tan(half)
        cen = b + (u + w) / np.linalg.norm(u + w) * (rr / math.sin(half))
        p0, p1 = b + u * d - cen, b + w * d - cen
        ang = PI - 2 * half
        for k in range(n + 1):
            t = k / n
            out.append(tuple(cen + (math.sin((1 - t) * ang) * p0 + math.sin(t * ang) * p1) / math.sin(ang)))
    return out


def area2(p):
    return 0.5 * sum(p[i][0] * p[(i + 1) % len(p)][1] - p[(i + 1) % len(p)][0] * p[i][1] for i in range(len(p)))


def offset2(p, d):
    """Moves a closed counter-clockwise outline inward by d."""
    q = np.array(p, float)
    e = np.roll(q, -1, axis=0) - q
    e /= np.maximum(np.linalg.norm(e, axis=1, keepdims=True), 1e-12)
    n = np.stack([-e[:, 1], e[:, 0]], axis=1)
    m = n + np.roll(n, 1, axis=0)
    ln = np.maximum((m * m).sum(axis=1, keepdims=True), 0.25)
    return q + m * (2.0 / ln) * d


def dense(p, step, closed=True):
    """Adds points so no edge is longer than `step`."""
    out = []
    m = len(p)
    for i in range(m if closed else m - 1):
        a, b = np.array(p[i], float), np.array(p[(i + 1) % m], float)
        k = max(1, int(math.ceil(np.linalg.norm(b - a) / step - 1e-6)))
        out += [tuple(a + (b - a) * j / k) for j in range(k)]
    if not closed:
        out.append(tuple(p[-1]))
    return out


# --- Solids -----------------------------------------------------------------------

def lathe(profile, mat, segs=48, a0=0.0, a1=360.0, dens=1.0):
    """Spins (r, y) points about the Y axis. Going UP faces outward, going down
    faces inward, so one run can go up a bowl's outside and down its inside."""
    pr = [(max(0.0, p[0]), p[1]) for p in profile]
    pr = [p for i, p in enumerate(pr) if i == 0 or math.dist(p, pr[i - 1]) > 1e-9]
    full = abs(a1 - a0) > 359.9
    cols = segs if full else segs + 1
    v, idx = [], []
    for r, y in pr:
        if r < 1e-6:
            idx.append([len(v)] * (segs + 1))
            v.append((0.0, y, 0.0))
        else:
            base = len(v)
            for j in range(cols):
                t = rad(a0 + (a1 - a0) * j / segs)
                v.append((r * math.cos(t), y, r * math.sin(t)))
            idx.append([base + (j % cols) for j in range(segs + 1)])
    # Runs of like slope unwrap together: flat ones as a disc, steep ones as a strip.
    kinds, groups = [], []
    for k in range(len(pr) - 1):
        dr, dy = pr[k + 1][0] - pr[k][0], pr[k + 1][1] - pr[k][1]
        kinds.append("d" if abs(dr) > abs(dy) * 1.05 else "s")
    k = 0
    while k < len(kinds):
        e = k
        while e + 1 < len(kinds) and kinds[e + 1] == kinds[k] and (
                kinds[k] == "s" or (pr[e + 2][0] - pr[e + 1][0]) * (pr[k + 1][0] - pr[k][0]) > 0):
            e += 1
        groups.append((k, e, kinds[k]))
        k = e + 1
    f, uv = [], []
    for gi, (k0, k1, kind) in enumerate(groups):
        off = gi * ISLE
        s = [0.0]
        for k in range(k0, k1 + 1):
            s.append(s[-1] + math.dist(pr[k], pr[k + 1]))
        if pr[k0][0] < pr[k1 + 1][0]:
            rr = [pr[k0][0] + q for q in s]
        else:
            rr = [pr[k1 + 1][0] + s[-1] - q for q in s]
        rm = sum(pr[k][0] for k in range(k0, k1 + 2)) / (k1 + 2 - k0)
        if kind == "d" and rr[0] > 0 and min(rr) > 0.6 * max(rr):
            kind = "s"  # a narrow flat ring packs far better opened out into a strip
        for k in range(k0, k1 + 1):
            A, B = (rr[k - k0], rr[k + 1 - k0]) if kind == "d" else (s[k - k0], s[k + 1 - k0])
            for j in range(segs):
                t0, t1 = rad(a0 + (a1 - a0) * j / segs), rad(a0 + (a1 - a0) * (j + 1) / segs)
                q = (idx[k][j], idx[k + 1][j], idx[k + 1][j + 1], idx[k][j + 1])
                if kind == "d":
                    w = ((off + A * math.cos(t0), A * math.sin(t0)), (off + B * math.cos(t0), B * math.sin(t0)),
                         (off + B * math.cos(t1), B * math.sin(t1)), (off + A * math.cos(t1), A * math.sin(t1)))
                else:
                    w = ((off + rm * t0, A), (off + rm * t0, B), (off + rm * t1, B), (off + rm * t1, A))
                if q[0] == q[3]:
                    q, w = q[:3], w[:3]
                elif q[1] == q[2]:
                    q, w = (q[0], q[1], q[3]), (w[0], w[1], w[3])
                if len(set(q)) >= 3:
                    f.append(q)
                    uv.append(w)
    return Part(v, f, uv, mat, dens)


def box(sx, sy, sz, mat, r=0.003, seg=2, cut=0.3, dens=1.0, at=(0, 0, 0)):
    """A box with truly rounded edges and corners, centred on `at`."""
    h = np.array([sx, sy, sz]) / 2.0
    r = min(r, h.min() * 0.98)
    core = h - r

    def ticks(a):
        rim = [r * math.tan(PI / 4 * i / seg) for i in range(1, seg + 1)]
        n = max(1, int(math.ceil(2 * core[a] / cut)))
        mid = [-core[a] + 2 * core[a] * i / n for i in range(n + 1)]
        return [-core[a] - t for t in reversed(rim)] + mid + [core[a] + t for t in rim]

    tk = [ticks(0), ticks(1), ticks(2)]
    v, look, f, uv = [], {}, [], []

    def vert(p):
        c = np.clip(p, -core, core)
        d = p - c
        q = c + d / max(np.linalg.norm(d), 1e-12) * r
        key = tuple(np.round(q, 7) + 0.0)
        if key not in look:
            look[key] = len(v)
            v.append(q)
        return look[key]

    n = 0
    for ax in range(3):
        a, b = (ax + 1) % 3, (ax + 2) % 3
        for sgn in (1, -1):
            n += 1
            g = []
            for s in tk[a]:
                row = []
                for t in tk[b]:
                    p = np.zeros(3)
                    p[ax], p[a], p[b] = sgn * h[ax], s, t
                    row.append((vert(p), (n * ISLE + s, t)))
                g.append(row)
            for i in range(len(tk[a]) - 1):
                for j in range(len(tk[b]) - 1):
                    q = [g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1]]
                    if sgn < 0:
                        q = q[::-1]
                    if len({c[0] for c in q}) == 4:
                        f.append([c[0] for c in q])
                        uv.append([c[1] for c in q])
    return Part(np.array(v) + np.array(at), f, uv, mat, dens)


def extrude(outline, depth, mat, axis="z", r=0.0, seg=2, holes=(), dens=1.0, at=(0, 0, 0), cut=None, r_back=None):
    """A flat outline pushed `depth` along an axis (centred), edges rounded by r.
    axis z: outline is (x, y). axis y: (x, z). axis x: (z, y)."""
    loops = []
    for i, lp in enumerate([outline] + list(holes)):
        lp = [tuple(p) for p in lp]
        lp = [p for j, p in enumerate(lp) if math.dist(p, lp[j - 1]) > 1e-6]
        if (area2(lp) < 0) != (i > 0):
            lp = lp[::-1]
        if cut:
            lp = dense(lp, cut)
        loops.append(lp)
    rb = r if r_back is None else r_back
    hd = depth / 2
    if rb > 0:
        steps = [(rb * (1 - math.sin(PI / 2 * i / seg)), -hd + rb * (1 - math.cos(PI / 2 * i / seg))) for i in range(seg + 1)]
    else:
        steps = [(0.0, -hd)]
    if r > 0:
        steps += [(r * (1 - math.cos(PI / 2 * i / seg)), hd - r * (1 - math.sin(PI / 2 * i / seg))) for i in range(seg + 1)]
    else:
        steps.append((0.0, hd))
    steps = [q for i, q in enumerate(steps) if i == 0 or math.dist(q, steps[i - 1]) > 1e-9]
    v, f, uv = [], [], []

    def put(p, z):
        v.append((p[0], p[1], z) if axis == "z" else (p[0], z, p[1]) if axis == "y" else (z, p[1], p[0]))
        return len(v) - 1

    rings = []
    isl = 1
    for lp in loops:
        rr = [[put(p, z) for p in (offset2(lp, ins) if ins > 1e-9 else lp)] for ins, z in steps]
        rings.append(rr)
        m = len(lp)
        s = [0.0]
        for i in range(m):
            s.append(s[-1] + math.dist(lp[i], lp[(i + 1) % m]))
        t = [0.0]
        for a, b in zip(steps, steps[1:]):
            t.append(t[-1] + math.dist(a, b))
        o = isl * ISLE
        for k in range(len(steps) - 1):
            for i in range(m):
                j = (i + 1) % m
                f.append((rr[k][i], rr[k][j], rr[k + 1][j], rr[k + 1][i]))
                uv.append(((o + s[i], t[k]), (o + s[i + 1], t[k]), (o + s[i + 1], t[k + 1]), (o + s[i], t[k + 1])))
        isl += 1
    for end in (0, -1):
        ins = steps[end][0]
        ls = [offset2(lp, ins) if ins > 1e-9 else np.array(lp) for lp in loops]
        ids = [i for rr in rings for i in rr[end]]
        pts = [p for q in ls for p in q]
        for a, b, c in tessellate_polygon([[Vector((p[0], p[1], 0)) for p in q] for q in ls]):
            A, B, C = pts[a], pts[b], pts[c]
            ar = (B[0] - A[0]) * (C[1] - A[1]) - (C[0] - A[0]) * (B[1] - A[1])
            if abs(ar) < 1e-12:
                continue
            tri = (a, b, c) if (ar > 0) == (end == -1) else (a, c, b)
            f.append(tuple(ids[i] for i in tri))
            uv.append(tuple((isl * ISLE + pts[i][0], pts[i][1]) for i in tri))
        isl += 1
    v = np.array(v) + np.array(at)
    f, uv = outward(v, f, uv)
    p = Part(v, f, uv, mat, dens)
    if cut:
        for ax in {"z": (0, 1), "y": (0, 2), "x": (1, 2)}[axis]:
            p = slice_part(p, ax, cut)
    return p


def slice_part(p, axis, step):
    """Cuts a part's faces on planes every `step` along an axis (so long
    pieces can unwrap in several patches)."""
    lo, hi = p.v[:, axis].min(), p.v[:, axis].max()
    n = int(math.ceil((hi - lo) / step - 1e-6))
    if n < 2:
        return p
    v = [tuple(q) for q in p.v]
    F, U = list(p.f), list(p.uv)
    for i in range(1, n):
        c = lo + (hi - lo) * i / n
        cache, nf, nu = {}, [], []
        for q, w in zip(F, U):
            ds = [v[k][axis] - c for k in q]
            if min(ds) > -1e-7 or max(ds) < 1e-7:
                nf.append(q)
                nu.append(w)
                continue
            A, B, UA, UB = [], [], [], []
            for j in range(len(q)):
                j2 = (j + 1) % len(q)
                k, l, a, b = q[j], q[j2], ds[j], ds[j2]
                if a >= -1e-7:
                    A.append(k)
                    UA.append(w[j])
                if a <= 1e-7:
                    B.append(k)
                    UB.append(w[j])
                if (a > 1e-7 and b < -1e-7) or (a < -1e-7 and b > 1e-7):
                    t = a / (a - b)
                    key = (min(k, l), max(k, l))
                    if key not in cache:
                        cache[key] = len(v)
                        v.append(tuple(np.array(v[k]) * (1 - t) + np.array(v[l]) * t))
                    un = tuple(np.array(w[j]) * (1 - t) + np.array(w[j2]) * t)
                    A.append(cache[key])
                    UA.append(un)
                    B.append(cache[key])
                    UB.append(un)
            for a, b in ((A, UA), (B, UB)):
                if len(a) >= 3:
                    nf.append(tuple(a))
                    nu.append(tuple(b))
        F, U = nf, nu
    return Part(v, F, U, p.mat, p.dens)


def sweep(path, prof, mat, closed=False, closed_prof=True, up=(0, 1, 0), caps=True, dens=1.0, step=None, scale=None, flip=False):
    """Runs a 2D profile (sideways, up) along a 3D path; sideways = path direction x up,
    which is to the RIGHT of travel. up=None: a free tube frame."""
    P = [np.array(p, float) for p in (dense(path, step, closed) if step else path)]
    P = [p for i, p in enumerate(P) if i == 0 or np.linalg.norm(p - P[i - 1]) > 1e-7]
    if closed and np.linalg.norm(P[0] - P[-1]) < 1e-7:
        P = P[:-1]
    prof = [tuple(q) for q in prof]
    if closed_prof:
        prof = [q for j, q in enumerate(prof) if math.dist(q, prof[j - 1]) > 1e-8]
        if area2(prof) < 0:
            prof = prof[::-1]
    n, m = len(P), len(prof)
    tang = []
    for i in range(n):
        a = P[i] - P[i - 1] if (closed or i > 0) else P[1] - P[0]
        b = P[(i + 1) % n] - P[i] if (closed or i < n - 1) else P[-1] - P[-2]
        tang.append((a / np.linalg.norm(a), b / np.linalg.norm(b)))
    v = []
    prev = None
    for i in range(n):
        a, b = tang[i]
        t = a + b
        t = t / max(np.linalg.norm(t), 1e-9)
        if up is not None:
            bu = np.array(up, float)
            s = np.cross(t, bu)
            s /= max(np.linalg.norm(s), 1e-9)
            miter = 1.0 / max(0.35, math.sqrt(max(0.0, (1 + float(a @ b)) / 2)))
        else:
            if prev is None:
                s = np.cross(t, np.array([0, 1.0, 0]) if abs(t[1]) < 0.9 else np.array([1.0, 0, 0]))
            else:
                s = prev - t * float(prev @ t)
            s /= np.linalg.norm(s)
            prev = s
            bu = np.cross(s, t)
            miter = 1.0
        k = scale(i / max(1, n - 1)) if scale else 1.0
        for x, y in prof:
            v.append(P[i] + s * x * k * miter + bu * y * k)
    ps, us = [0.0], [0.0]
    for j in range(m if closed_prof else m - 1):
        ps.append(ps[-1] + math.dist(prof[j], prof[(j + 1) % m]))
    walls = n if closed else n - 1
    for i in range(walls):
        us.append(us[-1] + float(np.linalg.norm(P[(i + 1) % n] - P[i])))
    f, uv = [], []
    # side x up = -direction, so a counter-clockwise profile runs clockwise seen from behind.
    for i in range(walls):
        k = (i + 1) % n
        for j in range(m if closed_prof else m - 1):
            l = (j + 1) % m
            f.append((i * m + j, i * m + l, k * m + l, k * m + j))
            uv.append(((us[i], ps[j]), (us[i], ps[j + 1]), (us[i + 1], ps[j + 1]), (us[i + 1], ps[j])))
    if caps and not closed and closed_prof:
        for e, base in ((0, 0), (1, (n - 1) * m)):
            for a, b, c in tessellate_polygon([[Vector((x, y, 0)) for x, y in prof]]):
                A, B, C = prof[a], prof[b], prof[c]
                ar = (B[0] - A[0]) * (C[1] - A[1]) - (C[0] - A[0]) * (B[1] - A[1])
                if abs(ar) < 1e-13:
                    continue
                tri = (a, b, c) if (ar > 0) == (e == 0) else (a, c, b)
                f.append(tuple(base + q for q in tri))
                uv.append(tuple((ISLE * (e + 1) + prof[q][0], prof[q][1]) for q in tri))
    # Check the walls really face away from the path (up may lean either way).
    if closed_prof:
        s = 0.0
        for i in range(walls):  # over the whole run: one tight corner alone can read either way
            cen = (np.mean(v[i * m:(i + 1) * m], axis=0) + np.mean(v[(i + 1) % n * m:((i + 1) % n + 1) * m], axis=0)) / 2
            for q in f[i * m:(i + 1) * m]:
                nn = np.cross(v[q[1]] - v[q[0]], v[q[2]] - v[q[0]])
                s += float(nn @ (np.mean([v[k] for k in q], axis=0) - cen))
        if s < 0:
            f, uv = [q[::-1] for q in f], [q[::-1] for q in uv]
    if flip:
        f, uv = [q[::-1] for q in f], [q[::-1] for q in uv]
    return Part(v, f, uv, mat, dens)


def tube(path, r, mat, sides=12, closed=False, smooth=0, caps=True, dens=1.0, step=None, scale=None, n=6):
    """A round bar or pipe along a path; `smooth` rounds the path's corners by that radius."""
    if smooth:
        path = fillet(path, smooth, n, closed)
    return sweep(path, circle(r, sides), mat, closed=closed, up=None, caps=caps, dens=dens, step=step, scale=scale)


def grid(fn, nu, nv, mat, wrap_u=False, wrap_v=False, flip=False, dens=1.0, close=False):
    """A surface fn(u, v) -> (x, y, z), u and v in 0..1."""
    cu, cv = nu if wrap_u else nu + 1, nv if wrap_v else nv + 1
    v = np.array([[fn(i / nu, j / nv) for j in range(cv)] for i in range(cu)], float)
    full = np.array([[v[i % cu, j % cv] for j in range(nv + 1)] for i in range(nu + 1)])
    us = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(full, axis=0), axis=2).mean(axis=1))])
    vs = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(full, axis=1), axis=2).mean(axis=0))])
    f, uv = [], []
    for i in range(nu):
        for j in range(nv):
            i2, j2 = (i + 1) % cu, (j + 1) % cv
            q = (i * cv + j, i2 * cv + j, i2 * cv + j2, i * cv + j2)
            w = ((us[i], vs[j]), (us[i + 1], vs[j]), (us[i + 1], vs[j + 1]), (us[i], vs[j + 1]))
            f.append(q[::-1] if flip else q)
            uv.append(w[::-1] if flip else w)
    p = weld(Part(v.reshape(-1, 3), f, uv, mat, dens))
    if close:
        f, uv = outward(p.v, p.f, p.uv)
        p = Part(p.v, f, uv, mat, dens)
    return p


def weld(p, eps=1e-6):
    """Joins vertices that sit on each other (grid poles, seams)."""
    key, remap, v = {}, [], []
    for q in p.v:
        k = tuple(np.round(q / eps).astype(np.int64))
        if k not in key:
            key[k] = len(v)
            v.append(q)
        remap.append(key[k])
    f, uv = [], []
    for q, w in zip(p.f, p.uv):
        nq, nw = [], []
        for a, b in zip(q, w):
            if remap[a] not in nq:
                nq.append(remap[a])
                nw.append(b)
        if len(nq) >= 3:
            f.append(nq)
            uv.append(nw)
    return Part(v, f, uv, p.mat, p.dens)


# --- Things used on many props -------------------------------------------------------

def sphere(r, mat, segs=20, rings=10, dens=1.0):
    return lathe([(r * math.sin(PI * i / rings), -r * math.cos(PI * i / rings)) for i in range(rings + 1)], mat, segs, dens=dens)


def screw(mat, r=0.004, h=0.0016):
    """A domed, slotted screw head facing +Y, origin on the surface."""
    return [lathe([(r, -0.0004), (r, h * 0.35), (r * 0.86, h * 0.75), (r * 0.5, h), (0, h * 1.05)], mat, 12, dens=0.8),
            box(r * 1.7, h * 0.25, r * 0.26, "slotblack", r=0.0001, seg=1, dens=0.4, at=(0, h * 0.99, 0))]


def hexbolt(mat, r=0.011, h=0.008):
    pts = [(r * math.cos(rad(60 * i)), r * math.sin(rad(60 * i))) for i in range(6)]
    return [extrude(pts, h, mat, axis="y", r=h * 0.18, seg=1, at=(0, h / 2 + h * 0.18, 0), dens=0.8),
            lathe([(r * 1.35, 0), (r * 1.35, h * 0.18), (0, h * 0.2)], mat, 16, dens=0.7)]


def pad(outline, h, mat, crown=0.006, bulge=0.012, nv=10, dens=1.0, y0=0.0):
    """An upholstered cushion on a closed (x, z) outline: bulging sides, a soft shoulder and a crowned top."""
    q = np.array(outline, float)
    if area2(q) < 0:
        q = q[::-1]
    c = q.mean(axis=0)
    prof = []  # (inset, height, blend toward the middle)
    for i in range(5):
        t = i / 4
        prof.append((bulge * (1 - math.sin(t * PI)), h * 0.72 * t, 0.0))
    for i in range(1, 5):
        a = PI / 2 * i / 4
        prof.append((bulge + h * 0.5 * (1 - math.cos(a)), h * 0.72 + h * 0.28 * math.sin(a), 0.0))
    for i in range(1, nv + 1):
        t = i / nv
        prof.append((bulge + h * 0.5, h + crown * (1 - (1 - t) ** 2), t))
    rows = []
    for ins, y, t in prof:
        o = offset2(q, ins)
        o = o + (c - o) * t
        rows.append(np.column_stack([o[:, 0], np.full(len(o), y0 + y), o[:, 1]]))
    n, m = len(q), len(rows)
    p = grid(lambda u, v: rows[int(round(v * (m - 1)))][int(round(u * n)) % n], n, m - 1, mat, wrap_u=True, dens=dens)
    # The top reads better laid flat than as a long strip.
    uv = []
    for f, w in zip(p.f, p.uv):
        if min(p.v[i][1] for i in f) > y0 + h * 0.72 - 1e-6:
            uv.append([(ISLE + p.v[i][0], p.v[i][2]) for i in f])
        else:
            uv.append(w)
    f, uv = outward(p.v, p.f, uv)
    return Part(p.v, f, uv, mat, dens)


def piping(outline, y, r, mat, dens=0.8):
    """A welt cord round an (x, z) outline."""
    return tube([(x, y, z) for x, z in outline], r, mat, sides=8, closed=True, dens=dens)
