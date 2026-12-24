"""The clothes of about 1941 to 1965, cut to measurements of the time (docs/springfield/SOURCES.md).

Each function returns the pieces of one garment for a dress form. Greys are dyed in the game; anything
with a colour of its own (denim, a print, saddle shoes) is painted here.
"""

import math

import numpy as np

from cloth import TAU, Piece, Shell, Sleeve, blur, bump, disc, ribbon, smooth, unit
from form import B, hull_radius

GREY = (0.86, 0.86, 0.86)
WHITE = (0.93, 0.92, 0.90)


# ---- Parts many garments share ----------------------------------------------------------------

def tube(sh, s0, s1, nr, nc, paint, seam=-math.pi / 2, **kw):
    a = seam + np.linspace(0, TAU, nc + 1)
    s = np.linspace(s0, s1, nr)
    return Piece(sh.at(a[None, :], s[:, None]), paint, wrap=True, **kw)


def sleeves(sl, a1, nr, nc, paint, lining=4, thick=0.0018, loose=None):
    a = np.linspace(0, TAU, nc + 1)
    s = np.linspace(a1, sl.start, nr)
    p = Piece(sl.at(a[None, :], s[:, None]), paint, part="arm_l", wrap=True, lining={"v0": lining}, thick=thick, loose=loose)
    return [p, p.mirrored()]


def cuff(sl, a0, a1, lift, paint, nc=28, thick=0.002):
    a = np.linspace(0, TAU, nc + 1)
    s = np.linspace(a1, a0, 5)
    g = np.array([lift, lift, lift, lift, lift * 0.35])
    p = Piece(sl.at(a[None, :], s[:, None], np.broadcast_to(g[:, None], (5, nc + 1))), paint, part="arm_l", wrap=True, lining={"v0": 3}, thick=thick)
    return [p, p.mirrored()]


def buttons(points, normals, r, paint, part="bust", h=0.0028):
    out = []
    for p, n in zip(points, normals):
        b = Piece(disc(p, n, r, h), paint, out=n, part=part, wrap=True, size=(TAU * r, r * 1.8), hide=False)
        if out:
            b.share = out[0]
        out.append(b)
    return out


def on(sh, ang, s, lift=0.0):
    p = sh.at(ang, s, lift)
    q = sh.at(ang, s, np.asarray(lift) + 0.01)
    return p, unit(q - p)


def panel(sh, ang, y, w, h, lift, paint, nr=6, nc=10, slope=0.0, shape=None, thick=0.002, droop=0.0):
    """A flat piece sewn on: `ang`, `y` its middle, w by h metres."""
    s = sh.s_of(y, ang)
    c = sh.at(ang, s)
    R = math.hypot(c[0], c[2] - sh.zc)
    u, v = np.meshgrid(np.linspace(-0.5, 0.5, nc), np.linspace(-0.5, 0.5, nr))
    if shape:
        v = shape(u, v)
    L = np.full(u.shape, float(lift))
    L[0], L[-1], L[:, 0], L[:, -1] = [lift * 0.7] * 4
    L = L + droop * (0.5 - v)
    P = sh.at(ang + u * w / R, s + (v * h + slope * u * w) / sh.length, L)
    n = on(sh, ang, s)[1]
    return Piece(P, paint, out=n, lining={"v0": 1, "v1": 1, "u0": 1, "u1": 1}, thick=thick, size=(w, h), hide=False)


def push(form, P, least, part="bust", skip_rows=0):
    """Keeps points at least this far off the body."""
    P = P.copy()
    least = np.broadcast_to(least, P.shape[:-1])
    for i in np.ndindex(P.shape[:-1]):
        if i[0] < skip_rows:
            continue
        loc, nor, _t, d = form.nearest(part, P[i])
        sd = (P[i] - loc) @ nor
        if sd < least[i]:
            P[i] = loc + nor * least[i]
    return P


def collar(sh, gap, stand, fall, point, spread, off, paint, nc=44, lift=0.002, roll=0.003, tilt=0.12, thick=0.0016, belly=0.0):
    """A shirt or coat collar: it stands round the neck, turns over and falls to its points."""
    q = np.linspace(-1, 1, nc)
    ang = math.pi + q * (math.pi - gap)
    C = sh.at(ang, np.ones(nc), lift)
    centre = np.array([0, 0, sh.form.J["neck"][2]])
    d = unit((C - centre) * [1, 0, 1])
    tang = unit(np.gradient(C, axis=0))
    away = np.where(q[:, None] < 0, 1, -1) * tang * [1, 0.2, 1]   # back round the neck, from the opening
    Y = np.array([0, 1.0, 0])
    up = unit(Y - tilt * d)
    front = smooth(0.45, 1.0, np.abs(q))
    st = stand * (1 - 0.35 * front)[:, None]
    L = fall + (point - fall) * front ** 1.5 + belly * np.sin(np.pi * front)
    rows = [C - Y * 0.004, C + up * st * 0.5, C + up * st, C + up * (st + roll * 0.9) + d * roll]
    top = C + up * (st + roll * 0.4) + d * roll * 2.2
    rows.append(top)
    for t in np.linspace(0, 1, 8)[1:]:
        g = (t * L)[:, None]
        slide = away * (spread * t * L * smooth(0.72, 1.0, np.abs(q)))[:, None]
        rows.append(top + d * g * 0.34 - Y * g * 0.94 + slide)
    P = np.array(rows)
    least = np.full(P.shape[:2], -1.0)
    least[5:] = off
    P = push(sh.form, P, least, skip_rows=4)
    P[5:] = blur(blur(P[5:], 4, 1, False), 1, 0, False)
    # The leaf faces out; the stand faces the neck. One face each way, so make it two-sided.
    return Piece(P, paint, out=lambda p: np.concatenate([-np.broadcast_to(d, p[:4].shape), np.broadcast_to(d + 0.5 * Y, p[4:].shape)]),
                 lining="all", thick=thick, hide=False)


def button_paint(colour, rough=0.3):
    def paint(p):
        p.col[:] = colour
        p.rough[:] = rough
        r = 1 - p.y / p.V
        a = p.x / p.U * TAU
        for k in range(4):
            q = TAU * (k + 0.5) / 4
            hole = np.hypot(r * np.cos(a) - 0.2 * math.cos(q), r * np.sin(a) - 0.2 * math.sin(q)) < 0.09
            p.col[hole] *= 0.25
    return paint


PLAIN_BUTTON = button_paint((0.88, 0.87, 0.84))
DARK_BUTTON = button_paint((0.30, 0.28, 0.27))


def poplin(colour=GREY, *extra):
    def paint(p):
        p.poplin(colour)
        for e in extra:
            e(p)
    return paint


def wool(colour=GREY, *extra, tile=0.22, contrast=0.75):
    def paint(p):
        p.cloth("poly_wool_herringbone", colour, tile, contrast, 0.9, 0.35, turn=True)
        for e in extra:
            e(p)
    return paint


def sleeve_seams(p):
    p.seam(p.x)
    p.seam(p.U - p.x)
    p.seam(p.y - p.V + 0.026, 0.0008)
    p.creases(np.sin(TAU * (p.y + 0.004 * np.sin(p.x * 60)) / 0.024) * bump(p.y, 0.45 * p.V, 0.05) * bump(p.x / p.U, 0.75, 0.2) * smooth(0.25, 0.4, p.V), 0.0010)


# ---- Shirts, ties ------------------------------------------------------------------------------

def shirt_shell(f, untucked=False, **kw):
    hem = f.waist - (0.20 if untucked else 0.12)
    tuck = f.waist + 0.020 if f.female else f.waist - 0.016
    seedy = 1.7 if f.female else 0.4

    def folds(a, y, G):
        blouse = bump(y, f.waist + 0.02, 0.07) * (0 if untucked else 1)
        side = smooth(0.4, 1.2, np.abs(a)) * (1 - 0.5 * smooth(2.2, 3.0, np.abs(a)))
        d = blouse * (0.004 + 0.004 * np.sin(15 * a + seedy + 2 * np.sin(3 * a)))
        d += 0.0028 * side * np.sin(TAU * (y + 0.35 * np.abs(a) * 0.12) / 0.075 + 2 * a) * smooth(f.neck - 0.12, f.neck - 0.22, y)
        d += 0.0022 * np.sin(9 * a + seedy) * smooth(f.neck - 0.18, f.waist, y)
        return d if untucked else d * smooth(tuck + 0.004, tuck + 0.040, y)
    return Shell(f, hem, ease=(0.009 if f.female else 0.013) if not untucked else 0.020, waist_ease=(0.004 if f.female else 0.008) if not untucked else None, hip_ease=0.002 if f.female else 0.003 if not untucked else None,
                 cling=0.45 if not untucked else 0.10, folds=folds, tuck=None if untucked else tuck, **kw)


def shirt(f, long_sleeves=True, open_neck=False, untucked=False, cloth=None, name="shirt"):
    """A cotton shirt with a one-piece collar, a sewn front band, a yoke and a chest pocket."""
    sh = shirt_shell(f, untucked, neck_out=0.007, front=-0.040, v=0.075 if open_neck else 0.0)
    base = cloth or poplin()

    def body(p):
        base(p)
        side = p.U * 0.25  # the front's middle, a quarter turn on from the side seam
        for x in (0.0, 0.5 * p.U, p.U):
            p.seam(p.x - x)
            p.stitch(p.x - x - 0.005, p.y)
        back = 0.75 * p.U
        yoke = 0.80 * p.V
        p.seam(np.where(np.abs(p.x - back) < 0.20 * p.U, p.y - yoke, 1))
        p.stitch(np.where(np.abs(p.x - back) < 0.20 * p.U, p.y - yoke - 0.004, 1), p.x)
        pleat = np.where(p.y < yoke, np.minimum(np.abs(p.x - back - 0.03), np.abs(p.x - back + 0.03)), 1)
        p.seam(pleat, 0.0014, 0.0022)
        if not f.female:
            p.pocket(side + 0.082, 0.70 * p.V, 0.105, 0.125, point=0.018)
        if untucked:
            p.hem(0.018)
        p.creases(np.sin(TAU * (p.x + 0.4 * p.y) / 0.05) * bump(p.y, 0.28 * p.V, 0.06), 0.0009)
    out = [tube(sh, 0, 1, 40, 76, body, lining={"v0": 3, "v1": 1} if untucked else {"v1": 1},
                loose=(lambda q, d: 0.5 * smooth(0.008, 0.03, d) * smooth(f.neck - 0.2, f.waist, q[:, 1])))]
    # The front band and its buttons.
    s1 = 0.995
    ss = np.linspace(sh.s_of(f.waist - 0.06) if not untucked else 0.0, s1, 26)
    band = 0.017
    xs = np.linspace(-band, band, 4) * (1 if not f.female else -1)
    A = np.array([np.interp(xs, sh.at(np.linspace(-0.4, 0.4, 41), np.full(41, s))[:, 0], np.linspace(-0.4, 0.4, 41)) for s in ss])

    def placket(p):
        base(p)
        for x in (0.005, p.U - 0.005):
            p.stitch(p.x - x, p.y)
    out.append(Piece(sh.at(A, ss[:, None], 0.0022), placket, out=(0, 0, 1), lining={"u0": 1, "u1": 1, "v1": 1}, hide=False))
    ys = np.arange(sh.at(0.0, s1)[1] - (0.085 if not open_neck else 0.05), f.waist - (0.02 if not untucked else 0.12), -0.088)
    pts = [on(sh, 0.0, sh.s_of(y), 0.0025) for y in ys]
    out += buttons([p for p, _ in pts], [n for _, n in pts], 0.0056, PLAIN_BUTTON)

    def leaf(p):
        base(p)
        p.stitch(p.y - 0.005, p.x)
        for x in (0.005, p.U - 0.005):
            p.stitch(np.where(p.y < 0.55 * p.V, p.x - x, 1), p.y)
    if open_neck:
        out.append(collar(sh, 0.50, 0.020, 0.048, 0.088, 0.75, 0.018, leaf, tilt=-0.15))
    else:
        out.append(collar(sh, 0.06, 0.031, 0.043, 0.072, 0.40, 0.017, leaf))

    def slv(p):
        base(p)
        sleeve_seams(p)
        if not long_sleeves:
            p.hem(0.022)
    if long_sleeves:
        sl = Sleeve(f, lambda q: 0.012 - 0.003 * smooth(0.3, 0.9, q), end=0.985, folds=0.0022, seed=1.3)
        out += sleeves(sl, 0.925, 46, 26, slv, lining=1)

        def cf(p):
            base(p)
            p.stitch(p.y - 0.005, p.x)
            p.stitch(p.y - p.V + 0.005, p.x)
            p.stitch(p.x - 0.3 * p.U, p.y)
        cs = Sleeve(f, 0.005, end=1.0, folds=0.0, seed=1.3)
        out += cuff(cs, 0.905, 0.985, 0.003, cf)
    else:
        e = 0.40 if not f.female else 0.36
        k = 0.3 if f.female else 1.0      # a blouse has to go under a cardigan
        sl = Sleeve(f, lambda q: 0.009 + 0.004 * k + 0.016 * k * smooth(0.0, 0.35, q), end=e, folds=0.004 * k, seed=0.7, crown=0.003)
        out += sleeves(sl, e, 20, 28, slv, lining=6)
    return out


