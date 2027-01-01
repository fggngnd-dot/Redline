"""Cloth: surfaces that lie on the dress form, and the pieces garments are sewn from."""

import math

import numpy as np

from form import hull_radius

TAU = 2 * math.pi


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def smooth(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bump(x, c, w):
    return np.exp(-(((np.asarray(x, float) - c) / w) ** 2))


def wave(x, *parts):
    """A few sines that never quite repeat: folds."""
    return sum(a * np.sin(f * x + p) for a, f, p in parts)


def blur(a, n, axis, wrap):
    """Repeated 1-2-1 smoothing along one axis."""
    a = np.moveaxis(np.array(a, float), axis, 0)
    for _ in range(n):
        if wrap:
            a = 0.25 * np.roll(a, 1, 0) + 0.5 * a + 0.25 * np.roll(a, -1, 0)
        else:
            b = np.pad(a, [(1, 1)] + [(0, 0)] * (a.ndim - 1), "edge")
            a = 0.25 * b[:-2] + 0.5 * b[1:-1] + 0.25 * b[2:]
    return np.moveaxis(a, 0, axis)


def bilinear(g, r, c, wrap):
    """Samples a grid at fractional rows and columns."""
    r = np.clip(r, 0, g.shape[0] - 1)
    r0 = np.minimum(r.astype(int), g.shape[0] - 2)
    fr = (r - r0)[..., None]
    c0 = np.floor(c).astype(int)
    fc = (c - c0)[..., None]
    if wrap:
        a, b = c0 % g.shape[1], (c0 + 1) % g.shape[1]
    else:
        a, b = np.clip(c0, 0, g.shape[1] - 1), np.clip(c0 + 1, 0, g.shape[1] - 1)
    return (g[r0, a] * (1 - fc) + g[r0, b] * fc) * (1 - fr) + (g[r0 + 1, a] * (1 - fc) + g[r0 + 1, b] * fc) * fr


class Shell:
    """Cloth round the body: from the hem straight up to the armpits, then over the bust and
    shoulders to the neckline. A point is (angle, s): angle 0 the front, a quarter turn the wearer's
    +x side; s 0 the hem, `sa` the armpits, 1 the neckline."""

    NA, NL, NU = 160, 60, 48

    def __init__(self, form, hem, ease=0.012, waist_ease=None, hip_ease=None, cling=0.25, front=-0.045, back=0.0, neck_out=0.004,
                 shoulder=0.012, pad=0.0, folds=None, legs=True, v=0.0, scoop=0.0, tuck=None):
        self.form, self.hem = form, hem
        f = form
        ang = np.arange(self.NA) / self.NA * TAU
        self.arm_y = ya = f.J["l-shoulder"][1] - (0.125 if not f.female else 0.105)
        self.xs = f.shoulder_x + shoulder
        ys = np.linspace(hem, ya, self.NL)
        part = "torso" if legs else "trunk"
        zc = np.array([f.slice(part, max(y, f.ankle + 0.05))[:, 1] for y in [ya]][0])
        self.zc = zc = 0.5 * (zc.min() + zc.max())
        body = np.zeros((self.NL, self.NA))
        for i, y in enumerate(ys):
            body[i] = hull_radius(f.slice(part, y), np.array([0, zc]), ang)
        body = blur(body, 2, 0, False)
        e = np.full(self.NL, ease)
        if waist_ease is not None:
            e = e + (waist_ease - ease) * bump(ys, f.waist, 0.10)
        if hip_ease is not None:
            e = e + (hip_ease - ease) * smooth(f.waist - 0.03, f.waist - 0.17, ys)
        r = body + e[:, None]
        # Cloth hangs: going down it can only draw in so fast.
        dy = ys[1] - ys[0]
        for i in range(self.NL - 2, -1, -1):
            r[i] = np.maximum(r[i], r[i + 1] - cling * dy)
        r = np.maximum(blur(blur(r, 3, 0, False), 2, 1, True), body + 0.6 * e[:, None])
        if tuck is not None:    # tucked into a waistband at this height: flat against the body below it
            k = smooth(tuck + 0.030, tuck + 0.004, ys)[:, None]
            r = r * (1 - k) + (body + 0.0025) * k
        lower = np.stack([np.sin(ang) * r, np.broadcast_to(ys[:, None], r.shape), zc + np.cos(ang) * r], -1)

        # Over the bust and shoulders: rays from the middle of the chest swing up to the neckline.
        o = np.array([0, ya, zc])
        fr = 0.5 + 0.5 * np.cos(ang)
        hn = f.neck + back + (front - back) * fr ** 1.5 + 0.020 * np.sin(ang) ** 2 + 0.006 * (1 - fr)
        ring = np.zeros((self.NA, 3))
        nz = f.J["neck"][2]
        for k, a in enumerate(ang):
            d = np.array([math.sin(a), 0, math.cos(a)])
            p = np.array([0, hn[k], nz])
            t = f.ray("trunk", p, d, 0.4) or 0.07
            ring[k] = p + d * (min(t, 0.070) + neck_out)
        ring = blur(ring, 3, 0, True)
        self.neck_ring = ring.copy()
        if v or scoop:  # an open neck: a V (or a scoop) to this much below, narrow at the sides
            off = np.arctan2(np.sin(ang), np.cos(ang))
            drop = v * np.clip(1 - np.abs(off) / 1.15, 0, 1) + scoop * np.clip(np.cos(off), 0, 1) ** 1.5
            for k in range(self.NA):
                if drop[k] > 0:
                    q = ring[k] - [0, drop[k], 0]
                    n = f.nearest("bust", q + [0, 0, 0.05])
                    ring[k] = n[0] + n[1] * neck_out
            ring = blur(ring, 2, 0, True)
        end = unit(ring - o)
        start = np.stack([np.sin(ang), 0 * ang, np.cos(ang)], -1)
        raw = np.zeros((self.NU, self.NA))
        dirs = np.zeros((self.NU, self.NA, 3))
        sharp = np.arccos(np.clip((start * end).sum(-1), -1, 1))
        for i in range(self.NU):
            t = i / (self.NU - 1)
            dirs[i] = (np.sin((1 - t) * sharp)[:, None] * start + np.sin(t * sharp)[:, None] * end) / np.sin(sharp)[:, None]
            for k in range(self.NA):
                raw[i, k] = f.ray("bust", o, dirs[i, k], 0.6) or 0.12
            lim = self.xs / np.maximum(np.abs(dirs[i, :, 0]), 1e-6)
            raw[i] = np.minimum(raw[i], lim)
        t = np.linspace(0, 1, self.NU)[:, None]
        # Cloth spans the hollows (between the breasts, down the spine).
        horiz = np.linalg.norm(dirs[:, :, [0, 2]], axis=-1)
        for i in range(int(self.NU * 0.75)):
            h = raw[i] * horiz[i]
            pts = np.column_stack([np.sin(ang) * h, np.cos(ang) * h])
            hh = hull_radius(pts, np.zeros(2), ang)
            w = 1 - smooth(0.45, 0.75, i / self.NU)
            raw[i] = raw[i] * (1 - w) + w * np.maximum(raw[i], hh / np.maximum(horiz[i], 1e-3))
        want = r[-1]
        first = raw[0] + ease
        k = (want / first)
        up = (raw + ease) * (1 + (k - 1) * (1 - smooth(0.0, 0.35, t)))
        lim = self.xs / np.maximum(np.abs(dirs[:, :, 0]), 1e-6)
        q = up / lim           # round the corner where the sleeve is set in
        up = lim * np.where(q < 0.86, q, 0.86 + 0.17 * np.tanh((q - 0.86) / 0.17))
        last = np.linalg.norm(ring - o, axis=1)
        up = up * (1 - smooth(0.85, 1.0, t)) + last * smooth(0.85, 1.0, t)
        up = blur(blur(up, 2, 0, False), 1, 1, True)
        up[-1] = last
        upper = o + dirs * up[..., None]
        # A padded shoulder: squarer, and a touch wider.
        if pad:
            w = smooth(0.35, 0.95, np.abs(upper[..., 0]) / self.xs) * smooth(ya + 0.05, ya + 0.12, upper[..., 1])
            upper[..., 1] += pad * w
        G = np.vstack([lower, upper[1:]])
        length = np.linalg.norm(np.diff(G, axis=0), axis=-1).mean(axis=1)
        self.arc = np.concatenate([[0], np.cumsum(length)])
        self.length = self.arc[-1]
        self.sa = self.arc[self.NL - 1] / self.length
        self.G = G
        if folds is not None:
            n = self._normals()
            A = np.broadcast_to(ang, G.shape[:2])
            G = G + n * folds(np.arctan2(np.sin(A), np.cos(A)), G[..., 1], G)[..., None]
            self.G = G
        self.N = self._normals()

    def _normals(self):
        G = self.G
        du = np.roll(G, -1, 1) - np.roll(G, 1, 1)
        dv = np.gradient(G, axis=0)
        n = unit(np.cross(dv, du))
        c = G - np.array([0, 0, self.zc]) * [1, 0, 1]
        if (n[..., [0, 2]] * c[..., [0, 2]]).sum() < 0:
            n = -n
        return n

    def at(self, ang, s, lift=0.0):
        ang, s = np.broadcast_arrays(np.asarray(ang, float), np.asarray(s, float))
        r = np.interp(s * self.length, self.arc, np.arange(len(self.arc)))
        c = ang / TAU * self.NA
        p = bilinear(self.G, r, c, True)
        n = unit(bilinear(self.N, r, c, True))
        lift = np.asarray(lift, float)
        return p + n * (lift[..., None] if lift.ndim else lift)

    def s_of(self, y, ang=0.0):
        """The s where the surface at this angle is this high."""
        ss = np.linspace(0, 1, 400)
        yy = self.at(np.full(400, ang), ss)[:, 1]
        k = int(np.argmax(yy))
        return np.interp(y, yy[:k + 1], ss[:k + 1])

    def angle_of(self, x, s, back=False):
        """The angle where the surface at s reaches this far sideways (front or back)."""
        x, s = np.broadcast_arrays(np.asarray(x, float), np.asarray(s, float))
        a = np.linspace(-1.57, 1.57, 211) + (math.pi if back else 0)
        out = np.zeros(x.shape)
        for i in np.ndindex(x.shape):
            xs = self.at(a, np.full(211, s[i]))[:, 0]
            o = np.argsort(xs)
            out[i] = np.interp(x[i], xs[o], a[o])
        return out


class Sleeve:
    """Cloth round an arm: (angle, a): angle 0 the under seam, a 0 at the shoulder joint, 1 the wrist."""

    NA, NL = 72, 90

    def __init__(self, form, ease, wrist=None, end=1.0, folds=0.004, crown=0.0, seed=1.0, start=-0.12):
        f = form
        side = "l" if f.left > 0 else "r"  # always the +x arm; the other is its mirror image
        A, E, H = f.J[side + "-shoulder"], f.J[side + "-elbow"], f.J[side + "-hand"]
        L1, L2 = np.linalg.norm(E - A), np.linalg.norm(H - E)
        self.total = L1 + L2
        self.elbow = L1 / self.total
        s = np.linspace(start * self.total, end * self.total, self.NL)
        d1, d2 = unit(E - A), unit(H - E)
        w = smooth(L1 - 0.06, L1 + 0.06, s)[:, None]
        t = unit(d1 * (1 - w) + d2 * w)
        c = np.where(s[:, None] < L1, A + d1 * s[:, None], E + d2 * (s[:, None] - L1))
        c = blur(c, 6, 0, False)
        down = np.array([0, -1.0, 0])
        e1 = unit(down - t * (t @ down)[:, None])      # toward the under seam
        e2 = np.cross(t, e1)
        ang = np.arange(self.NA) / self.NA * TAU
        rows = np.nonzero(np.isin(f.tri_bone, [4, 5] if side == "l" else [6, 7]))[0]
        f.rows["one_arm"] = rows
        R = np.zeros((self.NL, self.NA))
        for i in range(self.NL):
            j = max(i, int(np.searchsorted(s, 0.07)))
            j = min(j, int(np.searchsorted(s, self.total - 0.012)))
            p = f.slice("one_arm", 0, normal=t[j], origin=c[j]) - c[j]
            p = p[np.linalg.norm(p, axis=1) < 0.12]
            R[i] = hull_radius(np.column_stack([p @ e2[j], p @ e1[j]]), np.zeros(2), ang)
        R = blur(blur(R, 6, 0, False), 2, 1, True)
        q = s / self.total
        e = np.asarray(ease(q) if callable(ease) else np.full(self.NL, ease))
        r = R + e[:, None]
        if wrist is not None:
            k = smooth(0.80, 0.98, q)[:, None] if not callable(wrist) else 0
            r = r * (1 - k) + k * np.maximum(R + 0.004, wrist)
        r = np.maximum(blur(r, 2, 0, False), R + 0.003)
        a = np.broadcast_to(ang, r.shape)
        x = np.broadcast_to(s[:, None], r.shape)
        wob = 0.010 * np.sin(2 * a + seed) + 0.006 * np.sin(5 * a + 2.1 * seed)
        inside = 0.55 + 0.45 * np.cos(a - 1.2)
        env = 1.6 * bump(x, L1, 0.075) * inside + 0.55 * smooth(L1, self.total * 0.95, x) + 0.35 * smooth(L1, 0.05, x)
        if end > 0.6:
            r = r + folds * env * np.sin(TAU * (x + wob) / 0.052 + seed * 3) + 0.4 * folds * env * np.sin(TAU * (x + 2 * wob) / 0.031 + seed)
        else:
            r = r + 0.6 * folds * np.sin(3 * a + seed) * smooth(0.0, end * self.total, x)
        # The sleeve head: eased into the armhole, a little full.
        r = r * (1 - 0.20 * smooth(-0.005, start * self.total, x)) + crown * bump(x, 0.02, 0.025) * (0.5 - 0.5 * np.cos(a))
        self.G = c[:, None] + (e1[:, None] * np.cos(a)[..., None] + e2[:, None] * np.sin(a)[..., None]) * r[..., None]
        self.N = unit(e1[:, None] * np.cos(a)[..., None] + e2[:, None] * np.sin(a)[..., None])
        self.s, self.start, self.end = s, start, end
        self.girth = TAU * r.mean()

    def at(self, ang, a, lift=0.0):
        ang, a = np.broadcast_arrays(np.asarray(ang, float), np.asarray(a, float))
        r = np.interp(a * self.total, self.s, np.arange(self.NL))
        c = ang / TAU * self.NA
        lift = np.asarray(lift, float)
        return bilinear(self.G, r, c, True) + unit(bilinear(self.N, r, c, True)) * (lift[..., None] if lift.ndim else lift)


class Piece:
    """One cut piece: a grid of points (rows up v, columns along u), sewn into its garment with its own
    patch of the atlas."""

    def __init__(self, P, paint, out=None, size=None, part="bust", loose=None, lining=None, thick=0.0015, repeat=1, ride=None,
                 mirror=False, wrap=False, share=None, hide=True, open_rows=None, ride_below=None):
        self.P = np.asarray(P, float)          # (rows, columns, 3)
        self.paint, self.part, self.loose, self.thick, self.ride = paint, part, loose, thick, ride
        self.lining = lining                    # {"v0": rows of the inside to make at this edge, ...} or "all"
        self.repeat = repeat                    # the patch repeats this many times along u (gores)
        self.mirror, self.wrap, self.share, self.hide = mirror, wrap, share, hide
        self.ride_below = ride_below            # `ride` counts below this height; above it, the body under the cloth
        self.open_rows = open_rows              # only these rows have side edges (elsewhere the two sides meet)
        du = np.linalg.norm(np.diff(self.P, axis=1), axis=-1).sum(axis=1)
        dv = np.linalg.norm(np.diff(self.P, axis=0), axis=-1).sum(axis=0)
        self.size = size or (float(np.percentile(du, 80)) / repeat, float(np.percentile(dv, 80)))
        if wrap:
            gu = np.empty_like(self.P)
            gu[:, 1:-1] = self.P[:, 2:] - self.P[:, :-2]
            gu[:, 0] = gu[:, -1] = self.P[:, 1] - self.P[:, -2]
        else:
            gu = np.gradient(self.P, axis=1)
        n = np.cross(gu, np.gradient(self.P, axis=0))
        bad = np.linalg.norm(n, axis=-1) < 1e-12
        n = unit(n)
        if bad.any():  # a point where the grid closes up: borrow the neighbours' normal
            m = blur(np.where(bad[..., None], 0, n), 3, 0, False)
            n = np.where(bad[..., None], unit(m), n)
        if out is None:
            c = self.P.mean(axis=1, keepdims=True)
            flip = (n * (self.P - c)).sum() < 0
        elif callable(out):
            flip = (n * out(self.P)).sum() < 0
        else:
            flip = (n * np.asarray(out, float)).sum() < 0
        self.flip = bool(flip)
        self.N = -n if flip else n

    def mirrored(self):
        import copy
        q = copy.copy(self)
        q.P = self.P * [-1, 1, 1]
        q.N = self.N * [-1, 1, 1]
        q.flip = not self.flip
        q.mirror = True
        q.share = self
        if self.part.endswith("_l"):
            q.part = self.part[:-2] + "_r"
        elif self.part.endswith("_r"):
            q.part = self.part[:-2] + "_l"
        if callable(self.ride):
            ride = self.ride
            q.ride = lambda p: ride(p)
        return q

    def mesh(self):
        """Vertices, normals, (u, v) in the patch and triangles, with the turned-in edges."""
        nr, nc = self.P.shape[:2]
        u = np.linspace(0, 1, nc)
        if self.repeat > 1:  # each gore uses the whole patch, there and back so its edges meet
            t = u * self.repeat
            u = np.abs((t + 1) % 2 - 1)
        uv = np.stack(np.broadcast_arrays(u[None, :], np.linspace(0, 1, nr)[:, None]), -1)
        P, N, UV = [self.P.reshape(-1, 3)], [self.N.reshape(-1, 3)], [uv.reshape(-1, 2)]
        idx = np.arange(nr * nc).reshape(nr, nc)

        def cells(g, mask, flip):
            a, b, c, d = g[:-1, :-1][mask], g[:-1, 1:][mask], g[1:, 1:][mask], g[1:, :-1][mask]
            t = np.vstack([np.column_stack([a, b, c]), np.column_stack([a, c, d])])
            return t[:, ::-1] if flip else t
        tris = [cells(idx, np.ones((nr - 1, nc - 1), bool), self.flip)]
        if self.lining:
            m = np.zeros((nr - 1, nc - 1), bool)
            if self.lining == "all":
                m[:] = True
                edges = {"v0": 1, "v1": 1, "u0": 1, "u1": 1} if not self.wrap else {"v0": 1, "v1": 1}
            else:
                edges = self.lining
                for k, n in edges.items():
                    n = max(1, n)
                    if k == "v0": m[:n] = True
                    if k == "v1": m[-n:] = True
                    if k == "u0": m[:, :n] = True
                    if k == "u1": m[:, -n:] = True
            if self.open_rows:
                m[self.open_rows[1]:] = False
            base = nr * nc
            P.append((self.P - self.N * self.thick).reshape(-1, 3))
            N.append(-self.N.reshape(-1, 3))
            UV.append(uv.reshape(-1, 2))
            inner = idx + base
            tris.append(cells(inner, m, not self.flip))
            strips = {"v0": (idx[0], inner[0], False), "v1": (idx[-1], inner[-1], True), "u0": (idx[:, 0], inner[:, 0], True),
                      "u1": (idx[:, -1], inner[:, -1], False)}
            for k in edges:
                o, i, fl = strips[k]
                if self.open_rows and k in ("u0", "u1"):
                    o, i = o[:self.open_rows[1] + 1], i[:self.open_rows[1] + 1]
                q = np.vstack([np.column_stack([i[:-1], i[1:], o[1:]]), np.column_stack([i[:-1], o[1:], o[:-1]])])
                tris.append(q[:, ::-1] if fl ^ self.flip else q)
        P, N, UV, T = np.vstack(P), np.vstack(N), np.vstack(UV), np.vstack(tris)
        used = np.zeros(len(P), bool)
        used[T] = True
        remap = np.cumsum(used) - 1
        T = remap[T]
        P, N, UV = P[used], N[used], UV[used]
        area = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1)
        return P, N, UV, T[area > 1e-10], np.nonzero(used)[0]


def ribbon(points, across, widths, ncross=4, crown=0.0, normal=None):
    """A strap or band along a path: `across` its sideways direction, `widths` how wide."""
    points, across = np.asarray(points, float), unit(np.asarray(across, float))
    w = np.broadcast_to(np.asarray(widths, float), len(points))
    t = np.linspace(-0.5, 0.5, ncross + 1)
    P = points[:, None] + across[:, None] * (t[None, :, None] * w[:, None, None])
    if crown and normal is not None:
        P = P + unit(np.asarray(normal, float))[:, None] * (crown * (1 - (2 * t) ** 2))[None, :, None]
    return P


def disc(centre, normal, radius, height, rings=((1.0, 0.0), (1.0, 0.6), (0.88, 1.0), (0.6, 0.72), (0.0, 0.72)), sides=14, up=(0, 1, 0)):
    """A button (or a rivet): rings of (radius, height), from the edge to the middle."""
    n = unit(np.asarray(normal, float))
    a = unit(np.cross(n, up))
    b = np.cross(n, a)
    t = np.linspace(0, TAU, sides + 1)
    return np.array([[np.asarray(centre) + (a * math.cos(q) + b * math.sin(q)) * radius * r + n * height * h for q in t] for r, h in rings])
