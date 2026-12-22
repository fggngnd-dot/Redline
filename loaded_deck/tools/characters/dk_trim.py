"""Everything sewn on after the cloth has hung: collars, lapels, flaps, buttons,
ties, belts. Each is laid onto the finished surface, so it follows its folds."""

import numpy as np
import mathutils

from dk_cut import Piece, resample
from dk_form import sm, blur
import dk_drape as D


class Surface:
    """The outside of what is worn so far."""

    def __init__(self, sewn):
        self.s = sewn
        self.T = sewn.tris(); self.V = sewn.P
        self.tree = D.bvh(self.V, self.T)

    def cast(self, p, d, lift=0.0, reach=0.3):
        """From p + d*reach back along -d onto the surface, then `lift` off it."""
        p, d = np.atleast_2d(p).astype(float), np.atleast_2d(d).astype(float)
        d = np.broadcast_to(d / np.linalg.norm(d, axis=1, keepdims=True), p.shape)
        lift = np.broadcast_to(lift, len(p))
        out = p.copy()
        for i in range(len(p)):
            hit = self.tree.ray_cast(mathutils.Vector(p[i] + d[i] * reach), mathutils.Vector(-d[i]), reach * 2)
            if hit[0] is None:
                hit = self.tree.find_nearest(mathutils.Vector(p[i]))
            n = np.array(hit[1]); n = n if n @ d[i] > 0 else -n
            out[i] = np.array(hit[0]) + n * lift[i]
        return out

    def near(self, p, lift=0.0):
        p = np.atleast_2d(p); out = p.copy(); N = p.copy()
        for i, q in enumerate(p):
            loc, n, _k, _d = self.tree.find_nearest(mathutils.Vector(q))
            out[i] = np.array(loc) + np.array(n) * lift; N[i] = np.array(n)
        return out, N


def front_line(P):
    """The left front edge of an open garment, top (shoulder seam) to hem."""
    return np.vstack([P["front"].P[:, 0], P["body"].P[1:, 0]])


def lapel(surf, line, y_button, gorge_y, width, name="lapel", rows=18, cols=6, peak=0.35, shawl=False, side=1):
    """Folds the front back along its edge from the button up to the gorge."""
    ln = line[line[:, 1].argsort()]
    ys = np.linspace(y_button, gorge_y, rows)
    E = np.stack([np.interp(ys, ln[:, 1], ln[:, k]) for k in range(3)], -1)
    u = np.linspace(0, 1, rows)
    tan = np.gradient(E, axis=0); tan /= np.linalg.norm(tan, axis=1, keepdims=True)
    lat = np.stack([tan[:, 1], -tan[:, 0], 0 * tan[:, 0]], -1) * side
    lat /= np.linalg.norm(lat, axis=1, keepdims=True)
    if shawl:
        w = width * np.sin(np.pi * (0.03 + 0.62 * u)) ** 0.8
    else:
        w = width * (0.04 + 0.96 * sm(-0.05, 0.92, u) ** 0.85)
    c = np.linspace(0, 1, cols) ** 1.15
    G = np.zeros((rows, cols, 3)); tops = np.zeros((rows, cols))
    for i in range(rows):
        G[i] = E[i] + lat[i] * (c * w[i])[:, None]
        if not shawl:                                  # the top edge climbs or drops to the notch
            G[i, :, 1] += -0.1 * width * 0 + (u[i] ** 3) * c * width * (-0.18 + peak * 0.3)
    q = surf.cast(G.reshape(-1, 3), (0, 0, 1)).reshape(G.shape)
    d = (c[None] * w[:, None])
    roll = 0.0052 * np.exp(-((d - 0.006) / 0.010) ** 2) * sm(0.0, 0.25, u)[:, None]
    lift = 0.0035 + roll
    q2 = surf.cast(G.reshape(-1, 3), (0, 0, 1), lift.ravel()).reshape(G.shape)
    q2[:, 0] = E + np.array([0, 0, 0.0012]) - lat * 0.0008
    p = Piece(name, q2[::-1], s=np.linspace(0, width, cols), thick=0.0025, flip=side < 0)
    p.info["rigid"] = False
    return p


