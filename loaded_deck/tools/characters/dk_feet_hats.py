"""Shoes and hats: made round the foot and the head rather than cut from cloth."""

import numpy as np

import dk_drape as D
import dk_trim as T
from dk_cut import Piece
from dk_form import blur, hull, polar, sm


def shoe(form, o):
    """One left shoe. Columns go round the sole's outline (heel, outside, toe, inside),
    rows climb from the sole to the topline, or to the ridge over the toes."""
    S = form.S
    foot = S[(S[:, 1] < o.get("reach", 0.10)) & (S[:, 0] > 0.0)]
    low = foot[foot[:, 1] < 0.055]
    # The foot's own axis, heel to toe, on the ground.
    c = low[:, [0, 2]].mean(0)
    _u, _s, vt = np.linalg.svd(low[:, [0, 2]] - c, full_matrices=False)
    ax = vt[0] if vt[0][1] > 0 else -vt[0]
    lat = np.array([ax[1], -ax[0]])
    lat = lat if lat[0] > 0 else -lat
    al = lambda p: (p[:, [0, 2]] - c) @ ax
    sd = lambda p: (p[:, [0, 2]] - c) @ lat
    a_low, s_low = al(low), sd(low)
    e = o.get("ease", 0.0045)
    z0, z1 = a_low.min() - e - 0.001, a_low.max() + o.get("toe", 0.016)
    Lg = z1 - z0
    ts = np.linspace(0, 1, 41)
    wo, wi, top = np.zeros(41), np.zeros(41), np.zeros(41)
    af, sf = al(foot), sd(foot)
    for k, t in enumerate(ts):
        z = np.clip(z0 + t * Lg, a_low.min() + 0.006, a_low.max() - 0.004)
        m = np.abs(a_low - z) < 0.007
        wo[k], wi[k] = s_low[m].max(), s_low[m].min()
        m = np.abs(af - z) < 0.007
        top[k] = foot[m, 1].max()
    # The last is shaped from the foot's widths up to the toes; its ends are its own.
    e_ = np.clip(ts, 0.15, o.get("last", 0.80))
    wo, wi = np.interp(e_, ts, wo), np.interp(e_, ts, wi)
    wo, wi, top = blur(wo, 1.5), blur(wi, 1.5), blur(top, 1.5)
    mid, half = (wo + wi) / 2, (wo - wi) / 2 + e
    # Toe and heel are closed by round (or pointed) ends.
    taper, pw = o.get("taper", 0.66), o.get("point", 2.2)
    mid = blur(mid, 2)
    ends = lambda t: (1 - np.clip((t - taper) / (1 - taper), 0, 1) ** pw) ** (o.get("blunt", 1.0) / pw) * np.sqrt(1 - np.clip((0.17 - t) / 0.17, 0, 1) ** 2)
    M = lambda t: np.interp(t, ts, mid)
    H_ = lambda t: np.interp(t, ts, half) * ends(np.asarray(t, float))
    n = o.get("cols", 30)                              # columns per side
    # Even steps along the sole's edge, so toe and heel are round.
    fine = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, 3001))
    d = np.hypot(np.diff(H_(fine)), np.diff(fine * Lg))
    d = np.concatenate([[0], np.cumsum(d)])
    tt = np.interp(np.linspace(0, d[-1], n + 1), d, fine)
    tcol = np.concatenate([tt, tt[::-1][1:]])

    def outline(grow=0.0):
        w, m, zz = H_(tt), M(tt), z0 + tt * Lg
        p = np.vstack([np.stack([m + w, zz], -1), np.stack([m - w, zz], -1)[::-1][1:]])
        if grow:
            d = np.gradient(p, axis=0)
            nr = np.stack([d[:, 1], -d[:, 0]], -1)
            nr[0] = nr[-1] = [0, -1]; nr[n] = [0, 1]
            nr /= np.maximum(np.linalg.norm(nr, axis=1, keepdims=True), 1e-9)
            p = p + nr * grow
        return p

    def world(p, y):
        xz = c + np.outer(p[:, 0], lat) + np.outer(p[:, 1], ax)
        return np.stack([xz[:, 0], np.broadcast_to(y, len(p)), xz[:, 1]], -1)
    # The bodies stand barefoot on y = 0: the heel and sole take up the lowest part of
    # the shoe, where the foot itself is hidden.
    heel_h, sole, heel_len = o.get("heel", 0.018), o.get("sole", 0.0050), o.get("heel_len", 0.27)
    low_h = o.get("under", 0.0070)                     # top of the sole under the ball of the foot
    spring = lambda t: o.get("spring", 0.006) * np.clip((t - 0.78) / 0.22, 0, 1) ** 2
    O = outline()
    yb = low_h + (heel_h - low_h) * (1 - sm(heel_len - 0.05, heel_len + 0.30, tcol)) + spring(tcol)
    thr, tline = o["throat"], o["topline"]             # where the opening ends (0 heel .. 1 toe), and its height
    box = o.get("box", 0.034)
    I = np.zeros((len(O), 3))
    ring = o.get("ring", False)                        # an ankle boot: the opening closes round the ankle
    zt = z0 + thr * Lg
    if ring:
        zt = af[np.abs(foot[:, 1] - tline(thr)) < 0.009].max() + o.get("hug", 0.003)
    zmin = lambda y: af[np.abs(foot[:, 1] - y) < 0.009].min() - o.get("hug", 0.003)
    for j, t in enumerate(tcol):
        s = 1 if j <= n else -1
        zz = z0 + t * Lg
        cl = o.get("close", 0.12)
        if thr - cl < t <= thr:                        # even steps round the throat's curve
            last = tcol[tcol <= thr].max()
            t = thr - cl + cl * np.sin((t - thr + cl) / (last - thr + cl) * np.pi / 2)
        if t <= thr:
            y = tline(t)
            zz = max(zmin(y), z0 + 0.001) * (1 - t / thr) + zt * t / thr
            m = (np.abs(af - np.clip(zz, zmin(y) + 0.008, 9)) < 0.007) & (np.abs(foot[:, 1] - y) < 0.009)
            if m.sum() > 3:
                w = sf[m].max() if s > 0 else sf[m].min()
            else:
                w = M(t) + s * H_(t) * 0.6
            back = np.sqrt(max(0.0, 1 - np.clip((0.12 - t) / 0.12, 0, 1) ** 2))
            close = 0.02 + 0.98 * max(0.0, 1 - np.clip((t - thr + cl) / cl, 0, 1) ** o.get("u", 2.0)) ** (1 / o.get("u", 2.0))
            I[j] = [M(t) + (w + s * o.get("hug", 0.003) - M(t)) * back * close, y, zz]
        else:
            u = (t - thr) / (1 - thr)                  # the ridge ends short of the toe; the last columns fan out round it
            tr = thr + u * (o.get("ridge", 0.90) - thr)
            k = sm(0.60, 0.84, tr)
            yr = (np.interp(tr, ts, top) + 0.005) * (1 - k) + (low_h + box) * k
            yr = min(yr, tline(thr) + (0.0 if ring else 0.004) * sm(0.0, 0.25, u))
            I[j] = [M(tr), yr - o.get("nose", 0.006) * sm(0.7, 1.0, u), zt + u * (z0 + o.get("ridge", 0.90) * Lg - zt)]
    # Smooth the topline and join it to the ridge evenly.
    for side in (slice(0, n + 1), slice(n, 2 * n + 1)):
        for k in (0, 1):
            keep = I[side][[0, -1], k].copy()
            v = blur(I[side][:, k], 1.0); v[0], v[-1] = keep
            I[side, k] = v
    I[-1] = I[0]
    m = o.get("rows", 9)
    v = np.linspace(0, 1, m)
    hx, hy = 1 - np.cos(v * np.pi / 2) ** o.get("fullness", 0.92), np.sin(v * np.pi / 2)
    hx[-1] = 1.0
    k = 1 - sm(thr - 0.22, thr + 0.02, tcol)           # round the ankle the wall leans in evenly instead of doming over
    G, aux = np.zeros((m, len(O), 3)), np.zeros((m, len(O), 2))
    for i in range(m):
        d = I[:, [0, 2]] - O
        xy = O + d * (v[i] ** 1.6 * k + hx[i] * (1 - k))[:, None]
        y = yb + (I[:, 1] - yb) * (hy[i] * (1 - k) + v[i] * k)
        t_ = (xy[:, 1] - z0) / Lg
        if o.get("split"):                             # the cleft beside the big toe
            y = y - 0.011 * np.exp(-((xy[:, 0] - M(t_) + 0.36 * H_(np.minimum(t_, 0.8))) / 0.0034) ** 2) * sm(0.74, 0.86, t_) * sm(0, 0.5, v[i])
        G[i] = world(xy, y)
        aux[i] = np.stack([t_, xy[:, 0] - M(t_)], -1)
    upper = Piece("upper", G[::-1], paint=o.get("paint", "leather"), thick=0.002, lining=4, aux=aux[::-1], shoe=o["kind"], length=Lg, throat=thr, round=2,
                  frame=(c, ax, lat, z0), top_t=np.linspace(0, thr, 24), top_y=np.array([float(tline(t)) for t in np.linspace(0, thr, 24)]))
    out = [upper]
    # The welt and sole, then the heel.
    welt = o.get("welt", 0.0028)
    ys_b = np.maximum(yb - sole, 0.0) * (1 - sm(0.52, 0.66, tcol)) + spring(tcol)
    Og = outline(welt)
    W = np.stack([world(O, yb + 0.0012), world(Og, yb + 0.0010), world(Og, yb - 0.0008), world(Og, ys_b + 0.0008), world(outline(welt - 0.0010), ys_b)])
    out.append(Piece("sole", W, paint="sole", norim=True, round=2))
    inner = world(np.stack([M(tcol), z0 + tcol * Lg], -1), ys_b)
    out.append(Piece("bottom", np.stack([W[-1], 0.5 * (W[-1] + inner), inner]), paint="sole", norim=True, face=(0, -1, 0)))
    if o.get("block", True):                           # the heel under the seat
        th = np.linspace(0, heel_len, 13)
        hw, hm = H_(th) + 0.002, M(th)
        zz = z0 + th * Lg; zz[0] -= 0.0015
        H = np.vstack([np.stack([hm + hw, zz], -1), np.stack([hm[-1] + hw[-1] * np.linspace(0.8, -0.8, 7), np.full(7, zz[-1] - 0.002)], -1),
                       np.stack([hm - hw, zz], -1)[::-1]])
        cc = np.array([hm.mean(), zz.mean() - o.get("rake", 0.0)])
        slim = o.get("slim", 0.97)
        lev = lambda s_, y: world(cc + (H - cc) * s_, y)
        yt = heel_h - sole + 0.0006
        rows = [lev(1.0, yt), lev(1 - (1 - slim) * 0.75, yt * 0.55), lev(slim, yt * 0.12), lev(slim, 0.0)]
        out.append(Piece("heel", np.stack(rows), paint="sole", norim=True, round=2))
        tipc = lev(0.0, 0.0)
        out.append(Piece("heeltip", np.stack([rows[-1], 0.5 * (rows[-1] + tipc), tipc]), paint="sole", norim=True, face=(0, -1, 0)))
    if o["kind"] == "oxford":                          # five rows of lacing and a small bow
        surf = T.Surface(D.Sewn([upper]))
        for r in range(5):
            t = thr + 0.012 + r * 0.034
            a = np.stack([M(t) + np.linspace(-0.012, 0.012, 7), np.full(7, z0 + t * Lg)], -1)
            out.append(tube(surf.cast(world(a, 0.2), (0, 1, 0.35), 0.0008), 0.0013, "lace%d" % r, "lace"))
        t = thr + 0.004
        u = np.linspace(0, 1, 11)
        for s in (1, -1):
            a = np.stack([M(t) + s * (0.004 + 0.026 * np.sin(np.pi * u) ** 0.8), z0 + t * Lg + 0.008 - 0.018 * u + 0.006 * np.sin(2 * np.pi * u)], -1)
            out.append(tube(surf.cast(world(a, 0.2), (s * 0.25, 1, 0.3), 0.0016 + 0.002 * np.sin(np.pi * u)), 0.0012, "bow%d" % (s > 0), "lace"))
    return out


