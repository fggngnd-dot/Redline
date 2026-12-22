"""Teo's head, sculpted from nothing: skull and face mass, then every feature.

    python head.py out.npz [grid mm]

Sizes come from the men in the US Army's ANSUR II survey who are Teo's age,
height and weight (37 of them, averages): head 201 long, 153 wide, 576
round, cheekbones 140, chin to nose root 123, pupils 63 apart, ear 63 x 35,
neck 383 round. y = 0 is the pupil line, z = 0 the ear hole.
"""
import sys
import time

import numpy as np

from field import CARVE, Sculpt, Skin, as_distance, evaluate, grid, relax, spline, surface

EYE = np.array([31.7, 0.0, 76.0])     # eyeball centre
EYE_R = 12.1

# Horizontal slices: y, front, back, half width, where it is widest (z), how
# square the front and back are (2 = an ellipse).
SLICES = np.array([
    [130,  99.0, -98, 75.5, -14, 2.35, 2.1],
    [ 62,  99.0, -98, 75.5, -14, 2.35, 2.1],
    [ 40, 101.0, -98, 75.5, -12, 2.38, 2.1],
    [ 22, 101.0, -97, 74.0,  -8, 2.40, 2.1],
    [  5,  96.5, -93, 71.0,   0, 2.40, 2.1],
    [-15,  96.0, -84, 67.5,   8, 2.25, 2.1],
    [-35,  97.0, -70, 62.0,  10, 2.05, 2.1],
    [-55,  97.0, -58, 56.0,  12, 1.95, 2.1],
    [-75,  95.0, -50, 50.0,  14, 1.85, 2.1],
    [-95,  94.0, -45, 44.0,  16, 1.80, 2.1],
    [-115, 90.0, -40, 38.0,  18, 1.80, 2.1],
    [-200, 86.0, -40, 34.0,  18, 1.80, 2.1],
], float)
CROWN_Y, CROWN_H = 28.0, 88.0          # the dome starts to close here; vertex at 116


def base(X, Y, Z):
    """The skull and face mass as one smooth solid."""
    order = np.argsort(SLICES[:, 0])
    from scipy.interpolate import PchipInterpolator
    y = np.clip(Y, SLICES[:, 0].min(), SLICES[:, 0].max())
    front, back, half, mid, pf, pb = (PchipInterpolator(SLICES[order, 0], SLICES[order, c])(y).astype(np.float32)[None, :, None] for c in range(1, 7))
    x = np.abs(X)[:, None, None] / half
    z = Z[None, None, :] - mid
    ahead = z > 0
    z = np.where(ahead, z / (front - mid), -z / (mid - back))
    p = np.where(ahead, pf, pb)
    up = (np.maximum(Y - CROWN_Y, 0) / CROWN_H)[None, :, None]
    g = (x ** p + z ** p) ** (1 / p)
    return ((g ** 2.25 + up ** 2.25) ** (1 / 2.25) - 1.0).astype(np.float32)


def lid(az, el, r):
    """A point r mm from the eyeball's centre: degrees outward and up from straight ahead."""
    a, e = np.radians(az), np.radians(el)
    return EYE + r * np.array([np.sin(a) * np.cos(e), np.sin(e), np.cos(a) * np.cos(e)])


# The lid edges, nose side to temple side (degrees on the eyeball).
UPPER = [(-66, -8), (-54, 1), (-32, 11), (-8, 14.8), (15, 14.8), (42, 9.5), (69, 1)]
LOWER = [(-66, -8), (-52, -13), (-28, -18.5), (0, -22), (26, -20.5), (50, -12), (69, 1)]


