"""Skins that can be cut: a car's body as one smooth wrap (nose, sides, tail and top), and its
glasshouse as another. Panels, doors, windows, arches, lamps and grilles are cut out of them
exactly, by any function of position, keeping the uncut skin's smooth normals."""
from kit import *
from scipy.ndimage import gaussian_filter1d

GAP = 0.0019


class Skin(Surf):
    """A Surf that also carries (s, v): where on the wrap each point is.
    s: 0..1 round the front corner from the middle, 1..2 down the side, 2..3 round the back.
    v: 0..1 up the side, 1..2 in across the top."""

    def __init__(self, P, N, T, A):
        super().__init__(P, N, T); self.A = np.asarray(A, float)

    def cut(self, f):
        d = f(self.P, self.A); s = d > 0; T = self.T; k = s[T].sum(1); keep = T[k == 3]
        P, N, A, out, n0 = [self.P], [self.N], [self.A], [keep], len(self.P)
        mix = T[(k == 1) | (k == 2)]
        if len(mix):
            odd = np.where(s[mix].sum(1) == 1, np.argmax(s[mix], 1), np.argmin(s[mix], 1)); r = np.arange(len(mix))
            a, b, c = mix[r, odd], mix[r, (odd + 1) % 3], mix[r, (odd + 2) % 3]
            ue, inv = np.unique(np.sort(np.concatenate([np.c_[a, b], np.c_[a, c]]), 1), axis=0, return_inverse=True); inv = inv.ravel()
            i, j = ue.T; lo, hi = np.zeros(len(ue)), np.ones(len(ue)); di, dj = d[i].copy(), d[j].copy(); t = di / (di - dj)
            mx = lambda X: X[i] * (1 - t)[:, None] + X[j] * t[:, None]
            for _ in range(5):
                w = f(mx(self.P), mx(self.A)); same = (w > 0) == (di > 0)
                lo, hi = np.where(same, t, lo), np.where(same, hi, t); di, dj = np.where(same, w, di), np.where(same, dj, w)
                t = lo + (hi - lo) * np.clip(di / np.where(di == dj, 1, di - dj), .02, .98)
            P.append(mx(self.P)); N.append(unit(mx(self.N))); A.append(mx(self.A))
            ab, ac = n0 + inv[:len(mix)], n0 + inv[len(mix):]; one = s[a]
            out += [np.stack([a, ab, ac], 1)[one], np.stack([ab, b, c], 1)[~one], np.stack([ab, c, ac], 1)[~one]]
        P, N, A, T = map(np.concatenate, (P, N, A, out)); used = np.unique(T); m = np.full(len(P), -1); m[used] = np.arange(len(used))
        return Skin(P[used], N[used], m[T], A[used]).weld()

    def split(self, f, gap=GAP):
        """(inside, outside) of f > 0, with a panel gap between."""
        return self.cut(lambda P, A: f(P, A) - gap), self.cut(lambda P, A: -f(P, A) - gap)

    def weld(self, tol=2e-5):
        if len(self.T) == 0: return self
        _, idx, inv = np.unique(np.round(self.P / tol).astype(np.int64), axis=0, return_index=True, return_inverse=True)
        T = inv.ravel()[self.T]; T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
        return Skin(self.P[idx], self.N[idx], T, self.A[idx])

    def offset(self, d): return Skin(self.P + self.N * d, self.N, self.T, self.A)

    def loops(self, where=None, step=.008, smooth=1.2, least=.06):
        """The open edges as evenly spaced point lines: [(points, normals, closed)]."""
        e = self.border(); keep = np.ones(len(e), bool)
        if where is not None:
            w = where(self.P, self.A); keep = w[e[:, 0]] & w[e[:, 1]]
        e = e[keep]; nxt = dict(e.tolist()); starts = set(nxt) - set(nxt.values()); out = []
        todo = list(starts) + [k for k in nxt if k not in starts]; seen = set()
        for k in todo:
            if k in seen: continue
            ch = [k]; seen.add(k); closed = False
            while ch[-1] in nxt:
                q = nxt[ch[-1]]
                if q == k: closed = True; break
                if q in seen: break
                ch.append(q); seen.add(q)
            p, n = self.P[ch], self.N[ch]
            if closed: p, n = np.r_[p, p[:1]], np.r_[n, n[:1]]
            d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))]
            if d[-1] < least: continue
            m = max(6, int(d[-1] / step)); t = np.linspace(0, d[-1], m, endpoint=not closed)
            md = "wrap" if closed else "nearest"
            I = lambda X: gaussian_filter1d(np.stack([np.interp(t, d, X[:, c]) for c in range(3)], 1), smooth, axis=0, mode=md)
            out.append((I(p), unit(I(n)), closed))
        return out