def tube(line, r, name, paint, k=6):
    """A round cord along a line."""
    line = np.asarray(line)
    tn = np.gradient(line, axis=0)
    if np.allclose(line[0], line[-1]):                 # a ring: its ends share a direction
        tn[0] = tn[-1] = line[1] - line[-2]
    tn /= np.maximum(np.linalg.norm(tn, axis=1, keepdims=True), 1e-9)
    a = np.cross(tn, [0.02, 0.05, 1.0] if np.ptp(line[:, 2]) < np.ptp(line[:, 1]) else [0, 1.0, 0.01])
    a /= np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-9)
    b = np.cross(a, tn)
    ang = np.linspace(0, 2 * np.pi, k + 1)
    P = line[:, None] + (a[:, None] * np.cos(ang)[None, :, None] + b[:, None] * np.sin(ang)[None, :, None]) * r
    return Piece(name, P, paint=paint, norim=True, round=1)


# ---------------------------------------------------------------- hats

def hat_base(form, drop_f, drop_b, ease, n=49):
    """The head's outline on a tilted plane: its distance from the middle per angle (0 front)."""
    th = np.linspace(-np.pi, np.pi, n)
    topy = form.S[:, 1].max()
    yf, yb = topy - drop_f, topy - drop_b
    h = form.S[form.S[:, 1] > form.hd[1]]
    h = np.vstack([h, h * [-1, 1, 1]])
    zf, zb = h[:, 2].max(), h[:, 2].min()
    level = yb + (yf - yb) * np.clip((h[:, 2] - zb) / (zf - zb), 0, 1)
    q = h[(h[:, 1] > level - 0.006)][:, [0, 2]]        # everything above the band must fit inside it
    c = np.array([0, 0.5 * (q[:, 1].min() + q[:, 1].max())])
    r = blur(polar(hull(q), c, th), 2.0, wrap=False) + ease
    r[-1] = r[0] = 0.5 * (r[0] + r[-1])
    y = yb + (yf - yb) * np.clip(r * np.cos(th) / (2 * r.max()) + 0.5, 0, 1)
    return th, c, r, y, topy