def neck_path(P, kf, nb, gorge_y=None):
    """Left neckline: from the gorge (or centre front) up to the shoulder seam and round to the centre back."""
    fr, bk = P["front"].P, P["back"].P
    line = fr[:, 0][::-1]
    if gorge_y is not None:
        line = line[line[:, 1] >= gorge_y - 1e-4]
        back = bk[0, :nb + 1][::-1]
        return np.vstack([line, back[1:]])
    return np.vstack([fr[0, :kf + 1], bk[0, :nb + 1][::-1][1:]])


def coat_collar(surf, path, stand=0.022, leaf=0.042, tip=0.036, notch=0.02, n=26, shawl_w=None, name="collar", lift=0.0045):
    """A turned-down collar, left half: rows from the gorge to the centre back,
    columns up the stand, over the roll and down the leaf."""
    S = resample(path, n=n)
    u = np.linspace(0, 1, n)
    st = stand * sm(0.05, 0.75, u)
    wd = (tip + (leaf - tip) * sm(0.1, 0.8, u)) if shawl_w is None else (shawl_w + (leaf - shawl_w) * sm(0.0, 0.8, u))
    cols = [0.0, 0.45, 0.85, 1.0]
    m = 6
    G = np.zeros((n, len(cols) + m, 3))
    tan = np.gradient(S, axis=0); tan /= np.linalg.norm(tan, axis=1, keepdims=True)
    axis = np.array([0, 0, S[-1, 2] + 0.07])
    for i in range(n):
        out = S[i] - np.array([0, S[i, 1], axis[2]]); out[1] = 0; out /= np.linalg.norm(out)
        side = np.cross(tan[i], [0, 0, 1.0]); side[2] = 0
        side = side if side[0] >= 0 else -side
        k = sm(0.15, 0.6, u[i])                        # in front it lies flat on the chest, behind it stands
        o = out * k + (side / max(np.linalg.norm(side), 1e-6)) * (1 - k)
        o /= np.linalg.norm(o)
        up = np.array([0, 1.0, 0])
        for j, c in enumerate(cols):
            G[i, j] = S[i] + up * st[i] * c - out * 0.004 * np.sin(np.pi * c) + np.array([0, 0, 0.001])
        R = S[i] + up * st[i]
        for j in range(m):
            c = (j + 1) / m
            drop = -up * wd[i] * k * 0.9 * c
            p = R + o * (wd[i] * c * (1 - 0.72 * k) + 0.004) + drop
            if shawl_w is None and i < 4:              # the notch: the collar's end slants back
                p = p + tan[i] * notch * c * (1 - i / 4) * 0.7
            G[i, len(cols) + j] = p
    # The leaf rests on what is under it.
    L = G[:, len(cols):].reshape(-1, 3)
    d = np.zeros_like(L)
    kk = np.repeat(sm(0.1, 0.5, u), m)[:, None]
    rad = L - np.array([0, 0, axis[2]]); rad[:, 1] = 0; rad /= np.linalg.norm(rad, axis=1, keepdims=True)
    d = np.array([0, 0.25, 1.0]) * (1 - kk) + (rad * 0.55 + np.array([0, 0.85, 0])) * kk
    c = np.tile(np.arange(1, m + 1) / m, n)
    hit = surf.cast(L, d, lift + 0.003 * np.exp(-((c - 0.15) / 0.2) ** 2), reach=0.12)
    near, N = surf.near(L)
    depth = np.einsum("ij,ij->i", L - hit, d / np.linalg.norm(d, axis=1, keepdims=True))
    w = np.maximum(sm(0.1, 0.55, c), 1 - kk[:, 0])[:, None]
    L2 = L * (1 - w) + hit * w
    L2 = np.where((depth < 0)[:, None], hit, L2)
    G[:, len(cols):] = L2.reshape(n, m, 3)
    return Piece(name, G, t=np.linspace(0, np.linalg.norm(np.diff(S, axis=0), axis=1).sum(), n), thick=0.0025, leaf_from=len(cols))


