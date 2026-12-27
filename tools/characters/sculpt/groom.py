"""Every hair on Teo's head, grown from code: scalp, brows, lashes, stubble.

Hair grows the way hair does: a density map with a real hairline, a direction
field that turns round a crown whorl, clumps that share a tip, strays that
don't. Works on the head sculpt (head.py); positions in mm round his eyes.
"""
import numpy as np
from scipy.spatial import cKDTree

import head
from field import normals, spline

BROW = [(8, 13.0), (18, 14.3), (30, 15.6), (40, 15.5), (54, 11.4)]          # x, height of its middle
CROWN = np.array([-10.0, 106.0, -52.0])


def smooth(v, a, b):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def between(x, pts):
    p = np.asarray(pts, float)
    return np.interp(x, p[:, 0], p[:, 1])


HAIRLINE = [(-110, -58), (-80, -64), (-55, -52), (-34, -26), (-22, 6), (-14, 39), (-3, 37), (2, -4), (9, -13), (27, -12), (31, 2), (36, 12), (44, 29), (54, 52), (62, 68), (72, 68), (80, 71), (110, 71)]


def masks(P):
    """Where things are on the face, 0..1 each, from the unbent sculpt."""
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
    # hairline: how low hair grows, by how far forward (z) the spot is
    low = between(z, HAIRLINE)
    low = low + 1.6 * np.sin(P[:, 0] * 0.55) * (z > 40) + 1.2 * np.sin(P[:, 0] * 0.21 + 1)
    on_head = 1 - smooth(x - between(y, [(-200, 60), (-80, 52), (-40, 62), (-10, 69.5), (20, 74), (60, 77), (130, 77)]), 0.5, 3.0)      # not the ear
    low = low + 2.2 * np.sin(P[:, 0] * 1.31 + 0.7 * z) * np.sin(P[:, 0] * 0.83 - 0.4 * z)                    # no two hairs start on one line
    at = np.arange(-112.0, 114.0, 0.25); edge = np.column_stack([at, between(at, HAIRLINE)]); edge = np.vstack([edge[:-1] + k * np.diff(edge, axis=0) for k in np.linspace(0, 1, 24)])
    wave = low - between(z, HAIRLINE); far = cKDTree(edge).query(np.column_stack([z, y - wave]))[0] * np.sign(y - low)                   # mm in from the hairline, whichever way it runs
    side = smooth(z, -52, -24) * (1 - smooth(z, 66, 76)); scalp = smooth(far, -5 + side, 17 + 3 * side) * on_head; burn = smooth(z, -8, 8) * side * (1 - smooth(y, 8, 58)); roots = scalp ** (1 + 1.9 * side * (1 - 0.8 * smooth(y, 30, 62))) * (1 - 0.70 * burn)       # the temples thin out to single hairs
    corner = smooth(z, 2, 26) * smooth(y, 18, 38) * on_head; roots = np.maximum(roots, corner * 0.85 * smooth(scalp, 0.05, 0.50)); fan = np.exp(-((y - 68) / 25) ** 2) * smooth(z, -85, -50) * (1 - smooth(z, 58, 72)) * (x > 30); roots = roots * (1 + 1.3 * fan * smooth(scalp, 0.2, 0.6)) * (1 + 0.6 * smooth(z, 40, 58) * smooth(y, 55, 66) * smooth(scalp, 0.2, 0.6))                       # the forehead's corners: fine short hairs close together, not bare skin in stripes
    up = between(x, [(0, -57.4), (5, -56.4), (12, -58.8), (19.5, -62.3), (25.5, -65.3)])
    lo = between(x, [(0, -73.8), (7, -73.6), (13.5, -71.8), (19, -69.4), (25.5, -66.0)])
    lips = smooth(np.minimum(up - y, y - lo), -1.8, 2.4) * (1 - 0.95 * smooth(x, 16, 25)) * (x < 26) * (z > 78)
    line = between(x, [(0, -46), (12, -47), (20, -50), (30, -58), (44, -50), (56, -36), (64, -20), (70, -10)])
    beard = smooth(line - y, -4, 26 - 15 * np.exp(-(x / 26) ** 2) * smooth(y, -76, -66)) * smooth(y, -150, -118) * smooth(z, -12, 2) * (1 - lips)
    beard *= 1 - 0.75 * np.exp(-((x - 17) / 5) ** 2 - ((y + 80) / 5) ** 2)
    beard *= np.where((y > -47) & (x < 22), 0, 1)
    eye = np.exp(-(((x - 31) / 18) ** 2 + ((y + 1) / 13) ** 2)) * (z > 50)
    under = np.exp(-(((x - 27) / 11) ** 2 + ((y + 13) / 5) ** 2)) * (z > 50)
    blood = (0.32 * np.exp(-((x / 17) ** 2 + ((y + 34) / 9) ** 2)) * (z > 90) + 0.20 * np.exp(-(((x - 38) / 24) ** 2 + ((y + 34) / 22) ** 2)) * (z > 40)
             + 0.8 * (1 - on_head) * (1 - smooth(z, 4, 16)) * smooth(y, -46, -34) + 0.35 * np.exp(-((x / 14) ** 2 + ((y + 98) / 11) ** 2)) * (z > 70))
    brow_y = between(x, BROW)
    wide = between(x, [(8, 3.2), (18, 3.9), (30, 3.6), (42, 2.7), (54, 1.2)])
    brow = np.exp(-np.abs((y - brow_y) / wide) ** 2.6) * smooth(x, 7, 13) * (1 - smooth(x, 48, 55)) * (z > 55)
    pink = np.zeros(len(P))                                                   # the wet corner of the eye
    for at, r in head.CARUNCLE: pink = np.maximum(pink, 1 - smooth(np.linalg.norm(np.column_stack([x, y, z]) - at, axis=1), r + 0.1, r + 1.0))
    return dict(pink=pink, fan=fan, scalp=scalp, roots=roots, side=side, burn=burn, corner=corner, lips=lips, beard=beard, eye=eye, under=under, blood=np.clip(blood, 0, 1), brow=brow)


