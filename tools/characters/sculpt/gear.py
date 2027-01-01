"""What the city's services carry, modelled for whoever wears it while they are packed (pack.py): pockets, straps and patches cut
from the very cloth they lie on, so nothing floats or sinks; a duty belt closed round their own waist with everything on it;
badges, radio, microphone and its cord. Hard things are boxes, prisms and turned shapes with their edges rounded in Blender.

    blender -b --factory-startup --python-use-system-env -P gear.py -- kitfolder          paints the two materials (webbing, moulded polymer)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import ConvexHull, cKDTree

import clothes as K
import duty
import extras
import signs
from clothes import arm, clip, rims
from extras import sheet, tube
from field import normals, spline
from groom import smooth
from person import WOMAN

TAU = 2 * np.pi
TILE = dict(extras.TILE, web=20.0, poly=40.0)
# colours, linear
WEB, POLY, POLY2, STEEL_, CHROME, GOLD, GUN, GUN2 = (0.017, 0.017, 0.019), (0.020, 0.020, 0.022), (0.034, 0.034, 0.037), (0.19, 0.193, 0.20), (0.27, 0.275, 0.29), (0.42, 0.27, 0.075), (0.045, 0.046, 0.050), (0.018, 0.018, 0.019)
RUBBER, LEATHER, PALE = (0.013, 0.013, 0.014), (0.016, 0.015, 0.015), (0.60, 0.61, 0.58)


# ---- shapes ------------------------------------------------------------------------------------
def done(bm):
    bmesh.ops.triangulate(bm, faces=bm.faces[:]); bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:]); bm.verts.index_update(); V = np.array([v.co[:] for v in bm.verts]); T = np.array([[v.index for v in f.verts] for f in bm.faces]); bm.free()
    if np.einsum("ij,ij->i", np.cross(V[T[:, 0]], V[T[:, 1]]), V[T[:, 2]]).sum() < 0: T = T[:, ::-1]
    return V, T


def rbox(w, h, d, r=2.0, seg=3, at=(0, 0, 0), taper=(1, 1)):
    """A box w wide, h high, d deep round `at`, its edges rounded; taper: how wide and deep its foot is."""
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts: low = v.co.y < 0; v.co = Vector((v.co.x * w * (taper[0] if low else 1), v.co.y * h, v.co.z * d * (taper[1] if low else 1)))
    bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(r, 0.49 * min(w, h, d)), segments=seg, profile=0.5, affect="EDGES", clamp_overlap=True); V, T = done(bm); return V + np.array(at, float), T


def prism(outline, depth, r=1.2, seg=2, at=(0, 0, 0)):
    """An outline (x, y) as thick as `depth` in z, both its rims rounded."""
    bm = bmesh.new(); f = bm.faces.new([bm.verts.new((x, y, 0)) for x, y in outline]); bm.normal_update(); q = bmesh.ops.extrude_face_region(bm, geom=[f]); up = [v for v in q["geom"] if isinstance(v, bmesh.types.BMVert)]; [setattr(v, "co", v.co + Vector((0, 0, depth))) for v in up]
    flat = [e for e in bm.edges if abs(e.verts[0].co.z - e.verts[1].co.z) < 1e-6]
    if r: bmesh.ops.bevel(bm, geom=flat, offset=r, segments=seg, profile=0.5, affect="EDGES", clamp_overlap=True)
    V, T = done(bm); return V + np.array(at, float), T


def turned(profile, n=20, at=(0, 0, 0)):
    """A profile of (radius, height) turned round the y axis."""
    p = np.array(profile, float); a = np.linspace(0, TAU, n, endpoint=False); P = np.stack([p[:, :1] * np.cos(a), np.repeat(p[:, 1:], n, 1), p[:, :1] * np.sin(a)], -1).transpose(1, 0, 2); V, T = P.reshape(-1, 3), sheet(P, close_u=True)
    c = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]); T = T[np.linalg.norm(c, axis=1) > 1e-9]; out = (normals(V, T) * V * [1, 0, 1]).sum(); return V + np.array(at, float), T if out > 0 else T[:, ::-1]


def rounded(w, h, r, n=6):
    """A rectangle's outline with round corners."""
    P = []
    for cx, cy, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)): a = np.radians(a0 + np.linspace(0, 90, n)); P.append(np.column_stack([cx + r * np.cos(a), cy + r * np.sin(a)]))
    return np.vstack(P)


def turn(V, axis, deg, about=(0, 0, 0)):
    a = np.radians(deg); c, s = np.cos(a), np.sin(a); i, j = dict(x=(1, 2), y=(2, 0), z=(0, 1))[axis]; P = np.array(V, float) - about; Q = P.copy(); Q[:, i], Q[:, j] = P[:, i] * c - P[:, j] * s, P[:, i] * s + P[:, j] * c; return Q + about


def halved(R, T):
    """Every triangle into four, whatever is carried in the rows R going along."""
    e = np.sort(np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1); u, inv = np.unique(e, axis=0, return_inverse=True); m = inv.reshape(3, -1).T + len(R); a, b, c = T.T; return np.vstack([R, 0.5 * (R[u[:, 0]] + R[u[:, 1]])]), np.vstack([np.column_stack(q) for q in ((a, m[:, 0], m[:, 2]), (m[:, 0], b, m[:, 1]), (m[:, 2], m[:, 1], c), (m[:, 0], m[:, 1], m[:, 2]))])


def outline(P):
    """Signed distance to a closed outline, - inside."""
    A, B = P, np.roll(P, -1, 0)

    def f(x, y):
        q = np.column_stack([x, y]); e = B - A; w = q[:, None] - A[None]; t = np.clip((w * e).sum(-1) / (e * e).sum(-1), 0, 1); d = np.linalg.norm(w - e * t[..., None], axis=-1).min(1)
        cross = (A[None, :, 1] > q[:, None, 1]) != (B[None, :, 1] > q[:, None, 1]); xs = A[:, 0] + (q[:, None, 1] - A[:, 1]) / np.where(np.abs(e[:, 1]) < 1e-9, 1e-9, e[:, 1]) * e[:, 0]; return np.where(((xs > q[:, None, 0]) & cross).sum(1) % 2 == 1, -d, d)
    return f


# ---- short sleeves, and the skin what is worn hides --------------------------------------------------
CUT = 232.0


def bare_arm(c): return (np.abs(c[:, 0]) > 180) & (arm(c)[0] > CUT - 30)


def pattern(k, name, uv):
    """Where points of a garment were in its pattern, by their place in its texture. uv: v counted from the bottom, as in the kit's files."""
    U = k["cut_uv"].reshape(-1, 2) * 1000; F = np.arange(len(U)).reshape(-1, 3); tree = BVHTree.FromPolygons(np.column_stack([U, 0 * U[:, 0]]).tolist(), F.tolist()); X = k["cut_x"]; out = np.zeros((len(uv), 3)); Q = np.column_stack([np.asarray(uv) * 1000, np.zeros(len(uv))])
    for i, q in enumerate(Q.tolist()):
        p, _, f, _ = tree.find_nearest(q); a, b, c = U[F[f]]; M = np.column_stack([b - a, c - a]); s, t = np.linalg.solve(M, np.array(p[:2]) - a) if abs(np.linalg.det(M)) > 1e-9 else (0.33, 0.33); x = X[k["cut_f"][f]]; out[i] = x[0] * (1 - s - t) + x[1] * s + x[2] * t
    return out


def shortened(q, k):
    """The same shirt with its sleeves cut above the elbow and hemmed."""
    X = pattern(k, "", q["uv"]); l = arm(X)[0]; sl = np.abs(X[:, 0]) > 190; R = np.hstack([q["v"], q["n"], q["uv"], q["w"], q["col"], np.asarray(q["loose"])[:, None]]); f = np.where(sl, CUT - l, 50.0); sv = k["shell_v"]; sn = normals(sv, k["shell_f"]); inner = ((q["n"] * sn[cKDTree(sv).query(q["v"])[1]]).sum(1) < 0)
    T = q["t"][~(inner[q["t"]] & sl[q["t"]]).any(1)]; C, T = clip(np.hstack([R, f[:, None], l[:, None]]), T, f); n = R.shape[1]; r = rims(T); on = np.zeros(len(C), bool); on[np.unique(r)] = True; on &= (np.abs(C[:, n]) < 1e-6) & (np.abs(C[:, 0]) > 150)
    e = r[on[r].all(1)]; used, at = np.unique(e, return_inverse=True); at = at.reshape(-1, 2); rows = [C[used]]; base = len(C)                                     # the edge turned in: round the fold, then 22 mm back up inside
    U = np.sign(C[used, 0])[:, None] * [1, 0, 0] * 0.766 + np.array([0, -0.643, 0])
    for out, along in ((-0.9, 1.4), (-2.0, 1.0), (-2.6, -4.0), (-3.0, -22.0)): g = C[used].copy(); g[:, :3] += C[used, 3:6] * out + U * along; g[:, 3:6] = C[used, 3:6] * (1 if out > -1 else -1); g[:, n - 4:n - 1] *= 0.9 if out > -2.5 else 0.6; rows.append(g)
    F = [T]; m = len(used)
    for j in range(4):
        a = used if j == 0 else base + (j - 1) * m + np.arange(m); b = base + j * m + np.arange(m); F += [np.column_stack([a[at[:, 1]], a[at[:, 0]], b[at[:, 0]]]), np.column_stack([a[at[:, 1]], b[at[:, 0]], b[at[:, 1]]])]
    C = np.vstack([C] + rows[1:]); q = dict(q); q.update(v=C[:, :3], n=C[:, 3:6] / np.maximum(np.linalg.norm(C[:, 3:6], axis=1, keepdims=True), 1e-9), uv=C[:, 6:8], w=C[:, 8:n - 4], col=C[:, n - 4:n - 1], loose=C[:, n - 1], t=np.vstack(F)); return q


GLOVED = dict(medic=532.0, winter=548.0, winter_sgt=548.0, turnout=548.0, turnout_lt=548.0, tactical=548.0)


def covers(what, V, T, C):
    """Triangles of skin that gloves hide."""
    if what not in GLOVED: return np.zeros(len(T), bool)
    c = V[T].mean(1); hid = (np.abs(c[:, 0]) > 300) & (arm(c)[0] > GLOVED[what] + 10)
    if what == "tactical": hid |= (c[:, 1] > 1500) & (np.abs(c[:, 0]) < 110) & ((duty.box(c[:, 0], c[:, 1], 0, 1687, 66, 24, 20) > 7) | (c[:, 2] < 15))
    return hid


# ---- fitting ------------------------------------------------------------------------------------------
extras.TILE.update(web=TILE["web"], poly=TILE["poly"])