def shirt_collar(form, surf, path, stand=0.03, leaf=0.042, point=0.07, spread=0.045, gap=0.004, n=24, rounded=0.0, name="collar",
                 off=0.006, flare=0.006, front_drop=0.006):
    """Stand and leaf, left half, columns from the centre front to the centre back."""
    S = resample(path, n=n)
    f = np.linspace(0, 1, n)
    zc = 0.5 * (S[0, 2] + S[-1, 2])
    rad = S - np.array([0, 0, zc]); rad[:, 1] = 0; rn = np.linalg.norm(rad, axis=1, keepdims=True); rad = rad / rn
    # The top of the stand closes in on the neck.
    h = stand - front_drop * (1 - sm(0, 0.35, f))
    T = S + np.array([0, 1.0, 0]) * h[:, None]
    neck = np.array([_radius(form, T[i], rad[i], zc) for i in range(n)])
    neck = blur(neck, 1.5)
    r_top = np.maximum(neck + off, rn[:, 0] - 0.012)
    T = np.array([0, 0, zc]) + rad * r_top[:, None] + np.array([0, 1.0, 0]) * T[:, 1:2]
    k = np.linspace(0, 1, 5)[:, None, None]
    st = S * (1 - k) + T * k
    st[:, 0, 0] = 0
    A = Piece(name + "_stand", st[::-1], thick=0.002)
    # The leaf: from the top of the stand down to its edge.
    m = 7
    G = np.zeros((m, n, 3))
    top = T + rad * 0.0022
    top[0, 0] = gap
    # The bottom edge: from the point round to the back.
    tip = np.array([spread, T[0, 1] - point * 0.92, 0])
    low = T[:, 1] - leaf
    b = np.zeros((n, 3))
    q = sm(0.0, 0.42, f)
    ang = np.arctan2(rad[:, 0], rad[:, 2])
    ang_tip = np.arctan2(tip[0], S[0, 2] - zc + 0.012)
    ab = ang_tip + (np.pi - ang_tip) * f
    yb = tip[1] * (1 - q) + low * q
    if rounded:
        yb = yb + rounded * (1 - sm(0, 0.12, f))
    for i in range(n):
        o = np.array([np.sin(ab[i]), 0, np.cos(ab[i])])
        rr = r_top[i] + 0.016 + flare
        b[i] = np.array([0, yb[i], zc]) + o * rr
    b[-1, 0] = 0
    for r in range(m):
        c = r / (m - 1)
        G[r] = top * (1 - c) + b * c
        G[r] += rad * 0.0045 * np.sin(np.pi * min(1, c * 1.3)) ** 1
    L = G[2:].reshape(-1, 3)
    d = np.tile(rad * 0.8 + np.array([0, 0.75, 0]), (m - 2, 1))
    hit = surf.cast(L, d, 0.004, reach=0.09)
    dd = d / np.linalg.norm(d, axis=1, keepdims=True)
    depth = np.einsum("ij,ij->i", L - hit, dd)
    c = np.repeat(np.arange(2, m) / (m - 1), n)
    w = sm(0.35, 1.0, c)[:, None]
    L = np.where((depth < 0)[:, None], hit, L * (1 - w) + hit * w)
    # It never cuts into its own stand.
    G[2:] = L.reshape(m - 2, n, 3)
    r_now = np.linalg.norm((G - np.array([0, 0, zc]))[:, :, [0, 2]], axis=2)
    need = r_top[None] + 0.0035
    fix = (r_now < need) & (np.arange(m)[:, None] > 0)
    dirv = (G - np.array([0, 0, zc])) * [1, 0, 1]; dirv /= np.maximum(np.linalg.norm(dirv, axis=2, keepdims=True), 1e-9)
    G = G + dirv * (np.where(fix, need - r_now, 0))[..., None]
    G[:, -1, 0] = 0
    return A, Piece(name + "_leaf", G, thick=0.0022, stitch=[("b", 0.006), ("l", 0.006)])


