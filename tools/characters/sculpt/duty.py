"""What the city's services wear (service.py), cut and draped by kit.py: a uniform shirt tucked into the trousers, a winter
duty jacket, a firefighter's turnout coat and trousers, a blazer. Painted pale and undyed like everything in the kit.
Pockets, flaps, straps and patches are laid on when somebody is dressed (gear.py); their stitching is painted here, so both
read the same outlines (PARTS, in the pattern's millimetres).
"""
import numpy as np

from groom import smooth
from person import WOMAN

TAU = 2 * np.pi
UP = 45 if WOMAN else 0                                                          # her waist sits this much higher


def box(x, y, cx, cy, w, h, r=0.0):
    """Signed distance (- inside) to a rounded rectangle, w and h half sizes."""
    a, b = np.abs(x - cx) - w + r, np.abs(y - cy) - h + r; return np.hypot(np.maximum(a, 0), np.maximum(b, 0)) + np.minimum(np.maximum(a, b), 0) - r


# chest pocket: (centre x, centre y, half width, half height), its flap (height, how far the middle and corners hang lower)
POCKET = (70, 1300, 45, 56) if WOMAN else (80, 1313, 53, 63)


def pocket(x, y):
    cx, cy, w, h = POCKET; return box(np.abs(x), y + 0.16 * np.maximum(np.abs(np.abs(x) - cx) - w * 0.55, 0) * -1.0, cx, cy, w, h, 6)


def flap(x, y):
    """A scalloped flap: a point in the middle, the corners rounded up."""
    cx, cy, w, h = POCKET; u = (np.abs(x) - cx) / (w + 1.5); top = cy + h + 5; low = top - 46 - 9 * np.cos(np.clip(u, -1, 1) * np.pi) * 0.9
    return np.maximum.reduce([np.abs(np.abs(x) - cx) - w - 1.5, y - top, low - y])


def pleat(x):
    return np.abs(np.abs(x) - POCKET[0]) - 13