def tie(f):
    """A four-in-hand, 3 1/2 inches at its widest."""
    sh = shirt_shell(f, neck_out=0.007, front=-0.040)
    y0, y1 = sh.at(0.0, 1.0)[1] - 0.006, f.waist + 0.015
    n = 30
    y = np.linspace(y1 - 0.02, y0, n)
    t = (y - y[0]) / (y[-1] - y[0])
    w = 0.030 + 0.058 * (1 - smooth(0.08, 0.95, t))
    s = np.array([sh.s_of(v) for v in y])
    P = np.zeros((n, 9, 3))
    u = np.linspace(-0.5, 0.5, 9)
    for i in range(n):
        base = sh.at(0.0, s[i], 0.0065)
        P[i] = base + np.column_stack([u * w[i], np.zeros(9), 0.0035 * (1 - (2 * u) ** 2)])
    # The point at the bottom.
    P[0, :, 1] += np.abs(u) * 2 * w[0] * 0.5 - 0.02
    P[1, :, 1] = 0.5 * (P[0, :, 1] + P[2, :, 1])

    def silk(p):
        p.poplin((0.80, 0.80, 0.80), 0.45, 0.02)
        twill = 0.5 + 0.5 * np.sin(TAU * (p.x + p.y) / 0.0024)
        p.col *= (0.94 + 0.06 * twill)[..., None]
        d = (p.x - p.y) % 0.034
        p.dye(p.stripe(d - 0.012, 0.0045), (0.98, 0.95, 0.86))
        p.dye(p.stripe(d - 0.0215, 0.0012), (0.35, 0.34, 0.33))
    blade = Piece(P, silk, out=(0, 0, 1), lining={"u0": 1, "u1": 1, "v0": 1}, thick=0.003, size=(0.09, y0 - y1), hide=False)
    # The knot.
    c = sh.at(0.0, 1.0, 0.012)
    a = np.linspace(0, TAU, 17)
    k = []
    for t, wx, wz in ((0.0, 0.0, 0.0), (0.02, 0.011, 0.008), (0.15, 0.0135, 0.0105), (0.5, 0.0175, 0.012), (0.8, 0.0205, 0.012), (0.97, 0.019, 0.009), (1.0, 0.0, 0.0)):
        k.append(np.column_stack([np.sin(a) * wx, np.full(17, c[1] - 0.026 + 0.036 * t), c[2] + 0.001 + np.cos(a) * wz]))

    def knot(p):
        silk(p)
        p.creases(np.sin(TAU * (p.x + 0.5 * p.y) / 0.011) * smooth(0, 0.4, p.y / p.V), 0.0004)
    return [blade, Piece(np.array(k), knot, wrap=True, size=(0.10, 0.036), hide=False)]


# ---- Jackets and coats -------------------------------------------------------------------------

def jacket(f, hem, ease, waist_ease=None, cling=0.2, hip_ease=None, button_y=None, nbuttons=3, spacing=0.10, cut=0.05, lapel=0.085, gorge=0.055,
           notch=0.075, pad=0.010, sleeve_end=0.955, sleeve_ease=0.024, wrist=0.046, cloth=None, pockets="flap", vent=True, belt=False,
           collar_fall=0.044, collar_point=0.058, flare=0.0, breast=True, shoulder=0.017, thick=0.003, notched=True, button=None, rows=1, row_gap=0.075,
           button_r=None, sleeve_buttons=True):
    """A tailored front: notched lapels rolling to the top button, a collar, set-in sleeves, pockets."""
    cloth = cloth or wool()
    button = button or DARK_BUTTON
    side = -1 if f.female else 1        # men button left over right, women right over left
    yb = button_y if button_y is not None else f.waist + 0.03

    def folds(a, y, G):
        low = smooth(f.waist, hem, y)
        d = flare * low * (1 + 0.55 * np.sin(5 * a + 0.8)) + 0.0025 * np.sin(4 * a + 1.0) * low
        d += 0.0030 * bump(y, f.waist + 0.01, 0.05) * smooth(0.5, 1.2, np.abs(a)) * np.sin(TAU * y / 0.045 + 3 * a)
        return d
    sh = Shell(f, hem, ease=ease, waist_ease=waist_ease, hip_ease=hip_ease, cling=cling, neck_out=0.013, front=-0.045, back=0.002,
               shoulder=shoulder, pad=pad, folds=folds)
    sb = float(sh.s_of(yb))
    over = -0.020
    nr = 58
    s = np.unique(np.concatenate([np.linspace(0, sb, 26), np.linspace(sb, 1, 33)]))

    def edge(s):
        y = sh.at(np.zeros_like(s), s)[:, 1]
        e = np.full(len(s), over)
        low = np.clip((yb - 0.10 - y) / max(yb - 0.10 - hem, 0.01), 0, 1)
        e += cut * low ** 1.6 + (0.7 * cut) * np.clip(1 - s / 0.10, 0, 1) ** 2
        t = np.clip((s - sb) / (1 - sb), 0, 1)
        return np.where(s > sb, over + (gorge - over) * t ** 0.9, e)
    e = edge(s)
    a0 = sh.angle_of(e, s)
    nc = 88
    t = np.linspace(0, 1, nc)
    t = t - 0.055 * np.sin(TAU * t)           # closer together at the front edges
    a1 = TAU - a0
    A = a0[:, None] * (1 - t) + a1[:, None] * t
    # The buttoned side lies over the other.
    lie = 0.0045 * (1 - smooth(0.02, 0.10, t if side > 0 else 1 - t))
    P = sh.at(A, s[:, None], lie[None, :])

    def body(p):
        cloth(p)
        u = p.x / p.U
        for c in (0.27, 0.73):
            p.seam((u - c) * p.U)
        for c in (0.125, 0.875):                # the dart from under the breast to the pocket
            yy = p.y / p.V
            p.seam(np.where((yy > 0.16) & (yy < 0.62), (u - c) * p.U, 1), 0.0012, 0.0014)
        p.seam(np.where(p.y > (0.17 if vent else 0.0) * p.V, (u - 0.5) * p.U, 1))
        if vent:
            p.seam(np.where(p.y < 0.17 * p.V, (u - 0.5) * p.U, 1), 0.003, 0.0025)
        for x in (p.x, p.U - p.x):
            p.stitch(np.where(p.y < sb * p.V, x - 0.005, 1), p.y)
    out = [Piece(P, body, out=lambda q: (q - [0, 0, sh.zc]) * [1, 0, 1], lining={"v0": 5, "u0": 7, "u1": 7, "v1": 2}, thick=thick,
                 ride=skirt_ride(f, f.waist, hem, 0.62) if hem < f.crotch - 0.15 else None, ride_below=f.J["l-upper-leg"][1] + 0.05,
                 loose=lambda q, d: 0.8 * smooth(ease * 0.8, ease * 0.8 + 0.03, d) * smooth(f.waist + 0.04, hem, q[:, 1]))]
    # Lapels: the front edge folded back.
    if lapel:
        n, m = 24, 9
        sg = 0.985
        sn = float(sh.s_of(sh.at(0.25, sg)[1] - notch, 0.25))
        for sx in (1, -1):
            c = np.linspace(0, 1, m)
            tt = np.linspace(0, 1, n)[:, None]
            top = sg + (sn - sg) * c ** 0.9
            S = sb - 0.004 + tt * (top - sb + 0.004)
            w = lapel * np.clip(tt, 0, 1) ** 0.72 * (1 + 0.05 * np.sin(np.pi * tt))
            X = np.array([edge(S[:, j]) for j in range(m)]).T + c * w
            ang = sh.angle_of(X, S)
            lift = 0.0035 + (0.0045 if sx == side else 0) + 0.007 * smooth(0, 0.25, c) * (1 - 0.35 * smooth(0.6, 1.0, c)) * smooth(0.0, 0.2, tt)
            L = sh.at(ang, S, np.broadcast_to(lift, S.shape)) * [sx, 1, 1]

            def facing(p):
                cloth(p)
                p.stitch(p.U - p.x - 0.005, p.y)
                p.stitch(p.V - p.y - 0.005, p.x)
                if sx > 0:                     # the buttonhole for a flower
                    d = np.maximum(np.abs(p.x - 0.80 * p.U) - 0.011, 0) + np.abs(p.y - 0.90 * p.V)
                    p.seam(d, 0.001, 0.0014)
            out.append(Piece(L, facing, out=(0, 0, 1), lining={"u1": 2, "v1": 2}, thick=thick, size=(lapel, float((sg - sb) * sh.length)), hide=False))

    def leaf(p):
        cloth(p)
        p.stitch(p.y - 0.005, p.x)
    gap = float(sh.angle_of(gorge if lapel else 0.03, 0.99))
    out.append(collar(sh, gap, 0.024, collar_fall, collar_point, 0.95 if notched else 0.5, ease + 0.013, leaf, tilt=0.05, thick=thick, lift=0.004))
    # Sleeves, with their vent buttons.
    sl = Sleeve(f, lambda q: sleeve_ease * (1 - 0.12 * smooth(0.4, 1, q)), wrist=wrist, end=sleeve_end, folds=0.0036, seed=2.1, crown=0.011)

    def slv(p):
        cloth(p)
        sleeve_seams(p)
        p.seam(p.x - 0.62 * p.U)
        p.hem(0.035)
    out += sleeves(sl, sleeve_end, 50, 28, slv, lining=5, thick=thick)
    if sleeve_buttons:
        a = np.full(3, 0.62 * TAU)
        k = sleeve_end - (0.03 + 0.018 * np.arange(3)) / sl.total
        pts = sl.at(a, k, 0.0005)
        nn = unit(sl.at(a, k, 0.01) - pts)
        bs = buttons(pts, nn, 0.007, button, "arm_l")
        out += bs + [b.mirrored() for b in bs]
    # Front buttons (a second row on a double-breasted coat, as far to the other side).
    ys = [yb - spacing * k for k in range(nbuttons) if yb - spacing * k > hem + 0.06]
    xs = [0.0] if rows == 1 else [-0.5 * row_gap, 0.5 * row_gap]
    pts = [on(sh, float(sh.angle_of(x, sh.s_of(y))), sh.s_of(y), 0.005) for y in ys for x in xs]
    out += buttons([p for p, _ in pts], [n for _, n in pts], button_r or (0.0105 if not flare else 0.013), button, h=0.004)

    def flap(p):
        cloth(p)
        d = np.minimum(np.minimum(p.x, p.U - p.x), p.y)
        p.stitch(d - 0.005, p.x + p.y)
    if pockets:
        y = max(f.waist - 0.115, hem + 0.13)
        for sx in (1, -1):
            if pockets == "flap":
                out.append(panel(sh, sx * 0.80, y, 0.150, 0.055, 0.006, flap, droop=0.002, slope=-0.06 * sx,
                                 shape=lambda u, v: v * (1 - 0.35 * smooth(0.42, 0.5, np.abs(u)) * (v < 0))))
            else:
                def patch(p):
                    cloth(p)
                    d = np.minimum(np.minimum(p.x, p.U - p.x), p.y)
                    p.stitch(d - 0.006, p.x + p.y)
                    p.hem(p.V - 0.025)
                out.append(panel(sh, sx * 0.72, y - 0.05, 0.165, 0.19, 0.005, patch, nr=8,
                                 shape=lambda u, v: v * (1 - 0.18 * smooth(0.36, 0.5, np.abs(u)) * (v < 0))))
    if breast:
        out.append(panel(sh, 0.58, f.J["l-shoulder"][1] - 0.115, 0.098, 0.024, 0.004, flap, nr=3, nc=8, slope=0.12))
        # A folded handkerchief.
        out.append(panel(sh, 0.58, f.J["l-shoulder"][1] - 0.098, 0.070, 0.022, 0.0022, poplin(WHITE), nr=4, nc=12, slope=0.12,
                         shape=lambda u, v: np.where(v > 0, v * (1.1 + 0.35 * np.cos(u * 22)), v)))
    if belt:
        a = np.linspace(0, TAU, 61)
        y = f.waist
        s = np.array([sh.s_of(y, q) for q in a])
        C, N = sh.at(a, s, 0.004), None
        G = np.array([C + [0, h, 0] for h in (-0.024, -0.008, 0.008, 0.024)])
        out.append(Piece(G, leaf, wrap=True, lining={"v0": 1, "v1": 1}, thick=0.003, hide=False))
    return out