def tidy(N):
    bad = np.linalg.norm(N, axis=-1) < .5
    if bad.any():
        for i in range(N.shape[0]):
            r = i + 1 if i < N.shape[0] // 2 else i - 1
        order = list(range(N.shape[0] // 2, -1, -1)) + list(range(N.shape[0] // 2, N.shape[0]))
        for i in order:
            b = bad[i]
            if b.any(): N[i, b] = N[min(i + 1, N.shape[0] - 1) if i < N.shape[0] // 2 else i - 1, b]
    return N


class Wrap:
    """zf, zr(v): the nose and the tail at each height; W(z) half width; tuck(v) the side's section;
    yb(z) lower edge; top(a, z) height across the top, a = 0 middle .. 1 edge; cf, cr: corner lengths;
    pf, pr: how square the corners are in plan (2 round); soft: the shoulder's radius (m)."""

    def __init__(w, zf, zr, W, tuck, yb, top, cf, cr, pf=2.6, pr=2.6, soft=.03, disp=None, res=.014, open_top=False):
        w.W, w.tuck, w.top, w.yb, w.res = W, tuck, top, yb, res
        zz = np.linspace(zr(.5), zf(.5), 40); Hh = float(np.mean(top(np.ones(40), zz) - yb(zz))); n1 = max(5, int(Hh / res)); n2 = max(4, int(float(W(zz).max()) / res))
        def corner(p, c):
            th = np.linspace(0, np.pi / 2, 400); x, z = np.sin(th) ** (2 / p), np.cos(th) ** (2 / p)
            d = np.r_[0, np.cumsum(np.hypot(np.diff(x) * float(W(zz).max()), np.diff(z) * c))]; m = max(5, int(d[-1] / res)); t = np.linspace(0, d[-1], m + 1)
            return np.interp(t, d, x), np.interp(t, d, z), t / d[-1]
        fx, fz, fs = corner(pf, cf); bx, bz, bs = corner(pr, cr)
        m = max(6, int((zf(.5) - zr(.5) - cf - cr) / res)); q = np.linspace(0, 1, m + 1)[1:-1]
        cx = np.r_[fx, np.ones(len(q)), bx[::-1]]; S = np.r_[fs, 1 + q, 3 - bs[::-1]]
        v = np.linspace(0, 1, n1 + 1); Zf, Zr = zf(v), zr(v); ln = np.clip((Zf - Zr) * .90 / (cf + cr), None, 1.); cF, cR = cf * ln, cr * ln
        Z = np.concatenate([(Zf - cF)[None] + cF * fz[:, None], (Zf - cF)[None] + ((Zr + cR) - (Zf - cF))[None] * q[:, None], (Zr + cR)[None] - cR * bz[::-1][:, None]])
        X = W(Z) * tuck(v)[None] * cx[:, None]; a = cx[:, None]
        Yt = top(np.repeat(a, n1 + 1, 1), Z); Yb = yb(Z); Y = Yb + v[None] * (Yt - Yb)
        ze, xe = Z[:, -1:], X[:, -1:]; r = np.linspace(0, 1, n2 + 1)[1:][None]
        X2 = xe * (1 - r); Z2 = np.repeat(ze, n2, 1); Y2 = top(cx[:, None] * (1 - r), Z2)
        G = np.stack([np.c_[X, X2], np.c_[Y, Y2], np.c_[Z, Z2]], -1)
        if soft > 0:
            k = min(60, n2 - 1); M = np.concatenate([G, G[:, -2:-2 - k:-1] * (-1, 1, 1)], 1); sg = soft / res
            B = gaussian_filter1d(M, sg, axis=1, mode="nearest")[:, :G.shape[1]]; wt = np.clip(np.arange(G.shape[1]) / (2 * sg + 1), 0, 1)[None, :, None]
            G = G + (B - G) * wt
        G[:, -1, 0] = 0; G[0, :, 0] = 0; G[-1, :, 0] = 0
        A = np.stack([np.repeat(S[:, None], G.shape[1], 1), np.repeat(np.r_[v, 1 + r[0]][None], len(S), 0)], -1)
        def normals(G):
            du, dv = np.gradient(G, axis=1), np.gradient(G, axis=0); N = np.cross(dv, du); l = np.linalg.norm(N, axis=-1, keepdims=True); N = np.where(l > 1e-9, N / np.maximum(l, 1e-12), 0)
            if N[len(S) // 2, n1 // 2, 0] < 0: N = -N
            N[0, :, 0] = 0; N[-1, :, 0] = 0; N[:, -1, 0] = 0
            return tidy(unit(N))
        N = normals(G)
        if disp is not None:
            G = G + N * disp(G.reshape(-1, 3), A.reshape(-1, 2)).reshape(G.shape[:2])[..., None]; G[:, -1, 0] = 0; G[0, :, 0] = 0; G[-1, :, 0] = 0; N = normals(G)
        w.G, w.N, w.A, w.n1 = G, N, A, n1
        P = G.reshape(-1, 3); T = ring_tris(*G.shape[:2], False); fn = face_normals(P, T); T = T[np.linalg.norm(fn, axis=1) > 1e-10]; fn = face_normals(P, T)
        Nf = N.reshape(-1, 3); fl = np.einsum("ij,ij->i", fn, Nf[T].sum(1)) < 0; T[fl] = T[fl][:, ::-1]
        w.skin = Skin(P, Nf, T, A.reshape(-1, 2)).weld()

    def ring(w, y, front=True, out=0., smax=1.25):
        """A line round one end at height y (x >= 0, from the middle outward), pushed out by `out`."""
        S = w.A[:, 0, 0]; idx = np.where(S <= smax)[0] if front else np.where(S >= 3 - smax)[0][::-1]; p, n = [], []
        for i in idx:
            Y = w.G[i, :w.n1 + 1, 1]; k = np.clip(np.searchsorted(Y, y), 1, w.n1); t = np.clip((y - Y[k - 1]) / max(Y[k] - Y[k - 1], 1e-6), 0, 1)
            p.append(w.G[i, k - 1] * (1 - t) + w.G[i, k] * t); n.append(w.N[i, k])
        p, n = np.array(p), np.array(n); n[:, 1] = 0; n = unit(n); p[:, 1] = y
        return p + n * out, n


class Probe:
    """Ray casts onto skins, to set things on them."""

    def __init__(s, *surfs):
        from mathutils.bvhtree import BVHTree
        P = np.concatenate([q.P for q in surfs]); o = np.cumsum([0] + [len(q.P) for q in surfs]); T = np.concatenate([q.T + k for q, k in zip(surfs, o)])
        s.b = BVHTree.FromPolygons(P.tolist(), T.tolist())

    def hit(s, o, d):
        o, d = np.array(o, float), np.array(d, float); m = np.array([-1. if o[0] < 0 else 1., 1, 1]); o, d = o * m, d * m; o[0] = max(o[0], 2e-4)
        q, n, _, _ = s.b.ray_cast(o.tolist(), d.tolist())
        if q is None: return None, None
        n = np.array(n); n = n if n @ d < 0 else -n
        if o[0] < 1e-3: n[0] = 0; n = unit(n)
        return np.array(q) * m, n * m

    def side(s, z, y): return s.hit((3, y, z), (-1, 0, 0))
    def front(s, x, y): return s.hit((x, y, 6), (0, 0, -1))
    def back(s, x, y): return s.hit((x, y, -6), (0, 0, 1))
    def down(s, x, z): return s.hit((x, 4, z), (0, -1, 0))

    def line(s, fn, pts, off=0.):
        P, N = [], []
        for a in pts:
            p, n = fn(*a)
            if p is not None: P.append(p + n * off); N.append(n)
        return np.array(P), np.array(N)


# --- fields: > 0 inside ---

def rrect(e, r):
    """A rounded box from its edges' inside distances (each > 0 inside)."""
    e = np.stack(e); m = np.maximum(r - e, 0); return np.where(e.min(0) > r, e.min(0), r - np.sqrt((m ** 2).sum(0)))


def oval(u, v, cu, cv, ru, rv, p=2.):
    k = (np.abs((u - cu) / ru) ** p + np.abs((v - cv) / rv) ** p) ** (1 / p); return (1 - k) * min(ru, rv)