class Kit:
    def __init__(self, who, what, worn, skin, bones, folder):
        self.who, self.what, self.bones, self.out, self.folder, self.skin = who, what, bones, [], folder, skin; self.cloth, self.npz = {}, {}; self.parts = worn
        for name, V, N, uv, W, T, col in worn:
            g = name.split("/")[-1].split(".")
            if name.endswith("/jeans"): self.cloth["legs"] = (name.split("/")[0], V, N, uv, W, T, np.broadcast_to(np.asarray(col, float), (len(V), 3)))
            if len(g) > 1 and g[0] == g[1]: self.cloth[g[0]] = (name.split("/")[0], V, N, uv, W, T, np.broadcast_to(np.asarray(col, float), (len(V), 3)))
        self.trunk = extras.Worn([(V, T, W) for name, V, N, uv, W, T, col in worn if "shoes" not in name and "laces" not in name and "/blazer" not in name] + ([(skin[0], skin[3], skin[2])] if what[:9] == "detective" else []), bones); self._x = {}

    def bone(self, **w):
        r = np.zeros((1, len(self.bones)))
        for n, v in w.items(): r[0, self.bones.index(n)] = v
        return r / r.sum()

    def X(self, g):
        """(rows of everything about a garment's outer side, triangles)"""
        if g == "legs" and g not in self._x:                                                     # trousers are laid out by where they are
            layer, V, N, uv, W, T, col = self.cloth[g]; fn = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]); c = V[T].mean(1); o = (c - np.column_stack([np.sign(c[:, 0]) * 100, c[:, 1], np.full(len(c), -8.0)])) * [1, 0, 1]; self._x[g] = (np.hstack([V, N, uv, col, V, W]), T[(fn * o).sum(1) > 0])
        if g not in self._x:
            layer, V, N, uv, W, T, col = self.cloth[g]; k = self.npz.setdefault(g, np.load(os.path.join(self.folder, g + ".npz"), allow_pickle=True)); X = pattern(k, g, np.asarray(uv) * [1, -1] + [0, 1]); sv = k["shell_v"]; sn = normals(sv, k["shell_f"]); j = cKDTree(sv).query(V)[1]; fn = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]); fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-9)
            T = T[(fn * sn[j[T[:, 0]]]).sum(1) > 0]; self._x[g] = (np.hstack([V, N, uv, col, X, W]), T)
        return self._x[g]

    def put(self, name, layer, V, N, uv, W, T, col, lin=True):
        """layer: metal, or a texture of the kit. col: linear unless it was already turned."""
        e = np.linalg.norm(np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]), axis=1); T = T[e > 1e-5]; col = np.broadcast_to(np.asarray(col, float), (len(V), 3)); u, inv = np.unique(T, return_inverse=True); W = np.broadcast_to(W, (len(V), len(self.bones)))
        self.out.append((("metal" if layer == "metal" else "lens" if layer == "lens" else "cloth:" + layer) + "/x" + name, V[u], N[u], np.asarray(uv, float)[u] if uv is not None else np.zeros((len(u), 2)), W[u], inv.reshape(-1, 3), np.clip(col[u], 0, 4) ** (1 / 2.2 if lin else 1)))

    def solid(self, name, mat, V, T, col, W, local=None, N=None):
        """A hard thing: its texture laid on from the three sides. local: the same points before they were put in place."""
        N = normals(V, T) if N is None else N
        if mat in ("metal", "lens"): return self.put(name, mat, V, N, None, W, T, col)
        L = V if local is None else local; fn = np.abs(np.cross(L[T[:, 1]] - L[T[:, 0]], L[T[:, 2]] - L[T[:, 0]])); ax = np.argmax(fn, 1); key = np.column_stack([T.reshape(-1), np.repeat(ax, 3)]); u, inv = np.unique(key, axis=0, return_inverse=True); i, a = u[:, 0], u[:, 1]
        uv = np.where((a == 0)[:, None], L[i][:, [2, 1]], np.where((a == 1)[:, None], L[i][:, [0, 2]], L[i][:, [0, 1]])) / TILE[mat]; col = np.broadcast_to(np.asarray(col, float), (len(V), 3))[i]; W = np.broadcast_to(W, (len(V), len(self.bones)))[i]; self.put(name, "x" + mat, V[i], N[i], uv, W, inv.reshape(-1, 3), col)

    # ---- cloth on cloth
    def lift(self, g, f, up, name, layer=None, uv=None, col=None, sub=1, sink=0.5, shade=1.0, keep=None, even=0):
        """The part of garment g where f(pattern points) < 0, raised by `up` mm, with its edge turned down to the cloth."""
        R, T = self.X(g); n = R.shape[1]; d = f(R[:, 11:14]); T = T[d[T].min(1) < 22]
        if keep is not None: T = T[keep(R)[T].all(1)]
        u, inv = np.unique(T, return_inverse=True); A, T = R[u], inv.reshape(-1, 3)
        for _ in range(sub): A, T = halved(A, T)
        d = f(A[:, 11:14]); A, T = clip(A, T, -d)
        if not len(T): print("nothing of", name); return None
        w, inv = np.unique(np.round(A[:, :3], 3), axis=0, return_inverse=True); inv = inv.reshape(-1); r = rims(inv[T]); first = np.zeros(len(w), int); first[inv[::-1]] = np.arange(len(A))[::-1]; r = first[r]
        if even:                                                                                 # its outline runs clean, and the cloth over it lies calm
            u, e = np.unique(r, return_inverse=True); e = e.reshape(-1, 2); P = A[u, :3].copy(); nb = np.maximum(np.bincount(e.reshape(-1), minlength=len(u)), 1)[:, None]
            for q in range(even): m = np.zeros_like(P); np.add.at(m, e[:, 0], P[e[:, 1]]); np.add.at(m, e[:, 1], P[e[:, 0]]); P = P + (0.5 if q % 2 == 0 else -0.51) * (m / nb - P)
            dist, i = cKDTree(A[u, :3]).query(A[:, :3], k=min(5, len(u))); wt = 1 / (dist + 0.3) ** 2; wt /= wt.sum(1, keepdims=True); A = A.copy(); A[:, :3] += ((P - A[u, :3])[i] * wt[..., None]).sum(1) * (1 - smooth(dist[:, 0], 0, 14))[:, None]
            dist, i = cKDTree(A[:, :3]).query(A[:, :3], k=min(40, len(A))); A[:, 3:6] = (A[i, 3:6] * np.exp(-(dist / 7.0) ** 2)[..., None]).sum(1)
        N = A[:, 3:6] / np.linalg.norm(A[:, 3:6], axis=1, keepdims=True); top = A[:, :3] + N * (up(A[:, 11:14])[:, None] if callable(up) else up); b = np.unique(r); at = np.full(len(A), -1); at[b] = np.arange(len(b)); s = np.zeros((len(A), 3)); q = np.cross(A[r[:, 1], :3] - A[r[:, 0], :3], N[r[:, 0]]); np.add.at(s, r[:, 0], q); np.add.at(s, r[:, 1], q); s = s[b] / np.maximum(np.linalg.norm(s[b], axis=1, keepdims=True), 1e-9)
        Vs = np.vstack([top, top[b] + s * 0.25 - N[b] * 0.25, A[b, :3] + s * 0.35 - N[b] * sink]); Ns = np.vstack([N, N[b] * 0.5 + s * 0.85, s]); m, k = len(A), len(b); i = at[r]; F = [T]
        for lo, hi in ((lambda q: r[:, q], lambda q: m + i[:, q]), (lambda q: m + i[:, q], lambda q: m + k + i[:, q])): F += [np.column_stack([lo(1), lo(0), hi(0)]), np.column_stack([lo(1), hi(0), hi(1)])]
        Ns /= np.linalg.norm(Ns, axis=1, keepdims=True); rows = np.vstack([A, A[b], A[b]]); col = rows[:, 8:11] * shade if col is None else np.broadcast_to(np.asarray(col, float), (len(rows), 3)) ** (1 / 2.2)
        self.put(name, layer or self.cloth[g][0][6:], Vs, Ns, rows[:, 6:8] if uv is None else uv(rows[:, 11:14]), rows[:, 14:], np.vstack(F), col, lin=False); return rows

    def sign(self, g, cell, chart, shape=None, up=1.1, name=None, sub=1, grow=1.0):
        """Something from the sheet sewn on. chart(pattern points) -> x right, y up from its middle, mm, 1e3 where it isn't."""
        w, h = signs.CELLS[cell]; f = outline(shape * grow) if shape is not None else lambda x, y: duty.box(x, y, 0, 0, w / 2 * grow, h / 2 * grow, 1.0); return self.lift(g, lambda X: f(*chart(X).T), up, name or cell, "xsigns", lambda X: signs.uv(cell, *(chart(X) / grow).T), (1, 1, 1), sub)

    def spot(self, g, x, y, wide=26.0, front=True):
        """A place on the front (or back) of a garment: middle, right, up, out, weights."""
        R, T = self.X(g); ok = ((R[:, 13] > 0) == front) & (np.abs(R[:, 11] - x) < 90); d = np.hypot(R[:, 11] - x, R[:, 12] - y) + 1e3 * ~ok; w = np.exp(-(d / wide) ** 2); w /= w.sum(); p = R[np.argsort(d)[:8]]; q = 1 / (d[np.argsort(d)[:8]] + 1); at = (p[:, :3] * q[:, None]).sum(0) / q.sum(); o = (R[:, 3:6] * w[:, None]).sum(0); return self.frame(at, o) + ((R[:, 14:] * w[:, None]).sum(0),)

    @staticmethod
    def frame(at, o, up=(0, 1.0, 0)):
        o = np.asarray(o, float) / np.linalg.norm(o); r = np.cross(up, o); r /= np.linalg.norm(r); return np.asarray(at, float), r, np.cross(o, r), o

    @staticmethod
    def place(fr, P): return fr[0] + P[:, :1] * fr[1] + P[:, 1:2] * fr[2] + P[:, 2:3] * fr[3]

    def seat(self, fr, P, gap=1.0, most=0.30, tree=None):
        """Leans and lifts a rigid thing until its back clears what is under it. -> the points moved, still local."""
        tree = tree or self.trunk; lo = P[P[:, 2] < P[:, 2].min() + 6]; lo = lo[np.linspace(0, len(lo) - 1, min(len(lo), 60)).astype(int)]; z, y = [], []
        for p in lo:
            a = self.place(fr, np.array([[p[0], p[1], 130.0]]))[0]; q = tree.ray(a, -fr[3])
            if q: z.append(130 - np.linalg.norm(q[0] - a) - p[2]); y.append(p[1])
        if not z: return P
        z, y = np.array(z), np.array(y); best = min(((lambda o: ((o + b * -y - z).mean(), b, o))((z + b * y).max()) for b in np.linspace(0, most, 13)), key=lambda q: q[0]); _, b, o = best; Q = np.array(P, float); Q[:, 2] += max(o, 0) + gap - b * P[:, 1]; return Q

    def mount(self, name, fr, W, pieces, gap=1.0, most=0.30, seat=True, tree=None):
        """pieces: (suffix, material, V, T, colour); all moved together as one rigid thing."""
        n = np.cumsum([0] + [len(p[2]) for p in pieces]); P = np.vstack([p[2] for p in pieces]); Q = self.seat(fr, P, gap, most, tree) if seat else P; G = self.place(fr, Q)
        for (s, mat, V, T, col), a, b in zip(pieces, n[:-1], n[1:]): self.solid(name + s, mat, G[a:b], T, col, W, V)
        return Q, G, n

    # ---- the belt
    def ring(self, y0, half, n=160, over=0.8, soft=3.0):
        """The outline of whatever is worn at a height: a belt spans hollows. -> angles, radius there, how much it widens downwards, its middle."""
        c = np.array([0, 0, -8.0]); az = np.linspace(0, TAU, n, endpoint=False); ys = np.linspace(y0 - half, y0 + half, 7); R = []
        for y in ys:
            hit = []
            for a in az: d = np.array([np.sin(a), 0, np.cos(a)]); q = self.trunk.ray(c + [0, y, 0] + d * 420, -d); hit.append(q[0][[0, 2]] if q else None)
            P = np.array([h for h in hit if h is not None]) - c[[0, 2]]; e = ConvexHull(P).equations; D = np.column_stack([np.sin(az), np.cos(az)]); k = D @ e[:, :2].T; R.append(np.where(k > 1e-6, -e[:, 2] / np.maximum(k, 1e-6), 1e9).min(1))
        R = np.array(R); slope = np.polyfit(ys - y0, R, 1)[0]; slope = gaussian_filter1d(slope, 5, mode="wrap"); r = gaussian_filter1d((R - slope * (ys - y0)[:, None]).max(0), soft, mode="wrap") + over; r += max(0.0, ((R - slope * (ys - y0)[:, None]).max(0) - r).max()); return az, r, slope, c + [0, y0, 0]

    def belt(self, y0, half, thick, mat, col, name="belt", W=None, rise=0.0):
        """Closes a belt round the waist and remembers it, for what hangs on it."""
        az, r, sl, c = self.ring(y0, half); D = np.stack([np.sin(az), 0 * az, np.cos(az)], -1); tall = y0 + rise * np.cos(az); prof = np.array([(-1, 0), (-1, .55), (-.95, .88), (-.86, 1), (-.45, 1.02), (0, 1.02), (.45, 1.02), (.86, 1), (.95, .88), (1, .55), (1, 0), (0, -.1), (-1, 0)])
        G = np.stack([c * [1, 0, 1] + D * (r + sl * a * half + b * thick)[:, None] + np.column_stack([0 * az, tall + a * half, 0 * az]) for a, b in prof], 1); G = np.vstack([G, G[:1]]); V = G.reshape(-1, 3); T = sheet(G); T = T if (normals(V, T) * (V - c)).sum() > 0 else T[:, ::-1]
        if W is None: W = self.trunk.weights(c * [1, 0, 1] + D * r[:, None] + [0, y0, 0], 60, 40.0); W = gaussian_filter1d(W, 8, axis=0, mode="wrap"); W[:, :] = 0.5 * W + 0.5 * self.bone(Pelvis=1)
        m = len(prof); along = np.r_[0, np.cumsum(np.linalg.norm(np.diff(G[:, 5], axis=0), axis=1))]; along *= np.round(along[-1] / TILE[mat]) * TILE[mat] / along[-1]; uv = np.stack([np.repeat(along[:, None], m, 1), np.repeat(prof[None, :, 0] * half + prof[None, :, 1] * thick * 0.5, len(G), 0)], -1).reshape(-1, 2) / TILE[mat]
        shade = np.tile(np.array([.7, .8, .9, 1, 1, 1, 1, 1, .9, .8, .7, .6, .7])[None, :, None] * np.asarray(col), (len(G), 1, 1)).reshape(-1, 3); self.put(name, "x" + mat, V, normals(V, T), uv, np.repeat(np.vstack([W, W[:1]]), m, 0), T, shade); self.ringed = dict(az=az, r=r + thick, c=c, W=W, y=tall, half=half, sl=sl, thick=thick); return self.ringed

    def at(self, deg, dy=0.0):
        """A place on the belt: degrees from the buckle, + to the wearer's left. -> frame, weights."""
        b = self.ringed; a = np.radians(deg) % TAU; i = lambda v: np.interp(a, np.r_[b["az"], TAU], np.r_[v, v[:1]]); p = lambda a: b["c"] + np.array([np.sin(a), 0, np.cos(a)]) * np.interp(a % TAU, np.r_[b["az"], TAU], np.r_[b["r"], b["r"][:1]]) + [0, np.interp(a % TAU, np.r_[b["az"], TAU], np.r_[b["y"], b["y"][:1]]) - b["y"].mean() + b["y"].mean() - b["c"][1], 0]                  # noqa: E731
        t = p(a + 0.05) - p(a - 0.05); o = np.cross(t * [1, 0, 1], [0, 1.0, 0]); o = o if o @ np.array([np.sin(a), 0, np.cos(a)]) > 0 else -o; j = int(round(a / TAU * len(b["az"]))) % len(b["az"]); return self.frame(p(a) + [0, dy, 0], o), b["W"][j]

    # ---- the things on it. Local: x to the viewer's right, y up from the belt's middle, z out of it
    def holster(self, deg, name="holster", drop=34.0, W=None, fr=None):
        """A duty holster with the pistol in it, grip up and back; the pistol is a part of its own."""
        f, w = self.at(deg) if fr is None else (fr, W); back = -1.0 if (f[1] @ np.array([0, 0, 1.0])) > 0 else 1.0; m = np.array([back, 1, 1]); y = -drop
        side = np.array([(-16, 34), (18, 34), (22, 20), (23, -40), (19, -112), (13, -122), (-9, -122), (-15, -112), (-21, -52), (-24, -8), (-22, 20)], float); P = []
        flip = lambda V, T: (V * m, T if back > 0 else T[:, ::-1])                                                                     # noqa: E731
        out = spl(side, 44); P.append(("Body", "poly", *flip(*prism(out * [-1, 1], 35, 4.5, 3, (0, y, 9))), POLY));
        P.append(("Seam", "poly", *flip(*prism(spl(side * [1.13, 1.02] + [0, 1], 44) * [-1, 1], 4.5, 1.6, 2, (0, y, 24.5))), POLY2))                                                      # the two halves meet in a flange
        P.append(("Loop", "web", *rbox(62, 66, 7, 2.5, 3, (0, 0, 4.0)), WEB)); P.append(("Hang", "poly", *rbox(46, 44 + drop, 6, 2.4, 3, (0, -drop * 0.55, 8.5)), POLY2)); P += [("Screw%d" % j, "metal", *turn3(turned([(0, 1.6), (2.6, 1.6), (3.2, 0.8), (3.2, 0)], 12), (sx, -drop * 0.8 + sy, 11.6)), STEEL_) for j, (sx, sy) in enumerate(((-16, 8), (16, 8)))]
        P.append(("Hood", "poly", *flip(*rbox(15, 12, 40, 3.5, 3, (-11, y + 42, 26.5))), POLY)); P.append(("Strap", "web", *flip(*rbox(9, 46, 2.4, 1.0, 2, (-3, y + 20, 45.6))), WEB)); P.append(("Snap", "metal", *turn3(turned([(0, 2.6), (3.5, 2.2), (5.2, 0.9), (5.4, 0)], 16), (-3 * back, y + 6, 46.4)), GUN))
        # the pistol: muzzle down, its grip to the back
        gun = lambda V, T: flip(V, T)                                                                                                  # noqa: E731
        slide = [(-13, 52), (12.5, 52), (14, 50), (14, -20), (-13, -20)]; P.append(("PistolSlide", "metal", *gun(*prism(np.array(slide)[::-1] * [-1, 1] * 1.0, 25, 2.6, 2, (0, y, 14))), GUN))
        P += [("PistolRib%d" % j, "metal", *gun(*rbox(17, 1.5, 26.2, 0.5, 1, (-1, y + 48 - 3.4 * j, 26.5))), GUN2) for j in range(5)]; P.append(("PistolSight", "metal", *gun(*rbox(6.5, 5.5, 16, 1.0, 2, (-15, y + 47, 26.5))), GUN2))
        grip = spl(np.array([(13, 56), (22, 60), (30, 56), (44, 50), (74, 42), (83, 40), (86, 30), (84, 8), (72, 6), (48, 12), (35, 14), (28, 8), (14, 6), (11, 30)], float), 64); P.append(("PistolGrip", "poly", *gun(*prism(grip, 27, 7.0, 4, (0, y, 13))), GUN2)); P.append(("PistolPlate", "poly", *gun(*rbox(9, 40, 29, 2.5, 3, (86, y + 22, 26.5))), POLY2))
        P.append(("PistolPad", "poly", *gun(*prism(spl(np.array([(36, 46), (70, 38), (78, 34), (77, 14), (68, 11), (48, 17), (38, 19)], float), 40), 29.4, 1.6, 2, (0, y, 11.8))), (0.026, 0.026, 0.028))); return self.mount(name, f, w, [p for p in P if p], gap=0.6, most=0.16)

    def pouch(self, deg, w, h, d, name, lid=0.48, mat="web", col=WEB, dy=-8.0, snap=True, n=1):
        """A lidded pouch, or n of them side by side on one back."""
        f, W = self.at(deg); P = [("Back", mat, *rbox(w * n + 6 * (n - 1) + 4, max(h, 60), 5, 2, 2, (0, min(dy, 0) * 0.5, 3.0)), col)]
        for j in range(n):
            x = (j - (n - 1) / 2) * (w + 5); P.append(("Box%d" % j, mat, *rbox(w, h, d, min(6.0, d * 0.3), 4, (x, dy, 4 + d / 2), (0.94, 0.90)), np.array(col) * 0.92)); top = dy + h / 2; lh = h * lid
            prof = np.array([(top - 6, 1.0), (top + 1.5, 2.5), (top + 3.2, 7), (top + 3.0, d - 1), (top - 1.5, d + 6.2), (top - 8, d + 7.2), (top - lh + 8, d + 7.4), (top - lh, d + 6.6)]); prof = spline3(prof, 26); xs = np.r_[-1, -0.97, np.linspace(-0.9, 0.9, 11), 0.97, 1]
            G = np.stack([np.column_stack([np.full(len(prof), x + q * (w / 2 + 1.2)), prof[:, 0] + np.where(np.arange(len(prof)) > 18, 1, 0) * 4.5 * np.abs(q) ** 3, prof[:, 1] - (1.6 if abs(q) > 0.99 else 0.3 if abs(q) > 0.95 else 0)]) for q in xs]); P.append(("Lid%d" % j, mat, *slab(G, 2.2), col))
            if snap: P.append(("Snap%d" % j, "metal", *turn3(turned([(0, 2.4), (3.4, 2.0), (5.0, 0.8), (5.2, 0)], 16), (x, top - lh + 10, d + 7.4)), GUN))
        return self.mount(name, f, W, P, most=0.18)

    def radio(self, deg, name="radio"):
        """A hand radio in a cradle: knobs and a stub aerial on top, a grille, a small dark display, keys."""
        f, W = self.at(deg); d = 30.0; y = 18.0; P = [("Cradle", "web", *rbox(62, 74, d + 9, 7, 4, (0, -10, d / 2 + 6)), WEB), ("Loop", "web", *rbox(50, 62, 6, 2.5, 3, (0, 0, 3)), WEB), ("Body", "poly", *rbox(54, 118, d, 5, 3, (0, y + 10, d / 2 + 6), (0.97, 0.95)), POLY), ("Strap", "web", *rbox(13, 3, d + 12, 1.2, 2, (-6, y + 69, d / 2 + 6)), WEB), ("StrapF", "web", *rbox(13, 54, 2.4, 1.0, 2, (-6, y + 43, d + 11.2)), WEB)]
        P += [("Grille%d" % j, "poly", *rbox(26, 1.6, 1.6, 0.6, 1, (11, y + 44 - 4.4 * j, d + 6.4)), POLY2) for j in range(5)]; P.append(("Aerial", "poly", *turned([(0, 0), (6.5, 0), (6.5, 12), (5.0, 16), (4.6, 60), (3.8, 88), (2.4, 91), (0, 91.5)], 16, (17, y + 68, d / 2 + 4)), RUBBER)); P += [("Knob%d" % j, "poly", *turned([(0, 0), (r, 0), (r, h_), (r - 1.2, h_ + 1.2), (0, h_ + 1.2)], 14, (x, y + 68, d / 2 + 6)), POLY2) for j, (x, r, h_) in enumerate(((-17, 6.5, 13), (-2, 5, 9)))]
        P.append(("Plug", "poly", *rbox(10, 26, 16, 2.5, 3, (-30, y + 44, d / 2 + 6)), POLY2)); Q, G, n = self.mount(name, f, W, P, most=0.16); i = [p[0] for p in P].index("Plug"); self.plug = (G[n[i]:n[i + 1]].mean(0) + np.array([0, -12, 0]), W); return Q

    def torch(self, deg, name="torch"):
        f, W = self.at(deg); self.mount(name, f, W, [("Loop", "web", *rbox(36, 62, 6, 2.5, 3, (0, 0, 3)), WEB), ("Sleeve", "web", *turned([(0, -44), (13, -44), (17, -41), (17.6, 20), (16, 22), (0, 22)], 20, (0, 0, 22)), WEB), ("Body", "metal", *turned([(0, 15), (13, 15), (13, 31), (14, 33), (14, 36), (12.6, 38), (12.6, 50), (15.6, 56), (16.2, 70), (15.2, 72), (13.5, 72), (13.2, 69), (0, 68)], 24, (0, 0, 22)), (0.028, 0.028, 0.031))], most=0.14)

    def keeper(self, deg):
        f, W = self.at(deg); h = self.ringed["half"] * 2; self.mount("keeper%d" % int(deg % 360), f, W, [("", "web", *rbox(17, h + 7, 3.2, 1.3, 2, (0, 0, 1.2)), np.array(WEB) * 1.25), ("S0", "metal", *turn3(turned([(0, 2.0), (3.0, 1.7), (4.4, 0.6), (4.6, 0)], 14), (0, 10, 2.8)), GUN), ("S1", "metal", *turn3(turned([(0, 2.0), (3.0, 1.7), (4.4, 0.6), (4.6, 0)], 14), (0, -10, 2.8)), GUN)], seat=False)

    def buckle(self, col=POLY2, mat="poly"):
        f, W = self.at(0); h = self.ringed["half"] * 2; self.mount("buckle", f, W, [("Base", mat, *rbox(74, h + 5, 7, 3.0, 3, (0, 0, 2.0)), col), ("Tongue", mat, *rbox(40, h - 7, 5, 2.4, 3, (0, 0, 6.2)), np.array(col) * 0.8), ("KeyL", mat, *rbox(9, 20, 5, 2, 3, (29, 0, 5.4)), np.array(col) * 1.3), ("KeyR", mat, *rbox(9, 20, 5, 2, 3, (-29, 0, 5.4)), np.array(col) * 1.3)], seat=False)

    # ---- on the chest
    def badge(self, fr, W, cell="seal_police", metal=CHROME, size=0.86, clip_=True, name="badge"):
        """A struck metal shield: a raised rim, rays, a painted seal, the city's name on a bar."""
        P0 = signs.smooth_line(signs.polygon("badge"), 72) * size; dome = lambda V, h=4.5: V + np.column_stack([0 * V[:, 0], 0 * V[:, 0], h * (1 - np.clip((V[:, 0] / (30 * size)) ** 2 * 0.8 + (V[:, 1] / (42 * size)) ** 2 * 0.6, 0, 1))]); P = []                   # noqa: E731
        rows = np.stack([np.column_stack([P0 * q, np.full(len(P0), z)]) for q, z in ((1.0, 0.0), (1.0, 1.6), (0.985, 2.3), (0.95, 2.5), (0.925, 2.2), (0.91, 1.5), (0.7, 1.5), (0.45, 1.5), (0.2, 1.5), (0.0, 1.5))], 1); a = np.arctan2(P0[:, 0], P0[:, 1]); rows[:, 6:8, 2] += 0.55 * np.sign(np.cos(a * 24))[:, None]; V = dome(rows.reshape(-1, 3)); T = sheet(rows, close_u=True); T = T if (normals(V, T)[:, 2]).sum() > 0 else T[:, ::-1]; P.append(("", "metal", V, T, metal))
        place = self.place; r0 = 17.0 * size; t = np.linspace(0, TAU, 49); rr = np.array([0, .25, .5, .75, .93, 1.0, 1.06, 1.06]); zz = np.array([3.4, 3.4, 3.3, 3.2, 3.1, 3.0, 2.2, 0.5]); D = np.stack([np.column_stack([r0 * q * np.sin(t), r0 * q * np.cos(t) - 2 * size, np.full(49, z)]) for q, z in zip(rr, zz)], 1); dv = dome(D.reshape(-1, 3)); dt = sheet(D); dt = dt if normals(dv, dt)[:, 2].sum() > 0 else dt[:, ::-1]; fl = D.reshape(-1, 3); q = self.seat(fr, np.vstack([V, dv]), 0.6, 0.25); back = q - np.vstack([V, dv])
        G = place(fr, q); self.solid(name, "metal", G[:len(V)], T, metal, W); g = G[len(V):]; self.put(name + "Seal", "xsigns", g, normals(g, dt), signs.uv(cell, fl[:, 0] / r0 * 19, (fl[:, 1] + 2 * size) / r0 * 19), W, dt, (1, 1, 1))
        x = np.linspace(-1, 1, 15); yb = np.array([-1, -1, -.8, 0, .8, 1, 1]); zb = np.array([0, 1.7, 2.3, 2.5, 2.3, 1.7, 0]) + 2.0; B = np.stack([np.column_stack([np.full(7, 21.5 * size * u_), (22 + 4.8 * yb - 2.0 * u_ * u_) * size, zb]) for u_ in x]); bv = dome(B.reshape(-1, 3)); bt = sheet(B); bt = bt if normals(bv, bt)[:, 2].sum() > 0 else bt[:, ::-1]; shift = back[0] * 0; off = self.seat(fr, V, 0.6, 0.25) - V; k = np.linalg.norm(bv[:, None, :2] - V[None, :, :2], axis=-1).argmin(1); bv = bv + off[k] + shift; g = place(fr, bv); l = B.reshape(-1, 3); self.put(name + "Bar", "xsigns", g, normals(g, bt), signs.uv("bar_top", l[:, 0] / (21.5 * size) * 22, (l[:, 1] / size - 22 + 2.0 * (l[:, 0] / (21.5 * size)) ** 2) / 4.8 * 4.8), W, bt, (0.8, 0.8, 0.8) if metal == CHROME else (1.0, 0.80, 0.42))

    def mic(self, g, x, y, cord=True):
        """The speaker microphone clipped to a shoulder strap, and its coiled cord down to the radio."""
        fr = self.spot(g, x, y, 22); W = fr[4]; fr = fr[:4]; P = [("", "poly", *rbox(48, 68, 21, 6, 4, (0, 0, 13), (0.86, 0.9)), POLY), ("Ring", "poly", *turn3(turned([(0, 1.2), (15, 1.2), (15, 2.2), (17.5, 2.0), (18.5, 0)], 28), (0, 10, 23.4)), POLY2), ("Key", "poly", *rbox(5, 30, 12, 2, 3, (24.5, 4, 13)), POLY2), ("Clip", "metal", *rbox(18, 42, 5, 1.6, 2, (0, 8, 2.5)), GUN), ("Foot", "poly", *turned([(0, -10), (5.5, -10), (6.5, 2), (0, 2)], 12, (0, -34, 13)), RUBBER)]
        P += [("Slot%d" % j, "poly", *rbox(2.0 * np.sqrt(max(13 ** 2 - (4.3 * (j - 2.5)) ** 2, 9)), 1.7, 1.4, 0.5, 1, (0, 10 + 4.3 * (j - 2.5), 24.7)), GUN2) for j in range(6)]; Q, G, n = self.mount("mic", fr, W, P, most=0.35); foot = G[n[4]:n[5]]; a = foot[np.argsort(foot[:, 1])[:8]].mean(0)
        if not cord: return
        b, _ = self.plug; way, s = [a], np.sign(x); ang = lambda p: np.arctan2(p[0], p[2] + 8); a0, a1 = ang(a), ang(b)                                                                                                    # noqa: E731
        for t in np.linspace(0.05, 0.93, 30): u = a0 + (a1 - a0) * smooth(np.array(t), 0.25, 1.0) + s * 0.05 * np.sin(np.pi * t); yy = a[1] + (b[1] - a[1]) * t; d = np.array([np.sin(u), 0, np.cos(u)]); q = self.trunk.ray(np.array([0, yy, -8.0]) + d * 420, -d); way.append(q[0] + d * 7.0 if q else way[-1])
        P = spline(np.array(way + [b]), 12); P = gaussian_filter1d(P, 9, axis=0, mode="nearest"); P[0], P[-1] = a, b; L = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; at = lambda q: np.column_stack([np.interp(q, L, P[:, j]) for j in range(3)])                                                 # noqa: E731
        end = L[-1]; turns_ = (end * 0.72 - 24) / 4.6; q = np.r_[np.linspace(0, 24, 8)[:-1], np.linspace(24, end * 0.72, int(turns_ * 9)), np.linspace(end * 0.72, end, 22)[1:]]; c = at(q); tan = np.gradient(at(np.linspace(0, end, 200)), axis=0); tan = np.column_stack([np.interp(q, np.linspace(0, end, 200), tan[:, j]) for j in range(3)]); tan /= np.linalg.norm(tan, axis=1, keepdims=True); o = c - [0, 0, -8]; o[:, 1] = 0; o -= tan * (o * tan).sum(1, keepdims=True); o /= np.linalg.norm(o, axis=1, keepdims=True); e = np.cross(tan, o)
        ph = np.clip((q - 24) / 4.6, 0, turns_) * TAU; r = 4.3 * smooth(q, 20, 30) * (1 - smooth(q, end * 0.72 - 6, end * 0.72)); C = c + (o * np.cos(ph)[:, None] + e * np.sin(ph)[:, None]) * r[:, None]; V, T = tube(C, 1.35, U=o, k=5); w = self.trunk.weights(c, 24, 14.0); i = np.repeat(np.r_[0, np.arange(len(C)), len(C) - 1], 6); t = np.maximum(1 - q / 50, 0)[:, None]; u = np.maximum(1 - (end - q) / 60, 0)[:, None]; w = w * (1 - t) + W * t; w = w * (1 - u) + self.plug[1] * u; self.solid("cord", "poly", V, T, RUBBER, w[i])

    # ---- what every uniform shirt has
    def shirt(self, g="uniform", sleeves=True, straps=True):
        fr = lambda X: 1e3 * ((X[:, 2] < 0) | (np.abs(X[:, 0]) > 185)); pk = duty.POCKET; flat = lambda X: duty.pocket(X[:, 0], X[:, 1]) + fr(X)                                  # noqa: E731
        if g == "uniform" and self.what != "detective_tie":                                      # the top button open on a black undershirt
            y0, y1 = (1440, 1500) if WOMAN else (1452, 1520); self.lift(g, lambda X: np.maximum(np.maximum(np.abs(X[:, 0]) - 0.62 * (X[:, 1] - y0), np.abs(X[:, 0]) - (30 if WOMAN else 36)), y0 - X[:, 1]) + 1e3 * (X[:, 2] < 0), 0.7, "undershirt", col=(0.012, 0.012, 0.014), sub=2)
        self.lift(g, flat, lambda X: 1.3 + 0.9 * (1 - smooth(duty.pleat(X[:, 0]), -0.5, 0.5)), "pocket", sub=1); self.lift(g, lambda X: duty.flap(X[:, 0], X[:, 1]) + fr(X), 3.4, "flap", sub=2)
        low = pk[1] + pk[3] + 5 - 46 - 8.1 + 9
        for s in (1, -1): self.button(g, s * pk[0], low, 3.4, "flapb" + "LR"[s < 0])
        if straps:
            x0, x1, zc = (84, 168, -16) if WOMAN else (92, 184, -14); f = lambda X: np.maximum(duty.box(np.abs(X[:, 0]), X[:, 2], (x0 + x1) / 2, zc, (x1 - x0) / 2 + 12, 22 - 4 * (1 - smooth(np.abs(X[:, 0]), x0, x1)), 4), x0 + 0.45 * np.abs(X[:, 2] - zc) - np.abs(X[:, 0])) + 1e3 * (X[:, 1] < (1380 if WOMAN else 1400))                    # noqa: E731
            self.lift(g, f, 2.6, "strap", sub=1)
            for s in (1, -1): self.button(g, s * (x0 + 14), None, 2.6, "strapb" + "LR"[s < 0], z=zc)

    def button(self, g, x, y, up, name, z=None, col=(0.05, 0.05, 0.07)):
        if z is None: fr = self.spot(g, x, y, 10)
        else:
            R, _ = self.X(g); d = np.hypot(R[:, 11] - x, R[:, 13] - z) + 1e3 * (R[:, 12] < 1380); i = np.argsort(d)[:6]; q = 1 / (d[i] + 1); q /= q.sum(); fr = self.frame((R[i, :3] * q[:, None]).sum(0), (R[i, 3:6] * q[:, None]).sum(0), (1.0, 0, 0)) + ((R[i, 14:] * q[:, None]).sum(0),)
        V, T = turn3(turned([(0, 1.0), (3.6, 1.0), (4.4, 1.9), (5.4, 1.6), (5.8, 0.4), (5.8, -1)], 16), (0, 0, up)); self.solid(name, "gloss", self.place(fr, V), T, col, fr[4], V)

    def sleeve_sign(self, g, cell, s, l0, shape=None, turn_=0.0, **k):
        """On the outside of an upper arm, l0 mm below the shoulder joint."""
        R_ = 62.0 if WOMAN else 70.0

        def chart(X):
            l, f, o = arm(X); return np.column_stack([R_ * np.arctan2(-s * f, o), l0 - l]) + 1e3 * ((X[:, :1] * s < 150) | (o[:, None] < -10))
        return self.sign(g, cell, chart, shape, name=cell + "LR"[s < 0], **k)

    def tape(self, g, cell, x, y, front=True, grow=1.0, name=None, up=1.4, **_):
        """A name tape: embroidered webbing, stiffer than the shirt, so it lies in one even curve over the folds."""
        w, h = np.array(signs.CELLS[cell]) * grow; m = 1 if front else -1; R, _ = self.X(g); R = R[((R[:, 13] > 0) == front) & (np.abs(R[:, 11]) < 200)]; u, v = np.meshgrid(np.linspace(-.5, .5, 25), np.linspace(-.5, .5, 7), indexing="ij"); u, v = u.ravel() * w, v.ravel() * h
        d, i = cKDTree(R[:, 11:13]).query(np.column_stack([m * (u + x), v + y]), k=14); q = np.exp(-(d / 7.0) ** 2) + 1e-9; q /= q.sum(1, keepdims=True); S = (R[i, :3] * q[..., None]).sum(1); W = (R[i, 14:] * q[..., None]).sum(1); a, b = u / w * 2, v / h * 2
        M = np.column_stack([a * 0 + 1, a, b, a * a, a * b]); P = M @ np.linalg.lstsq(M, S, rcond=None)[0]; mid = P.reshape(25, 7, 3)[:, 3]; ax = mid[-1] - mid[0]; ax /= np.linalg.norm(ax); tall = (P.reshape(25, 7, 3)[:, -1] - P.reshape(25, 7, 3)[:, 0]).mean(0); tall -= ax * (tall @ ax); e_ = tall / np.linalg.norm(tall); mid = mid - e_ * ((mid - mid.mean(0)) @ e_)[:, None]; tall *= h / np.linalg.norm(tall); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(mid, axis=0), axis=1))]; t = s[12] + np.linspace(-.5, .5, 25) * w; line = np.stack([np.interp(t, s, mid[:, j], ) for j in range(3)], 1); line += ax * ((t - np.clip(t, 0, s[-1]))[:, None])
        N = np.cross(ax, tall) ; N /= np.linalg.norm(N); N = N if N[2] * m > 0 else -N; G = line[:, None] + tall * (np.linspace(-.5, .5, 7)[None, :, None]); flat = G.reshape(-1, 3); high = ((S - flat) @ N); G = G + N * (high.max() * 0.85 + np.percentile(high, 92) * 0.15 + up); rows = [G[:, :1] - tall / h * 0.3 - N * 4.5, G, G[:, -1:] + tall / h * 0.3 - N * 4.5]; G = np.concatenate(rows, 1); G = np.concatenate([G[:1] - ax * 0.3 - N * 4.5, G, G[-1:] + ax * 0.3 - N * 4.5]); U = np.r_[-.5, np.linspace(-.5, .5, 25), .5] * w / grow; V_ = np.r_[-.5, np.linspace(-.5, .5, 7), .5] * h / grow
        idx = np.r_[0, np.arange(25), 24]; idy = np.r_[0, np.arange(7), 6]; W = W.reshape(25, 7, -1)[idx][:, idy].reshape(27 * 9, -1); W = 0.5 * W + 0.5 * W.mean(0); uu, vv = np.meshgrid(U, V_, indexing="ij"); P = G.reshape(-1, 3); T = sheet(G); n = normals(P, T); T, n = (T, n) if (n @ N).sum() > 0 else (T[:, ::-1], -n); self.put(name or cell, "xsigns", P, n, signs.uv(cell, uu.ravel() * 0.995, vv.ravel() * 0.99), W, T, (1, 1, 1))

    def front_sign(self, g, cell, x, y, front=True, lean=0.0, **k):
        if cell[:5] == "name_": return self.tape(g, cell, x, y, front, **k)
        m = 1 if front else -1; return self.sign(g, cell, lambda X: np.column_stack([m * X[:, 0] - x, X[:, 1] - y - lean * (m * X[:, 0] - x)]) + 1e3 * (((X[:, 2] > 0) != front)[:, None] | (np.abs(X[:, :1]) > 200)), **k)

    def gloves(self, start, thick, col, mat, name="glove", calm=2, cuff=None):
        """Made over their own hands."""
        V, N, W, T, C = self.skin; l = arm(V)[0]; m = (np.abs(V[:, 0]) > 300)[T].all(1) & (l[T] > start).any(1); u, inv = np.unique(T[m], return_inverse=True); P, F, w = V[u].copy(), inv.reshape(-1, 3), W[u]
        from scipy.sparse import coo_matrix, diags
        e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); e = np.vstack([e, e[:, ::-1]]); A = coo_matrix((np.ones(len(e)), e.T), (len(P),) * 2).tocsr(); A.data[:] = 1; A = diags(1 / np.asarray(A.sum(1)).ravel()) @ A; n0 = normals(P, F); Q = P.copy()
        for _ in range(calm): Q = 0.5 * Q + 0.5 * (A @ Q)                                                                                            # nails, knuckle lines and veins don't show through
        short = ((P - Q) * n0).sum(1); Q = Q + n0 * np.maximum(short, 0)[:, None]; n1 = normals(Q, F); al = arm(Q)[0]; up = np.full(len(Q), float(thick))
        if cuff: up = up + cuff * (1 - smooth(al, start + 30, start + 62))
        Q = Q + n1 * up[:, None]; r = rims(F); b = np.unique(r); at = np.full(len(Q), -1); at[b] = np.arange(len(b)); Vs = np.vstack([Q, Q[b] - n1[b] * (up[b] + 1.5)[:, None]]); i = at[r] + len(Q); F = np.vstack([F, np.column_stack([r[:, 1], r[:, 0], i[:, 0]]), np.column_stack([r[:, 1], i[:, 0], i[:, 1]])]); n = normals(Vs, F); l, f, o = arm(Vs); h = len(u); w = np.vstack([w, w[b]])
        a = np.arctan2(f, o); uv = np.column_stack([a * 36, l]) / TILE[mat]; side = np.sign(Vs[:, 0]); split = []                                                          # laid on by the box way, hand by hand
        for s in (1, -1): k = (side[F] == s).all(1); q, inv = np.unique(F[k], return_inverse=True); self.solid(name + "LR"[s < 0], mat, Vs[q], inv.reshape(-1, 3), np.broadcast_to(np.asarray(col) * (1 - 0.25 * (np.arange(len(Vs)) >= h))[:, None], (len(Vs), 3))[q], w[q], np.column_stack([a[q] * 34, l[q], a[q] * 0]), N=n[q])

    # ---- outfits -------------------------------------------------------------------------------------
    def fit(self):
        return getattr(self, self.what.split("_")[0])()

    def duty_belt(self):
        y = 1032.0 if WOMAN else 989.0; self.belt(y, 27.0, 5.5, "web", WEB); self.buckle(); self.holster(-97); self.radio(100); self.pouch(44, 31, 82, 25, "mags", n=2, dy=-10); self.pouch(-42, 62, 58, 24, "gloves", lid=0.55, dy=-4); self.torch(70 if not WOMAN else 74); self.pouch(-142, 66, 84, 30, "cuffs", lid=0.55, dy=-8); self.pouch(140, 64, 70, 28, "kit", lid=0.5, dy=-4)
        for a in (-20, 20, -68, 122, 168, -168): self.keeper(a)

    def patrol(self):
        g = next(iter(self.cloth)); self.shirt(g); top = duty.POCKET[1] + duty.POCKET[3] + 5; self.duty_belt(); px = duty.POCKET[0]
        fr = self.spot(g, px + 2, top + 40, 30); self.badge(fr[:4], fr[4]); self.front_sign(g, "name_" + self.who, -px, top + 17, sub=2, grow=0.84)
        for s in (1, -1): self.sleeve_sign(g, "patch_police", s, 66 if not WOMAN else 60, signs.smooth_line(signs.polygon("police")) * 0.985, sub=2, grow=0.94)
        self.mic(g, 128 if not WOMAN else 112, top + 74 if not WOMAN else top + 66)
        if self.what.endswith("sgt") or self.what == "sergeant":
            for s in (1, -1): self.chevron(g, s, 172)

    sergeant = patrol

    def chevron(self, g, s, l0):
        f = lambda x, y: np.minimum.reduce([np.maximum(np.abs(y - (27 - 19 * j) - 6 + np.abs(x) * 34 / 35 - 6) - 6.2 * 1.95, np.abs(x) - 35) for j in range(3)])              # noqa: E731,F841
        hull = np.array([(-35.5, -37), (-35.5, 12), (0, 46), (35.5, 12), (35.5, -39), (0, -5)], float); self.sleeve_sign(g, "chevrons", s, l0, hull, sub=2, grow=0.86)

    def winter(self):
        g = "jacket"; self.duty_belt(); fr = self.spot(g, 84 if not WOMAN else 74, 1395 if not WOMAN else 1378, 34); self.badge(fr[:4], fr[4], size=0.92); self.front_sign(g, "name_" + self.who, -84 if not WOMAN else -76, 1372 if not WOMAN else 1356, sub=2, grow=0.8 if WOMAN else 0.9)
        self.lift(g, lambda X: np.maximum.reduce([np.abs(X[:, 0]) - 17, (1036 if WOMAN else 996) - X[:, 1], X[:, 1] - (1496 if WOMAN else 1488)]) + 1e3 * (X[:, 2] < 0), 3.2, "zipflap", sub=2)
        for j, y in enumerate(np.linspace(1060 if WOMAN else 1022, 1460, 6)): self.snap(g, 9, y, 3.2, "snap%d" % j)
        for s in (1, -1): self.sleeve_sign(g, "patch_police", s, 72, signs.smooth_line(signs.polygon("police")) * 0.985, sub=2, grow=0.98); (self.what.endswith("sgt")) and self.chevron(g, s, 178)
        self.mic(g, 122 if not WOMAN else 108, 1462 if not WOMAN else 1448); self.gloves(500, 1.5, (0.020, 0.020, 0.022), "leather", calm=5)

    # ---- trousers: cargo pockets, bands round the leg, pads
    @staticmethod
    def leg(X, s):
        """Round one leg: (angle from straight out to the side, towards the front +; height)."""
        cx = 104.0; return np.arctan2(X[:, 2] + 6, np.abs(X[:, 0]) - cx) + 0.0 * s, X[:, 1]

    def on_leg(self, s, f):
        return lambda X: f(*self.leg(X, s)) + 1e3 * ((X[:, 0] * s < 4) | (X[:, 1] > 1010))

    def cargo(self, y=700.0, h=92.0, w=82.0):
        for s in (1, -1):
            n = "LR"[s < 0]; R_ = 92.0; self.lift("legs", self.on_leg(s, lambda a, v: duty.box(a * R_, v, 0, y, w, h, 7)), lambda X: 2.0 + 5.5 * smooth(-duty.box(self.leg(X, 1)[0] * R_, X[:, 1], 0, y, w, h, 7), 2, 22) - 1.6 * np.exp(-((np.abs(self.leg(X, 1)[0] * R_) - 20) / 2.2) ** 2), "cargo" + n, sub=1)
            self.lift("legs", self.on_leg(s, lambda a, v: np.maximum(duty.box(a * R_, v, 0, y + h - 18, w + 3, 27, 3), -1e3)), 9.5, "cargoflap" + n, sub=1)
            for j, u in enumerate((-0.62, 0.62)):
                R, _ = self.X("legs"); a, v = self.leg(R[:, 11:14], s); d = np.hypot((a - u) * R_, v - (y + h - 34)) + 1e3 * (R[:, 11] * s < 4); fr = self.local(R, d); V, T = turn3(turned([(0, 1.5), (3.6, 1.3), (5.4, 0.5), (5.6, -0.6)], 16), (0, 0, 9.5)); self.solid("cargosnap%s%d" % (n, j), "metal", self.place(fr, V), T, GUN, fr[4], V)

    def local(self, R, d, wide=14.0):
        i = np.argsort(d)[:10]; q = np.exp(-(d[i] - d[i][0]) / wide); q /= q.sum(); return self.frame((R[i, :3] * q[:, None]).sum(0), (R[i, 3:6] * q[:, None]).sum(0)) + ((R[i, 14:] * q[:, None]).sum(0),)

    def band(self, g, f, name, half, edge=None, col=PALE, up=1.0, sub=1):
        """A reflective tape: pale cloth, a coloured border if it has one. f: distance from its middle line."""
        sq = lambda X: np.column_stack([np.arctan2(X[:, 0] if g != "legs" else np.abs(X[:, 0]) - 104, X[:, 2]) * 120, X[:, 1]]) / TILE["twill"]                                                                         # noqa: E731
        if edge is not None: self.lift(g, lambda X: f(X) - half - 13, up, name + "Edge", "xtwill", sq, edge, sub)
        self.lift(g, lambda X: f(X) - half, (lambda X: up(X, 1.3)) if callable(up) else up + (1.3 if edge is not None else 0), name, "xtwill", sq, col, sub)

    def slim_belt(self, col=LEATHER, metal=STEEL_, half=18.0):
        y = 1030.0 if WOMAN else 986.0; self.belt(y, half, 3.6, "leather", col); f, W = self.at(0); h = half * 2 + 8; o = rounded(46, h, 5); i = rounded(33, h - 13, 3)[::-1]; P = [("Pin", "metal", *rbox(27, 3.2, 3, 1.2, 2, (-3, 0, 4.0)), metal), ("Loop", "leather", *rbox(9, h - 3, 3.4, 1.2, 2, (-38, 0, 2.0)), np.array(col) * 0.9)]
        for n, (w_, h_, x, yy) in dict(T=(46, 6.5, 0, h / 2 - 3.2), B=(46, 6.5, 0, -h / 2 + 3.2), L=(6.5, h, -20, 0), R=(6.5, h, 20, 0)).items(): P.append(("Side" + n, "metal", *rbox(w_, h_, 4.6, 1.9, 3, (x, yy, 3.0)), metal))
        self.mount("buckle", f, W, P, seat=False)

    def shears(self, deg):
        """Bandage shears in their own sheath."""
        f, W = self.at(deg); P = [("Sheath", "web", *prism(spl(np.array([(-17, 22), (17, 22), (16, -20), (10, -84), (-8, -84), (-15, -20)], float), 40), 15, 3, 3, (0, 0, 3)), WEB), ("Loop", "web", *rbox(40, 50, 5, 2, 2, (0, 0, 2.5)), WEB)]; red = (0.34, 0.035, 0.016)
        for s in (1, -1):
            t = np.linspace(0, TAU, 40, endpoint=False); ring_ = np.column_stack([s * 15.5 + (12.5 + 1.5 * np.cos(2 * t)) * np.cos(t), 52 + (17 + 2 * s) * np.sin(t) + 2 * s, np.full(40, 10.0 + 1.8 * s)]); V, T = tube(ring_, 3.1, U=np.array([0, 0, 1.0]), k=8, closed=True); P.append(("Ring" + "LR"[s < 0], "poly", V, T, red)); P.append(("Arm" + "LR"[s < 0], "poly", turn(rbox(8, 26, 4.4, 1.8, 3)[0], "z", -s * 26) + [s * 6.5, 28, 10.0 + 1.8 * s], rbox(8, 26, 4.4, 1.8, 3)[1], red))
        P.append(("Screw", "metal", *turn3(turned([(0, 2.2), (4, 2.0), (4.6, 0.9), (4.6, 0)], 16), (0, 24, 13)), STEEL_)); self.mount("shears", f, W, P, most=0.14)

    def medic(self):
        g = "uniform"; self.shirt(g); top = duty.POCKET[1] + duty.POCKET[3] + 5; px = duty.POCKET[0]; self.front_sign(g, "name_" + self.who, -px, top + 17, sub=2, grow=0.84); self.front_sign(g, "name_ems_tag", px, top + 17, sub=2, grow=0.84, name="emstag")
        self.lettering(g, "PARAMEDIC", 0, 1392 if WOMAN else 1402, 30 if WOMAN else 34, 232 if WOMAN else 282)
        for s in (1, -1): self.sleeve_sign(g, "patch_ems", s, 62 if WOMAN else 68, signs.polygon("ems") * 0.985, sub=2, grow=0.94)
        self.slim_belt(); self.shears(-82); self.pouch(-118, 74, 92, 30, "aid", lid=0.5, dy=-10); self.radio(100); self.pouch(58, 52, 62, 24, "kit", lid=0.5, dy=-6); self.cargo(700 if not WOMAN else 712, 88, 76 if WOMAN else 82)
        self.band("legs", self.both(lambda a, v: np.abs(v - 335)), "legband", 23.0); self.gloves(532, 0.75, (0.028, 0.060, 0.175), "poly", calm=1)

    def both(self, f): return lambda X: f(*self.leg(X, 1)) + 1e3 * (np.abs(X[:, 0]) < 3)

    def lettering(self, g, words, x, y, tall, wide, front=False, col=PALE):
        """Words printed on the cloth: the letters' own outlines, cut from it."""
        import bpy
        font = bpy.data.fonts.load(os.path.join(bpy.utils.system_resource("DATAFILES"), "fonts", "Inter.woff2"), check_existing=True); cu = bpy.data.curves.new("w", "FONT"); cu.body = words; cu.font = font; cu.size = 1; cu.resolution_u = 3; cu.offset = 0.026; o = bpy.data.objects.new("w", cu); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update(); me = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); V = np.array([v.co[:2] for v in me.vertices]); F = [list(p.vertices) for p in me.polygons]
        T = np.array([[f[0], f[i], f[i + 1]] for f in F for i in range(1, len(f) - 1)]); bpy.data.objects.remove(o); lo, hi = V.min(0), V.max(0); V = (V - (lo + hi) / 2) / (hi - lo) * [wide, tall]; e = np.sort(np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1)
        R, _ = self.X(g); ok = (R[:, 13] > 0) == front; R = R[ok]; m = 1 if front else -1; Z = np.column_stack([V, 0 * V[:, 0]])
        for _ in range(8):                                                                                                                                       # fine enough to lie on the back's curve
            L = np.linalg.norm(Z[T][:, [1, 2, 0]] - Z[T], axis=2).max(1)
            if (L > 9).sum() == 0 or len(T) > 9000: break
            Z, T = self.split(Z, T, 9.0)
        self.printed(g, "lettering", "xtwill", Z, T, x, y, front, Z[:, :2] / TILE["twill"], col)

    def printed(self, g, name, layer, Z, T, x, y, front, uv, col, up=1.1):
        """A flat drawing (x right, y up, mm) laid on the cloth without following its small folds sideways."""
        R, _ = self.X(g); m = 1 if front else -1; fr = self.spot(g, m * x, y, 40, front); o = fr[3] * [1, 0.6, 1]; fr = self.frame(fr[0], o); P = self.place(fr, np.column_stack([Z[:, 0], Z[:, 1], 0 * Z[:, 0]])); N = np.tile(fr[3], (len(P), 1)); far = np.full(len(P), np.nan)
        for j in range(len(P)): q = self.trunk.ray(P[j] + fr[3] * 90, -fr[3]); far[j] = (q[0] - P[j]) @ fr[3] if q else np.nan
        far = np.where(np.isfinite(far), far, np.nanmedian(far)); d, i = cKDTree(P).query(P, k=min(16, len(P))); w = np.exp(-(d / 5.0) ** 2); far = np.maximum((far[i] * w).sum(1) / w.sum(1), far - 0.5) + up; P = P + fr[3] * far[:, None]; d, i = cKDTree(R[:, :3]).query(P, k=12); w = np.exp(-(d / 9.0) ** 2) + 1e-9; w /= w.sum(1, keepdims=True); mean = lambda A: (A[i] * w[..., None]).sum(1); N = mean(R[:, 3:6]); N /= np.linalg.norm(N, axis=1, keepdims=True)                                                                          # noqa: E731
        nn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); T = T if (nn * N[T[:, 0]]).sum() > 0 else T[:, ::-1]; self.put(name, layer, P, N, uv, mean(R[:, 14:]), T, col)

    @staticmethod
    def split(Z, T, most):
        """Halves every edge longer than `most`, leaving the rest."""
        at, Z, out = {}, list(Z), []
        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in at: at[k] = len(Z); Z.append((Z[a] + Z[b]) / 2)
            return at[k]
        for t in T.tolist():
            L = [np.linalg.norm(Z[t[i]] - Z[t[(i + 1) % 3]]) for i in range(3)]; i = int(np.argmax(L)); a, b, c = t[i], t[(i + 1) % 3], t[(i + 2) % 3]
            if L[i] > most: m = mid(a, b); out += [(a, m, c), (m, b, c)]
            else: out.append((a, b, c))
        return np.array(Z), np.array(out)

    # ---- firefighters
    def station(self):
        g = "crew"; q = np.linspace(0, 1, 13); t = np.linspace(0, TAU, 73); Z = np.stack([45.5 * q[:, None] * np.sin(t), 45.5 * q[:, None] * np.cos(t), 0 * q[:, None] * t], -1); T = sheet(Z); Z = Z.reshape(-1, 3); self.printed(g, "chestprint", "xsigns", Z * [39 / 45.5, 39 / 45.5, 1], T, 78, 1352, True, signs.uv("front_fire", Z[:, 0], Z[:, 1]), (0.72, 0.72, 0.72), 0.6); self.lettering(g, "FIRE DEPT", 0, 1390, 40, 270); self.cargo(700, 84, 76)

    def turnout(self):
        g, lime, silver = "turnout", (0.50, 0.60, 0.035), (0.60, 0.61, 0.59); sl = lambda X: np.abs(X[:, 0]) > 200; trunk = lambda y: (lambda X: np.abs(X[:, 1] - y) + 1e3 * (sl(X) & (arm(X)[0] > 60))); sleeve = lambda l0: (lambda X: np.abs(arm(X)[0] - l0) + 1e3 * (np.abs(X[:, 0]) < 200))             # noqa: E731
        for n, f in (("chest", trunk(1262)), ("hem", trunk(842)), ("upper", sleeve(235)), ("lower", sleeve(492))): self.band(g, f, "band" + n, 17.0, lime, silver, lambda X, e=0.0: 1.2 + e + 5.7 * (X[:, 2] > 0) * (1 - smooth(np.abs(X[:, 0] + 8), 38.5, 41.0)) * (np.abs(X[:, 0]) < 60))
        self.band("legs", self.both(lambda a, v: np.abs(v - 190)), "bandleg", 17.0, lime, silver, 1.2)
        self.lift(g, lambda X: np.maximum(np.abs(X[:, 0] + 8) - 40, 806 - X[:, 1]) + 1e3 * (X[:, 2] < 0), 5.5, "stormflap", sub=1, sink=3, even=60)
        for j, y in enumerate((880, 1000, 1120, 1235, 1380)):                                                                                                   # clasps: a hook on a plate, a ring on a strap
            fr = self.spot(g, 34, y, 16); P = [("Plate", "metal", *rbox(22, 26, 3, 1.1, 2, (14, 0, 7)), STEEL_), ("Hook", "metal", *tube(spline(np.array([(12, 0, 9), (-4, 0, 11), (-22, 0, 12), (-27, 5, 13), (-22, 9, 14), (-15, 7, 13)], float), 6), 2.3, k=8), STEEL_), ("RivA", "metal", *turn3(turned([(0, 1.6), (2.4, 1.2), (2.8, 0)], 10), (19, 8, 8.5)), CHROME), ("RivB", "metal", *turn3(turned([(0, 1.6), (2.4, 1.2), (2.8, 0)], 10), (19, -8, 8.5)), CHROME)]
            t = np.linspace(0, TAU, 32, endpoint=False); P.append(("Ring", "metal", *tube(np.column_stack([-34 + 11 * np.maximum(np.cos(t), -0.35), 15 * np.sin(t), np.full(32, 10.0)]), 2.1, U=np.array([0, 0, 1.0]), k=7, closed=True), STEEL_)); self.lift(g, lambda X, y=y: duty.box(X[:, 0], X[:, 1], -18, y, 13, 12, 1.5) + 1e3 * (X[:, 2] < 0), 9.0, "tab%d" % j, "xleather", lambda X: X[:, :2] / TILE["leather"], (0.05, 0.03, 0.018), 2); self.mount("clasp%d" % j, fr[:4], fr[4], P, seat=False)
        for s in (1, -1):
            n = "LR"[s < 0]; f = lambda X, a=0, b=0, c=948, h=60: duty.box(X[:, 0] * s, X[:, 1], 138, c, 74 + a, h + b, 8) + 1e3 * (X[:, 2] < 0)                   # noqa: E731,B023
            self.lift(g, f, lambda X: 3 + 13 * smooth(-f(X), 0, 24), "pocket" + n, sub=1, even=60); self.lift(g, lambda X: duty.box(X[:, 0] * s, X[:, 1], 138, 998, 79, 26, 5) + 1e3 * (X[:, 2] < 0), 18.5, "pocketflap" + n, sub=1, sink=6, even=60); self.sleeve_sign(g, "patch_fire", s, 118, signs.polygon("fire") * 0.985, sub=1, grow=0.95)          # noqa: B023
        self.lift(g, lambda X: duty.box(X[:, 0], X[:, 1], 104, 1352, 33, 50, 5) + 1e3 * (X[:, 2] < 0), lambda X: 3 + 9 * smooth(-duty.box(X[:, 0], X[:, 1], 104, 1352, 33, 50, 5), 0, 14), "radiopocket", sub=1)
        if self.what.endswith("lt"): self.front_sign(g, "name_lt", -104, 1390, sub=1, grow=0.85)
        self.front_sign(g, "name_" + self.who, 0, 905, front=False, sub=1, grow=1.5, name="tail"); self.lettering(g, "SHY TOWN FIRE", 0, 1345, 38, 268, col=lime)
        self.cargo(690, 95, 84); self.gloves(505, 2.6, (0.11, 0.070, 0.036), "leather", calm=7, cuff=3.0); return self.fire_helmet()

    def head(self): V, N, W, T, C = self.skin; return V, N, T, C

    def dome(self, V, hair, room, axes, rim):
        """A shell over the skull: an ellipsoid just big enough, cut along rim(azimuth) heights. -> az, el grid rows, radius function, the cut's elevation."""
        sk = extras.Skull(V, hair); d = extras.way(extras.AZ[:, None], extras.EL[None]); e = 1 / np.sqrt(((d / np.array(axes)) ** 2).sum(-1)); up = extras.EL > np.radians(8); k = ((sk.r + room) / e)[:, up].max(); r = lambda az, el: k / np.sqrt(((extras.way(az, el) / np.array(axes)) ** 2).sum(-1))                                                    # noqa: E731
        y = extras.C[1] + r(extras.AZ[:, None], extras.EL[None]) * np.sin(extras.EL)[None]; e0 = np.array([np.interp(rim(a), row, extras.EL) for a, row in zip(extras.AZ, y)]); e0 = gaussian_filter1d(e0, 1.5, mode="wrap"); return sk, r, e0

    def shell_(self, name, mat, col, P, thick, W, uvs=None, flip=False):
        """A closed-round grid (azimuth, up) made a shell with an inner side."""
        G = np.vstack([P, P[:1]]); V = G.reshape(-1, 3); T = sheet(G); N = normals(V, T); c = extras.C
        if (N * (V - c)).sum() < 0: T, N = T[:, ::-1], -N
        m = P.shape[1]; a = np.arange(len(G)) * m; N[a[-1]:a[-1] + m] = N[:m] = (N[:m] + N[a[-1]:a[-1] + m]) / np.maximum(np.linalg.norm(N[:m] + N[a[-1]:a[-1] + m], axis=1, keepdims=True), 1e-9); I = V - N * thick; col = np.broadcast_to(np.asarray(col, float), (len(V), 3)); az = np.repeat(np.linspace(0, TAU * 95, len(G))[:, None], m, 1); al = np.repeat(np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=1), axis=2).mean(0))][None], len(G), 0); uv = np.stack([az, al], -1).reshape(-1, 2) / TILE[mat]
        self.put(name, "x" + mat, V, N, uv, W, T, col); rim_ = np.column_stack([np.r_[a[:-1]], np.r_[a[1:]], a[1:] + len(V), a[:-1] + len(V)]); Tr = np.vstack([rim_[:, [1, 0, 3]], rim_[:, [1, 3, 2]]]); self.put(name + "In", "x" + mat, np.vstack([V, I]), np.vstack([-N, -N]), np.vstack([uv, uv]), W, np.vstack([T[:, ::-1] + len(V), Tr]), np.vstack([col, col]) * 0.5)

    def strap_round(self, pts, half, lift, name, W, mat="web", col=WEB, tree=None, c=(0, 1640.0, 0)):
        """A strap through points, each pushed out of what it lies on. pts: (azimuth degrees, height, least radius or 0)."""
        P, N = [], []
        Q = spline(np.array(pts, float), 8)
        for a, y, r in Q:
            a = np.radians(a); d = np.array([np.sin(a), 0, np.cos(a)]); q = tree.ray(np.array([c[0], y, c[2]]) + d * 300, -d); far = max(r, np.linalg.norm((q[0] - [c[0], y, c[2]])) if q else 0); P.append(np.array([c[0], y, c[2]]) + d * far); N.append(d)
        out = []; extras.strap(tree, P, N, half, lift, np.asarray(col, float), name, out, mat=mat, W=np.repeat(W, len(P), 0)); n_, m_, V, n, uv, w, T, cc = out[0]; self.put(name, "x" + mat, V, n, uv, w, T, cc)

    def skull_tree(self):
        V, N, T, C = self.head(); k = (V[T][..., 1].min(1) > 1470) & (np.abs(V[T][..., 0]).max(1) < 120); return extras.Worn([(V, T[k], self.skin[2])], self.bones)

    def fire_helmet(self):
        """The old leather pattern in black: eight ribs, a brim long at the back, a painted front piece, reflective panels."""
        V = self.head()[0]; H = self.bone(Head=1); rim = lambda a: 1738 + 10 * np.maximum(np.cos(a), 0) ** 2 - 10 * np.maximum(-np.cos(a), 0) ** 2; sk, r, e0 = self.dome(V, 3.0, 10.0, (96, 118, 116), rim); black = np.array((0.016, 0.016, 0.017))             # noqa: E731
        n, m = 96, 30; s = np.linspace(0, 1, m); az = extras.AZ; A = np.repeat(az[:, None], m, 1); el = e0[:, None] + (np.pi / 2 - e0[:, None]) * s; D = extras.way(A, el); rib = np.abs((A / TAU * 8 + 0.5) % 1 - 0.5) * TAU / 8 * 100 * np.cos(el); rr = r(A, el) + 4.2 * np.exp(-(rib / 4.2) ** 2) * smooth(s, 0.04, 0.16) * (1 - smooth(s, 0.90, 0.98)) + 1.8 * (1 - smooth(s, 0.05, 0.09)); P = extras.C + D * rr[..., None]; P[:, -1] = P[:, -1].mean(0); self.shell_("helmet", "poly", black, P, 4.0, H)
        o = np.stack([np.sin(az), 0 * az, np.cos(az)], -1); E = P[:, 0]; w = 30 + 62 * np.maximum(-np.cos(az), 0) ** 1.8 + 8 * np.maximum(np.cos(az), 0) ** 2; drop = 5 + 26 * np.maximum(-np.cos(az), 0) ** 1.8 + 5 * np.sin(az) ** 2; prof = [(-.10, 4.0), (0.0, 4.6), (.25, 3.2), (.6, 2.4), (.90, 2.4), (.97, 4.2), (1.02, 3.0), (1.03, 0), (1.0, -2.6), (.95, -2.0), (.6, -1.6), (.2, -1.2), (-.12, -1.0)]
        B = np.stack([E + o * (w * q)[:, None] + np.column_stack([0 * az, -drop * max(q, 0) ** 1.5 + z, 0 * az]) for q, z in prof], 1); G = np.vstack([B, B[:1]]); v = G.reshape(-1, 3); t = sheet(G); t = t if normals(v, t).reshape(G.shape)[:, 2, 1].mean() > 0 else t[:, ::-1]; uv = np.stack([np.repeat(np.linspace(0, 800, len(G))[:, None], len(prof), 1), np.repeat(np.linspace(0, 160, len(prof))[None], len(G), 0)], -1).reshape(-1, 2) / TILE["poly"]; self.put("brim", "xpoly", v, normals(v, t), uv, H, t, black)
        # the front piece stands up from the brim, a little bent round the shell
        S = signs.smooth_line(signs.polygon("front"), 80); rings = np.stack([S * q for q in (1.0, 1.0, .975, .8, .6, .4, .2, 0.0)], 1); zz = np.array([0, 2.2, 3.2, 3.2, 3.2, 3.2, 3.2, 3.2]); f = np.concatenate([rings, np.repeat(zz[None, :, None], len(S), 0)], -1); l = f.reshape(-1, 3).copy(); flat = l[:, :2].copy(); l[:, 2] -= 0.0042 * l[:, 0] ** 2; l[:, :2] *= 0.98; t = sheet(f, close_u=True); t = t if normals(l, t)[:, 2].sum() > 0 else t[:, ::-1]
        front = E[0]; lean = np.radians(8); fr = self.frame(front + [0, 64, 9.5], (0, np.sin(lean), np.cos(lean))); g = self.place(fr, l); self.put("frontpiece", "xsigns", g, normals(g, t), signs.uv("shield_fire", flat[:, 0], flat[:, 1]), H, t, (1, 1, 1)); l2 = l - [0, 0, 1.2]; g = self.place(fr, l2); self.put("frontback", "xleather", g, -normals(g, t), flat / TILE["leather"], H, t[:, ::-1], LEATHER)
        top = front + [0, 124, 0]; hook = spline(np.array([self.place(fr, np.array([[0, 60, 3]]))[0], self.place(fr, np.array([[0, 72, 0]]))[0], extras.C + extras.way(np.array(0.0), np.array(np.radians(62))) * (r(np.array(0.0), np.array(np.radians(62))) + 10), extras.C + extras.way(np.array(0.0), np.array(np.radians(72))) * (r(np.array(0.0), np.array(np.radians(72))) + 2)]), 8); v, t = tube(hook, np.linspace(4.2, 6.5, len(hook)), U=np.array([1.0, 0, 0]), tall=1.0); self.solid("eagle", "metal", v, t, GOLD, H)                                                      # noqa: F841
        for j, a0 in enumerate((67.5, 112.5, 157.5, -67.5, -112.5, -157.5)):                                                                                                # reflective panels between the ribs
            a = np.radians(a0) + np.linspace(-1, 1, 9)[:, None] * np.linspace(0.17, 0.12, 5)[None]; e = np.interp(np.radians(a0) % TAU, np.r_[az, TAU], np.r_[e0, e0[0]]) + np.linspace(0.17, 0.50, 5)[None] + 0 * a; ribs_ = np.abs((a / TAU * 8 + 0.5) % 1 - 0.5) * TAU / 8 * 100 * np.cos(e); g = extras.C + extras.way(a, e) * (r(a, e) + 4.2 * np.exp(-(ribs_ / 4.2) ** 2) + 0.9)[..., None]; v, t = slab_out(g, 0.9); self.solid("panel%d" % j, "twill", v, t, (0.52, 0.62, 0.04), H)
        V_, N_, T_, C_ = self.head(); tr = self.skull_tree(); g = np.linspace(0, 1, 9); a = np.radians(np.linspace(72, 288, 64)); y0 = E[:, 1].mean() + 2; side = np.abs(np.sin(a)); rad = []                                                       # the cloth that hangs over ears and neck
        for q in g: y = y0 - 78 * q; c = np.array([0, y, 0.0]); rad.append([max((np.linalg.norm(h[0] - c) if (h := tr.ray(c + np.array([np.sin(b), 0, np.cos(b)]) * 300, -np.array([np.sin(b), 0, np.cos(b)]))) else 0), 70) for b in a])
        rad = np.array(rad).T; top_ = np.interp(a, np.r_[az, TAU], np.r_[np.hypot(E[:, 0], E[:, 2]), np.hypot(*E[0, [0, 2]])]) - 6; rad = np.maximum(rad + 6, top_[:, None] * (1 - g) + (rad.max(1)[:, None] + 7) * g); rad = gaussian_filter1d(gaussian_filter1d(rad, 2, axis=0, mode="nearest"), 1, axis=1, mode="nearest") + 2 * np.sin(a * 11)[:, None] * g; F = np.stack([np.sin(a)[:, None] * rad, y0 - 78 * g[None] + 0 * rad, np.cos(a)[:, None] * rad], -1); v, t = slab_out(F, 2.2); self.solid("earflap", "twill", v, t, (0.02, 0.02, 0.022), H)
        self.strap_round([(74, 1722, 92), (66, 1690, 0), (56, 1640, 0), (40, 1606, 0), (16, 1590, 0), (0, 1588, 0), (-16, 1590, 0), (-40, 1606, 0), (-56, 1640, 0), (-66, 1690, 0), (-74, 1722, 92)], 9.0, 4.6, "chinstrap", H, tree=tr)
        return self.pressing(sk, e0)

    def pressing(self, sk, e0, room=1.5):
        def press(H):
            d = H - extras.C; q = np.linalg.norm(d, axis=-1); d = d / np.maximum(q, 1e-6)[..., None]; a = np.arctan2(d[..., 0], d[..., 2]); e = np.arcsin(np.clip(d[..., 1], -1, 1)); lim = np.interp(np.mod(a, TAU), np.r_[extras.AZ, TAU], np.r_[e0, e0[0]]); most = sk.at(a, e, sk.bare) + room; return extras.C + d * np.where(e > lim - 0.25, np.minimum(q, most), q)[..., None], ~(e > lim + 0.07).all(1)
        return press

    # ---- the tactical team
    def tactical(self):
        self.shirt("uniform", straps=False)
        for s in (1, -1): self.sleeve_sign("uniform", "patch_police", s, 70, signs.smooth_line(signs.polygon("police")) * 0.985, sub=2, grow=0.90)
        self.vest(); self.duty_tactical(); self.cargo(735, 74, 74); self.knees(); self.gloves(546, 1.9, (0.018, 0.018, 0.020), "twill", calm=5, cuff=2.0); self.balaclava(); return self.tac_helmet()

    def vest(self):
        """A plate carrier: two plates in their covers, a belly band, padded straps, rows of webbing, pouches, lettering on panels."""
        W = self.bone(Chest=0.62, Spine1=0.38); dark = np.array((0.020, 0.024, 0.036)); tr = self.trunk; half = lambda y: 128 - 36 * smooth(y, 62, 160)                                                                                                          # noqa: E731
        o = spl(np.array([(0, 158), (70, 158), (94, 140), (122, 66), (130, 20), (130, -120), (112, -152), (0, -156), (-112, -152), (-130, -120), (-130, 20), (-122, 66), (-94, 140), (-70, 158)], float), 88); self.plates = {}
        for side, cy in ((1, 1292.0), (-1, 1300.0)):
            gx, gy = np.meshgrid(np.linspace(-122, 122, 15), np.linspace(-146, 148, 17), indexing="ij"); pts, z = [], []
            for x, y in zip(gx.ravel(), gy.ravel()):
                if abs(x) > half(y) + 4: continue
                q = tr.ray((x, cy + y, side * 420.0), (0, 0, -side))
                if q: pts.append((x, y)); z.append(q[0][2] * side)
            p, z = np.array(pts), np.array(z); M = lambda p: np.column_stack([np.ones(len(p)), p[:, 1] / 100, (p[:, 1] / 100) ** 2, (p[:, 0] / 100) ** 2]); k = np.linalg.lstsq(M(p), z, rcond=None)[0]; k[3] = min(k[3], -4.0); k[3] = max(k[3], -13.0); k[2] = np.clip(k[2], -8, 4); k[0] += np.percentile(z - M(p) @ k, 96); base = lambda p, k=k, M=M: M(p) @ k                       # noqa: E731
            V, T = prism(o, 27.0, 7.0, 4); V, T = halved(*halved(V, T)); N0 = normals(V, T); f = lambda L, side=side, cy=cy, base=base: np.column_stack([L[:, 0] * 1.0, L[:, 1] + cy, side * (base(L[:, :2]) + L[:, 2])])                                                 # noqa: E731,F841
            G = f(V); T = T if side > 0 else T[:, ::-1]; n = "Front" if side > 0 else "Back"; self.solid("vest" + n, "web", G, T, dark, W, V); self.plates[side] = f
            for j, y in enumerate((-124, -88, -52, -16) + ((20, 56) if side > 0 else ())):                                                                       # webbing, sewn down every inch and a half
                x1 = half(y) - 10; x = np.linspace(-x1, x1, int(x1 / 2.4) | 1); bump = 1.9 - 1.5 * np.exp(-((np.mod(x + 19, 38) - 19) / 1.6) ** 2); q = np.array([(-12.5, 0), (-12, 1), (-8, 1.05), (0, 1.1), (8, 1.05), (12, 1), (12.5, 0)]); L = np.stack([np.column_stack([x, np.full(len(x), y + b), 27.0 + 0.2 + bump * c]) for b, c in q], 1); v = L.reshape(-1, 3); t = sheet(L); g = f(v); t = t if (normals(g, t)[:, 2] * side).sum() > 0 else t[:, ::-1]; self.solid("molle%s%d" % (n, j), "web", g, t, dark * 1.35, W, v)
        def panel(name, cell, side, x, y, k):
            w, h = np.array(signs.CELLS[cell]) * k; u = np.linspace(-1, 1, 21); L = np.stack([np.column_stack([x + u * (w / 2 + e), np.full(21, y + b * (h / 2 + e)), np.full(21, 27 + z)]) for b, e, z in ((-1, 0.6, 0.2), (-1, 0, 3.2), (-.5, 0, 3.4), (0, 0, 3.4), (.5, 0, 3.4), (1, 0, 3.2), (1, 0.6, 0.2))], 1); v = L.reshape(-1, 3); g = self.plates[side](v * [1, 1, 1]); t = sheet(L); t = t if (normals(g, t)[:, 2] * side).sum() > 0 else t[:, ::-1]; self.put(name, "xsigns", g, normals(g, t), signs.uv(cell, (v[:, 0] - x) * side / k, (v[:, 1] - y) / k), W, t, (1, 1, 1))
        panel("policefront", "front_police", 1, 0, 108, 0.98); panel("policeback", "back_police", -1, 0, 64, 0.84); panel("unit", "name_police_tag", -1, 0, 122, 0.8)
        # three magazine pouches, an open one for a light, a pouch for bandages
        place = lambda x, y, side=1: self.frame(self.plates[side](np.array([[x, y, 27.0]]))[0], (x * 0.0011 * 2 * 1.0, 0.03, side))                                                                          # noqa: E731
        for j, x in enumerate((-78, 0, 78)):
            P = [("Box", "web", *rbox(70, 118, 30, 7, 4, (0, 0, 17), (0.96, 0.9)), dark * 1.1), ("Mag", "poly", *rbox(58, 40, 21, 3, 3, (0, 62, 16)), POLY2), ("Band", "web", *rbox(20, 3, 34, 1.2, 2, (0, 84, 17)), WEB), ("BandF", "web", *rbox(20, 74, 2.6, 1.1, 2, (0, 47, 33.5)), WEB), ("Pull", "web", *rbox(14, 20, 3.2, 1.2, 2, (0, 4, 34.5)), dark * 1.6)] + [("Rib%d" % q, "web", *rbox(66, 9, 2, 0.9, 2, (0, -20 - 17 * q, 32.0 - 0.4 * q)), dark * 1.4) for q in range(2)]; self.mount("mag%d" % j, place(x, -66), W, P, seat=False)
        for nm, x, y, w_, h_ in (("admin", -58, 42, 92, 58), ("light", 62, 42, 76, 58)): self.mount(nm, place(x, y), W, [("Box", "web", *rbox(w_, h_, 22, 6, 4, (0, 0, 12)), dark * 1.08), ("Lid", "web", *rbox(w_ + 3, 24, 25, 5, 4, (0, h_ / 2 - 11, 13)), dark * 1.2), ("Zip", "web", *rbox(w_ - 14, 2.2, 1.6, 0.7, 2, (0, -6, 23.4)), WEB)], seat=False)
        # the belly band, closed over the front plate's lower edge, and the straps over the shoulders
        was = getattr(self, "ringed", None); self.belt(1212.0, 62.0, 7.0, "web", dark * 1.05, name="bellyband", W=np.repeat(W, 160, 0)); ring = self.ringed; self.ringed = was; az = ring["az"]
        for j, y in enumerate((-38, 0, 38)):
            for s in (1, -1): a = np.radians(np.linspace(58, 122, 40)) * s; rr = np.interp(a % TAU, np.r_[az, TAU], np.r_[ring["r"], ring["r"][:1]]) + ring["sl"].mean() * y; b = 1.8 - 1.4 * np.exp(-((np.mod(np.arange(40), 8) - 4) / 0.6) ** 2); L = np.stack([np.column_stack([np.sin(a) * (rr + b * c), np.full(40, 1212.0 + y + q), np.cos(a) * (rr + b * c) - 8]) for q, c in ((-12.5, -.6), (-12, 1), (0, 1.05), (12, 1), (12.5, -.6))], 1); v = L.reshape(-1, 3); t = sheet(L); t = t if (normals(v, t) * (v * [1, 0, 1])).sum() > 0 else t[:, ::-1]; self.solid("side%s%d" % ("LR"[s < 0], j), "web", v, t, dark * 1.4, W, v)
        for s in (1, -1):
            P, N = [self.plates[1](np.array([[s * 74, 138, 14.0]]))[0]], [np.array([0, 0.25, 1.0])]
            for a in np.radians(np.linspace(28, 152, 40)):
                d = np.array([0, np.sin(a), np.cos(a)]); q = tr.ray(np.array([s * np.interp(np.degrees(a), [28, 90, 152], [78, 88, 78]), 1372.0, -28.0]) + d * 420, -d)
                if q: P.append(q[0] + d * 1.5); N.append(d)
            P.append(self.plates[-1](np.array([[s * 74, 138, 14.0]]))[0]); N.append(np.array([0, 0.25, -1.0])); out = []; extras.strap(tr, P, N, 27.0, 9.0, dark * 1.05, "sh", out, mat="web", W=np.repeat(W, len(P), 0)); _, _, V, n, uv, w, T, c = out[0]; self.put("shoulder" + "LR"[s < 0], "xweb", V, n, uv, w, T, c)

    def duty_tactical(self):
        self.belt(989.0, 24.0, 5.5, "web", WEB); self.buckle(); self.radio(100); self.pouch(48, 31, 78, 25, "mags", n=2, dy=-8); self.pouch(-46, 66, 62, 26, "bang", lid=0.5, dy=-4); self.pouch(142, 78, 84, 34, "aid", lid=0.5, dy=-8); self.pouch(-140, 62, 74, 28, "cuffs", lid=0.55, dy=-6)
        R, _ = self.X("legs"); a, v = self.leg(R[:, 11:14], -1); d = np.hypot(a * 95, v - 845) + 1e3 * (R[:, 11] > -4); fr = self.local(R, d, 30.0); tree = self.trunk; w = fr[4]; f = self.frame(fr[0] + np.array([0, 10.0, 0]), fr[3] * [1, 0, 1])
        self.holster(0, drop=30.0, fr=f, W=w); self.lift("legs", lambda X: np.maximum(np.abs(X[:, 2] + 2) - 17, np.abs(X[:, 1] - 915) - 58) + 1e3 * (X[:, 0] > -60), 2.4, "hanger", "xweb", lambda X: X[:, [2, 1]] / TILE["web"], WEB)
        for j, y in enumerate((868, 796)): self.lift("legs", self.on_leg(-1, lambda a, v: np.abs(v - y) - 13), 2.4, "thighstrap%d" % j, "xweb", lambda X: np.column_stack([self.leg(X, -1)[0] * 95, X[:, 1]]) / TILE["web"], WEB)                                         # noqa: B023

    def knees(self):
        R, _ = self.X("legs")
        for s in (1, -1):
            n = "LR"[s < 0]; a, v = self.leg(R[:, 11:14], s); d = np.hypot((a - 1.5) * 75, v - 508) + 1e3 * (R[:, 11] * s < 4); fr = self.local(R, d, 30.0); W = np.asarray(fr[4]); fr = self.frame(fr[0], fr[3] * [0.4, 0.3, 1])
            self.lift("legs", self.on_leg(s, lambda a, v: duty.box((a - 1.5) * 72, v, 0, 508, 72, 92, 26)), lambda X: 2 + 8 * smooth(-duty.box((self.leg(X, 1)[0] - 1.5) * 72, X[:, 1], 0, 508, 72, 92, 26), 0, 16), "kneepad" + n, "xweb", lambda X: np.column_stack([self.leg(X, 1)[0] * 75, X[:, 1]]) / TILE["web"], WEB)
            B = extras.pouch((50, 66, 17), 3.2, 40, 18); V = B.reshape(-1, 3).copy(); V[:, 2] = np.maximum(V[:, 2], -2) + 9 - 0.0035 * V[:, 0] ** 2 - 0.0016 * V[:, 1] ** 2; V[:, 2] += 1.4 * np.exp(-((np.abs(V[:, 1]) - 26) / 2.5) ** 2) - 1.2 * np.exp(-(V[:, 1] / 2.5) ** 2); T = sheet(B); T = T if (normals(V, T) * (V - V.mean(0))).sum() > 0 else T[:, ::-1]; self.mount("kneecap" + n, fr, W, [("", "poly", V, T, POLY)], seat=False)
            for j, y in enumerate((572, 448)): self.lift("legs", self.on_leg(s, lambda a, v: np.abs(v - y) - 11), 1.8, "kneestrap%s%d" % (n, j), "xweb", lambda X: np.column_stack([self.leg(X, 1)[0] * 75, X[:, 1]]) / TILE["web"], WEB)                                        # noqa: B023

    def balaclava(self):
        """A thin knit hood over head, face and neck, open round the eyes."""
        V, N, W, T, C = self.skin; b = V[T].mean(1); k = (b[:, 1] > 1488) & (np.abs(b[:, 0]) < 118) & ~((b[:, 1] < 1530) & (np.abs(b[:, 0]) > 88)); u, inv = np.unique(T[k], return_inverse=True); P, F, w = V[u].copy(), inv.reshape(-1, 3), W[u]
        from scipy.sparse import coo_matrix, diags
        e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); e = np.vstack([e, e[:, ::-1]]); A = coo_matrix((np.ones(len(e)), e.T), (len(P),) * 2).tocsr(); A.data[:] = 1; A = diags(1 / np.asarray(A.sum(1)).ravel()) @ A; Q = P.copy(); ear = smooth(np.abs(P[:, 0]), 66, 76) * (P[:, 1] > 1630) * (P[:, 1] < 1745); mouth = np.exp(-((P[:, 1] - 1618) / 34) ** 2) * (P[:, 2] > 40)
        for i in range(160): q = A @ Q; t = np.where(i < 14, 0.5, 0.5 * np.maximum(ear, 0.5 * mouth * (i < 60)))[:, None]; Q = Q + t * (q - Q)
        n0 = normals(Q, F); tree = cKDTree(P); d, i = tree.query(Q, k=6); short = (((P[i] - Q[:, None]) * n0[:, None]).sum(-1)).max(1); short = np.where(ear > 0.5, np.minimum(short, 7.0), short); Q = Q + n0 * (np.clip(short, 0, 14) + 1.9)[:, None]
        for _ in range(3): Q = Q + 0.4 * (A @ Q - Q)
        win = duty.box(P[:, 0], P[:, 1], 0, 1687, 66, 24, 20) + 1e3 * (P[:, 2] < 15); R = np.hstack([Q, w, win[:, None]]); R, F2 = clip(R, F, win); v = R[:, :3]; n1 = normals(v, F2); r = rims(F2); m = np.unique(r); at = np.full(len(v), -1); at[m] = np.arange(len(m)); G = np.vstack([v, v[m] - n1[m] * 3.2]); i = at[r] + len(v); F3 = np.vstack([F2, np.column_stack([r[:, 1], r[:, 0], i[:, 0]]), np.column_stack([r[:, 1], i[:, 0], i[:, 1]])]); nn = normals(G, F3); a = np.arctan2(G[:, 0], G[:, 2] + 8); ww = np.vstack([R[:, 3:-1], R[m, 3:-1]])
        over = (np.ptp(a[F3], axis=1) > 3)[:, None] & (a[F3] < 0); q = np.unique(F3[over]); at = np.arange(len(G)); at[q] = len(G) + np.arange(len(q)); F3 = np.where(over, at[F3], F3); G, nn, ww, a = np.vstack([G, G[q]]), np.vstack([nn, nn[q]]), np.vstack([ww, ww[q]]), np.r_[a, a[q] + TAU]      # the knit closes at the back
        self.put("balaclava", "xknit", G, nn, np.column_stack([a * 84, G[:, 1]]) / 26.0, ww, F3, (0.020, 0.021, 0.025))

    def tac_helmet(self):
        """A high-cut helmet with rails, a mount in front, clear goggles worn down over the eyes."""
        V = self.head()[0]; H = self.bone(Head=1); col = np.array((0.024, 0.027, 0.036)); up = lambda a: 1744 + 12 * np.sin(a) ** 2 * (np.cos(a) > -0.5) - 50 * smooth(-np.cos(a), 0.45, 0.85)                                                            # noqa: E731
        sk, r, e0 = self.dome(V, 3.0, 11.0, (98, 104, 116), up); n, m = 96, 26; s = np.linspace(0, 1, m); az = extras.AZ; A = np.repeat(az[:, None], m, 1); el = e0[:, None] + (np.pi / 2 - e0[:, None]) * s; P = extras.C + extras.way(A, el) * (r(A, el) - 1.5 * np.exp(-((s - 0.0) / 0.03) ** 2))[..., None]; P[:, -1] = P[:, -1].mean(0); self.shell_("helmet", "poly", col, P, 7.0, H); v, t = tube(P[:, 0] - extras.way(az, e0) * 3.0, 3.8, k=7, closed=True); self.solid("edge", "poly", v, t, RUBBER, H)
        on = lambda a, e, h: extras.C + extras.way(a, e) * (r(a, e) + h)[..., None]; rim = lambda a: np.interp(a % TAU, np.r_[az, TAU], np.r_[e0, e0[0]])                                                                                               # noqa: E731
        for s_ in (1, -1):
            n_ = "LR"[s_ < 0]; a = np.radians(np.linspace(42, 138, 30)) * s_; e = np.radians(np.interp(np.degrees(np.abs(a)), [42, 90, 138], [25, 30, 21])); L = np.stack([on(a, e + d, h) for d, h in ((-.10, 0), (-.095, 5), (-.05, 7), (0, 4.5), (.05, 7), (.095, 5), (.10, 0))], 1); v = L.reshape(-1, 3); t = sheet(L); t = t if (normals(v, t) * (v - extras.C)).sum() > 0 else t[:, ::-1]; self.solid("rail" + n_, "poly", v, t, POLY, H)
            g = np.radians(np.linspace(58, 120, 12))[:, None] * s_; q = np.radians(np.linspace(46, 66, 6))[None] + 0 * g; v, t = slab_out(on(g + 0 * q, q, 1.6), 1.6); self.solid("loop" + n_, "web", v, t, col * 0.8, H)
            for j, a0 in enumerate((50, 128)): a1 = np.radians(a0) * s_; c = on(np.array(a1), np.array(rim(a1) + 0.12), 0.0); fr = self.frame(c, c - extras.C); v, t = turn3(turned([(0, 2.4), (4.2, 2.0), (5.4, 0.8), (5.6, -1)], 14), (0, 0, 0)); self.solid("bolt%s%d" % (n_, j), "metal", self.place(fr, v), t, GUN, H)
        c = on(np.array(0.0), np.array(np.radians(38)), 0.0); fr = self.frame(c, c - extras.C); self.mount("mount", fr, H, [("Base", "metal", *rbox(38, 46, 7, 2.5, 3, (0, 0, 2)), GUN2), ("Slot", "metal", *rbox(20, 30, 3, 1, 2, (0, -2, 6)), GUN)], seat=False)
        a = np.radians(np.linspace(152, 208, 16))[:, None]; q = np.radians(np.linspace(24, 36.5, 7))[None] + 0 * a; g = on(a + 0 * q, q, 2.0); v, t = slab_out(g, 2.0); u = np.stack([np.repeat(np.linspace(-62, 62, 16)[:, None], 7, 1), np.repeat(np.linspace(-12.5, 12.5, 7)[None], 16, 0)], -1).reshape(-1, 2); self.put("helmettag", "xsigns", v, normals(v, t), signs.uv("name_police_tag", *np.vstack([u, u]).T), H, t, (1, 1, 1))
        self.goggles(on, rim, H, az); tr = self.skull_tree(); self.strap_round([(80, 1752, 94), (74, 1700, 76), (58, 1640, 0), (40, 1606, 0), (16, 1590, 0), (0, 1588, 0), (-16, 1590, 0), (-40, 1606, 0), (-58, 1640, 0), (-74, 1700, 76), (-80, 1752, 94)], 9.0, 2.0, "chinstrap", H, tree=tr)
        if tr: self.strap_round([(112, 1750, 94), (100, 1700, 80), (78, 1650, 0), (60, 1628, 0)], 8.0, 2.0, "chinstrapL", H, tree=tr); self.strap_round([(-112, 1750, 94), (-100, 1700, 80), (-78, 1650, 0), (-60, 1628, 0)], 8.0, 2.0, "chinstrapR", H, tree=tr)
        hide = self.pressing(sk, e0 * 0 - 2.0, 0.3)

        def press(Q): P_, seen = hide(Q); seen = np.zeros(len(Q), bool); seen[:40] = True; return extras.C + (P_ - extras.C) * 0.9, seen                       # no hair shows: a few strands stay, inside, so the file keeps its shape
        return press

    def goggles(self, on, rim, H, az):
        V = self.head()[0]; F = V[(V[:, 2] > 5) & (V[:, 1] > 1625) & (V[:, 1] < 1745)]; tree = cKDTree(F[:, :2]); cy = 1684.0; t = np.linspace(0, TAU, 88, endpoint=False); x = 82 * np.sign(np.cos(t)) * np.abs(np.cos(t)) ** 0.62; y = 39 * np.sign(np.sin(t)) * np.abs(np.sin(t)) ** 0.66; y = y + 15 * np.exp(-(x / 13) ** 2) * (y < 0)
        face = lambda x, y: F[tree.query(np.column_stack([x, y]), k=6)[1], 2].max(1); bend = lambda x: -0.0052 * x ** 2 - 0.000000115 * x ** 4; rim_ = np.clip(face(np.clip(x, -76, 76), cy + y), 10, None) + 3.0; z1 = max((face(np.linspace(-60, 60, 41), np.full(41, cy)) - bend(np.linspace(-60, 60, 41))).max() + 9, 112.0); rings = []                                                                       # noqa: E731
        rim_ = gaussian_filter1d(rim_, 2.0, mode="wrap"); front = z1 + bend(x); rim_ = np.minimum(rim_, front - 8)
        for q, z in ((1.00, rim_), (1.05, rim_ + 1), (1.05, rim_ * 0.5 + front * 0.5), (1.03, front - 3), (1.02, front + 1.5), (0.97, front + 2.6), (0.92, front + 1.8), (0.905, front - 0.5), (0.90, rim_ * 0.4 + front * 0.6), (0.94, rim_)): rings.append(np.column_stack([x * q, cy + y * q, z]))
        G = np.stack(rings, 1); v = G.reshape(-1, 3); f = sheet(G, close_u=True); c = np.repeat(np.column_stack([x * 0.975, cy + y * 0.975, 0.5 * (rim_ + front)]), G.shape[1], 0); f = f if (normals(v, f) * (v - c)).sum() > 0 else f[:, ::-1]; self.solid("goggles", "poly", v, f, RUBBER, H)
        k = np.linspace(0, 1, 8); L = np.stack([np.column_stack([x * 0.915 * q, cy + y * 0.915 * q, z1 + bend(x * 0.915 * q) + 0.6]) for q in k], 1); v = L.reshape(-1, 3); f = sheet(L, close_u=True); f = f if normals(v, f)[:, 2].sum() > 0 else f[:, ::-1]; self.put("goggle", "lens", v, normals(v, f), None, H, f, (1, 1, 1))
        a = np.radians(np.linspace(54, 306, 90)); dg = np.degrees(a); y_ = np.interp(dg, [54, 74, 100, 180, 260, 286, 306], [1686, 1712, 1764, 1752, 1764, 1712, 1686]); P, N = [], []; table = np.radians(np.linspace(-30, 60, 60)); hd = self.skull_tree()
        for b, yy in zip(a, y_):
            d = np.array([np.sin(b), 0, np.cos(b)]); p = on(np.full(60, b), table, 0.0); R_ = np.hypot(p[:, 0], p[:, 2]); shell = np.interp(yy, p[:, 1], R_) * smooth(yy, 1716, 1752); q = hd.ray(np.array([0, yy, 0.0]) + d * 300, -d); bare = np.linalg.norm(q[0] - [0, yy, 0]) + 3.5 if q else 0; P.append(np.array([0, yy, 0]) + d * max(shell + 1.0, bare)); N.append(d)
        P[0] = np.array([82 * 1.04, 1686, rim_.min() * 0 + np.interp(0, [0, 1], [front[0], front[0]]) - 5]); P[-1] = P[0] * [-1, 1, 1]; out = []; extras.strap(hd, P, N, 11.0, 2.2, np.array(WEB), "s", out, mat="web", W=np.repeat(H, len(P), 0)); _, _, v, n, uv, w, f, c = out[0]; self.put("gogglestrap", "xweb", v, n, uv, w, f, c)

    # ---- detectives
    def detective(self):
        self.slim_belt((0.030, 0.017, 0.010) if not WOMAN else LEATHER, CHROME if WOMAN else GOLD); self.shirt_plain(); f, W = self.at(24); o = signs.smooth_line(signs.polygon("badge"), 60) * 0.92 * [1.10, 1.07]; fr = (f[0] - np.array([0, 8.0, 0]), f[1], f[2], f[3]); self.mount("badgeholder", fr, W, [("", "leather", *prism(o, 4.2, 1.5, 2, (0, 0, 1.0)), LEATHER)], gap=0.4, most=0.2)
        fb = (fr[0] + f[3] * 6.0, *fr[1:]); self.badge(fb, W, "seal_detective", GOLD, 0.80, name="badge"); self.small_holster(-98 if not WOMAN else -102); self.blazer()
        if self.what.endswith("tie"): self.tie()

    def shirt_plain(self): pass

    def small_holster(self, deg):
        """A close leather holster worn on the belt, most of the pistol inside."""
        f, w = self.at(deg); back = -1.0 if f[1][2] > 0 else 1.0; flip = lambda V, T: (V * [back, 1, 1], T if back > 0 else T[:, ::-1]); brown = (0.045, 0.024, 0.013) if not WOMAN else LEATHER; y = -8.0                                                                                  # noqa: E731
        P = [("Body", "leather", *flip(*prism(spl(np.array([(-16, 26), (16, 30), (20, 14), (20, -40), (15, -82), (-11, -82), (-18, -44), (-22, -6)], float), 40), 25, 5, 3, (0, y, 4))), brown), ("Wing", "leather", *rbox(74, 44, 3.6, 1.5, 2, (0, 0, 3.0)), brown), ("PistolSlide", "metal", *flip(*prism(np.array([(-12, -30), (13, -30), (13, 42), (-12, 42)], float), 21, 2.4, 2, (0, y, 6))), GUN), ("PistolSight", "metal", *flip(*rbox(6, 4.5, 12, 1, 2, (-13, y + 38, 16))), GUN2)] + [("PistolRib%d" % j, "metal", *flip(*rbox(16, 1.4, 22, 0.5, 1, (-1, y + 39 - 3.2 * j, 16.5))), GUN2) for j in range(3)]
        P += [("PistolGrip", "poly", *flip(*prism(spl(np.array([(12, 44), (22, 47), (30, 43), (56, 36), (64, 32), (65, 20), (62, 4), (50, 3), (34, 10), (22, 8), (12, 8)], float), 56), 23, 6.0, 4, (0, y, 5))), GUN2)]; self.mount("holster", f, w, P, gap=0.5, most=0.12)

    def blazer(self):
        """Lapels and collar folded back, pocket flaps, buttons: cut from the jacket itself."""
        g = "blazer"; R, _ = self.X(g); y1, gorge = (1128, 1432) if WOMAN else (1120, 1440); edge = lambda y: (40 if WOMAN else 38) + 26 * smooth(1480 - y, 0, 420); w = lambda y: (56 if WOMAN else 68) * smooth(y, y1 - 12, gorge - 40) ** 0.75                                                                                                                                       # noqa: E731
        lap = lambda X: np.maximum.reduce([np.abs(X[:, 0]) - edge(X[:, 1]) - w(X[:, 1]), y1 - X[:, 1], edge(X[:, 1]) + 4.0 - np.abs(X[:, 0]), X[:, 1] - gorge - 0.16 * (np.abs(X[:, 0]) - 60)]) + 1e3 * (X[:, 2] < 0)                                                                                                    # noqa: E731
        self.lift(g, lap, lambda X: 2.2 + 5.5 * np.exp(-np.maximum(np.abs(X[:, 0]) - edge(X[:, 1]), 0) / 9), "lapel", sub=2, sink=1.5, shade=0.95, even=30); nl = lambda X: K.neckline(X, 1478, 1556, -4)                                                                                     # noqa: E731
        col = lambda X: np.maximum.reduce([-nl(X) - 46 + 10 * smooth(X[:, 2], 0, 60), np.where(X[:, 2] > 0, gorge + 9 + 0.16 * (np.abs(X[:, 0]) - 60) - X[:, 1], -50), np.abs(X[:, 0]) - 128])                                                                                     # noqa: E731
        self.lift(g, col, lambda X: 2.8 + 7.5 * np.exp(-np.maximum(-nl(X), 0) / 10), "collar", sub=2, sink=1.5, shade=0.95, even=120); py = 985 if WOMAN else 962
        for s in (1, -1): self.lift(g, lambda X: duty.box(X[:, 0] * s, X[:, 1] + 0.10 * (X[:, 0] * s - 130), 134 if not WOMAN else 124, py, 64 if not WOMAN else 56, 25, 9) + 1e3 * (X[:, 2] < -60), 2.2, "pocketflap" + "LR"[s < 0], sub=2, even=60)                                                                 # noqa: B023
        if not WOMAN: self.lift(g, lambda X: np.maximum(np.abs(X[:, 0] - 112) - 46, np.abs(X[:, 1] - 1322 - 0.12 * (X[:, 0] - 112)) - 11) + 1e3 * (X[:, 2] < 0), 1.6, "breastpocket", sub=2, even=60)
        for j, y in enumerate((y1 - 22, y1 - 112)): self.button(g, -(edge(y) + 15), y, 1.0, "button%d" % j, col=(0.03, 0.028, 0.028))

    def tie(self):
        g = "dress"; half = lambda y: np.interp(y, [1012, 1046, 1180, 1440, 1462], [1.5, 37, 31, 17, 15]); off = lambda y: 5 * np.sin((1470 - y) / 120.0); f = lambda X: np.maximum.reduce([np.abs(X[:, 0] - off(X[:, 1])) - half(X[:, 1]), 1014 - X[:, 1], X[:, 1] - 1456]) + 1e3 * (X[:, 2] < 0); red = np.array((0.115, 0.014, 0.022))                                       # noqa: E731
        uv = lambda X: np.column_stack([X[:, 0] + X[:, 1], X[:, 1] - X[:, 0]]) / 1.414 / TILE["twill"]; self.lift(g, f, lambda X: 3.0 + 3.2 * np.sqrt(np.clip(1 - ((X[:, 0] - off(X[:, 1])) / (half(X[:, 1]) + 1)) ** 2, 0, 1)), "tie", "xtwill", uv, red, 2, 1.0); fr = self.spot(g, 0, 1456, 14); B = extras.pouch((19, 20, 11), 3.0, 32, 18); V = B.reshape(-1, 3).copy(); V[:, 0] *= 1 + 0.26 * V[:, 1] / 20; V[:, 2] += 9; T = sheet(B); T = T if (normals(V, T) * (V - V.mean(0))).sum() > 0 else T[:, ::-1]; self.mount("tieknot", fr[:4], fr[4], [("", "twill", V, T, red * 1.05)], seat=False)
        for s in (1, -1): P = [self.spot(g, s * x, y, 8) for x, y in ((12, 1462), (30, 1480), (46, 1494))]; q = spline(np.array([p[0] + p[3] * 4.5 for p in P]), 8); W = np.array([P[min(int(i / len(q) * 3), 2)][4] for i in range(len(q))]); out = []; extras.strap(self.trunk, q, np.array([P[1][3]] * len(q)), 8.0, 2.4, red, "b", out, mat="twill", W=W); _, _, V, n, uv_, w, T, c = out[0]; self.put("tieband" + "LR"[s < 0], "xtwill", V, n, uv_, w, T, c)

    def snap(self, g, x, y, up, name, col=GUN):
        fr = self.spot(g, x, y, 10); V, T = turn3(turned([(0, 1.5), (3.6, 1.3), (5.2, 0.5), (5.4, -0.6)], 16), (0, 0, up)); self.solid(name, "metal", self.place(fr, V), T, col, fr[4], V)