def build():
    s = Sculpt()
    b, t = s.ball, s.tube
    # ---- jaw: trim the mass to the jaw line, then the bone itself
    s.plane((0, -113, 90), (0.14, -1.0, -0.40), k=14)
    t([(61, -20, 6, 7), (57.5, -52, 9, 8), (51, -76, 19, 8), (39, -92, 48, 8.5), (22, -103, 76, 9), (0, -104.5, 86, 10)], k=14)
    b((51, -56, 27), (6.5, 25, 15), k=18, turn=(18, 0, 0))                # masseter
    b((0, -99, 88), (18, 12, 12.5), k=14)                                 # chin
    b((10, -103, 86), (8, 7, 8), k=10)
    # ---- brow and orbits
    b((32, -1, 93), (20, 13.5, 16), k=17, mode=CARVE, turn=(0, 20, 0))    # eye socket
    b((17.5, -2, 97), (6.5, 9, 9), k=9, mode=CARVE)                       # deep beside the nose root
    t([(6, 14.5, 95, 6.0), (18, 17.5, 93.5, 6.5), (32, 18.5, 87, 6.6), (45, 13, 75, 6.0), (52, 3, 64, 5)], k=13)
    b((0, 15, 94), (13, 9, 8), k=13)                                      # glabella
    b((74.5, 20, 45), (8, 32, 32), k=34, mode=CARVE)                        # temple hollow
    # ---- cheeks
    t([(62.0, -13, 12, 4), (59.5, -15, 40, 5.0), (53, -17, 62, 8), (42, -22, 74, 10.5)], k=22)    # zygomatic arch and body
    b((32, -28, 80), (15, 13, 11), k=16)                                  # cheek pad under the eye
    b((21, -58, 80), (15, 19, 15), k=16)                                  # muzzle: teeth behind the lips
    b((0, -58, 86.5), (20, 17, 15), k=14)
    b((28, -64, 70), (12, 14, 12), k=20)
    b((44, -42, 50), (15, 25, 22), k=30)                                  # cheek
    # ---- nose
    t([(0, 9, 92.0, 7.0), (0, -3, 96.8, 6.4), (0, -12, 102.4, 6.6), (0, -22, 107.2, 7.0), (0, -29, 110.8, 7.4)], k=11)
    t([(4, 4, 90, 6), (8, -12, 92.5, 7.5), (11, -25, 96, 8.5)], k=13)     # its side walls
    b((2.9, -30.5, 113.2), (6.0, 5.8, 6.4), k=10)                         # the two domes of the tip
    t([(8.5, -28.5, 108, 4.6), (12.4, -31.5, 103.5, 4.8), (14.4, -35.0, 98.8, 4.6), (13.6, -38.2, 95.0, 3.6)], k=9)      # wings
    t([(6.5, -35.6, 110, 2.6), (11.4, -38.4, 105, 2.4), (14.4, -40.2, 99.5, 2.3), (13.4, -41.0, 95.5, 2.2)], k=5)        # their lower rim
    t([(0, -34.6, 112.0, 4.6), (0, -38.2, 107.5, 4.2), (0, -41.0, 102.0, 4.6), (0, -43.0, 97.0, 5.4)], k=7)              # columella
    t([(8.3, -41.8, 104.6, 2.4), (8.8, -41.6, 100.6, 2.9)], k=2.4, mode=CARVE)
    t([(8.4, -40.0, 103.0, 2.9), (8.2, -34, 101.0, 3.0), (6.4, -26, 97, 2.6)], k=2.4, mode=CARVE)  # nostril
    # ---- eyes: lids are a shell over the eyeball
    b(EYE + [0, 0.8, -1.6], (16.4, 14.2, 15.0), k=8)
    t([(22, 12.8, 90.5, 3.2), (35, 13.4, 88.6, 4.2), (45, 8.8, 81, 3.8), (51, 1.5, 72, 2.4)], k=8)                      # fold above the lid
    return s


def eyes_and_mouth(s):
    """The openings: cut last, so their edges stay crisp."""
    t, b = s.tube, s.ball
    # lips: body of the upper and lower, then the line between them
    up = [(0, -61.0, 100.7, 3.5), (6, -60.4, 100.5, 3.7), (13, -61.2, 97.7, 3.1), (20, -62.9, 92.2, 2.0), (26.5, -64.5, 86.0, 1.3)]
    lo = [(0, -69.2, 99.3, 4.5), (7, -69.2, 98.6, 4.6), (14.5, -68.1, 95.3, 3.7), (20, -66.6, 90.6, 2.3), (26.5, -65.2, 85.8, 1.3)]
    b((0, -81, 104), (15, 4.0, 5), k=8, mode=CARVE)                       # dip under the lower lip
    t(up, k=3.4)
    t(lo, k=3.4)
    # eyelids: open the shell between the two edges
    U, L = spline(UPPER, 10), spline(LOWER, 10)
    n = 80
    ui, li = (np.array([np.interp(np.linspace(0, 1, n), np.linspace(0, 1, len(C)), C[:, c]) for c in (0, 1)]).T for C in (U, L))
    return ui, li