def _radius(form, p, rad, zc):
    s = form.neck
    m = np.abs(s[:, 1] - p[1]) < 0.012
    q = s[m] - np.array([0, 0, zc])
    along = q @ rad
    side = np.abs(q @ np.array([rad[2], 0, -rad[0]]))
    k = (side < 0.015) & (along > 0)
    return along[k].max() if k.any() else 0.05


def patch(surf, corners, name, d=(0, 0, 1), lift=0.0025, rows=4, cols=8, bulge=0.0, thick=0.002, paint="cloth", reach=0.15, sink_top=False, **info):
    """A four-cornered patch (top left, top right, bottom right, bottom left) laid on the cloth."""
    a, b, c, e = [np.asarray(q, float) for q in corners]
    u = np.linspace(0, 1, cols)[None, :, None]; v = np.linspace(0, 1, rows)[:, None, None]
    G = (a * (1 - u) + b * u) * (1 - v) + (e * (1 - u) + c * u) * v
    dd = d(G.reshape(-1, 3)) if callable(d) else d
    lf = np.full((rows, cols), lift) + bulge * np.sin(np.pi * np.linspace(0, 1, rows))[:, None]
    if sink_top:
        lf[0] = 0.0006
    P = surf.cast(G.reshape(-1, 3), dd, lf.ravel(), reach=reach).reshape(G.shape)
    return Piece(name, P, paint=paint, thick=thick, **info)


def outward(zc=0.02):
    def f(p):
        q = p - np.array([0, 0, zc]); q[:, 1] = 0
        return q / np.maximum(np.linalg.norm(q, axis=1, keepdims=True), 1e-9)
    return f


def button(surf, at, d=(0, 0, 1), r=0.0095, h=0.0032, name="button", paint="button", dome=0.0, lift=0.0012, thick=0):
    """A small lathe-turned button, its back on the cloth."""
    d = np.asarray(d(np.atleast_2d(np.asarray(at, float)))[0] if callable(d) else d, float)
    c = surf.cast(np.asarray(at, float), d, lift)[0]
    _q, n = surf.near(c); n = n[0]
    d /= np.linalg.norm(d)
    n = n if n @ d > 0 else -n
    n = n * 0.6 + d * 0.4; n /= np.linalg.norm(n)
    x = np.cross([0, 1, 0], n); x /= np.linalg.norm(x); y = np.cross(n, x)
    prof = [(1.0, 0.0), (1.0, 0.75), (0.86, 1.0), (0.45, 0.8 + dome * 1.6), (0.0, 0.8 + dome * 2)]
    k = 12
    a = np.linspace(0, 2 * np.pi, k + 1)
    G = np.array([[c + n * h * z + (x * np.cos(t) + y * np.sin(t)) * r * q for t in a] for q, z in prof])
    rr = [0]
    for i in range(1, len(prof)): rr.append(rr[-1] + max(r * abs(prof[i][0] - prof[i - 1][0]), h * abs(prof[i][1] - prof[i - 1][1])))
    p = Piece(name, G, s=np.linspace(0, 2 * np.pi * r, k + 1), t=rr, paint=paint, rigid=True)
    p.info["norim"] = True
    p.info["round"] = 2
    p.info["radius"] = r
    return p


def ribbon(surf, line, width, name, lift=0.003, cols=4, up=(0, 1, 0), paint="cloth", round_=0.0015, thick=0.0025, d=None, **info):
    """A strip along a line on the surface (belts, hat bands): width measured along `up`."""
    line = np.asarray(line, float)
    v = (np.linspace(0.5, -0.5, cols))
    G = line[None] + np.asarray(up, float)[None, None] * (v * width)[:, None, None]
    dd = d(G.reshape(-1, 3)) if callable(d) else d
    lf = lift + round_ * (1 - (2 * v) ** 2)
    P = surf.cast(G.reshape(-1, 3), dd, np.repeat(lf, len(line)), reach=0.12).reshape(G.shape)
    return Piece(name, P, paint=paint, thick=thick, **info)


def loft(rings, name, paint="cloth", flip=False, **info):
    return Piece(name, np.asarray(rings), paint=paint, flip=flip, **info)