def suit_jacket(f):
    """Bond Clothes, Rochester: three buttons, 31 inches from the collar to a rounded hem, notched lapels."""
    return jacket(f, f.neck - 0.745, 0.021, waist_ease=0.026, hip_ease=0.024, cling=0.16)


def cardigan(f):
    """A fine-knit cardigan, open, short enough to sit over a full skirt."""
    def knit(p):
        p.cloth("cotton_jersey", GREY, 0.16, 0.9, 0.92, 0.9)
        rib = 0.5 + 0.5 * np.sin(TAU * p.x / 0.0052)
        band = 1 - smooth(0.048, 0.052, p.y)
        p.h += (0.0009 * rib * band).astype(np.float32)
        p.dark *= (1 - 0.3 * (1 - rib) * band).astype(np.float32)
    hem = f.waist - 0.012

    def folds(a, y, G):
        return 0.004 * np.sin(8 * a + 0.6) * smooth(f.waist + 0.16, f.waist + 0.05, y) * smooth(hem, hem + 0.05, y)
    sh = Shell(f, hem, ease=0.020, waist_ease=0.021, hip_ease=0.020, cling=0.3, neck_out=0.007, front=-0.055, shoulder=0.016, folds=folds)
    s = np.linspace(0, 1, 42)
    y = sh.at(np.zeros(42), s)[:, 1]
    e = 0.030 + 0.035 * smooth(f.waist + 0.10, f.waist - 0.06, y) + 0.012 * smooth(f.waist + 0.05, f.neck - 0.05, y)
    a0 = sh.angle_of(e, s)
    t = np.linspace(0, 1, 76)
    A = a0[:, None] * (1 - t) + (TAU - a0)[:, None] * t

    def body(p):
        knit(p)
        for x in (p.x, p.U - p.x):
            p.step(0.022 - x, 0.0008)
            p.stitch(x - 0.022, p.y)
        for c in (0.27, 0.73):
            p.seam(p.x - c * p.U)
    out = [Piece(sh.at(A, s[:, None]), body, out=lambda q: (q - [0, 0, sh.zc]) * [1, 0, 1], lining={"v0": 4, "u0": 5, "u1": 5, "v1": 2}, thick=0.002,
                 loose=lambda q, d: 0.5 * smooth(0.012, 0.035, d) * smooth(f.neck - 0.2, f.waist, q[:, 1]))]
    sl = Sleeve(f, lambda q: 0.023 - 0.004 * smooth(0.4, 0.7, q), wrist=0.034, end=0.90, folds=0.0035, seed=0.4)

    def slv(p):
        knit(p)
        sleeve_seams(p)
        p.step(0.05 - p.y, -0.0006, 0.004)
    out += sleeves(sl, 0.90, 44, 26, slv, thick=0.002)
    ys = np.arange(y[-1] - 0.02, hem + 0.02, -0.062)
    pts = []
    for q in ys:
        k = sh.s_of(q)
        pts.append(on(sh, float(np.interp(k, s, a0)) + 0.07, k, 0.0015))
    out += buttons([p for p, _ in pts], [n for _, n in pts], 0.0058, PLAIN_BUTTON)
    return out


def overcoat(f):
    """A single-breasted wool overcoat to below the knee, cut full enough for the suit under it."""
    coat = wool(GREY, tile=0.30, contrast=0.5)
    if f.female:  # the 'swing' coat of the 1950s: narrow shoulders, a full hem
        return jacket(f, 0.315, 0.050, cling=-0.04, button_y=f.neck - 0.16, nbuttons=4, spacing=0.12, cut=0.012, lapel=0.075, gorge=0.05, notch=0.06,
                      pad=0.004, sleeve_end=0.93, sleeve_ease=0.034, wrist=0.062, cloth=coat, pockets="flap", vent=False, flare=0.055, breast=False,
                      collar_fall=0.06, collar_point=0.085, notched=False, shoulder=0.024, thick=0.004)
    return jacket(f, 0.435, 0.037, cling=0.03, button_y=f.waist + 0.10, nbuttons=4, spacing=0.125, cut=0.02, lapel=0.10, gorge=0.06, notch=0.085,
                  pad=0.014, sleeve_end=1.0, sleeve_ease=0.036, wrist=0.062, cloth=coat, pockets="flap", flare=0.034, breast=False,
                  collar_fall=0.055, collar_point=0.072, shoulder=0.034, thick=0.004)


# ---- Trousers ----------------------------------------------------------------------------------

def legs(f, top, hem, ease, seat, girths, crease, paint, nc_out=26, nc_in=14, stack=0.004, lining=3, waist_ease=0.008, loose=True, seed=0.0):
    """One leg and its half of the seat, from the waist to the hem, as one piece; and its mirror image.
    `girths`: (height, girth) the leg is at least this wide at."""
    yc = f.crotch + 0.012
    zc = 0.5 * sum(m(f.slice("torso", f.crotch + 0.06)[:, 1]) for m in (np.min, np.max))
    tO = np.linspace(0, 1, nc_out)
    th = tO * math.pi
    alO = -0.55 + tO * (math.pi + 1.10)
    tI = np.linspace(0, 1, nc_in + 1)[1:]
    alI = math.pi + 0.55 + tI * (TAU - math.pi - 1.10)
    al = np.concatenate([alO, alI])
    rows = []
    ys = np.linspace(top, yc, 20)
    R = np.array([hull_radius(f.slice("torso", y), np.array([0, zc]), th) for y in ys])
    e = waist_ease + (seat - waist_ease) * smooth(top - 0.01, top - 0.11, ys)
    R = blur(R, 1, 0, False) + e[:, None]
    for i in range(1, len(ys)):
        R[i] = np.maximum(R[i], R[i - 1] - 0.22 * (ys[0] - ys[1]))
    x0 = np.sin(th) * R
    z0 = zc + np.cos(th) * R
    z_front, z_back = z0[-1, 0], z0[-1, -1]
    for i, y in enumerate(ys):
        outer = np.column_stack([x0[i], np.full(nc_out, y), z0[i]])
        # Above the crotch the inside of the grid lies folded along the centre seam (it has no area).
        k = tI[:, None]
        seam = np.column_stack([np.zeros(nc_in), np.full(nc_in, y), z0[i, -1] + (z0[i, 0] - z0[i, -1]) * tI])
        rows.append((outer, seam))
    dip = 0.045 * np.sin(np.pi * tI) ** 0.7
    ring0 = np.vstack([rows[-1][0], np.column_stack([np.zeros(nc_in), yc - dip, z_back + (z_front - z_back) * tI])])
    yl = np.linspace(yc, hem, 48)
    gy, gg = np.array(girths).T
    P = []
    cs, hs = [], []
    for y in yl:
        q = f.slice("torso", min(max(y, 0.09), f.crotch - 0.03))
        q = q[q[:, 0] > 0]
        c = np.array([0.5 * (q[:, 0].min() + q[:, 0].max()), 0.5 * (q[:, 1].min() + q[:, 1].max())])
        cs.append(c)
        hs.append(q)
    cs = blur(np.array(cs), 6, 0, False)
    RR = np.array([hull_radius(hs[i], cs[i], al) for i in range(len(yl))]) + ease
    want = np.interp(yl, gy[::-1], gg[::-1]) / TAU
    r = np.maximum(RR, want[:, None] * (1 + 0.05 * np.cos(2 * al)))
    r = blur(r, 4, 0, False)
    d = yc - yl
    wob = 0.012 * np.sin(2 * al + seed) + 0.006 * np.sin(5 * al + 1 + seed)
    Y = yl[:, None]
    r = r + stack * smooth(hem + 0.17, hem + 0.02, Y) * np.sin(TAU * (Y + wob) / 0.055)
    r = r + 0.0035 * bump(Y, f.knee, 0.06) * np.clip(-np.cos(al), 0, 1) * np.sin(TAU * (Y + wob) / 0.035)
    r = r + 0.004 * bump(Y, f.crotch - 0.04, 0.05) * np.clip(np.cos(al), 0, 1) * np.sin(TAU * (Y + 0.35 * al * 0.1) / 0.045)
    if crease:
        fr = np.abs(np.arctan2(np.sin(al), np.cos(al)))
        r = r + crease * smooth(0.02, 0.18, d)[:, None] * (np.exp(-fr / 0.22) + np.exp(-(math.pi - fr) / 0.22))
    for i, y in enumerate(yl):
        ring = np.column_stack([cs[i, 0] + np.sin(al) * r[i], np.full(len(al), y), cs[i, 1] + np.cos(al) * r[i]
                                + 0.016 * np.clip(np.cos(al), 0, 1) * float(smooth(0.22, 0.05, y))])
        w = float(smooth(0.0, 0.17, d[i]))
        P.append((ring0 - [0, d[i], 0]) * (1 - w) + ring * w)
    P = np.array(P)
    P[..., 0] = np.maximum(P[..., 0], 0.0015)
    lo = (lambda q, dd: smooth(0.012, 0.04, dd) * smooth(f.knee, f.ankle, q[:, 1])) if loose else None
    seat_rows = np.array([o for o, _s in rows])[::-1]
    cx = 0.5 * f.J["l-upper-leg"][0] * f.left
    seatp = Piece(seat_rows, paint["seat"], out=lambda q: (q - [0, 0, zc]) * [1, 0, 1], part="leg_l", lining={"v1": 1}, thick=0.002)
    legp = Piece(P[::-1], paint["leg"], out=lambda q: q - q.mean(axis=1, keepdims=True), part="leg_l", lining={"v0": lining}, thick=0.002, loose=lo, wrap=False)
    # The two meet at the crotch: share the normals there, so no line shows.
    m = unit(seatp.N[0] + legp.N[-1, :nc_out])
    seatp.N[0] = legp.N[-1, :nc_out] = m
    return [seatp, legp, seatp.mirrored(), legp.mirrored()], (al, cs, r, yl)


def turnup(ring, height, lift, paint):
    al, cs, r, yl = ring
    ys = np.linspace(yl[-1], yl[-1] + height, 5)
    rows = []
    for k, y in enumerate(ys):
        rr = np.array([np.interp(-y, -yl, r[:, j]) for j in range(len(al))]) + (lift if k < 4 else lift * 0.6)
        c = np.array([np.interp(-y, -yl, cs[:, j]) for j in range(2)])
        rows.append(np.column_stack([c[0] + np.sin(al) * rr, np.full(len(al), y), c[1] + np.cos(al) * rr + 0.016 * np.clip(np.cos(al), 0, 1) * float(smooth(0.22, 0.05, y))]))
    P = np.array(rows)
    p = Piece(P, paint, out=lambda q: q - q.mean(axis=1, keepdims=True), part="leg_l", lining={"v0": 3, "v1": 1}, thick=0.002, hide=False)
    return [p, p.mirrored()]


def belt(f, y, off, width, paint, buckle=True, metal=(0.80, 0.78, 0.72), part="trunk"):
    zc = 0.5 * sum(m(f.slice("trunk", y)[:, 1]) for m in (np.min, np.max))
    a = np.linspace(0, TAU, 57)
    R = blur(hull_radius(f.slice("trunk", y), np.array([0, zc]), a[:-1])[None], 1, 1, True)[0] + off
    R = np.append(R, R[0])
    h = np.array([-0.5, -0.42, 0, 0.42, 0.5]) * width
    k = np.array([-0.001, 0.0006, 0.001, 0.0006, -0.001])
    P = np.array([np.column_stack([np.sin(a) * (R + q), np.full(57, y + v), zc + np.cos(a) * (R + q)]) for v, q in zip(h, k)])
    out = [Piece(P, paint, wrap=True, part=part, lining={"v0": 1, "v1": 1}, thick=0.0025, hide=False)]
    if buckle:
        z = zc + R[0]
        w, hh, r = width * 0.62, width * 0.55, 0.0018
        path = [(-w, -hh), (w, -hh), (w, hh), (-w, hh), (-w, -hh)]
        pts = np.array([(x * 0.9, y + yy, z + 0.0055) for x, yy in path])
        q = np.linspace(0, TAU, 7)
        G = []
        for i in range(5):
            o = unit(np.array([path[i][0], path[i][1], 0.0]))
            G.append([pts[i] + o * r * math.cos(t) * 1.4 + np.array([0, 0, r * math.sin(t)]) for t in q])

        def brass(p):
            p.col[:] = metal
            p.rough[:] = 0.28
        out.append(Piece(np.array(G), brass, out=lambda q: q - q.mean(axis=1, keepdims=True), part=part, size=(0.011, 0.12), hide=False))
    return out