def warp(V):
    """What makes him one man and not a mirror: small bends, all under 2 mm."""
    x, y, z = V.T.copy()
    face = 1 / (1 + np.exp(-(z - 55) / 9))
    low = np.exp(-((y + 36) / 26) ** 2)
    out = V.copy()
    out[:, 0] += face * (1.5 * low * np.exp(-(x / 22) ** 2) + 0.9 * np.exp(-((y + 100) / 22) ** 2))         # nose and chin off line
    out[:, 1] += face * (1.3 * np.exp(-((y - 16) / 11) ** 2) * np.tanh(x / 14)                               # one brow higher
                         - 0.8 * np.exp(-((y + 65) / 9) ** 2) * np.tanh(x / 12)                              # mouth tilts
                         + 0.5 * np.exp(-(y / 9) ** 2) * np.tanh(x / 14))
    out[:, 0] += 0.8 * np.exp(-((y + 70) / 30) ** 2) * np.exp(-((x - 58) / 18) ** 2)                         # left jaw a touch wider
    return out


def ear(s):
    """The ear, lying in its own plane, tipped back and out from the head."""
    O = np.array([70.5, 2.0, -9.0])
    back, up, out = np.array([0.36, -0.06, -0.93]), np.array([0.10, 0.985, -0.14]), None
    back /= np.linalg.norm(back)
    up = up - back * (up @ back); up /= np.linalg.norm(up)
    out = np.cross(up, back) * -1.0
    if out[0] < 0: out = -out
    P = lambda a, u, o, r: (*(O + back * a + up * u + out * o), r)     # noqa: E731  (backwards, up, outwards)
    T = np.column_stack([out, up, back])                                  # thin, tall, deep
    s.ball(O + back * 10 + up * 4 + out * 0.6, (4.0, 28.5, 18), k=5, turn=T)                                    # the plate it is made from
    s.tube([P(2, 3, 4, 2.4), P(-1, 14, 4.5, 2.8), P(3, 26, 4.5, 3.0), P(12, 32.5, 4.8, 3.2), P(21, 29, 5, 3.2), P(26, 18, 5, 3.0),
            P(26, 5, 4.5, 2.7), P(22, -8, 4, 2.5), P(16, -18, 3, 2.8)], k=2.6)                                        # helix
    s.ball(O + back * 8 + up * -24 + out * 2.0, (3.8, 9, 7.6), k=6, turn=T)                                 # lobe
    s.tube([P(10, 22, 3.5, 2.0), P(16, 12, 5.0, 2.8), P(17.5, 0, 5.5, 3.0), P(13.5, -11, 4.8, 2.8), P(9, -15, 4.5, 2.8)], k=3)  # antihelix
    s.tube([P(4, 13, 2.6, 1.6), P(11, 13, 3.6, 2.0), P(16, 10, 4.6, 2.4)], k=3)
    s.ball(O + back * -1.5 + up * -6 + out * 5.0, (3.0, 6.4, 4.2), k=3, turn=(0, 25, 0))                              # tragus
    s.ball(O + back * 7.5 + up * -1 + out * 6.6, (6.4, 10.0, 7.2), k=3.5, mode=CARVE, turn=T)               # the bowl
    s.ball(O + back * 11.5 + up * 22 + out * 6.6, (2.6, 4.6, 5.8), k=3, mode=CARVE, turn=T)
    s.tube([P(20, 24, 7.4, 1.3), P(21.8, 13, 8.0, 1.7), P(21.4, 0, 7.6, 1.5), P(18, -10, 6.8, 1.0)], k=2.4, mode=CARVE)  # groove inside the rim