def tie(surf, knot, y_end, width=0.055, step=0.02):
    """A narrow tie: a four-in-hand knot and the blade down the shirt front."""
    out = []
    kx, ky, kz = knot
    # Knot: a tapered, slightly lopsided wedge.
    a = np.linspace(0, 2 * np.pi, 15)
    R = []
    for v, w, dpt in ((0.0, 0.010, 0.006), (0.0, 0.0155, 0.0095), (0.35, 0.0145, 0.0105), (0.75, 0.0115, 0.009), (1.0, 0.0095, 0.0065), (1.02, 0.007, 0.004)):
        y = ky - v * 0.034
        c = surf.cast((0.0, y, 0), (0, 0, 1), 0.003)[0]
        cz = c[2] * 0.35 + kz * 0.65 * (1 - v) + c[2] * 0.65 * v
        R.append(np.stack([0.0012 * v + w * np.sin(a), np.full(15, y) + 0.003 * np.sin(a) * (1 - v), cz + 0.004 + dpt * np.cos(a)], -1))
    out.append(loft(R, "knot", paint="silk", norim=True, bias=1, round=1))
    ks = R[-2]
    y0 = ky - 0.030
    n = int((y0 - y_end) / step)
    ys = np.linspace(y0, y_end, n + 1)
    c = np.linspace(-1, 1, 7)
    v = (ys - y_end) / (y0 - y_end)
    w = np.interp(v, [0, 0.12, 0.5, 1.0], [width, width, width * 0.82, 0.018]) / 2
    G = np.zeros((n + 1, 7, 3))
    for i in range(n + 1):
        G[i] = np.stack([c * w[i], np.full(7, ys[i]) + (np.abs(c) * w[i] * 0.95 if i == n else 0), 0 * c], -1)
    lf = 0.0055 + 0.0030 * (1 - np.abs(c) ** 2)[None] * np.ones((n + 1, 1)) + (0.006 * sm(0.93, 1.0, v))[:, None]
    P = surf.cast(G.reshape(-1, 3), (0, 0, 1), lf.ravel()).reshape(G.shape)
    P[:, :, 2] = blur(P[:, :, 2], 1.6, 0)
    P[:, :, 2] = np.maximum(P[:, :, 2], P[:, :, 2].max(1, keepdims=True) - 0.006)
    out.append(Piece("blade", P, paint="silk", thick=0.003, bias=1))
    return out


def bow(surf, at, width=0.115, height=0.04):
    """A bow tie: two folded wings and the knot between them."""
    x0, y0, z0 = at
    out = []
    a = np.linspace(0, 2 * np.pi, 17)
    for sd in (1, -1):
        R = []
        for v in np.linspace(0, 1, 9):
            x = sd * (0.005 + v * (width / 2 - 0.005))
            h = height / 2 * (0.36 + 0.64 * sm(0, 0.75, v))
            t = 0.0055 * (0.75 + 0.5 * np.sin(np.pi * v)) * (0.65 if v == 1 else 1)
            z = z0 + 0.004 - 0.9 * max(0, abs(x) - 0.012) ** 1.5
            pl = 0.0016 * np.cos(np.linspace(0, 2 * np.pi, 17) * 6) * (1 - v)
            R.append(np.stack([np.full(17, x), y0 + (h + pl) * np.sin(a), z + t * np.cos(a)], -1))
        R.append(R[-1] * [1, 0, 0] + np.array([0, y0, R[-1][:, 2].mean()]) + (R[-1] - R[-1].mean(0)) * [0, 0.9, 0.05])
        out.append(loft(R, "wing" + ("" if sd > 0 else "R"), paint="silk", norim=True, round=1))
    R = []
    for v, k in ((-1, 0.55), (-0.96, 0.9), (-0.4, 1.0), (0.4, 1.0), (0.96, 0.9), (1, 0.55)):
        R.append(np.stack([v * 0.0085 * np.ones(17), y0 + 0.0115 * k * np.sin(a), z0 + 0.0045 + 0.0085 * k * np.cos(a)], -1))
    out.append(loft(R, "bowknot", paint="silk", norim=True, round=1))
    return out