def trouser_paint(cloth, f, top, pleats=True, seam_col=None, flat_seam=False, pockets="slant"):
    def seat(p):
        cloth(p)
        u = p.x / p.U
        p.seam(p.x)
        p.seam(p.U - p.x)
        p.seam(p.x - 0.5 * p.U)
        if flat_seam:
            for k in (0.003, 0.009):
                p.stitch(p.x - 0.5 * p.U - k, p.y, seam_col)
                p.stitch(p.U - p.x - k, p.y, seam_col)
        if pleats:
            for c, deep in ((0.17, 1.0), (0.26, 0.8)):
                fade = smooth(0.15 * p.V, 0.75 * p.V, p.y)
                d = (u - c) * p.U
                p.h += (0.0035 * deep * fade * smooth(-0.001, 0.001, d) * np.exp(-np.maximum(d, 0) / 0.02)).astype(np.float32)
                p.dark *= (1 - 0.5 * deep * fade * bump(d, -0.0008, 0.0016)).astype(np.float32)
        if pockets == "slant":
            d = (u - 0.44) * p.U + 0.10 * (p.y - p.V)
            p.seam(np.where(p.y > 0.35 * p.V, d, 1), 0.0022, 0.002)
        elif pockets == "jeans":
            d = np.hypot((u - 0.40) * p.U, (p.y - p.V)) - 0.085
            p.seam(np.where(u < 0.5, d, 1), 0.0016)
            for k in (0.003, 0.009):
                p.stitch(np.where(u < 0.5, d - k, 1), p.x + p.y, seam_col)
            p.pocket(0.74 * p.U, 0.52 * p.V, 0.135, 0.145, seam_col, point=0.02)
        if pockets == "slant":
            x = np.abs(p.x - 0.75 * p.U)
            p.seam(np.where(x < 0.068, p.y - 0.62 * p.V, 1), 0.002, 0.0018)
        # The waistband, its loops, and the fly.
        p.seam(p.y - p.V + 0.038)
        p.stitch(p.y - p.V + 0.041, p.x, seam_col)
        p.stitch(p.y - p.V + 0.004, p.x, seam_col)
        for c in (0.13, 0.40, 0.68, 0.97):
            p.step(0.0045 - np.abs((u - c) * p.U) - np.maximum(0, p.V - 0.046 - p.y) * 9, 0.0016)
        fly = np.where(p.y > 0.10 * p.V, p.x - 0.036 * smooth(0.08 * p.V, 0.22 * p.V, p.y), 1)
        p.stitch(fly, p.y, seam_col)

    def leg(p):
        cloth(p)
        n = 25 / 39.0
        for c in (0.5 * n, n + 0.5 * (1 - n)):
            p.seam((p.x / p.U - c) * p.U)
            if flat_seam:
                p.stitch((p.x / p.U - c) * p.U - 0.003, p.y, seam_col)
        if not flat_seam:       # pressed creases, front and back
            for c in (0.55 / (math.pi + 1.1) * n, n - 0.55 / (math.pi + 1.1) * n):
                p.h += (0.0012 * np.exp(-np.abs((p.x / p.U - c) * p.U) / 0.004) * (1 - smooth(0.8 * p.V, p.V, p.y))).astype(np.float32)
        else:
            p.hem(0.012, seam_col)
        p.creases(np.sin(TAU * (p.y + 0.006 * np.sin(p.x * 50)) / 0.03) * (0.5 * bump(p.y, 0.56 * p.V, 0.05) * smooth(0.5, 0.75, p.x / p.U) + 0.8 * smooth(0.14 * p.V, 0, p.y)), 0.0008)
    return {"seat": seat, "leg": leg}


def leather_belt(colour=(0.16, 0.10, 0.07)):
    def paint(p):
        p.leather(colour, 0.38)
        for y in (0.003, p.V - 0.003):
            p.stitch(p.y - y, p.x)
    return paint


def trousers(f):
    """Pleated wool trousers, high in the waist, 19 inches round the hem with a two inch turn-up."""
    top = f.waist - 0.02
    hem = 0.064
    cloth = wool()
    parts, ring = legs(f, top, hem, 0.014, 0.020, [(0.80, 0.68), (f.knee, 0.55), (hem, 0.485)], 0.012, trouser_paint(cloth, f, top), seed=0.5)

    def cf(p):
        cloth(p)
        p.stitch(p.V - p.y - 0.003, p.x)
    parts += turnup(ring, 0.050, 0.0035, cf)
    return parts + belt(f, top - 0.021, 0.0125, 0.030, leather_belt())


DENIM = (0.225, 0.275, 0.385)
ORANGE = (0.72, 0.50, 0.24)


def denim(p):
    p.cloth("denim_fabric", DENIM, 0.30, 0.45, 0.88, 0.6)


def jeans(f):
    """Blue jeans, stiff and straight, with four inches turned up at the bottom."""
    top = f.waist - 0.055
    hem = 0.075
    parts, ring = legs(f, top, hem, 0.013, 0.012, [(0.80, 0.62), (f.knee, 0.47), (hem, 0.43)], 0.0, trouser_paint(denim, f, top, False, ORANGE, True, "jeans"),
                       seed=1.4)

    def inside(p):
        p.cloth("denim_fabric", (0.60, 0.65, 0.70), 0.30, 0.8, 0.9, 0.5)
        p.hem(p.V - 0.010, ORANGE)
        for c in (0.32, 0.82):
            p.step(0.006 - np.abs(p.x - c * p.U), 0.0008)
    parts += turnup(ring, 0.095, 0.004, inside)
    return parts + belt(f, top - 0.020, 0.0125, 0.034, leather_belt((0.24, 0.13, 0.08)))


def overalls(f):
    """Bib overalls: a farmer's, over a work shirt."""
    top = f.waist - 0.015
    hem = 0.050
    col = (0.27, 0.32, 0.42)

    def cloth(p):
        p.cloth("denim_fabric", col, 0.30, 0.5, 0.9, 0.6)
    paint = trouser_paint(cloth, f, top, False, (0.86, 0.84, 0.78), True, "jeans")
    parts, _ring = legs(f, top, hem, 0.024, 0.030, [(0.80, 0.76), (f.knee, 0.60), (hem, 0.52)], 0.0, paint, stack=0.006, waist_ease=0.026, seed=2.2)
    sh = Shell(f, f.waist - 0.10, ease=0.024, waist_ease=0.026, cling=0.3, neck_out=0.010, shoulder=0.02)
    s0 = float(sh.s_of(top - 0.012))
    yt = f.J["l-shoulder"][1] - 0.075
    s1 = float(sh.s_of(yt))

    def bib(p):
        cloth(p)
        thread = (0.86, 0.84, 0.78)
        for d in (p.x, p.U - p.x, p.V - p.y):
            p.stitch(d - 0.006, p.x + p.y, thread)
            p.stitch(d - 0.012, p.x + p.y, thread)
        p.pocket(0.5 * p.U, 0.64 * p.V, 0.150, 0.150, thread)
        p.stitch(np.where(np.abs(p.y - 0.64 * p.V) < 0.075, p.x - 0.5 * p.U - 0.032, 1), p.y, thread)
    ss = np.linspace(s0, s1, 18)
    hw = 0.150 - 0.035 * smooth(0, 1, np.linspace(0, 1, 18))
    X = np.linspace(-1, 1, 19)[None, :] * hw[:, None]
    A = sh.angle_of(X, np.broadcast_to(ss[:, None], X.shape))
    parts.append(Piece(sh.at(A, ss[:, None], 0.002), bib, out=(0, 0, 1), lining={"u0": 2, "u1": 2, "v1": 2}, thick=0.0025, hide=False))
    # The back: a wedge up to where the straps cross.
    s2 = float(sh.s_of(f.J["l-shoulder"][1] - 0.17, math.pi))
    sb = np.linspace(float(sh.s_of(top - 0.012, math.pi)), s2, 14)
    hb = 0.165 - 0.120 * smooth(0, 1, np.linspace(0, 1, 14)) ** 0.8
    X = np.linspace(-1, 1, 15)[None, :] * hb[:, None]
    A = sh.angle_of(X, np.broadcast_to(sb[:, None], X.shape), back=True)

    def back(p):
        cloth(p)
        p.stitch(np.minimum(p.x, p.U - p.x) - 0.006, p.y, (0.86, 0.84, 0.78))
        p.seam(p.x - 0.5 * p.U)
    parts.append(Piece(sh.at(A, sb[:, None], 0.002), back, out=(0, 0, -1), lining={"u0": 2, "u1": 2, "v1": 1}, thick=0.0025, hide=False))
    # Straps, from the back over the shoulders to brass buckles on the bib.
    ssx = 0.089
    at_side = sh.at(np.full(200, math.pi / 2), np.linspace(sh.sa, 1, 200))
    s_sh = float(np.linspace(sh.sa, 1, 200)[np.nonzero(at_side[:, 0] > ssx + 0.006)[0][-1]])
    fr = np.linspace(s1 - 0.045, s_sh, 16)
    bk = np.linspace(s_sh, s2 - 0.02, 16)
    xf = 0.097 - 0.003 * np.linspace(0, 1, 16)
    xb = 0.094 - 0.082 * smooth(0, 1, np.linspace(0, 1, 16))
    Af, Ab = sh.angle_of(xf, fr), sh.angle_of(xb, bk, back=True)
    path = np.vstack([sh.at(Af, fr, 0.0045), sh.at(Ab, bk, 0.0045)[1:]])
    nrm = np.vstack([sh.at(Af, fr, 0.0145), sh.at(Ab, bk, 0.0145)[1:]]) - path
    path = blur(path, 4, 0, False)
    across = np.cross(nrm, np.gradient(path, axis=0))

    def strap(p):
        cloth(p)
        for d in (p.x, p.U - p.x):
            p.stitch(d - 0.005, p.y, (0.86, 0.84, 0.78))
    st = Piece(ribbon(path, across, 0.036, 4), strap, out=ribbon(nrm, across, 0.0, 4), lining={"u0": 1, "u1": 1, "v0": 1}, thick=0.0025, hide=False)
    parts += [st, st.mirrored()]

    def brass(p):
        p.col[:] = (0.78, 0.62, 0.34)
        p.rough[:] = 0.35
    c, n = on(sh, float(sh.angle_of(0.097, s1 - 0.030)), s1 - 0.030, 0.0075)
    bs = buttons([c], [n], 0.0085, brass, h=0.004)
    parts += bs + [b.mirrored() for b in bs]
    return parts


# ---- Dresses and skirts --------------------------------------------------------------------------

def skirt_ride(f, top, hem, give=0.72):
    """A skirt hangs from the hips and is pushed by both thighs: each point rides on three body points, one
    on the pelvis and one on the outside of each thigh."""
    P, W = f.P, f.W
    body = f.body
    hip = body[np.argmin(np.abs(P[body, 1] - (f.J["l-upper-leg"][1] + 0.05)) + 0.8 * np.abs(P[body, 0]) + 10 * (1 - W[body, B["pelvis"]]))]
    out = []
    for s in "lr":
        x = f.J[s + "-upper-leg"][0]
        y = 0.55 * f.J[s + "-upper-leg"][1] + 0.45 * f.knee
        out.append(body[np.argmin(np.abs(P[body, 1] - y) + 0.5 * np.abs(P[body, 0] - x * 1.4) + 10 * (1 - W[body, B["thigh_" + s]]))])
    # Round the hips, the pelvis point is the one on the same side of the body, so the skirt fits wide and narrow hips.
    level = f.J["l-upper-leg"][1] + 0.05
    near = body[(np.abs(P[body, 1] - level) < 0.045) & (W[body, B["pelvis"]] + W[body, B["spine"]] > 0.6)]
    hips = np.arctan2(P[near, 0], P[near, 2] - 0.015)

    def ride(p):
        t = give * smooth(top - 0.04, 0.5 * (f.crotch + f.knee), p[:, 1])
        a = np.arctan2(p[:, 0] * f.left, np.abs(p[:, 2] - 0.02) + 0.10)
        l = smooth(-0.9, 0.9, a)
        w = np.column_stack([1 - t, t * l, t * (1 - l)])
        around = np.arctan2(p[:, 0], p[:, 2] - 0.015)
        k = np.abs(np.angle(np.exp(1j * (around[:, None] - hips[None, :])))).argmin(axis=1) if len(near) else None
        first = near[k] if len(near) else np.full(len(p), hip)
        return np.column_stack([first, np.full(len(p), out[0]), np.full(len(p), out[1])]), w
    return ride