def neck(s):
    b, t = s.ball, s.tube
    t([(0, -40, -20, 44), (0, -80, -16, 46), (0, -120, -12, 50), (0, -160, -14, 54), (0, -205, -20, 60)], k=20)
    t([(62, -24, -24, 6), (53, -60, -10, 9), (40, -105, 12, 10), (24, -150, 32, 9), (11, -182, 40, 7)], k=12)  # sternomastoid
    t([(0, -108, 44, 12), (0, -124, 37, 11), (0, -145, 33, 11), (0, -180, 32, 11)], k=16)                      # windpipe
    b((0, -132, 44), (6, 8, 7), k=10)                                                                                    # Adam's apple
    t([(18, -20, -62, 11), (22, -44, -60, 13), (28, -104, -54, 19), (56, -160, -46, 24), (104, -188, -40, 24)], k=34)   # trapezius


def creases(V, F):
    """Folds and edges worked into the skin."""
    k = Skin(V, F)
    L = k.line
    k.dab((28.5, -64.4, 87), 4.0, -0.6)                                                                           # the corner tucks in
    L([(0, -56.6, 107, 0.9, -0.1), (4.8, -55.6, 107, 0.9, -0.5), (13, -58.2, 102, 0.9, -0.4), (21, -62, 95, 0.8, -0.25), (27, -64.8, 90, 0.8, 0)])   # raised lip border
    L([(0, -45.5, 106, 2.2, 0.8), (0, -55, 106, 2.6, 1.0)], both=False)                                          # philtrum
    L([(4.2, -45, 105, 1.4, -0.2), (5.0, -54.5, 106, 1.6, -0.6)])
    L([(17.5, -27.5, 100, 1.6, 0.4), (21.2, -33, 97, 1.7, 1.8), (20.6, -39, 96, 1.6, 2.0), (17, -42.5, 98, 1.6, 0.8)])   # behind the wing
    L([(21, -36, 95, 2.4, 0.4), (26, -45, 92, 3.0, 1.5), (31, -56, 87, 3.4, 1.3), (34, -67, 82, 3.4, 0.4)], sharp=0.8)   # smile fold
    L([(0, -80, 104, 5.0, 0.7), (12, -79, 101, 5, 0.5), (20, -76, 94, 4, 0.2)])                                # under the lower lip
    L([(0, -94, 101, 2.4, 0.2), (0, -102, 101, 2.6, 0.7), (0, -108, 98, 2.4, 0.1)], both=False)                  # faint cleft
    L([(18.5, 4.0, 87, 1.2, 0.0), (24, 8.0, 91, 1.2, 0.8), (32, 9.4, 91, 1.2, 1.1), (40, 7.4, 86, 1.2, 0.9), (47, 2.5, 78, 1.3, 0.4), (53, -3, 72, 1.6, 0.0)])  # lid crease
    L([(17, -5, 86, 1.6, 0.3), (22, -11.0, 87, 2.4, 0.7), (30, -15.0, 87, 2.8, 0.5), (38, -16, 83, 2.2, 0.2)])   # tear trough
    L([(15.2, -2.0, 86, 1.1, 0.9), (17.5, -1.6, 86, 1.0, 0.3)])                                                  # inner corner
    return k.done()


def lid_cut(d, ax, lo, h, ui, li):
    """Opens the lids and hollows them to the eyeball: worked per voxel in degrees on the eyeball."""
    X, Y, Z = ax
    ix = [np.where((A > c - 24) & (A < c + 24))[0] for A, c in ((Z, EYE[2]),)][0]
    iy = np.where(np.abs(Y - EYE[1]) < 22)[0]
    for sgn in (1, -1):
        jx = np.where(np.abs(X * sgn - EYE[0]) < 24)[0]
        x, y, z = np.meshgrid(X[jx] * sgn - EYE[0], Y[iy] - EYE[1], Z[ix] - EYE[2], indexing="ij")
        r = np.sqrt(x * x + y * y + z * z) + 1e-6
        az, el = np.degrees(np.arctan2(x, z)), np.degrees(np.arcsin(np.clip(y / r, -1, 1)))
        top, bot = np.interp(az, ui[:, 0], ui[:, 1], -90, -90), np.interp(az, li[:, 0], li[:, 1], 90, 90)
        gap = np.minimum(top - el, el - bot) * np.pi / 180 * 13.0            # mm inside the opening, + is open
        ends = np.minimum(az - ui[0, 0], ui[-1, 0] - az) * np.pi / 180 * 13.0
        gap = np.minimum(gap, ends)
        gap = np.where(z < 0, -10, gap)
        cut = np.maximum(np.maximum(-gap, EYE_R - 4 - r), r - 17.5)                                # negative in the opening
        shell = r - (EYE_R + 0.15)                                           # the eyeball's own room
        sub = d[np.ix_(jx, iy, ix)]
        kk = 1.1
        a, bb = -sub, np.minimum(cut, shell)
        hh = np.maximum(kk - np.abs(a - bb), 0) / kk
        d[np.ix_(jx, iy, ix)] = -(np.minimum(a, bb) - hh ** 3 * kk / 6)
    return d