def join(Q):
    """Adds the patterns and the cloth to kit.py (Q: its names)."""
    upper, hold, H, groove, stitch, on_sleeve, arm, base, noise = (Q[k] for k in ("upper", "hold", "H", "groove", "stitch", "on_sleeve", "arm", "base", "noise")); K = Q["K"]

    def serge(k, X, info, uvmm, L, g, pockets=True):
        """Uniform cloth: a fine close twill, pressed, seams sunk, every edge stitched twice."""
        P, Q_, u, v, fuzz, big = base(k, X, uvmm); t = np.sin((u + v) * TAU / 1.1); slv = on_sleeve(P); l, f, o = arm(P); x, y = P[:, 0], P[:, 1]; front = (P[:, 2] > 0) & ~slv
        c = 0.56 * (0.975 + 0.035 * big) * (0.975 + 0.025 * t + 0.04 * (fuzz - 0.5)); h = 0.035 * t + 0.03 * fuzz
        out = 1e3 * ~front; pk, fl = (pocket(x, y) + out, flap(x, y) + out) if pockets else (1e3 + 0 * x, 1e3 + 0 * x); d = Q["placket"](P, 0); cuff = slv & (l > g["cuff"] - 62); edge = l - (g["cuff"] - 62) + 1e3 * ~slv; under = fl < 0
        yoke = np.abs(y - (1432 if WOMAN else 1448) + 0.03 * np.abs(x)) + 1e3 * ((P[:, 2] > -25) | slv)
        pucker = noise(np.column_stack([L.sa * 0.15, L.s * 0.04, L.sa * 0]), 1.0, 2, 14) - 0.5; h += 0.35 * pucker * groove(L.s, 9) - 0.6 * groove(L.s, 0.9) + 0.3 * groove(L.s - 3, 2) - 0.5 * groove(yoke, 0.8)
        h += 0.8 * (1 - smooth(d, -0.6, 0.6)) + 0.8 * cuff * smooth(edge, 0, 1.2) - 0.6 * groove(pleat(x) + 1e3 * ((pk > -2) | under), 0.9) * pockets
        s = lambda a, b, at: stitch(a, b, at, 2.2, 0.8, 0.35)                                                                                   # noqa: E731
        st = np.maximum.reduce([s(-d, y, 3.2), s(-pk, x + y, 1.8) * ~under, s(-pk, x + y, 6.5) * ~under, s(-fl, x + y, 1.8), s(-fl, x + y, 6.5), s(edge, np.arctan2(f, o) * 40, 4), s(L.s, L.sa, 2.5), s(L.s, L.sa, 6), s(yoke, x, 3), s(L.r, L.ra, 7) * ~cuff])
        return c * (1 - 0.13 * st) * (1 - 0.22 * groove(pk - 0.8, 1.3) * ~under - 0.25 * groove(fl - 0.8, 1.5)), h + 0.10 * st, 0.86 - 0.05 * fuzz

    def shellcloth(k, X, info, uvmm, L, g):
        """A winter duty jacket: tight matte nylon weave over thin padding, a yoke, welted hand pockets, elastic at the hem and cuffs."""
        P, Q_, u, v, fuzz, big = base(k, X, uvmm); weave = np.sin(u * TAU / 1.3) * np.sin(v * TAU / 1.3); slv = on_sleeve(P); l, f, o = arm(P); x, y = P[:, 0], P[:, 1]; front = (P[:, 2] > 0) & ~slv; hem = g["hem"]
        yoke = np.abs(y - np.where(P[:, 2] > 0, 1392, 1400) - (UP * -0.3)) + 1e3 * slv; band = ~slv & (y < hem + 58); cuff = slv & (l > g["cuff"] - 50); py = hem + 118; px = (np.abs(x) - 118) * 0.93 + (y - py) * 0.36
        welt = np.maximum(np.abs(px) - 10, np.abs(y - py) - 62) + 1e3 * ~front; gather = np.cos(L.ra * TAU / 9 + 2.0 * noise(np.column_stack([L.ra * 0.05, L.ra * 0, L.ra * 0]), 1, 2, 5)); side = np.where(slv, 1.0, smooth(np.abs(x), 70, 120))
        c = 0.56 * (0.97 + 0.04 * big) * (0.98 + 0.03 * weave + 0.03 * (fuzz - 0.5)); pucker = noise(np.column_stack([L.sa * 0.10, L.s * 0.03, L.sa * 0]), 1.0, 2, 14) - 0.5; h = 0.03 * weave + 0.8 * pucker * groove(L.s, 14)
        h += 0.9 * gather * side * (band | cuff) * (0.5 + 0.5 * np.cos(np.where(slv, l - g["cuff"] + 25, y - hem - 29) * TAU / 19)) - 0.9 * groove(L.s, 1.0) - 0.9 * groove(yoke, 1.0) + 1.2 * (1 - smooth(welt, -0.9, 0.9)) - 0.8 * groove(y - hem - 58 + 1e3 * slv, 1.0) - 0.8 * groove(l - g["cuff"] + 50 + 1e3 * ~slv, 1.0)
        s = lambda a, b, at: stitch(a, b, at, 2.8, 0.9, 0.4)                                                                                    # noqa: E731
        st = np.maximum.reduce([s(L.s, L.sa, 3), s(L.s, L.sa, 8), s(yoke, x, 3), s(yoke, x, 8), s(-welt, y, 2.5), s(np.abs(y - hem - 58) + 1e3 * slv, L.ra, 3)])
        return c * (1 - 0.12 * st) * (1 - 0.35 * groove(welt - 0.9, 1.4)), h + 0.10 * st, 0.80 - 0.04 * fuzz

    def standup(V, F, X, BV, BN, high, gap=4.0, lean=0.10):
        """A collar that stands round the neck, closed in front."""
        R = Q["round_neck"](V, F, X)[:-1]; n = len(R); mid = R.mean(0); out = Q["unit"]((R - mid) * [1, 0, 1]); up = np.array([0, 1.0, 0]); t = np.arange(n) / n; front = np.exp(-(np.minimum(t, 1 - t) / 0.16) ** 2); tall = (high * (1 - 0.14 * front))[:, None]; w = gap
        lip = R - up * 5 + out * 5; vn = Q["normals"](V, F); d, j = Q["cKDTree"](V).query(lip, k=6); g_ = np.exp(-(d / 8.0) ** 2) + 1e-9; g_ /= g_.sum(1, keepdims=True); vn = (vn[j] * g_[..., None]).sum(1); vn /= np.linalg.norm(vn, axis=1, keepdims=True); lip = lip + vn * (1.2 - ((lip - (V[j] * g_[..., None]).sum(1)) * vn).sum(1))[:, None]
        prof = [lip, R + up * 1.5 + out * 2.0] + [R + up * tall * q + out * (lean * tall * q + 2.2 * np.sin(np.pi * q)) for q in (0.15, 0.4, 0.65, 0.88)] + [R + up * (tall + 1.2) + out * (lean * tall - w * 0.5)] + [R + up * tall * q + out * (lean * tall * q - w) for q in (0.9, 0.6, 0.3)] + [R - up * 5 - out * w]
        P = np.stack(prof, 1); m = P.shape[1]; P = np.vstack([P, P[:1]]).reshape(-1, 3); S, SN = BV, BN; tree = Q["cKDTree"](S); i = np.arange((n + 1) * m).reshape(n + 1, m)
        f = np.stack([i[:-1], i[1:], np.roll(i[1:], -1, 1), np.roll(i[:-1], -1, 1)], -1).reshape(-1, 4); T = np.vstack([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])
        for _ in range(3): d, j = tree.query(P); off = ((P - S[j]) * SN[j]).sum(1); P = P + SN[j] * ((2.0 - off).clip(0, 10) * (d < 20))[:, None]
        c = P.reshape(n + 1, m, 3).mean(1).repeat(m, 0); fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); return P, T if (fn * (P[T].mean(1) - c[T[:, 0]])).sum() > 0 else T[:, ::-1]

    def broadcloth(k, X, info, uvmm, L, g):
        """A dress shirt: the same shirt with a plain front."""
        return serge(k, X, info, uvmm, L, g, False)

    def nomex(k, X, info, uvmm, L, g):
        """Firefighters' outer cloth: a stiff plain weave with a stronger thread every few millimetres, seams doubled and sewn three times."""
        P, Q_, u, v, fuzz, big = base(k, X, uvmm); weave = np.sin(u * TAU / 1.5) * np.sin(v * TAU / 1.5); rip = np.maximum(groove(np.abs((u % 7.0) - 3.5), 0.45), groove(np.abs((v % 7.0) - 3.5), 0.45)); slv = on_sleeve(P); l, f, o = arm(P); y = P[:, 1]
        yoke = np.abs(y - 1402) + 1e3 * slv; cuff = np.abs(l - g["cuff"] + 34) + 1e3 * ~slv; c = 0.56 * (0.95 + 0.07 * big) * (0.975 + 0.03 * weave + 0.05 * (fuzz - 0.5)) * (1 - 0.05 * rip); pucker = noise(np.column_stack([L.sa * 0.10, L.s * 0.03, L.sa * 0]), 1.0, 2, 14) - 0.5
        h = 0.06 * weave + 0.10 * rip + 0.7 * pucker * groove(L.s, 14) - 1.0 * groove(L.s, 1.1) + 0.5 * groove(L.s - 5, 4) - 0.9 * groove(yoke, 1.0) + 0.9 * (1 - smooth(cuff - 34, -1, 1)) * slv; s = lambda a, b, at: stitch(a, b, at, 3.2, 1.0, 0.5)                                                    # noqa: E731
        st = np.maximum.reduce([s(L.s, L.sa, 3), s(L.s, L.sa, 8), s(L.s, L.sa, 13), s(yoke, P[:, 0], 3), s(yoke, P[:, 0], 8), s(L.r, L.ra, 6), s(L.r, L.ra, 22)]); return c * (1 - 0.16 * st) * (1 - 0.10 * groove(L.r, 5)), h + 0.12 * st, 0.90 - 0.04 * fuzz

    def suiting(k, X, info, uvmm, L, g):
        """A wool jacket: a fine dry twill with a little fleck, a chest dart, a vent behind."""
        P, Q_, u, v, fuzz, big = base(k, X, uvmm); t = np.sin((u + v) * TAU / 1.2); fleck = noise(np.column_stack([u, v, u * 0]), 1.4, 2, 22); slv = on_sleeve(P); x, y = np.abs(P[:, 0]), P[:, 1]; dart = np.abs(x - 112 + 0.03 * (y - 1100)) + 1e3 * ((P[:, 2] < 0) | slv | (y > 1265) | (y < 960)); vent = np.minimum(np.abs(x - 118), 1e3) + 1e3 * ((P[:, 2] > 0) | (y > 1000) | slv)
        l, f, o = arm(P); c = 0.56 * (0.985 + 0.02 * big) * (0.96 + 0.03 * t + 0.10 * (fleck - 0.5)); h = 0.05 * t + 0.10 * fuzz - 0.8 * groove(L.s, 1.0) * (L.r > 6) + 0.3 * groove(L.s - 4, 3) - 0.7 * groove(dart, 0.9) - 1.0 * groove(vent, 1.1)
        return c * (1 - 0.18 * groove(L.s, 1.4) - 0.30 * groove(vent, 1.5) - 0.12 * groove(dart, 1.2)), h, 0.92 - 0.03 * fuzz

    def bunker(b):
        """A firefighter's trousers: wide, stiff, straight to the boot."""
        ease = lambda P: 12.0 + 8 * smooth(960 - P[..., 1], 0, 150) + 7 * smooth(620 - P[..., 1], 0, 200) + 6 * smooth(260 - P[..., 1], 0, 130)                 # noqa: E731
        V, F = Q["shell"](b, (-320, 20, -245), (320, 1120, 220), 8.0, 11, ease, slit=838); V, F = Q["clip"](V, F, 1020 + 8 * smooth(-V[:, 2], -40, 80) - V[:, 1]); return Q["tidy"](*Q["clip"](V, F, V[:, 1] - 64 - 0.10 * (V[:, 2] + 20)))

    Q.update(serge=serge, broadcloth=broadcloth, shellcloth=shellcloth, standup=standup, nomex=nomex, suiting=suiting)
    tucked = lambda hem, grip: (lambda P: np.maximum(hold(hem, 562 if not WOMAN else 560, 1, 1505)(P), 0.95 * (1 - smooth(P[:, 1], hem + 14, hem + 34)) * (np.abs(P[:, 0]) < 260)))                  # noqa: E731
    S = dict(extra=0.024, bend=2.4, mass=0.26, frames=64, tension=20, cloth="serge", band=0, thick=1.2, trim="collar")
    J = dict(extra=0.030, bend=7.0, mass=0.45, frames=64, tension=20, cloth="shellcloth", band=0, thick=3.2, trim="stand", high=52)
    BL = dict(extra=0.014, bend=8.0, mass=0.45, frames=60, tension=22, cloth="suiting", band=0, thick=2.8, trim=None, over="uniform"); TC = dict(extra=0.022, bend=12.0, mass=0.7, frames=60, tension=24, cloth="nomex", band=0, thick=4.0, trim="stand", high=74)
    if WOMAN: Q["KIT"].update(uniform=dict(S, make=upper((8, 16, 7), (7, 17, 9), 1018, 560, H, 0), hold=tucked(1018, 1)), jacket=dict(J, make=upper((13, 24, 9), (15, 30, 12), 1030, 560, H, 0), hold=tucked(1030, 1)), blazer=dict(BL, make=upper((9, 17, None), (10, 17, None), 872, 552, (1478, 1556, -4), 0, open_=40), hold=hold(872, 552, 1, 1500)))
    else: Q["KIT"].update(uniform=dict(S, make=upper((9, 18, 8), (9, 21, 9), 972, 562, H, 0), hold=tucked(972, 1)), jacket=dict(J, make=upper((14, 26, 9), (15, 32, 12), 990, 562, H, 0), hold=tucked(990, 1)), blazer=dict(BL, make=upper((12, 20, None), (12, 21, None), 842, 556, (1478, 1556, -4), 0, open_=38), hold=hold(842, 556, 1, 1500)), turnout=dict(TC, make=upper((20, 34, 24), (22, 38, None), 800, 566, H, 0, hangs=(1060, 0.045)), hold=hold(800, 566, 1, 1505)),
                              bunker=dict(make=bunker, extra=0.016, bend=14.0, mass=0.5, frames=50, tension=28, hold=lambda P: smooth(P[:, 1], 965, 995), cloth="nomex", band=0, thick=3.0, trim=None))
    Q["KIT"]["dress"] = dict(Q["KIT"]["uniform"], cloth="broadcloth")