def ringpts(c, r, th, y):
    return np.stack([c[0] + r * np.sin(th), np.broadcast_to(y, len(th)), c[1] + r * np.cos(th)], -1)


def fedora(form):
    """A 1964 snap brim: 4.5 cm brim turned down in front, centre dent and front pinch, grosgrain band."""
    th, c, r, y, topy = hat_base(form, 0.083, 0.098, 0.0065)
    pinch = np.exp(-((np.abs(th) - 0.60) / 0.24) ** 2)
    # The crown's shoulder: highest in front, sloping back, open where the dent runs out.
    ct = topy + 0.025 + 0.011 * np.cos(th) - 0.011 * np.exp(-(th / 0.20) ** 2)
    wall = lambda v: r * (1 - 0.20 * v ** 2.0) - 0.021 * pinch * sm(0.30, 1.0, v)
    rows = [ringpts(c, wall(v), th, y + (ct - y) * np.sin(v * np.pi / 2) ** 0.92) for v in np.linspace(0, 1, 12)]
    re = wall(1.0)
    for v in (0.12, 0.28, 0.46, 0.64, 0.82, 1.0):      # over the edge and down into the crease
        k = 1 - v
        x, z = re * k * np.sin(th), re * k * np.cos(th)
        dent = 0.021 * np.exp(-(x / 0.019) ** 2) * (1 - sm(0.60, 1.0, -z / re.max()))
        yy = ct * k + (topy + 0.029) * v + 0.0045 * np.sin(min(1, v * 2.2) * np.pi / 2) - dent * sm(0, 0.35, v)
        rows.append(np.stack([c[0] + x, yy, c[1] + z], -1))
    crown = Piece("crown", rows, paint="felt", norim=True, round=2)
    b, f = [], np.cos(th)
    for v in np.linspace(0, 1, 7):
        w = 0.045 + 0.004 * np.sin(th) ** 2
        dy = np.where(f > 0, -0.012 * f * v ** 1.3, -0.010 * f * v ** 2) + 0.008 * np.sin(th) ** 2 * v ** 1.6
        b.append(ringpts(c, r + w * v, th, y + 0.0015 + dy))
    brim = Piece("brim", b, paint="felt", thick=0.0028, lining=20, face=(0, 1, 0), stitch=[("b", 0.004)])
    band = Piece("band", [ringpts(c, wall(v) + 0.0014, th, y + 0.001 + (ct.mean() - y) * np.sin(v * np.pi / 2) ** 0.92) for v in np.linspace(0, 0.30, 4)], paint="ribbon", thick=0.0012, round=2)
    s = T.Surface(D.Sewn([crown, band]))
    corners = []
    for a, yy in ((1.36, 0.036), (1.76, 0.036), (1.76, 0.004), (1.36, 0.004)):
        rr, y0 = np.interp(a, th, r), np.interp(a, th, y)
        corners.append([c[0] + rr * np.sin(a), y0 + yy, c[1] + rr * np.cos(a)])
    bow = T.patch(s, corners, "bow", d=T.outward(c[1]), lift=0.0022, bulge=0.0016, rows=4, cols=6, paint="ribbon", outward=float(c[1]))
    return [crown, brim, band, bow]