def mouth_cut(d, ax):
    """Parts the lips by a hair and hollows the mouth behind them."""
    X, Y, Z = ax; jx, iy, iz = np.where(np.abs(X) < 32)[0], np.where(np.abs(Y + 64) < 26)[0], np.where((Z > 38) & (Z < 116))[0]
    x, y, z = np.meshgrid(X[jx], Y[iy], Z[iz], indexing="ij"); a = np.abs(x)
    line = np.interp(a, [0, 6, 13, 20, 27], [-64.9, -64.2, -64.0, -63.9, -63.6])
    half = 0.60 * np.sqrt(np.clip(1 - (a / 26.5) ** 2, 0, 1)) - 0.12
    slit = np.maximum(np.abs(y - line) - half, 74 - z)
    q = np.sqrt((x / 23.5) ** 2 + ((y + 65) / 14.5) ** 2 + ((z - 70) / 21.5) ** 2); room = (q - 1) * 14
    cut = np.minimum(slit, room); g = np.ix_(jx, iy, iz); sub = d[g]; kk = 0.8
    hh = np.maximum(kk - np.abs(-sub - cut), 0) / kk
    d[g] = -(np.minimum(-sub, cut) - hh ** 3 * kk / 6)
    return d


def main(out, h=0.8, lo=(-100, -195, -112), hi=(100, 124, 134)):
    t0 = time.time()
    d, ax = grid(lo, hi, h)
    d = as_distance(base(*ax), h)
    s = build(); ui, li = eyes_and_mouth(s); ear(s); neck(s)
    evaluate(d, *lo, h, 0, *s.packed())
    d = mouth_cut(lid_cut(d, ax, lo, h, ui, li), ax)
    d[:, 0, :] = np.maximum(d[:, 0, :], 1.0)
    V, F = surface(d, lo, h)
    P = creases(relax(V, F), F)
    V = warp(P)
    # eyeballs: a globe with the cornea's bulge
    n, m = 96, 64
    a, e = np.meshgrid(np.linspace(0, 2 * np.pi, n, endpoint=False), np.linspace(0, np.pi, m), indexing="ij")
    r = EYE_R + 0.0 * e
    lim = np.arcsin(5.9 / 12.1)
    r = np.where(e < lim, EYE_R + 1.0 * (1 - (e / lim) ** 2), r)
    E = np.stack([r * np.sin(e) * np.cos(a), r * np.sin(e) * np.sin(a), r * np.cos(e)], -1).reshape(-1, 3)
    q = np.arange(n * m).reshape(n, m)
    f = np.stack([q, np.roll(q, -1, 0), np.roll(np.roll(q, -1, 0), -1, 1), np.roll(q, -1, 1)], -1)[:, :-1].reshape(-1, 4)
    np.savez(out, head_v=V, head_f=F, rest=P, eyel_v=warp(E + EYE), eyel_f=f[:, ::-1], eyer_v=warp(E + EYE * [-1, 1, 1]), eyer_f=f[:, ::-1])
    band = V[(V[:, 1] > 20)]
    print("head %.0f long, %.0f wide; %d vertices, %.0f s" % (np.ptp(band[:, 2]), np.ptp(band[np.abs(band[:, 1] - 50) < 6][:, 0]), len(V), time.time() - t0))


if __name__ == "__main__":
    main(sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 0.8)