def turn3(m, at):
    """A turned shape stood up out of a surface (its axis along z) at a place."""
    V, T = m; return np.column_stack([V[:, 0], -V[:, 2], V[:, 1]]) + np.array(at, float), T


def slab_out(G, thick):
    """A sheet of points standing away from the middle of the head, made `thick` inwards."""
    n, m = G.shape[:2]; V = G.reshape(-1, 3); T = sheet(G); N = normals(V, T)
    if (N * (V - extras.C)).sum() < 0: T, N = T[:, ::-1], -N
    r = rims(T); k = len(V); return np.vstack([V, V - N * thick]), np.vstack([T, T[:, ::-1] + k, np.column_stack([r[:, 1], r[:, 0], r[:, 0] + k]), np.column_stack([r[:, 1], r[:, 0] + k, r[:, 1] + k])])


def spl(P, n):
    """A closed outline rounded."""
    return signs.smooth_line(np.asarray(P, float), n)


def spline3(P, n):
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; from_ = np.linspace(0, s[-1], n)
    from scipy.interpolate import PchipInterpolator
    return np.column_stack([PchipInterpolator(s, P[:, j])(from_) for j in range(P.shape[1])])


def slab(G, thick):
    """A grid of points (n, m, 3) made into a sheet with a thickness, closed all round."""
    n, m = G.shape[:2]; V = G.reshape(-1, 3); T = sheet(G); N = normals(V, T)
    if N[:, 2].sum() + N[:, 1].sum() < 0: T = T[:, ::-1]; N = -N
    r = rims(T); k = len(V); return np.vstack([V, V - N * thick]), np.vstack([T, T[:, ::-1] + k, np.column_stack([r[:, 1], r[:, 0], r[:, 0] + k]), np.column_stack([r[:, 1], r[:, 0] + k, r[:, 1] + k])])