def police_cap(form):
    """A peaked cap: stiff band, a crown that flares out and rides high in front, a glossy
    peak, a gilt strap and an invented badge (a plain rayed disc, no real force's emblem)."""
    th, c, r, y, topy = hat_base(form, 0.066, 0.082, 0.0065)
    f = 0.5 + 0.5 * np.cos(th)
    band = Piece("band", [ringpts(c, r + 0.001 * np.sin(np.pi * v), th, y + 0.040 * v) for v in np.linspace(0, 1, 4)], paint="ribbon", norim=True, round=2)
    rise = 0.034 + 0.020 * f
    # The top must clear the head.
    lift = max(0.0, topy + 0.008 - (y + 0.0398 + rise).mean())
    rise = rise + lift
    R = [ringpts(c, r + 0.0005 + 0.026 * np.sin(v * np.pi / 2) ** 0.9, th, y + 0.0398 + rise * v ** 1.15) for v in np.linspace(0, 1, 6)]
    re, yt = r + 0.0265, y + 0.0398 + rise
    for v in (0.06, 0.2, 0.45, 0.72, 1.0):
        R.append(ringpts(c, re * (1 - v), th, yt * (1 - v) + (yt.mean() + 0.001) * v + 0.0035 * np.sin(min(1, v * 6) * np.pi / 2) - 0.004 * v))
    crown = Piece("crown", R, paint="cloth", norim=True, round=2, piping=5)
    a = np.linspace(-1.12, 1.12, 21)
    ra, ya = np.interp(a, th, r), np.interp(a, th, y)
    w = 0.052 * np.clip(np.cos(a / 1.12 * np.pi / 2), 0, 1) ** 0.55
    P = []
    for v in np.linspace(0, 1, 6):
        rr = ra + 0.001 + w * v
        P.append(np.stack([c[0] + rr * np.sin(a), ya + 0.003 - 0.62 * w * v ** 1.1 - 0.006 * (1 - np.cos(a)) * v, c[1] + rr * np.cos(a)], -1))
    peak = Piece("peak", P, paint="patent", thick=0.0022, lining=20, face=(0, 1, 0))
    a = np.linspace(-1.25, 1.25, 23)
    ra, ya = np.interp(a, th, r), np.interp(a, th, y)
    strap = Piece("strap", [ringpts(c, ra + 0.0022 + 0.0012 * np.sin(np.pi * v), a, ya + 0.0035 + 0.011 * v) for v in (0, 0.5, 1)], paint="gilt", thick=0.001, outward=float(c[1]))
    s = T.Surface(D.Sewn([band, crown]))
    out = [band, crown, peak, strap]
    out.append(T.button(s, (0, np.interp(0, th, y) + 0.052, c[1] + np.interp(0, th, r)), r=0.0165, h=0.004, paint="badge", dome=0.35, name="badge"))
    for sd in (1, -1):
        rr, y0 = np.interp(1.25 * sd, th, r), np.interp(1.25 * sd, th, y)
        out.append(T.button(s, (c[0] + rr * np.sin(1.25 * sd), y0 + 0.009, c[1] + rr * np.cos(1.25)), d=T.outward(c[1]), r=0.0062, h=0.003, paint="brass", dome=0.5,
                            name="cb%d" % (sd > 0)))
    return out
