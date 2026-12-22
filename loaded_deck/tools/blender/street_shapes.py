"""Shapes for the street kit, mapped to its trim sheets as they are made.

Written in the game's own axes: metres, +X right, +Y up, the front facing +Z.
`detail` 1 is the full model; below 1 is the far version (fewer sides, no small parts).
"""
import math
import random
from contextlib import contextmanager

from mathutils import Matrix, Quaternion, Vector

from tokyo_street_layout import METAL, METRES, PRINT, SIZE, WOOD

TAU = math.tau
PX = SIZE / METRES  # pixels to the metre on a trim sheet


def curve(pts, n=4):
    """A smooth line through points (Catmull-Rom), n pieces to a span."""
    p = [Vector(v) for v in pts]
    p = [2 * p[0] - p[1], *p, 2 * p[-1] - p[-2]]
    out = []
    for a, b, c, d in zip(p, p[1:], p[2:], p[3:]):
        for i in range(n):
            t = i / n
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out + [p[-2]]


class Part:
    def __init__(self):
        self.verts, self.polys = [], []  # polys: (vertex indices, uvs, material, smooth)


class Piece:
    def __init__(self, name, detail=1.0):
        self.name, self.detail, self.far = name, detail, detail < 1.0
        self.parts, self.where, self.stack = {"": Part()}, "", [Matrix.Identity(4)]
        self.rng = random.Random(name.split(".")[0])

    # --- Where things go -------------------------------------------------------------
    @contextmanager
    def at(self, x=0.0, y=0.0, z=0.0, ry=0.0, rx=0.0, rz=0.0, s=1.0):
        """Move, then turn (degrees)."""
        r = math.radians
        m = Matrix.Translation((x, y, z)) @ Matrix.Rotation(r(ry), 4, "Y") @ Matrix.Rotation(r(rx), 4, "X") @ Matrix.Rotation(r(rz), 4, "Z") @ Matrix.Scale(s, 4)
        self.stack.append(self.stack[-1] @ m)
        yield
        self.stack.pop()

    @contextmanager
    def part(self, name):
        """What is made inside goes in its own node, <piece>.<name>."""
        old, self.where = self.where, name
        self.parts.setdefault(name, Part())
        yield
        self.where = old

    def sides(self, n, least=5):
        return n if not self.far else max(least, round(n * self.detail))

    def put(self, verts, polys, closed=True):
        """polys: (indices, uvs, material, smooth). Closed shapes are turned to face outward."""
        verts = [Vector(v) for v in verts]
        if closed:
            mid = sum(verts, Vector()) / len(verts)
            vol = 0.0
            for idx, *_ in polys:
                a = verts[idx[0]] - mid
                for i in range(1, len(idx) - 1):
                    vol += a.dot((verts[idx[i]] - mid).cross(verts[idx[i + 1]] - mid))
            if vol < 0:
                polys = [(idx[::-1], uv[::-1], m, s) for idx, uv, m, s in polys]
        p, m = self.parts[self.where], self.stack[-1]
        base = len(p.verts)
        p.verts += [m @ v for v in verts]
        p.polys += [([base + i for i in idx], uv, mat, s) for idx, uv, mat, s in polys]

    # --- Texture places ----------------------------------------------------------------
    def strip(self, name, off=None):
        """-> (material, uv(along metres, across 0..1), strip height in metres)."""
        if name.startswith("="):  # a plain colour, no texture
            return name[1:], (lambda a, c: (0.0, 0.0)), 1.0
        mat, table = ("street_wood", WOOD) if name in WOOD else ("street_metal", METAL)
        y, h = table[name]
        off = self.rng.random() if off is None else off
        pad = 5
        return mat, (lambda a, c: (off + a / METRES, 1 - (y + pad + min(max(c, 0), 1) * (h - 2 * pad)) / SIZE)), h / PX

    @staticmethod
    def region(name, inset=1.5):
        x, y, w, h = PRINT[name]
        return lambda u, v: ((x + inset + u * (w - 2 * inset)) / SIZE, 1 - (y + inset + (1 - v) * (h - 2 * inset)) / SIZE)

    # --- Solids --------------------------------------------------------------------------
    def box(self, strip, c, size, ch=0.0, off=None, skip=""):
        """A box about its centre, its edges cut by `ch`. The grain runs along each face's long side.
        Faces wider than the strip are laid in rows. skip: faces nobody sees, e.g. "-y"."""
        mat, uv, tall = self.strip(strip, off)
        c, s = Vector(c), [v / 2 for v in size]
        ch = 0.0 if self.far else min(ch, min(s) * 0.45)
        verts, polys = [], []

        def quad(ps, uvs, sm=False):
            b = len(verts)
            verts.extend(ps)
            polys.append((list(range(b, b + len(ps))), uvs, mat, sm))

        skips = skip.split()
        for ax in range(3):
            for sg in (1, -1):
                if ("+" if sg > 0 else "-") + "xyz"[ax] in skips:
                    continue
                a, b = (ax + 1) % 3, (ax + 2) % 3
                if sg < 0:
                    a, b = b, a
                la, lb = 2 * (s[a] - ch), 2 * (s[b] - ch)
                swap = lb > la  # u runs along the longer side
                long_, wide = (lb, la) if swap else (la, lb)
                rows = 1 if wide <= tall * 1.3 or self.far else math.ceil(wide / tall - 0.05)
                start = self.rng.uniform(0.04, max(0.04, 0.96 - wide / tall)) if wide < tall else 0.0
                span = min(1.0, wide / tall) if rows == 1 else 1.0
                for r in range(rows):
                    t0, t1 = r / rows, (r + 1) / rows

                    def P(i, t):
                        p = Vector((0, 0, 0))
                        p[ax] = sg * s[ax]
                        u, v = (t, i) if swap else (i, t)
                        p[a], p[b] = -la / 2 + la * u, -lb / 2 + lb * v
                        return p + c
                    v0, v1 = (start, min(1, start + span))
                    if r % 2 and strip != "tile":
                        v0, v1 = v1, v0
                    ps = [P(0, t0), P(1, t0), P(1, t1), P(0, t1)]
                    uvs = [uv(0, v0), uv(long_, v0), uv(long_, v1), uv(0, v1)]
                    if swap:
                        ps, uvs = ps[::-1], uvs[::-1]
                    quad(ps, uvs)
        if ch:  # worn edges: the strip's own ragged rim
            for ax in range(3):
                a, b = (ax + 1) % 3, (ax + 2) % 3
                L = s[ax] - ch
                for sa in (1, -1):
                    for sb in (1, -1):
                        def E(t, on_a):
                            p = Vector((0, 0, 0))
                            p[ax] = t
                            p[a], p[b] = (sa * s[a], sb * (s[b] - ch)) if on_a else (sa * (s[a] - ch), sb * s[b])
                            return p + c
                        ps = [E(-L, True), E(L, True), E(L, False), E(-L, False)]
                        uvs = [uv(0, 0.0), uv(2 * L, 0.0), uv(2 * L, 0.05), uv(0, 0.05)]
                        if sa * sb < 0:
                            ps, uvs = ps[::-1], uvs[::-1]
                        quad(ps, uvs)
            for sx in (1, -1):
                for sy in (1, -1):
                    for sz in (1, -1):
                        g = (sx, sy, sz)
                        ps = [c + Vector([g[i] * (s[i] if i == k else s[i] - ch) for i in range(3)]) for k in range(3)]
                        if sx * sy * sz < 0:
                            ps = ps[::-1]
                        quad(ps, [uv(0, 0.02)] * 3)
        self.put(verts, polys, closed=False)

    def beam(self, strip, a, b, w, t=None, ch=0.0, up=(0, 1, 0), off=None):
        """A squared timber or flat bar from a to b; w across, t along `up`."""
        a, b = Vector(a), Vector(b)
        d = b - a
        z = d.normalized()
        x = Vector(up).cross(z)
        x = x.normalized() if x.length > 1e-4 else Vector((1, 0, 0))
        y = z.cross(x)
        m = Matrix((x, y, z)).transposed().to_4x4()
        self.stack.append(self.stack[-1] @ Matrix.Translation((a + b) / 2) @ m)
        self.box(strip, (0, 0, 0), (w, w if t is None else t, d.length), ch, off)
        self.stack.pop()

    def tube(self, strip, pts, r, n=8, caps=True, closed=False, off=None, least=4, bend=0):
        """A round bar through points; r a number or one radius for each point. bend: smooth it, this many pieces to a span."""
        if bend:
            pts = curve(pts, bend if not self.far else 1)
        mat, uv, tall = self.strip(strip, off)
        pts = [Vector(p) for p in pts]
        n = self.sides(n, least)
        rs = [r] * len(pts) if isinstance(r, (int, float)) else r
        k = len(pts)
        dirs = []
        for i in range(k):
            if closed:
                d = pts[(i + 1) % k] - pts[i - 1]
            else:
                d = pts[min(i + 1, k - 1)] - pts[max(i - 1, 0)]
            dirs.append(d.normalized())
        side = dirs[0].cross(Vector((0, 1, 0)))
        side = side.normalized() if side.length > 1e-3 else Vector((1, 0, 0))
        verts, polys, along = [], [], [0.0]
        cover = min(1.0, math.pi * max(rs) / tall)
        for i in range(k):
            if i:
                side = (dirs[i - 1].rotation_difference(dirs[i]) @ side).normalized()
                along.append(along[-1] + (pts[i] - pts[i - 1]).length)
            up = dirs[i].cross(side)
            verts += [pts[i] + (side * math.cos(TAU * j / n) + up * math.sin(TAU * j / n)) * rs[i] for j in range(n)]
        across = [(1 - abs(2 * j / n - 1)) * cover for j in range(n + 1)]
        for i in range(k if closed else k - 1):
            a, b = i * n, ((i + 1) % k) * n
            u0, u1 = along[i], along[i + 1] if i + 1 < k else along[i] + (pts[0] - pts[i]).length
            for j in range(n):
                q = (j + 1) % n
                polys.append(([a + j, a + q, b + q, b + j], [uv(u0, across[j]), uv(u0, across[j + 1]), uv(u1, across[j + 1]), uv(u1, across[j])], mat, True))
        if caps and not closed:
            for end, base in ((0, 0), (1, (k - 1) * n)):
                idx = [base + j for j in range(n)]
                rr = rs[-1] if end else rs[0]
                if rr < 1e-4:
                    continue
                uvs = [uv(rr * math.cos(TAU * j / n), 0.5 + rr * math.sin(TAU * j / n) / tall) for j in range(n)]
                polys.append((idx if end else idx[::-1], uvs if end else uvs[::-1], mat, False))
        self.put(verts, polys)

    def ring(self, strip, c, R, r, n=20, m=6, normal=(0, 1, 0)):
        c, q = Vector(c), Vector((0, 1, 0)).rotation_difference(Vector(normal))
        n = self.sides(n, 14 if n >= 24 else 8)  # wheels stay round from afar
        self.tube(strip, [c + q @ Vector((R * math.cos(TAU * i / n), 0, R * math.sin(TAU * i / n))) for i in range(n)], r, m, closed=True, least=3)

    def lathe(self, strip, profile, n=16, c=(0, 0, 0), normal=(0, 1, 0), caps=True, region=None, least=6):
        """Turns (radius, height) round an axis. With `region`, one printed sheet goes right round."""
        mat, uv, tall = ("street_print", None, 1) if region else self.strip(strip)
        R = self.region(region) if region else None
        n = self.sides(n, least)
        c, q = Vector(c), Vector((0, 1, 0)).rotation_difference(Vector(normal))
        ln = [0.0]
        for (r0, h0), (r1, h1) in zip(profile, profile[1:]):
            ln.append(ln[-1] + math.hypot(r1 - r0, h1 - h0))
        big = max(r for r, _ in profile)
        verts, polys = [], []

        turn = TAU / 4 if region else 0.0  # the lettering sits at a quarter and three quarters: front and back

        def T(j, i):
            if region:
                return R(j / n, ln[i] / ln[-1])
            v = ln[i] / tall
            v = v % 2
            return uv(TAU * big * j / n, v if v <= 1 else 2 - v)
        for r, h in profile:
            verts += [c + q @ Vector((-max(r, 0) * math.sin(TAU * j / n + turn), h, -max(r, 0) * math.cos(TAU * j / n + turn))) for j in range(n)]
        for i in range(len(profile) - 1):
            a, b = i * n, (i + 1) * n
            for j in range(n):
                k = (j + 1) % n
                if profile[i][0] <= 1e-6:
                    polys.append(([a + j, b + k, b + j], [T(j + .5, i), T(j + 1, i + 1), T(j, i + 1)], mat, True))
                elif profile[i + 1][0] <= 1e-6:
                    polys.append(([a + j, a + k, b + j], [T(j, i), T(j + 1, i), T(j + .5, i + 1)], mat, True))
                else:
                    polys.append(([a + j, a + k, b + k, b + j], [T(j, i), T(j + 1, i), T(j + 1, i + 1), T(j, i + 1)], mat, True))
        if caps:
            for i, rev in ((0, True), (len(profile) - 1, False)):
                if profile[i][0] > 1e-6:
                    idx = [i * n + j for j in range(n)]
                    uvs = [T(0, i)] * n
                    polys.append((idx[::-1] if rev else idx, uvs, mat, False))
        self.put(verts, polys)

    def ball(self, strip, c, r, n=12, squash=1.0):
        m = 3 if self.far else max(4, n // 2)
        self.lathe(strip, [(r * math.sin(math.pi * i / m), -r * squash * math.cos(math.pi * i / m)) for i in range(m + 1)], n, c, caps=False)

    def loft(self, strip, rings, caps=True):
        """Skins equal-length closed outlines."""
        mat, uv, tall = self.strip(strip)
        n = len(rings[0])
        verts = [Vector(p) for ring in rings for p in ring]
        polys, h = [], [0.0]
        for a, b in zip(rings, rings[1:]):
            h.append(h[-1] + (Vector(a[0]) - Vector(b[0])).length)
        per = [0.0]
        for j in range(n):
            per.append(per[-1] + (Vector(rings[0][(j + 1) % n]) - Vector(rings[0][j])).length)
        for i in range(len(rings) - 1):
            for j in range(n):
                k = (j + 1) % n
                polys.append(([i * n + j, i * n + k, (i + 1) * n + k, (i + 1) * n + j],
                              [uv(per[j], h[i] / tall), uv(per[j + 1], h[i] / tall), uv(per[j + 1], h[i + 1] / tall), uv(per[j], h[i + 1] / tall)], mat, True))
        if caps:
            for i, rev in ((0, True), (len(rings) - 1, False)):
                idx = [i * n + j for j in range(n)]
                x0, z0 = min(v[0] for v in rings[i]), min(v[2] for v in rings[i])  # laid flat from above
                uvs = [uv(rings[i][j][0] - x0, (rings[i][j][2] - z0) / tall) for j in range(n)]
                polys.append((idx[::-1] if rev else idx, uvs[::-1] if rev else uvs, mat, False))
        self.put(verts, polys)

    # --- Sheets ---------------------------------------------------------------------------
    def sheet(self, look, fn, nu, nv, both=True, cut=(0, 1, 0, 1)):
        """A surface fn(u, v) -> point, u left to right and v bottom to top as seen from its front.
        look: a printed region, or a strip (then laid by size)."""
        if look in PRINT:
            R, mat = self.region(look), "street_print"
            uv = lambda u, v: R(cut[0] + (cut[1] - cut[0]) * u, cut[2] + (cut[3] - cut[2]) * v)
        else:
            mat, S, tall = self.strip(look)
            w, h = (Vector(fn(1, 0.5)) - Vector(fn(0, 0.5))).length, (Vector(fn(0.5, 1)) - Vector(fn(0.5, 0))).length
            uv = (lambda u, v: S(u * w, v * min(1, h / tall))) if w >= h else (lambda u, v: S(v * h, u * min(1, w / tall)))
        nu, nv = (max(1, nu // 3), max(1, nv // 3)) if self.far else (nu, nv)
        verts = [Vector(fn(i / nu, j / nv)) for j in range(nv + 1) for i in range(nu + 1)]
        polys = []
        for j in range(nv):
            for i in range(nu):
                idx = [j * (nu + 1) + i, j * (nu + 1) + i + 1, (j + 1) * (nu + 1) + i + 1, (j + 1) * (nu + 1) + i]
                uvs = [uv(i / nu, j / nv), uv((i + 1) / nu, j / nv), uv((i + 1) / nu, (j + 1) / nv), uv(i / nu, (j + 1) / nv)]
                polys.append((idx, uvs, mat, True))
        self.put(verts, polys, closed=False)
        if both:  # a hair behind, so the two faces never fight
            back = []
            for j in range(nv + 1):
                for i in range(nu + 1):
                    u, v, e = i / nu, j / nv, 1e-3
                    p = Vector(fn(u, v))
                    du = Vector(fn(min(1, u + e), v)) - Vector(fn(max(0, u - e), v))
                    dv = Vector(fn(u, min(1, v + e))) - Vector(fn(u, max(0, v - e)))
                    back.append(p - du.cross(dv).normalized() * 0.002)
            self.put(back, [(idx[::-1], uvs[::-1], m, s) for idx, uvs, m, s in polys], closed=False)

    def sign(self, look, c, w, h, both=False, cut=(0, 1, 0, 1)):
        """A flat printed face at c, facing +Z."""
        x, y, z = c
        self.sheet(look, lambda u, v: (x + (u - 0.5) * w, y + (v - 0.5) * h, z), 1, 1, both, cut)

    def wrap(self, look, r, a0, a1, y0, y1, n=6, both=False):
        """A sheet bent round the Y axis from angle a0 to a1 (degrees, 0 = the front, + = to the right)."""
        if self.far:  # fewer, flatter pieces: keep their middles clear of the post beneath
            n = max(3, math.ceil(n / 2))
            r /= math.cos(math.radians(abs(a1 - a0)) / n / 2)
        def fn(u, v):
            a = math.radians(a0 + (a1 - a0) * u)
            return (r * math.sin(a), y0 + (y1 - y0) * v, r * math.cos(a))
        self.sheet(look, fn, n * 3 if self.far else n, 1, both)

    def wall(self, strip, w, h, t, holes, c=(0, 0, 0), ry=0.0):
        """An upright wall w x h with square holes (x0, x1, y0, y1), its foot's middle at c."""
        with self.at(*c, ry=ry):
            xs = sorted({-w / 2, w / 2, *(v for o in holes for v in o[:2])})
            for x0, x1 in zip(xs, xs[1:]):
                cuts = sorted((o[2], o[3]) for o in holes if o[0] < x1 - 1e-6 and o[1] > x0 + 1e-6)
                y = 0.0
                for a, b in cuts + [(h, h)]:
                    if a > y + 1e-6:
                        self.box(strip, ((x0 + x1) / 2, (y + a) / 2, 0), (x1 - x0, a - y, t))
                    y = b

    def count(self, part=None):
        return sum(len(i) - 2 for n, p in self.parts.items() if part in (None, n) for i, *_ in p.polys)