def skirt(f, top, hem, radius, folds, paint, gores=12, amp=0.030, nr=26, per=9, ease=0.011, band=None, seed=0.0, shape=0.85, inner="all", back=0.0):
    zc = 0.5 * sum(m(f.slice("torso", top)[:, 1]) for m in (np.min, np.max))
    nc = gores * per
    a = np.linspace(0, TAU, nc + 1)
    y = top + (hem - top) * np.linspace(0, 1, nr) ** 1.08
    R0 = blur(hull_radius(f.slice("torso", top), np.array([0, zc]), a[:-1])[None], 2, 1, True)[0] + ease
    P = []
    t = (top - y) / (top - hem)
    body = np.array([hull_radius(f.slice("torso", v), np.array([0, zc]), a[:-1]) for v in y])
    body = np.maximum.accumulate(np.where(y[:, None] > f.crotch - 0.05, body, 0), axis=0) + (0.012 * smooth(0, 0.06, top - y) + 0.012 * smooth(f.knee + 0.1, hem, y))[:, None]
    fold = np.sin(folds * a[:-1] + 0.6 * np.sin(3 * a[:-1] + seed)) + 0.35 * np.sin(2 * folds * a[:-1] + 1.0 + seed) + 0.25 * np.sin(5 * a[:-1] + seed)
    for i in range(nr):
        r = R0 + (radius - R0) * t[i] ** shape
        r = r + amp * smooth(0.02, 0.9, t[i]) ** 1.2 * fold * (0.6 + 0.4 * t[i])
        if back:  # the fullness drawn round to the back (the early bustle): most just below the waist, then falling
            r = r + back * np.clip(-np.cos(a[:-1]), 0, 1) ** 1.6 * (smooth(0.0, 0.18, t[i]) * (1 - 0.45 * t[i]))
        r = np.maximum(r, body[i])
        r = np.append(r, r[0])
        sway = 0.006 * t[i] * np.append(fold, fold[0])
        P.append(np.column_stack([np.sin(a) * r, np.full(nc + 1, y[i]) + sway, zc + np.cos(a) * r]))
    P = np.array(P)[::-1]
    out = [Piece(P, paint, wrap=True, part="torso", lining=inner, thick=0.002, repeat=gores, ride=skirt_ride(f, top, hem),
                 loose=lambda q, d: smooth(top - 0.12, hem, q[:, 1]))]
    if band:
        out += belt(f, top - 0.002, ease + 0.004, band[0], band[1], buckle=band[2])
    return out


def gore(cloth, hem=0.05):
    def paint(p):
        cloth(p)
        p.seam(p.x, 0.0008)
        p.hem(hem)
        # Soft folds run down the cloth, deeper toward the hem.
        p.creases(np.sin(TAU * p.x / 0.09 + 1.2 * np.sin(p.y * 6)) * (1 - 0.6 * p.y / p.V), 0.0016)
    return paint


def cotton_dress_cloth(p):
    p.poplin(GREY, 0.78, 0.03)


def dots(p):
    p.poplin((0.10, 0.13, 0.30), 0.75, 0.03)
    k = 0.026
    row = np.floor(p.y / k)
    x = (p.x + 0.5 * k * (row % 2)) % k - 0.5 * k
    y = p.y % k - 0.5 * k
    p.dye(1 - smooth(0.0042, 0.0050, np.hypot(x, y)), (0.95, 0.94, 0.90))


def gingham(p):
    p.poplin((0.95, 0.94, 0.91), 0.8, 0.03)
    k = 0.012
    a, b = np.floor(p.x / k) % 2, np.floor(p.y / k) % 2
    m = 0.5 * (a + b)
    red = np.array([0.72, 0.10, 0.12])
    p.col *= (1 - m[..., None] * (1 - red))


def plaid(p):
    """A yarn-dyed plaid: wide bands with fine lines, dyed in the game."""
    p.poplin((0.90, 0.90, 0.90), 0.85, 0.03)
    v = np.ones_like(p.x)
    for c in (p.x, p.y):
        d = c % 0.085
        v *= 1 - 0.34 * (np.abs(d - 0.030) < 0.014)
        v *= 1 - 0.45 * (np.abs(d - 0.066) < 0.0022)
        v *= 1 - 0.25 * (np.abs(d - 0.074) < 0.0014)
    p.col *= v[..., None]


def dress(f, cloth=cotton_dress_cloth, sash=None):
    """A shirtwaist dress: buttons to the waist, a small collar, short sleeves, a belt, and a skirt cut as a
    circle over a petticoat, 43 inches from collar to hem as Anne Fogarty's of 1954."""
    def folds(a, y, G):
        return 0.0022 * np.sin(13 * a + 1) * bump(y, f.waist + 0.03, 0.05) + 0.0015 * np.sin(6 * a)
    sh = Shell(f, f.waist - 0.03, ease=0.009, waist_ease=0.006, cling=0.6, front=-0.050, neck_out=0.006, v=0.045, folds=folds, shoulder=0.013)

    def bodice(p):
        cloth(p)
        for x in (0.0, 0.5 * p.U, p.U):
            p.seam(p.x - x)
        m = 0.25 * p.U
        for sx in (-1, 1):
            p.seam(np.where(p.y < 0.52 * p.V, p.x - m - sx * 0.085 - 0.03 * sx * (0.5 - p.y / p.V), 1), 0.0012)      # bust darts
            p.seam(np.where(p.y < 0.45 * p.V, p.x - 0.75 * p.U - sx * 0.085, 1), 0.001)
        p.stitch(np.where(p.y > 0, p.x - m - 0.018, 1), p.y)
    out = [tube(sh, 0, 1, 34, 72, bodice, lining={"v1": 2})]
    ys = np.arange(sh.at(0.0, 1.0)[1] - 0.018, f.waist + 0.02, -0.052)
    pts = [on(sh, 0.0, sh.s_of(y), 0.0004) for y in ys]
    out += buttons([p for p, _ in pts], [n for _, n in pts], 0.0065, PLAIN_BUTTON)

    def leaf(p):
        cloth(p)
        p.stitch(p.y - 0.005, p.x)
    out.append(collar(sh, 0.20, 0.014, 0.046, 0.062, 0.85, 0.013, leaf, tilt=-0.10, belly=0.004))
    e = 0.33
    sl = Sleeve(f, lambda q: 0.010 + 0.012 * smooth(0.0, 0.3, q), end=e, folds=0.004, seed=0.3, crown=0.006)

    def slv(p):
        cloth(p)
        sleeve_seams(p)
        p.step(0.028 - p.y, 0.0014)
        p.stitch(p.y - 0.030, p.x)
    out += sleeves(sl, e, 18, 26, slv, lining=5)
    hem = f.neck - 1.045
    out += skirt(f, f.waist + 0.004, hem, 0.345, 12, gore(cloth), amp=0.026, seed=0.4)
    out += belt(f, f.waist + 0.002, 0.0125, 0.032, sash or (lambda p: (cloth(p), p.stitch(p.y - 0.003, p.x), p.stitch(p.V - p.y - 0.003, p.x))), buckle=True,
                metal=(0.88, 0.86, 0.80))
    return out


def dress_dots(f):
    def red(p):
        p.leather((0.62, 0.07, 0.08), 0.35)
    return dress(f, dots, red)


def dress_gingham(f):
    return dress(f, gingham, poplin((0.94, 0.93, 0.90)))


def full_skirt(f):
    """A gathered felt or wool skirt."""
    cl = wool(GREY, tile=0.25, contrast=0.4)
    return skirt(f, f.waist + 0.004, f.neck - 1.04, 0.325, 14, gore(cl), amp=0.028, seed=1.9, band=(0.036, cl, False))


def straight_skirt(f):
    """A straight wool skirt, past the knee, with a kick pleat."""
    cl = wool(GREY, tile=0.22, contrast=0.6)

    def paint(p):
        cl(p)
        for x in (0.0, p.U):
            p.seam(p.x - x)
        p.hem(0.045)
        for c in (0.15, 0.35, 0.65, 0.85):
            p.seam(np.where(p.y > 0.76 * p.V, (p.x / p.U - c) * p.U, 1), 0.001)
        p.seam(np.where(p.y < 0.28 * p.V, p.x - 0.5 * p.U, 1), 0.003, 0.003)
        p.creases(np.sin(TAU * p.y / 0.045) * bump(p.y, 0.55 * p.V, 0.05), 0.0012)
    zc = 0.03
    top, hem = f.waist + 0.004, f.neck - 1.02
    return skirt(f, top, hem, 0.195, 4, paint, gores=1, per=64, amp=0.006, seed=0.8, shape=0.55, band=(0.032, cl, False), ease=0.007)


# ---- Shoes, socks, gloves, hats --------------------------------------------------------------------