class Ground:
    def __init__(self, P, V, F, M):
        self.P, self.V, self.F, self.M, self.N = P, V, F, M, normals(V, F)
        self.area = 0.5 * np.linalg.norm(np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]), axis=1)
        self.tree = cKDTree(V)

    def scatter(self, mask, n, rng):
        w = self.area * self.M[mask][self.F].mean(1) ** 1.0
        f = self.F[rng.choice(len(w), n, p=w / w.sum())]
        r = rng.random((n, 2)); r = np.where(r.sum(1, keepdims=True) > 1, 1 - r, r)
        b = np.column_stack([1 - r.sum(1), r])[:, :, None]
        nn = (self.N[f] * b).sum(1)
        return (self.V[f] * b).sum(1), nn / np.linalg.norm(nn, axis=1, keepdims=True), (self.P[f] * b).sum(1)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def scalp_hair(g, n, rng, points=12):
    R, N, P = g.scatter("roots", n, rng)
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    top = smooth(y, 58, 90)                                                   # 0 on the faded sides, 1 on top
    length = 5.5 + 9.0 * smooth(y, -30, 50) + 60 * top + 30 * top * smooth(z, 15, 75)            # a longer top over short sides, so it has the length to bend over and fall
    length *= rng.normal(1.0, 0.10, n).clip(0.55, 1.3)
    length *= 1 - 0.40 * np.exp(-(np.linalg.norm(R - CROWN, axis=1) / 30) ** 2)                  # round the whorl it stays shorter, or the turning hairs loop up off it
    edge = g.M["scalp"][g.tree.query(R)[1]]
    temple = smooth(z, -52, -24) * (1 - smooth(z, 66, 76)); length *= (0.45 - 0.20 * temple + (0.55 + 0.20 * temple) * smooth(edge, 0.3, 1.0)) * (1 - 0.45 * temple * (1 - smooth(y, 25, 62)))                            # fine short hairs at the hairline
    # combing: away from the whorl, forward on top, down at the sides and back
    away = unit(R - CROWN); spin = np.cross(np.array([0, 1.0, 0.25]), away)
    near = np.exp(-(np.linalg.norm(R - CROWN, axis=1) / 26) ** 2)[:, None]
    comb = near * (0.5 * away + 0.9 * spin) + (1 - near) * (top[:, None] * [0.32, 0.0, 1.0] + (1 - top[:, None]) * [0.0, -1.0, 0.18])
    part = smooth(z, 45, 85) * top                                            # the front lifts and swings to his left
    comb = comb + (part * smooth(edge, 0.10, 0.75))[:, None] * [0.24, 0.58, -0.12] + (part * (1 - smooth(edge, 0.10, 0.75)))[:, None] * [0.55, 0.35, 0.10]
    # over the temple the top runs forward and the side runs down: the hairs between them lie across, or the scalp shows where they part
    fan = g.M["fan"][g.tree.query(R)[1]]; comb = comb * (1 - 0.75 * fan)[:, None] + (0.75 * fan)[:, None] * [0.0, -0.62, 0.62]; length = length * (1 + 0.45 * fan * smooth(edge, 0.45, 0.9)) * (1 - 0.38 * temple * (1 - smooth(edge, 0.5, 1.0)))
    comb = unit(comb - N * (comb * N).sum(1, keepdims=True))
    lift = (0.28 + 0.62 * part + 0.50 * top)[:, None] * (1 - 0.65 * near)                       # the whorl lies flat
    # clumps share a comb direction and length and are drawn to their middle hair
    k = max(8, n // 42)
    lead = rng.choice(n, k, replace=False)
    far, who = cKDTree(R[lead]).query(R)
    lead_of = lead[who]
    wild = unit(rng.normal(size=(n, 3)))
    clump_wild = unit(rng.normal(size=(k, 3)))[who]
    inner = smooth(edge, 0.35, 0.95) * (1 - 0.6 * fan)                                          # at the hairline each hair goes its own way: no clumps to end in teeth
    front = smooth(y, 30, 66) * smooth(z, -20, 25); locks = inner * (1 - 0.75 * front)       # the front is one sweep: few locks in it, or it ends in teeth on the forehead
    comb = unit(comb + (0.06 + 0.24 * locks)[:, None] * clump_wild + (0.22 - 0.15 * inner)[:, None] * wild)             # inside a lock hairs run together: crossing every way, lit ones read as a hatch of dashes
    length = length * (1 - 0.45 * locks) + length[lead_of] * 0.45 * locks
    length = length * (1 + locks * (0.36 * rng.random(k)[who] - 0.18) + top * (1.00 * rng.random(k)[who] ** 2.0 - 0.25)) * (1 - (0.45 * (1 - inner) + 0.30 * inner * front) * rng.random(n))
    length = length * (1 - 0.35 * temple * (1 - smooth(y, 70, 92)) * rng.random(n))
    length = length * (1 + 0.55 * front * smooth(x, -42, 44) * (1 - 0.4 * smooth(y, 88, 108)))             # enough over his left temple to cut to a line
    length = np.minimum(length, 135 + 10 * np.abs(np.sin(7.3 * R[:, 0])))                                      # where the forward and fan lengths stack up, a few hairs ran to 28 cm
    pts = np.zeros((n, points, 3)); pts[:, 0] = R - N * 0.4
    step = (length / (points - 1))[:, None]
    fringe = (1 - inner) * smooth(z, 40, 62); lift = lift * (1 - 0.72 * fringe)[:, None]                                 # the front edge lies flatter, so its hairs read as strands from the front
    lift = lift * np.clip(55 / np.maximum(length, 1), 0.45, 1.0)[:, None] ** 0.8                        # a long hair rises as high as a short one, then lies over: no taller helmet
    d = unit(N * lift + comb * 0.55)
    for i in range(1, points):
        t = i / (points - 1)
        q = pts[:, i - 1] + d * step
        hit = g.tree.query(q, workers=-1)[1]                                  # stay above the scalp
        h = ((q - g.V[hit]) * g.N[hit]).sum(1)
        want = 0.4 + 1.2 * t + 3.4 * top * rng.random(n) * t
        q += g.N[hit] * np.maximum(want - h, 0)[:, None]
        pts[:, i] = q
        along = unit(comb - g.N[hit] * (comb * g.N[hit]).sum(1, keepdims=True))
        sag = top * smooth(t, 0.35, 1.0) * smooth(length, 45, 90) * (0.10 + 0.14 * rng.random(k)[who]) * smooth(1 - np.abs(g.N[hit][:, 1]), 0.25, 0.75)      # the long top's own weight: where the head turns down, so does it
        d = unit(d * 0.62 + along * 0.42 + np.column_stack([0 * x, -0.07 - 0.20 * part * smooth(t, 0.2, 0.7) - sag, -0.10 * part * smooth(t, 0.3, 0.8)]) + 0.05 * wild * np.sin(9 * t + 6 * far)[:, None])
    t = np.linspace(0, 1, points)[None, :, None]
    pull = (0.62 * inner * (1 - 0.62 * front) * (1 - 0.7 * temple * (1 - smooth(y, 70, 92))))[:, None, None] * smooth(t, 0.12, 1.0) * smooth(length, 15, 32)[:, None, None] * (rng.random(n) > 0.06)[:, None, None]
    pts = pts + pull * (pts[lead_of] + 0.35 * (R - R[lead_of])[:, None, :] - pts)
    # and the small locks gather into big ones, a finger wide, each lying a little higher or lower than the next
    b = max(4, n // 330); boss = rng.choice(n, b, replace=False); of = cKDTree(R[boss] * [1, 1, 0.55]).query(R * [1, 1, 0.55] + rng.normal(0, 1.6, (n, 3)))[1]; lead = boss[of]
    big = (inner * smooth(length, 18, 36) * (1 - 0.7 * fan) * smooth(np.linalg.norm(R - CROWN, axis=1), 34, 64) * (1 - 0.85 * temple * (1 - smooth(y, 70, 92))) * (1 - 0.65 * smooth(z, 46, 70) * (1 - smooth(edge, 0.8, 1.0))) * (1 - 0.5 * part))[:, None, None] * smooth(t, 0.25, 1.0)      # not where the front starts, or they part over bare skin
    pts = pts + 0.60 * big * (pts[lead] + 0.55 * (R - R[lead])[:, None, :] - pts) + big * (N * (2.6 * rng.random(b)[of] - 0.7)[:, None])[:, None, :] * np.sin(np.pi * np.clip(t, 0, 0.92))
    scalp_hair.tone = (1 + 0.19 * rng.normal(size=b).clip(-1.6, 1.6)[of] * inner + 0.09 * rng.normal(size=k).clip(-1.6, 1.6)[who])[:, None]          # one lock is a shade lighter than the next
    return settle(g, trim(pts, rng, rng.normal(0, 1, b).clip(-1.5, 1.5)[of])), 0.040


def settle(g, pts):
    """Hair over the temples falls against the head: what stands more than 5 mm off it there comes most of the way in, or it juts out like the brim of a cap."""
    q = pts.reshape(-1, 3); near = g.tree.query(q, workers=-1)[1]; n = g.N[near]; h = ((q - g.V[near]) * n).sum(1)
    w = smooth(np.abs(q[:, 0]), 24, 46) * smooth(q[:, 2], -40, 0) * (1 - smooth(q[:, 1], 80, 100)); t = np.tile(np.linspace(0, 1, pts.shape[1]), len(pts))
    down = 0.80 * w * smooth(t, 0.05, 0.4) * np.maximum(h - 3.5, 0); print("temples: hair stood %.1f mm off, now %.1f" % (h[(w > 0.7) & (t > 0.6)].mean(), (h - down)[(w > 0.7) & (t > 0.6)].mean()))
    return (q - n * down[:, None]).reshape(pts.shape)


CUTLINE = [(-90, 52), (-60, 60), (-34, 64), (-10, 62), (8, 56), (24, 50), (40, 44), (54, 40), (90, 34)]      # how low the front may hang (mm over the eyes), by the angle round the head


def trim(pts, rng, lock):
    """The barber's last pass: hair that hangs over the forehead is point-cut to a line that wanders, each lock ending a little
    higher or lower than the next, and feathered, so it has neither wedges nor a ruler's edge in it."""
    n, m = pts.shape[:2]; tip = pts[:, -1]; root = pts[:, 0]
    a = np.degrees(np.arctan2(tip[:, 0], tip[:, 2])); wander = 3.6 * np.sin(a / 6.1 + 0.8) + 2.8 * np.sin(a / 3.7 + 2.1) + 2.0 * np.sin(a / 2.3 + 4.0)
    line = between(a, CUTLINE) + 1.5 + (wander + 3.2 * lock) * smooth(90 - np.abs(a), 0, 40) + rng.normal(0, 7.0, n) - 18 * rng.random(n) ** 3
    line = np.where((tip[:, 2] > 12) & (root[:, 1] > line + 6), line, -1e3)
    under = pts[..., 1] < line[:, None]; i = np.where(under.any(1), under.argmax(1), m - 1); r = np.arange(n); j = np.maximum(i - 1, 0)
    ya, yb = pts[r, j, 1], pts[r, i, 1]; end = np.where(under.any(1), j + np.clip((ya - line) / np.maximum(ya - yb, 1e-6), 0, 1), m - 1)
    at = np.linspace(0, 1, m)[None] * np.maximum(end, 1.5)[:, None]; k = np.minimum(at.astype(int), m - 2); f = (at - k)[..., None]
    return pts[r[:, None], k] * (1 - f) + pts[r[:, None], k + 1] * f


def brow_hair(g, n, rng, points=7):
    R, N, P = g.scatter("brow", n, rng)
    s, x = np.sign(P[:, 0]), np.abs(P[:, 0])
    out = smooth(x, 9, 24)
    above = (P[:, 1] - between(x, BROW)) / 4
    d = np.column_stack([s * (0.36 + 0.74 * out), 0.86 - 0.81 * out - 0.45 * above - 0.35 * smooth(x, 32, 48), -0.25 * out])
    d = unit(d + rng.normal(size=(n, 3)) * 0.14)
    d = unit(d - N * (d * N).sum(1, keepdims=True))
    ln = (7.4 * rng.normal(1, 0.16, n) * (0.88 + 0.12 * out) * (1 - 0.35 * smooth(x, 38, 52)))[:, None]
    pts = np.zeros((n, points, 3))
    for i in range(points):
        t = i / (points - 1)
        pts[:, i] = R - N * 0.3 + d * ln * t + N * (0.3 + 1.5 * np.sin(np.pi * t * 0.62)) - np.array([0, 1.0, 0]) * t * t * ln * 0.12
    return pts, 0.036


def lash_hair(rng, points=8):
    out = []
    for edge, n, ln, curl in ((head.UPPER, 190, 6.4, 0.8), (head.LOWER, 58, 3.1, -0.7)):
        C = spline(edge, 20)
        for s in (1, -1):
            u = np.sort(rng.random(n)) * 0.86 + 0.09
            q = np.array([np.interp(u, np.linspace(0, 1, len(C)), C[:, c]) for c in (0, 1)]).T
            r = np.array([head.lid(a, e + 0.35 * curl, 13.25) for a, e in q])
            fwd = unit(r - head.EYE)
            fan = np.column_stack([np.sin(np.radians(q[:, 0])) * 0.9 + 0.12, np.zeros(n), np.zeros(n)])
            d0 = unit(fwd + fan + [0, -0.62 * curl, 0] + rng.normal(size=(n, 3)) * 0.10); L = (ln * rng.triangular(0.42, 1.0, 1.12, n) * (0.62 + 0.42 * u))[:, None]; bend = rng.normal(1.0, 0.16, n)[:, None]
            group = np.round(u * 27 + 0.35 * rng.normal(size=n)) / 27
            pts = np.zeros((n, points, 3))
            for i in range(points):
                t = i / (points - 1)
                pts[:, i] = r + d0 * L * t + np.array([0, 1.0, 0]) * curl * L * bend * (1.18 * t * t - 0.16 * t ** 4) - fwd * L * 0.16 * t * t * t + np.array([1.0, 0, 0]) * ((group - u) * 16 * t * 0.6)[:, None]
            out.append(head.warp((pts * [s, 1, 1]).reshape(-1, 3)).reshape(n, points, 3))
    return np.concatenate(out), 0.041


def stubble(g, n, rng, points=2):
    R, N, P = g.scatter("beard", n, rng)
    lip = (P[:, 1] > -68) & (np.abs(P[:, 0]) < 28) & (P[:, 2] > 70); keep = ~lip | (rng.random(n) < 0.22)          # over the lip the painted shadow does the work: seen face on, whole hairs there are only dots
    R, N, P = R[keep], N[keep], P[keep]; n = len(P)
    d = unit(N * 0.75 + np.column_stack([0.1 * np.sign(P[:, 0]), np.full(n, -0.8), np.full(n, 0.2)]) + rng.normal(size=(n, 3)) * 0.28)
    ln = rng.uniform(0.4, 1.15, n)[:, None, None]
    return (R - N * 0.2)[:, None, :] + d[:, None, :] * ln * np.linspace(0, 1, points)[None, :, None], 0.034


def grow(P, V, F, seed=1983, scalp=80000):
    rng = np.random.default_rng(seed)
    g = Ground(P, V, F, masks(P))
    return dict(scalp=scalp_hair(g, scalp, rng), brow=brow_hair(g, 1500, rng), lash=lash_hair(rng), stubble=stubble(g, 15000, rng)), g