# ---- materials ---------------------------------------------------------------------------------------
def paint(folder, size=512):
    from PIL import Image
    from scipy.ndimage import gaussian_filter
    y, x = np.meshgrid(np.arange(size) / size, np.arange(size) / size, indexing="ij"); rng = np.random.default_rng(9); cloud = lambda s: (lambda g: (g - g.min()) / np.ptp(g))(gaussian_filter(rng.normal(size=(size, size)), s, mode="wrap")); mats = {}                  # noqa: E731
    k = 14; a, b = np.mod(x * k, 1), np.mod(y * k, 1); over = np.mod(np.floor(x * k) + np.floor(y * k), 2) > 0; yarn = np.where(over, np.sin(np.pi * a) ** 0.5 * (0.75 + 0.25 * np.sin(np.pi * b)), np.sin(np.pi * b) ** 0.5 * (0.75 + 0.25 * np.sin(np.pi * a))); fibre = 0.5 + 0.5 * np.sin(np.where(over, b, a) * TAU * 3); mats["web"] = (0.58 + 0.42 * yarn + 0.10 * (cloud(1.0) - 0.5) + 0.05 * (fibre - 0.5), 0.55 * yarn + 0.05 * fibre, 0.84 - 0.05 * yarn)
    c = cloud(1.3); mats["poly"] = (0.93 + 0.10 * (cloud(18) - 0.5) + 0.06 * (c - 0.5), 0.16 * c + 0.05 * cloud(3), 0.56 + 0.10 * cloud(10))
    for n, (c, h, ro) in mats.items():
        mm = TILE[n] / size; gy, gx = np.gradient(np.pad(h, 1, mode="wrap")); gx, gy = gx[1:-1, 1:-1] / mm, gy[1:-1, 1:-1] / mm; N = np.stack([-gx, gy, np.ones_like(gx)], -1); N /= np.linalg.norm(N, axis=-1, keepdims=True); occ = np.clip(1 - 0.5 * (h.max() - h) / np.ptp(h), 0, 1)
        for s, im in (("albedo", np.repeat(np.clip(c, 0, 1)[..., None] ** (1 / 2.2), 3, 2)), ("normal", N * 0.5 + 0.5), ("arm", np.stack([occ, ro, 0 * x], -1))): Image.fromarray((np.clip(im, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(folder, "x%s_%s.jpg" % (n, s)), quality=94, subsampling=0)


if __name__ == "__main__": paint(sys.argv[sys.argv.index("--") + 1])