def shoe(f, kind, upper, sole_colour=(0.10, 0.075, 0.06), ease=0.007):
    """A leather shoe on a last drawn round the foot: `kind` oxford, saddle or flat."""
    low = kind == "flat"
    s = "l" if f.left > 0 else "r"
    P = f.P[f.body]
    b = f.bone[f.body]
    v = P[(b == B["foot_" + s]) & (P[:, 1] < f.ankle + 0.03)]
    q = v[:, [0, 2]]
    c = q.mean(axis=0)
    ax = np.linalg.svd(q - c)[2][0]
    ax = ax if ax[1] > 0 else -ax
    lat = np.array([ax[1], -ax[0]])
    al, sd = (q - c) @ ax, (q - c) @ lat
    a0, a1 = al.min() - ease * 1.2, al.max() + ease + 0.010
    L = a1 - a0
    N = 40
    t = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, N))
    lo, hi, top = np.zeros(N), np.zeros(N), np.zeros(N)
    for k in range(N):
        m = np.argsort(np.abs(al - (a0 + t[k] * L)))[:14]
        lo[k], hi[k], top[k] = sd[m].min(), sd[m].max(), v[m, 1].max()
    lo, hi, top = (blur(z, 12, 0, False) for z in (lo, hi, top))
    toe = np.clip((t - 0.74) / 0.26, 0, 1)
    heel = np.clip((0.13 - t) / 0.13, 0, 1)
    mid = 0.5 * (lo + hi)
    half = (np.maximum(0.5 * (hi - lo), 0.036 * smooth(0.0, 0.5, t) * smooth(1.02, 0.9, t)) + ease) * np.maximum(1 - toe ** 2.7, 0) ** 0.5 * np.maximum(1 - heel ** 2.4, 0) ** 0.5 * 1.0
    box = smooth(0.60, 0.92, t)
    h = (np.maximum(top, 0.03) + ease) * (1 - box) + box * (0.050 - 0.012 * smooth(0.9, 1.0, t))
    h = h * (1 - 0.25 * toe ** 3)
    # The top line: how high the upper comes along the foot.
    if low:
        line = 0.050 + 0.014 * smooth(0.20, 0.0, t) - 0.016 * bump(t, 0.42, 0.18)
        throat = 0.70
    else:
        line = 0.070 + 0.010 * smooth(0.16, 0.0, t) - 0.008 * bump(t, 0.22, 0.08) + 0.06 * smooth(0.30, 0.50, t)
        throat = 0.52
    M = 33
    y0 = 0.001
    G = np.zeros((N, M, 3))
    n = 2.5
    th = np.linspace(-np.pi, np.pi, 721)
    prof_x = np.sign(np.sin(th)) * np.abs(np.sin(th)) ** (2 / n)
    prof_y = 0.5 + 0.5 * np.sign(np.cos(th)) * np.abs(np.cos(th)) ** (2 / n)
    for k in range(N):
        X, Y = prof_x * half[k], y0 + (h[k] - y0) * prof_y
        cut = line[k] if t[k] < throat else 1.0
        cut = cut + (0.05 * smooth(throat - 0.10, throat, t[k]) if t[k] < throat else 0)
        keep = (th > 0) & (Y <= cut)
        top_half = th >= 0
        a_top = float(np.interp(-cut, -Y[top_half], th[top_half])) if cut < h[k] else 0.0
        # From the opening's edge on one side, under the foot, round to the other.
        w = np.linspace(a_top, TAU - a_top, M)
        w = np.where(w > np.pi, w - TAU, w)
        xx = np.interp(w, th, X)
        yy = np.interp(w, th, Y)
        base = c + ax * (a0 + t[k] * L) + lat * mid[k]
        G[k, :, 0] = base[0] + lat[0] * xx
        G[k, :, 1] = yy
        G[k, :, 2] = base[1] + lat[1] * xx
    centre = np.array([c[0], 0.03, c[1]])

    def outward(p):
        return p - p.mean(axis=1, keepdims=True)
    up = Piece(G, upper, out=outward, part="foot_l", lining={"u0": 1, "u1": 1} if low else {"u0": 3, "u1": 3}, thick=0.0015, size=(0.26, L))
    shut = np.nonzero(np.linalg.norm(G[:, 0] - G[:, -1], axis=1) < 1e-4)[0]
    up.N[shut, 0] = up.N[shut, -1] = unit(up.N[shut, 0] + up.N[shut, -1])
    up.open_rows = (0, int(shut[shut > N // 3].min()))
    out = [up]
    # The welt, the sole's edge and the heel, all following the outline.
    ring = np.concatenate([np.arange(N), np.arange(N - 2, 0, -1), [0]])
    sg = np.concatenate([np.ones(N), -np.ones(N - 2), [1]])
    tt = t[ring]
    wide = half[ring] + (0.0045 if not low else 0.0015)
    line_xz = (c + ax * (a0 + tt * L)[:, None]) + lat * (mid[ring] + sg * wide)[:, None] + ax * (0.0035 * (smooth(0.9, 1, tt) - smooth(0.1, 0, tt)))[:, None]
    spring = 0.006 * smooth(0.78, 1.0, tt)
    deep = -0.009 if not low else -0.006
    hd = (-0.022 if not low else -0.012)
    heelt = 1 - smooth(0.265, 0.285, tt)
    bottom = deep + (hd - deep) * heelt + spring
    inset = 0.0
    rows = []
    for y, g in ((0.007, -0.004), (0.007, 0.0), (0.0, 0.0008)):
        rows.append(np.column_stack([line_xz[:, 0], np.full(len(tt), y) + spring, line_xz[:, 1]]))
    rows.append(np.column_stack([line_xz[:, 0], bottom, line_xz[:, 1]]))
    W = np.array(rows)
    W[0, :, [0, 2]] = (c + ax * (a0 + tt * L)[:, None] + lat * (mid[ring] + sg * (wide - 0.006))[:, None]).T

    def edge(p):
        p.leather(sole_colour, 0.42)
        p.stitch(p.y - p.V * 0.90, p.x, (0.55, 0.45, 0.30), pitch=0.005)
        for k in range(2):
            p.seam(p.y - p.V * (0.28 + 0.14 * k), 0.0004, 0.0006)
    out.append(Piece(W[::-1], edge, out=lambda p: (p - centre) * [1, 0, 1], part="foot_l", wrap=True, hide=False))
    x = np.linspace(-1, 1, 5)
    bt = deep + (hd - deep) * (1 - smooth(0.265, 0.285, t)) + 0.006 * smooth(0.78, 1.0, t)
    wd = half + (0.0045 if not low else 0.0015)
    S = np.array([[np.append(c + ax * (a0 + t[k] * L) + lat * (mid[k] + u * wd[k]), bt[k]) for u in x] for k in range(N)])[:, :, [0, 2, 1]]

    def under(p):
        p.leather((0.36, 0.25, 0.16) if not low else sole_colour, 0.6)
        p.dark *= (0.75 + 0.25 * smooth(0, 0.01, np.minimum(p.x, p.U - p.x))).astype(np.float32)
    out.append(Piece(S, under, out=(0, -1, 0), part="foot_l", hide=False))
    if not low:  # the tongue and the laces over it
        i0, i1 = int(np.searchsorted(t, 0.33)), int(np.searchsorted(t, 0.60))
        rows = []
        for k in range(i0, i1):
            base = c + ax * (a0 + t[k] * L) + lat * mid[k]
            w = min(half[k] * 0.55, 0.021)
            rows.append([(base[0] + lat[0] * u * w, h[k] - 0.0008 - 0.004 * u * u, base[1] + lat[1] * u * w) for u in np.linspace(-1, 1, 7)])
        out.append(Piece(np.array(rows), (lambda p: upper(p, True)), out=(0, 1, 0), part="foot_l", lining={"v0": 2}, thick=0.002, hide=False))
        cotton = (lambda col: (lambda p: p.poplin(col, 0.9, 0.05)))((0.93, 0.92, 0.88) if kind == "saddle" else (0.12, 0.10, 0.09))
        first = None
        for k in np.linspace(i0 + 1, i1 - 2, 5).astype(int):
            base = c + ax * (a0 + t[k] * L) + lat * mid[k]
            u = np.linspace(-1, 1, 9)
            path = np.column_stack([base[0] + lat[0] * u * 0.016, h[k] + 0.0022 - 0.0035 * u * u, base[1] + lat[1] * u * 0.016])
            g = Piece(ribbon(path, np.broadcast_to([ax[0], 0, ax[1]], path.shape), 0.0042, 2), cotton, out=(0, 1, 0), part="foot_l", hide=False,
                      lining={"u0": 1, "u1": 1}, thick=0.0012, share=first)
            first = first or g
            out.append(g)
    return out + [p.mirrored() for p in out]


def oxford_upper(p, tongue=False):
    p.leather((0.80, 0.80, 0.80), 0.24, 0.25)
    if tongue:
        return
    p.creases(np.sin(TAU * p.y / 0.007) * bump(p.y, 0.70 * p.V, 0.014) * smooth(0.0, 0.2, np.abs(p.x / p.U - 0.5)), 0.0006)
    cap = p.y - 0.82 * p.V - 0.010 * np.cos(TAU * p.x / p.U)
    p.seam(cap, 0.0007, 0.001)
    p.stitch(cap - 0.0025, p.x)
    p.stitch(cap - 0.0050, p.x)
    quarter = p.y - 0.56 * p.V + 0.05 * p.V * np.cos(TAU * p.x / p.U)
    p.seam(quarter, 0.0007, 0.001)
    p.stitch(quarter + 0.003, p.x)
    p.stitch(np.minimum(p.x, p.U - p.x) - 0.004, p.y)
    p.seam(np.where(p.y < 0.5 * p.V, p.y - 0.03, 1), 0.0006, 0.001)


def oxfords(f):
    return shoe(f, "oxford", oxford_upper)


def saddle_shoes(f):
    def upper(p, tongue=False):
        p.leather((0.92, 0.91, 0.87), 0.4, 0.25)
        if tongue:
            return
        d = np.abs(p.y / p.V - 0.47) - 0.105 - 0.10 * np.abs(p.x / p.U - 0.5) * (p.y / p.V < 0.47)
        p.dye(1 - smooth(-0.004, 0.004, d), (0.13, 0.10, 0.09))
        p.stitch((d + 0.012) * p.V, p.x)
        p.stitch(np.minimum(p.x, p.U - p.x) - 0.004, p.y)
        p.seam(p.y - 0.82 * p.V - 0.010 * np.cos(TAU * p.x / p.U), 0.0005, 0.001)
    return shoe(f, "saddle", upper, (0.42, 0.13, 0.09))


def flats(f):
    def upper(p, tongue=False):
        p.leather((0.82, 0.82, 0.82), 0.28, 0.2)
        d = np.minimum(p.x, p.U - p.x)
        p.step(0.005 - d, 0.0008)
        p.stitch(d - 0.006, p.y)
    return shoe(f, "flat", upper)


def socks(f, top, turn=False, colour=GREY, sheer=False):
    """Socks: knitted, up to `top`; bobby socks have theirs turned down. `sheer`: a woman's stocking, the fine
    knit of rayon or silk drawn up over the knee (the 1920s' short skirts put them on show)."""
    def rib(p):
        if sheer:
            p.cloth("cotton_jersey", colour, 0.04, 0.45, 0.98, 0.35)
            r = 0.5 + 0.5 * np.sin(TAU * p.x / 0.0012)
            p.dark *= (0.95 + 0.05 * r).astype(np.float32)
            return
        p.cloth("cotton_jersey", colour, 0.12, 0.8, 0.95, 0.8)
        r = 0.5 + 0.5 * np.sin(TAU * p.x / 0.0045)
        p.h += (0.0005 * r).astype(np.float32)
        p.dark *= (0.82 + 0.18 * r).astype(np.float32)
    s = "l" if f.left > 0 else "r"
    a = np.linspace(0, TAU, 29)

    def ring(y, off):
        q = f.P[f.tris[f.rows["leg_l" if s == "l" else "leg_r"]]]
        p = f.slice("torso", y)
        p = p[p[:, 0] > 0]
        # The ankle only, not the foot in front of it.
        back = p[:, 1].min()
        if not sheer or y < 0.14:
            p = p[p[:, 1] < back + 0.105 + 0.10 * smooth(0.10, 0.05, y)]
        c = 0.5 * (p.min(axis=0) + p.max(axis=0))
        r = hull_radius(p, c, a[:-1]) + off
        r = np.append(r, r[0])
        return np.column_stack([c[0] + np.sin(a) * r, np.full(len(a), y), c[1] + np.cos(a) * r])
    ys = np.linspace(0.052, top, 30 if sheer else 12)
    out = [Piece(np.array([ring(y, 0.0012 if sheer else 0.0022) for y in ys]), rib, part="foot_l", wrap=True, lining={"v1": 1})]
    if turn:
        k = [(top, 0.0022), (top + 0.003, 0.005), (top, 0.0075), (top - 0.020, 0.0085), (top - 0.040, 0.008), (top - 0.045, 0.0055)]
        out.append(Piece(np.array([ring(y, o) for y, o in k])[::-1], rib, part="foot_l", wrap=True, hide=False))
    return out + [p.mirrored() for p in out]


def bobby_socks(f):
    return socks(f, 0.150, True, WHITE)


def dress_socks(f):
    return socks(f, 0.24)


def stockings(f):
    """1926: rayon or silk stockings, rolled or gartered just above the knee, under the knee-length dress."""
    return socks(f, 0.60, False, (0.62, 0.5, 0.42), sheer=True)


class Skin:
    """A close-fitting piece: the body's own faces, lifted off it (gloves)."""

    def __init__(self, f, faces, lift, paint):
        ids = sorted({v for q in faces for v in q})
        at = {v: i for i, v in enumerate(ids)}
        self.body = np.array(ids)
        T = np.array([(at[q[0]], at[q[k]], at[q[k + 1]]) for q in faces for k in range(1, len(q) - 1)])
        P = f.P[self.body]
        n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
        N = np.zeros_like(P)
        for k in range(3):
            np.add.at(N, T[:, k], n)
        self.N = unit(N)
        self.P0 = P + self.N * lift
        self.T, self.paint, self.size = T, paint, (0.12, 0.24)
        self.share, self.mirror, self.hide, self.loose, self.part = None, False, True, None, None
        c = P.mean(axis=0)
        ax = np.linalg.svd(P - c)[2]
        q = (P - c) @ ax.T
        q = (q - q.min(axis=0)) / np.ptp(q, axis=0)
        self.uv = q[:, [1, 0]]
        self.ride = "own"

    def mesh(self):
        return self.P0, self.N, self.uv, self.T, None


def gloves(f):
    """Short white cotton gloves."""
    out = []
    for s in "lr":
        H, E = f.J[s + "-hand"], f.J[s + "-elbow"]
        d = unit(H - E)
        fs = [q for _i, q in f.faces if ((f.P[q].mean(axis=0) - H) @ d) > -0.035 and f.bone[q[0]] == B["forearm_" + s]]
        def cotton(p):
            p.cloth("cotton_jersey", WHITE, 0.10, 0.5, 0.92, 0.5)
        out.append(Skin(f, fs, 0.0016, cotton))
    out[1].share = out[0]
    return out


def head_ring(f, y, off, a):
    p = f.slice("head", y)
    c = np.array([0, 0.5 * (p[:, 1].min() + p[:, 1].max())])
    return c, blur(hull_radius(p, c, a[:-1])[None], 2, 1, True)[0] + off


def fedora(f, straw=False):
    """Felt, creased down the middle and pinched at the front, a 2 3/8 inch brim snapped down over the eyes."""
    top = f.height
    y0 = top - 0.098
    a = np.linspace(0, TAU, 57)
    c, R = head_ring(f, y0, 0.0075, a)
    R = np.append(R, R[0])
    ca, sa = np.cos(a), np.sin(a)
    tilt = 0.10

    def place(x, y, z):  # a little forward
        dy, dz = y - y0, z - c[1]
        return np.column_stack([x, y0 + dy * math.cos(tilt) - dz * math.sin(tilt) * 0.55, c[1] + dz * math.cos(tilt) + dy * math.sin(tilt) * 0.55])
    crown = []
    H = 0.122
    for t, k in ((0, 1.0), (0.12, 1.0), (0.3, 0.985), (0.5, 0.955), (0.7, 0.905), (0.84, 0.84), (0.93, 0.75), (0.98, 0.62), (1.0, 0.45), (1.0, 0.24), (1.0, 0.0)):
        r = R * k
        x, z = sa * r, c[1] + ca * r
        fr = np.clip((z - c[1]) / 0.10, -1, 1)
        pinch = 1 - 0.30 * smooth(0.45, 1.0, t) * np.exp(-((fr - 0.62) / 0.35) ** 2)
        x = x * pinch
        yy = y0 + H * t * (1 - 0.10 * smooth(0.2, -1.0, fr) * smooth(0.6, 1, t))
        yy = yy - 0.026 * np.exp(-((x / 0.026) ** 2)) * smooth(0.88, 1.0, t) * smooth(0.0, 0.5, 1.2 - np.abs(fr))
        crown.append(place(x, yy, z))
    cloth = (lambda p: p.straw((0.86, 0.80, 0.66))) if straw else (lambda p: p.felt(GREY))
    out = [Piece(np.array(crown), cloth, wrap=True, part="head", out=lambda q: q - [0, y0 + 0.02, c[1]])]
    brim = []
    for t in (0.0, 0.12, 0.35, 0.6, 0.85, 1.0):
        r = R + 0.060 * t + 0.0005
        snap = 0.020 * np.cos(a) * t ** 1.4                  # down in front, up behind
        curl = 0.010 * np.abs(sa) ** 3 * t ** 2
        brim.append(place(sa * r, y0 + 0.002 - snap + curl, c[1] + ca * r))

    def brim_paint(p):
        cloth(p)
        p.stitch(p.V - p.y - 0.004, p.x)
    out.append(Piece(np.array(brim), brim_paint, wrap=True, part="head", out=(0, 1, 0), lining="all", thick=0.0022, hide=False))
    band = []
    for h, o in ((0.0, 0.0008), (0.002, 0.0022), (0.018, 0.0022), (0.036, 0.0020), (0.038, 0.0004)):
        k = 1 - 0.02 * (h / 0.036)
        r = R * k + o
        band.append(place(sa * r, np.full(len(a), y0 + 0.002 + h), c[1] + ca * r))

    def ribbon_paint(p):
        p.poplin((0.20, 0.19, 0.18), 0.5, 0.02)
        r = 0.5 + 0.5 * np.sin(TAU * p.x / 0.0022)
        p.col *= (0.85 + 0.3 * r)[..., None]
    out.append(Piece(np.array(band), ribbon_paint, wrap=True, part="head", hide=False))
    # The bow, on the left.
    i = 14
    r = R[i] + 0.004
    bow = []
    for z, w, o in ((-0.024, 0.017, 0.001), (-0.016, 0.017, 0.004), (-0.005, 0.0125, 0.003), (0.0, 0.0115, 0.0045), (0.005, 0.0125, 0.003), (0.016, 0.017, 0.004),
                    (0.024, 0.017, 0.001)):
        q = np.linspace(-1, 1, 5)
        bow.append(place(np.full(5, r * f.left / abs(f.left) + o), y0 + 0.021 + q * w, np.full(5, c[1] + z)))
    out.append(Piece(np.array(bow), ribbon_paint, out=(1, 0, 0), part="head", lining="all", thick=0.0012, hide=False))
    return out


def straw_hat(f):
    return fedora(f, True)


def flat_cap(f):
    """A tweed cap, its crown pulled forward onto a short peak."""
    top = f.height
    y0 = top - 0.092
    a = np.linspace(0, TAU, 49)
    c, R = head_ring(f, y0, 0.006, a)
    R = np.append(R, R[0])
    ca, sa = np.cos(a), np.sin(a)
    rows = []
    for y, k, fw in ((0.0, 1.0, 0.0), (0.014, 1.03, 0.004), (0.032, 1.12, 0.016), (0.052, 1.17, 0.022), (0.074, 1.14, 0.020), (0.092, 1.00, 0.014), (0.105, 0.78, 0.006),
                     (0.113, 0.50, 0.0), (0.117, 0.24, 0.0), (0.118, 0.0, 0.0)):
        r = R * k * (1 + 0.012 * np.sin(9 * a) * smooth(0.0, 0.04, y))
        z = c[1] + ca * r + fw * np.clip(ca, 0, 1)
        yy = y0 + y - 0.020 * np.clip(ca, 0, 1) ** 1.5 * smooth(0.01, 0.06, y) - 0.004
        rows.append(np.column_stack([sa * r, yy, z]))
    cl = wool(GREY, tile=0.14, contrast=1.1)

    def paint(p):
        cl(p)
        for k in range(8):
            p.seam(np.where(p.y > 0.05, p.x - p.U * k / 8, 1))
    out = [Piece(np.array(rows), paint, wrap=True, part="head", out=lambda q: q - [0, y0 + 0.02, c[1]])]
    b = np.linspace(-0.95, 0.95, 25)
    r = np.interp(b % TAU, a, R)
    peak = []
    for t in (0.0, 0.3, 0.65, 1.0):
        reach = 0.052 * t * np.clip(np.cos(b * 1.55), 0, 1) ** 0.55
        peak.append(np.column_stack([np.sin(b) * (r + reach * 0.35), y0 - 0.002 - 0.020 * t * np.cos(b * 1.2) - 0.006 * (b / 0.95) ** 2, c[1] + np.cos(b) * r + reach]))

    def under(p):
        cl(p)
        for k in range(3):
            p.stitch(p.V - p.y - 0.005 - 0.012 * k, p.x)
    out.append(Piece(np.array(peak), under, out=(0, 1, 0.2), part="head", lining="all", thick=0.004, hide=False))
    return out


def small_hat(f):
    """A felt beret-shaped hat, wide and shallow, with three silk flowers at the side."""
    top = f.height
    y0 = top - 0.090
    a = np.linspace(0, TAU, 49)
    c, R = head_ring(f, y0, 0.010, a)
    R = np.append(R, R[0])
    ca, sa = np.cos(a), np.sin(a)
    rows = []
    for y, k in ((-0.004, 1.0), (0.010, 1.01), (0.020, 1.03), (0.030, 1.13), (0.042, 1.22), (0.054, 1.23), (0.068, 1.13), (0.082, 0.93), (0.094, 0.66), (0.101, 0.38), (0.104, 0.18), (0.105, 0.0)):
        r = R * k
        rows.append(np.column_stack([sa * r, y0 + y + 0.018 * ca * smooth(0.10, 0.0, y), c[1] + ca * r - 0.006]))
    out = [Piece(np.array(rows), lambda p: p.felt(GREY), wrap=True, part="head", lining={"v0": 2}, out=lambda q: q - [0, y0 + 0.02, c[1]])]

    def silk(p):
        p.poplin((0.95, 0.93, 0.88), 0.5, 0.02)
        p.dark *= (0.55 + 0.45 * smooth(0, 0.5, 1 - p.y / p.V)).astype(np.float32)
    first = None
    for ang, h, size in ((1.00, 0.046, 0.021), (1.36, 0.044, 0.018), (1.18, 0.066, 0.015)):
        r = np.interp(ang, a, R) * (1.22 if h < 0.06 else 1.15)
        cc = np.array([math.sin(ang) * r, y0 + h, c[1] + math.cos(ang) * r])
        n = unit(np.array([math.sin(ang), 0.35, math.cos(ang)]))
        for ring, lift, turn in ((1.0, 0.004, 0.0), (0.68, 0.008, 0.6)):
            q = np.linspace(0, TAU, 31)
            u = unit(np.cross(n, [0, 1, 0]))
            v = np.cross(n, u)
            G = []
            for k, l in ((1.0, 0.004), (0.7, 0.006), (0.35, 0.003), (0.0, 0.0)):
                rr = size * ring * k * (0.82 + 0.18 * np.abs(np.cos(2.5 * q + turn)))
                G.append(cc + n * (lift + l * ring) + np.outer(np.cos(q) * rr, u) + np.outer(np.sin(q) * rr, v))
            g = Piece(np.array(G), silk, out=n, part="head", wrap=True, size=(0.09, 0.02), lining="all", thick=0.0006, hide=False, share=first)
            first = first or g
            out.append(g)
    return out


def sport_shirt(f):
    return shirt(f, long_sleeves=False, open_neck=True, untucked=False)


def plaid_shirt(f):
    return shirt(f, long_sleeves=False, open_neck=True, untucked=False, cloth=plaid)


def work_shirt(f):
    """Chambray, long sleeves, no tie."""
    def chambray(p):
        p.poplin((0.86, 0.88, 0.92), 0.88, 0.10)
    return shirt(f, True, False, False, chambray)


def blouse(f):
    return shirt(f, long_sleeves=False, open_neck=False)


# ---- Before the fifties: the police of 1926 and 1871, the twenties' dress and hat, 1871's skirt --------

NAVY_FIXED = (0.055, 0.065, 0.12)   # painted, not dyed: the bits of a uniform the brass is set on


def brass_paint(p):
    """Stamped brass, domed: brighter at the crown."""
    r = np.clip(1 - p.y / p.V, 0, 1)
    p.col[:] = np.array([0.78, 0.60, 0.28], np.float32) * (0.75 + 0.35 * r)[..., None]
    p.rough[:] = 0.28


def star_badge(points, normals, r, part="bust"):
    """A six-pointed star on a dark ground (Shy Town's police have worn a star since they had a uniform)."""
    def paint(p):
        u = p.x / p.U * TAU
        rr = np.clip((1 - p.y / p.V) * 1.08, 0, 1)   # the rim's two rows are the first few hundredths
        k = np.cos(6 * u)                      # six points
        edge = 0.40 + 0.56 * np.clip(k, 0, 1) ** 1.6
        star = rr < edge
        p.col[:] = NAVY_FIXED
        p.rough[:] = 0.8
        p.col[star] = np.array([0.80, 0.63, 0.30], np.float32) * (0.8 + 0.3 * (1 - rr[star]))[..., None]
        p.rough[star] = 0.3
        p.dark[np.abs(rr - edge) < 0.04] *= 0.6
    out = []
    for c, n in zip(points, normals):
        rings = [(1.0, 0.0), (1.0, 0.5)] + [(t, 0.9) for t in np.linspace(0.97, 0.0, 16)]
        out.append(Piece(disc(c, n, r, 0.0022, rings=rings, sides=36), paint, out=n, part=part, wrap=True, size=(TAU * r, r * 1.8), hide=False))
    return out


def only_brass(pieces):
    return [p for p in pieces if p.paint in (brass_paint,) or getattr(p, "brass", False)]


def leather_belt_on(f, y, off, width=0.055):
    out = belt(f, y, off, width, lambda p: (p.leather((0.06, 0.05, 0.045), 0.3), p.stitch(p.y - 0.004, p.x), p.stitch(p.V - p.y - 0.004, p.x)),
               metal=(0.78, 0.60, 0.28))
    for q in out:
        q.brass = True
    return out


def tunic_cut(f):
    """The patrolman's coat of the twenties: navy serge to mid-thigh, buttoned to the throat under a small turned-down
    collar, five buttons, four flapped pockets (Chicago's photographs of 1922-28 show nearly the same)."""
    return jacket(f, f.crotch - 0.13, 0.022, waist_ease=0.020, hip_ease=0.026, cling=0.10, button_y=f.neck - 0.07, nbuttons=5, spacing=0.105,
                  cut=0.0, lapel=0.0, gorge=0.012, notch=0.0, pad=0.012, sleeve_end=0.97, cloth=wool(GREY, tile=0.18, contrast=0.35),
                  pockets="flap", vent=True, breast=False, collar_fall=0.030, collar_point=0.040, notched=False, button=brass_paint,
                  button_r=0.0095, sleeve_buttons=False, thick=0.0032)


def tunic(f):
    return [p for p in tunic_cut(f) if p.paint is not brass_paint]


def frock_cut(f):
    """1871's: a double-breasted frock coat to the knee, two rows of six buttons, buttoned to a low standing collar."""
    return jacket(f, f.knee - 0.015, 0.026, waist_ease=0.018, hip_ease=0.030, cling=0.06, button_y=f.neck - 0.075, nbuttons=6, spacing=0.078,
                  cut=0.0, lapel=0.0, gorge=0.010, notch=0.0, pad=0.010, sleeve_end=0.98, cloth=wool(GREY, tile=0.20, contrast=0.35),
                  pockets=None, vent=True, breast=False, collar_fall=0.022, collar_point=0.026, notched=False, button=brass_paint, rows=2,
                  row_gap=0.13, button_r=0.0090, flare=0.022, thick=0.0034)


def frock(f):
    return [p for p in frock_cut(f) if p.paint is not brass_paint]


def chest_star(f, ease):
    sh = Shell(f, f.waist, ease=ease)
    y = f.J["l-shoulder"][1] - 0.14
    a = 0.52 * f.left
    pt, n = on(sh, a, sh.s_of(y, a), 0.009)
    return star_badge([pt], [n], 0.030)


def cap_badge(f, y_above, reach):
    """The cap's or helmet's star, on its front."""
    a = np.linspace(0, TAU, 49)
    c, R = head_ring(f, f.height - y_above, reach, a)
    p = np.array([0.0, f.height - y_above, c[1] + R[0] + 0.009])
    return star_badge([p], [np.array([0.0, 0.15, 1.0]) / math.hypot(0.15, 1.0)], 0.022, part="head")


def tunic_brass(f):
    out = only_brass(tunic_cut(f)) + chest_star(f, 0.030) + leather_belt_on(f, f.waist - 0.01, 0.030)
    return out + cap_badge(f, 0.052, 0.012)


def frock_brass(f):
    out = only_brass(frock_cut(f)) + chest_star(f, 0.034) + leather_belt_on(f, f.waist - 0.005, 0.036, 0.050)
    return out + cap_badge(f, 0.040, 0.020)


def service_cap(f):
    """The peaked cap: a stiff band, a crown that spreads into a flat top, a black leather peak."""
    top = f.height
    y0 = top - 0.090
    a = np.linspace(0, TAU, 57)
    c, R = head_ring(f, y0, 0.007, a)
    R = np.append(R, R[0])
    ca, sa = np.cos(a), np.sin(a)
    rows = []
    for y, k in ((0.0, 1.0), (0.012, 1.0), (0.030, 1.0), (0.046, 1.01), (0.056, 1.06), (0.070, 1.15), (0.082, 1.19), (0.090, 1.19), (0.094, 1.12),
                 (0.097, 0.85), (0.098, 0.45), (0.098, 0.0)):
        r = R * k
        lift = 0.012 * ca * smooth(0.05, 0.09, y)      # the top tilts up at the front
        rows.append(np.column_stack([sa * r, y0 + y + lift - 0.006 * ca, c[1] + ca * r]))
    cl = wool(GREY, tile=0.15, contrast=0.3)

    def paint(p):
        cl(p)
        p.seam(p.y - 0.048, 0.0012)                 # the band's top edge
        p.stitch(p.y - 0.004, p.x)
    out = [Piece(np.array(rows), paint, wrap=True, part="head", lining={"v0": 2}, out=lambda q: q - [0, y0 + 0.03, c[1]])]
    b = np.linspace(-1.05, 1.05, 27)
    r = np.interp(b % TAU, a, R)
    peak = []
    for t in (0.0, 0.3, 0.65, 1.0):
        reach = 0.058 * t * np.clip(np.cos(b * 1.42), 0, 1) ** 0.5
        peak.append(np.column_stack([np.sin(b) * (r + reach * 0.3), y0 - 0.002 - 0.028 * t * np.cos(b * 1.1), c[1] + np.cos(b) * r + reach]))
    out.append(Piece(np.array(peak), lambda p: p.leather((0.11, 0.11, 0.12), 0.18, 0.1), out=(0, 1, 0.2), part="head", lining="all", thick=0.0035, hide=False))
    # The chin strap, above the peak.
    st = []
    for h in (0.004, 0.016):
        st.append(np.column_stack([sa[18:40] * 0 + np.sin(b[3:25]) * (r[3:25] + 0.003), np.full(22, y0 + h), c[1] + np.cos(b[3:25]) * (r[3:25] + 0.003)]))
    out.append(Piece(np.array(st), lambda p: p.leather((0.12, 0.12, 0.13), 0.2, 0.1), part="head", out=(0, 0, 1), lining="all", thick=0.0015, hide=False))
    return out


def helmet(f):
    """The tall felt helmet of the 1870s: a high crown, a short brim all round, longer behind."""
    top = f.height
    y0 = top - 0.080
    a = np.linspace(0, TAU, 57)
    c, R = head_ring(f, y0, 0.010, a)
    R = np.append(R, R[0])
    ca, sa = np.cos(a), np.sin(a)
    rows = []
    for y, k in ((0.0, 1.0), (0.025, 1.02), (0.055, 1.02), (0.090, 0.99), (0.125, 0.92), (0.155, 0.80), (0.178, 0.62), (0.192, 0.42), (0.200, 0.20), (0.202, 0.0)):
        r = R * k * (1 + 0.05 * ca * smooth(0.06, 0.18, y))
        rows.append(np.column_stack([sa * r, np.full(len(a), y0 + y), c[1] + ca * r - 0.008 * smooth(0.08, 0.2, y)]))
    cl = lambda p: p.felt(GREY, 0.85)

    def paint(p):
        cl(p)
        for k in range(4):
            p.seam(np.where(p.y > 0.03, p.x - p.U * (k + 0.5) / 4, 1), 0.0007)
    out = [Piece(np.array(rows), paint, wrap=True, part="head", lining={"v0": 2}, out=lambda q: q - [0, y0 + 0.05, c[1]])]
    brim = []
    for t in (0.0, 0.4, 1.0):
        w = 0.020 + 0.018 * np.clip(-ca, 0, 1) + 0.010 * np.clip(ca, 0, 1)
        r = R + w * t + 0.001
        brim.append(np.column_stack([sa * r, y0 + 0.002 - 0.010 * t * (0.5 + 0.5 * np.abs(ca)), c[1] + ca * r]))
    out.append(Piece(np.array(brim), lambda p: (cl(p), p.stitch(p.V - p.y - 0.003, p.x)), wrap=True, part="head", out=(0, 1, 0), lining="all", thick=0.003, hide=False))
    return out


def twenties_dress(f):
    """A day dress of 1926: straight from the shoulders to a low waist at the hips, a sash there, a pleated skirt
    to just below the knee, sleeves to the forearm and a shallow vee."""
    cl = lambda p: p.poplin(GREY, 0.82, 0.04)
    low = f.crotch + 0.075

    def folds(a, y, G):
        return 0.0025 * np.sin(7 * a + 0.4) * smooth(f.waist + 0.10, low, y) + 0.0012 * np.sin(13 * a)
    sh = Shell(f, low - 0.035, ease=0.020, waist_ease=0.030, hip_ease=0.016, cling=0.05, front=-0.04, neck_out=0.006, v=0.065, folds=folds,
               shoulder=0.012)

    def bodice(p):
        cl(p)
        for x in (0.0, 0.5 * p.U, p.U):
            p.seam(p.x - x)
        p.hem(0.012)
    out = [tube(sh, 0, 1, 36, 72, bodice, lining={"v1": 2, "v0": 1})]
    e = 0.72
    sl = Sleeve(f, lambda q: 0.014 + 0.008 * smooth(0.3, 0.9, q), end=e, folds=0.0035, seed=0.9, crown=0.005)

    def slv(p):
        cl(p)
        sleeve_seams(p)
        p.hem(0.02)
    out += sleeves(sl, e, 34, 26, slv, lining=4)

    def pleats(p):
        cl(p)
        p.seam(p.x, 0.0012, 0.0016)
        p.hem(0.03)
        p.creases(np.sin(TAU * p.x / p.U * 2), 0.0012)
    out += skirt(f, low, f.knee - 0.075, 0.215, 16, pleats, gores=16, per=6, amp=0.010, seed=2.3, shape=0.9, ease=0.016)
    # The sash round the hips, over the bodice's own hem.
    def sash(p):
        p.poplin(GREY, 0.6, 0.02)
        p.creases(np.sin(TAU * p.y / 0.012), 0.0006)
    a = np.linspace(0, TAU, 73)
    ys = low - 0.030
    S = np.array([sh.s_of(ys, q) for q in a])
    rows = [sh.at(a, S, 0.0) + [0, h, 0] for h in (-0.026, -0.022, 0.0, 0.022, 0.026)]
    lift = np.array([0.0015, 0.0045, 0.0055, 0.0045, 0.0015])
    G = []
    for r, l in zip(rows, lift):
        d = unit((r - [0, 0, sh.zc]) * [1, 0, 1])
        G.append(r + d * l)
    out.append(Piece(np.array(G), sash, wrap=True, part="torso", lining={"v0": 1, "v1": 1}, thick=0.0025, hide=False))
    return out


def cloche(f):
    """The cloche: felt pulled down to the eyebrows, a bell crown, a narrow brim turned down, a ribbon band."""
    top = f.height
    y0 = top - 0.100
    a = np.linspace(0, TAU, 49)
    c, R = head_ring(f, top - 0.085, 0.012, a)
    R = np.append(R, R[0])
    ca, sa = np.cos(a), np.sin(a)
    rows = []
    for y, k in ((-0.012, 1.10), (-0.004, 1.08), (0.006, 1.03), (0.020, 1.01), (0.045, 1.0), (0.070, 1.0), (0.095, 0.96), (0.115, 0.86), (0.130, 0.70),
                 (0.140, 0.48), (0.146, 0.24), (0.148, 0.0)):
        r = R * k
        drop = 0.016 * np.clip(-ca, 0, 1) * smooth(0.03, -0.012, y)   # deeper at the back of the neck
        rows.append(np.column_stack([sa * r, y0 + y - drop + 0.010 * ca * smooth(0.02, -0.01, y), c[1] + ca * r - 0.004]))
    out = [Piece(np.array(rows), lambda p: p.felt(GREY, 0.9), wrap=True, part="head", lining={"v0": 3}, out=lambda q: q - [0, y0 + 0.06, c[1]])]
    band = []
    for h, o in ((0.012, 0.0006), (0.014, 0.0022), (0.034, 0.0022), (0.036, 0.0006)):
        band.append(np.column_stack([sa * (R * 1.01 + o), np.full(len(a), y0 + h), c[1] + ca * (R * 1.01 + o) - 0.004]))

    def ribbon_paint(p):
        p.poplin((0.30, 0.28, 0.27), 0.45, 0.02)
        p.col *= (0.85 + 0.3 * (0.5 + 0.5 * np.sin(TAU * p.x / 0.0022)))[..., None]
    out.append(Piece(np.array(band), ribbon_paint, wrap=True, part="head", hide=False))
    return out


def long_skirt(f):
    """1871's: a full wool skirt to the instep, gathered to the back over the first bustle."""
    cl = wool(GREY, tile=0.24, contrast=0.35)
    return skirt(f, f.waist + 0.004, f.ankle - 0.025, 0.40, 12, gore(cl, 0.06), amp=0.024, nr=34, seed=0.7, shape=0.95, band=(0.034, cl, False),
                 back=0.10)


def bodice(f):
    """A fitted long-sleeved bodice buttoned to a small collar at the throat."""
    return shirt(f, long_sleeves=True, open_neck=False, cloth=wool(GREY, tile=0.20, contrast=0.25), name="bodice")


# In dressing order: what is put on first. Atlas: which texture it is painted on (the years before the fifties have their own).
MEN = [("socks", dress_socks, "small"), ("oxfords", oxfords, "small"), ("shirt", shirt, "top"), ("sport_shirt", sport_shirt, "top"), ("plaid_shirt", plaid_shirt, "top"),
       ("tie", tie, "small"), ("trousers", trousers, "bottom"), ("jeans", jeans, "bottom"), ("overalls", overalls, "bottom"),
       ("jacket", suit_jacket, "top"), ("overcoat", overcoat, "bottom"), ("fedora", fedora, "small"),
       ("straw_hat", straw_hat, "small"), ("cap", flat_cap, "small"),
       ("tunic", tunic, "past"), ("frock", frock, "past"), ("tunic_brass", tunic_brass, "past"), ("frock_brass", frock_brass, "past"),
       ("service_cap", service_cap, "past"), ("helmet", helmet, "past")]
WOMEN = [("stockings", stockings, "past"), ("bobby_socks", bobby_socks, "small"), ("flats", flats, "small"), ("saddle_shoes", saddle_shoes, "small"),
         ("blouse", blouse, "top"), ("full_skirt", full_skirt, "bottom"), ("straight_skirt", straight_skirt, "bottom"),
         ("dress", dress, "bottom"), ("dress_dots", dress_dots, "bottom"), ("dress_gingham", dress_gingham, "bottom"), ("cardigan", cardigan, "top"),
         ("overcoat", overcoat, "top"), ("gloves", gloves, "small"), ("hat", small_hat, "small"),
         ("bodice", bodice, "past"), ("long_skirt", long_skirt, "past"), ("twenties_dress", twenties_dress, "past"), ("cloche", cloche, "past")]
