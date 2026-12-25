"""How Teo's face moves: every expression as a field of offsets over the
unbent sculpt (mm, head coordinates), named like the units the game blends
(game/src/FaceSim.cpp). Also his teeth, gums and tongue.

The jaw turns about its real hinge, the lids slide round the eyeball, and the
lips part along the sculpted slit; the rest are soft pulls placed where the
muscles attach.
"""
import numpy as np

import head
from field import normals, spline
from groom import between, smooth
from person import FACE_B, FACE_C, FACE_G, WHO, WOMAN

HINGE = np.array([0.0, -20.0, 4.0])                                     # the jaw's axis, just before the ear holes


def lip_line(x):
    """Height of the line between the lips."""
    return np.interp(np.abs(x), head.LIP_X, head.LIP_Y)


def inside(P):
    """1 in the mouth, 0 on the skin outside it."""
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
    front = between(x, [(0, 96.2), (8, 95.4), (14, 91.4), (19, 86), (24.5, 79)])                 # where the wet part of the lip begins
    slit = smooth(front - z, -1.0, 1.0) * (x < 25.5) * smooth(3.4 - np.abs(y - lip_line(x)), 0, 1.6)
    room = smooth(1.13 - np.sqrt((x / 23.5) ** 2 + ((y + 65) / 14.5) ** 2 + ((z - 70) / 21.5) ** 2), 0, 0.06)      # the hollow head.mouth_cut makes
    return np.maximum(slit * (z > 74), room)


def lower(P):
    """1 on whatever hangs from the jaw, 0 on what stays with the skull."""
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
    d = lip_line(x) - y                                                                      # mm below the lip line
    soft = 0.12 + 13 * smooth(x, 23, 36) + 9 * smooth(80 - z, 0, 22) * (inside(P) < 0.5)       # a clean split between the lips, cheeks that stretch
    j = smooth(d, -soft, soft)
    j *= smooth(z, -12, 30)                                                                  # fades toward the ear and down the throat
    return j * smooth(y, -152, -112)


def bump(P, at, r):
    """A soft pull at a spot (and, for x > 0, only on that side)."""
    q = (P - np.asarray(at, float)) / np.asarray(r, float)
    return np.exp(-(q ** 2).sum(1))


def turn(P, degrees):
    """Where P goes when the jaw opens."""
    a = np.radians(degrees); q = P - HINGE; c, s = np.cos(a), np.sin(a)
    return np.column_stack([q[:, 0], q[:, 1] * c - q[:, 2] * s, q[:, 1] * s + q[:, 2] * c]) - q


# ---- lids -------------------------------------------------------------------------
_u, _l = spline(head.UPPER, 12), spline(head.LOWER, 12)


def lids(P, side, up, low):
    """Moves the lids on one side. up, low: 0 where they rest .. 1 where they meet (three quarters of the way down) ."""
    E = head.EYE * [side, 1, 1]; q = P - E; x = q[:, 0] * side; r = np.linalg.norm(q, axis=1) + 1e-6
    az, el = np.degrees(np.arctan2(x, q[:, 2])), np.degrees(np.arcsin(np.clip(q[:, 1] / r, -1, 1)))
    top, bot = np.interp(az, _u[:, 0], _u[:, 1]), np.interp(az, _l[:, 0], _l[:, 1]); meet = bot + 0.22 * (top - bot)
    near = smooth(26 - r, 0, 9) * (q[:, 2] > -2) * smooth(82 - np.abs(az - 1), 0, 12); mid = 0.5 * (top + bot)
    upper = (el > mid) * (1 - smooth(el, top + 5, top + 34)); under = (el <= mid) * (1 - smooth(-el, -bot + 3, -bot + 24))
    de = near * (upper * up * (meet - top) + under * low * (meet - bot))
    push = near * np.clip(13.35 - r, 0, 2) * np.clip(np.abs(de) / 8, 0, 1) * (np.abs(az) < 45)      # over the cornea's bulge
    a = np.radians(de); c, s = np.cos(a), np.sin(a); n = np.column_stack([q[:, 0], q[:, 1] * c + q[:, 2] * s, -q[:, 1] * s + q[:, 2] * c])
    return n * (1 + push / r)[:, None] - q, de


def lash_turn(roots, points, side, up, low):
    """Lashes turn with the lid they grow from. roots (n,3), points (n,k,3)."""
    _, de = lids(roots, side, up, low); a = np.radians(de)[:, None]; c, s = np.cos(a), np.sin(a); q = points - head.EYE * [side, 1, 1]
    return np.stack([np.zeros_like(q[..., 0]), q[..., 1] * c + q[..., 2] * s - q[..., 1], -q[..., 1] * s + q[..., 2] * c - q[..., 2]], -1)


# ---- the units ----------------------------------------------------------------------
def both(P, f):
    """A pull given for the left side, mirrored onto the right."""
    M = P * [-1, 1, 1]
    return f(P) + f(M) * [-1, 1, 1]


def pull(P, at, r, to):
    return bump(P, at, r)[:, None] * np.asarray(to, float)


def mouth(name, P):
    J = lower(P); x = np.abs(P[:, 0]); out = 1 - inside(P)
    lips = np.exp(-(((P[:, 1] + 64.5) / 13) ** 2)) * smooth(34 - x, 0, 14) * smooth(P[:, 2], 66, 80)
    corner = np.clip(1 - (x / 26.0) ** 2, 0, 1) ** 0.75                                       # an open mouth is an oval: it closes to nothing, roundly, at the corners
    if name == "mouth-closed":                                                                # the sculpt's lips stand a hair apart: this brings them together
        d = P[:, 1] - lip_line(x); by = 0.95 * np.clip((26.6 - x) / 1.4, 0, 1) * smooth(4.2 - np.abs(d), 0, 3.0) * smooth(P[:, 2], 70, 76) * (x < 26)
        # at rest they also settle back against the teeth, a touch thinner, with the corners drawn out: lips that only meet stand out in a pout
        rest = lips * np.exp(-(d / 11) ** 2) * smooth(25 - x, 0, 13) * out
        settle = (rest * (np.where(d < 0, 2.2, 1.5) if FACE_G else np.where(d < 0, 2.9, 2.3)))[:, None] * [0, 0, -1.0] + (rest * np.clip(d, -7, 7) * (0.07 if FACE_G else 0.22))[:, None] * [0, -1.0, 0]
        if FACE_B: settle += both(P, lambda q: pull(q, (27, -64, 88), (16, 11, 22), (1.6, 0.3, -0.3) if FACE_C else (1.6, 0.9, -1.0)))       # what follows was fitted to Teo's cheeks: on hers it raised a pad past the corners
        else: settle += both(P, lambda q: pull(q, (27, -64, 88), (14, 9, 20), (2.0, 0.7, -2.3)) + pull(q, (35.5, -62, 80), (6.5, 10, 14), (0, 0, 2.0)))
        # one even slope from the corner to the cheek (fitted, under 2 mm): the hollow there caught a hard shadow in side light
        for ex, ey, dz in () if FACE_B else ((26, -61, -0.7), (26, -68, -0.4), (31, -54, 0.45), (31, -61, 0.3), (31, -68, 1.1), (31, -75, 0.5), (36, -61, -0.4), (36, -68, -0.45), (41, -75, -0.4)):
            settle += both(P, lambda q: pull(q, (ex, ey, 92 - (ex - 24) * 0.95), (5.5, 6.5, 16), (0, 0, dz)))
        return (-np.sign(d) * np.minimum(by, np.abs(d) + 0.22 * np.clip(1 - (x / 25.6) ** 8, 0, 1)))[:, None] * [0, 1.0, 0] + settle
    if name == "mouth-corners-closed":                                                        # what of that stays when the mouth opens
        D = mouth("mouth-closed", P) * smooth(x, 18.5, 23.5)[:, None]
        if WOMAN: D[:, 1] += lips * J * np.interp(x, [0, 4, 8, 12, 16, 20, 24], [0.2, -0.2, -0.7, -1.1, -0.9, -0.3, 0])      # parted, the lower lip is one even curve: the dip that fits the upper lip's bow lets go
        return D
    if name == "mouth-open":                                                                 # the corners go half way: the lips draw an oval between them
        t = (1 - corner) * np.exp(-((P[:, 1] + 64.5) / 17) ** 2) * smooth(P[:, 2], 56, 76); J = J * (1 - t) + 0.46 * t * smooth(46 - x, 0, 20)
        D = turn(P, 13.0) * J[:, None] + (lips * (1 - J) * out)[:, None] * [0, -0.8, 0]
        if WOMAN: D[:, 1] += lips * J * np.interp(x, [0, 5, 10, 16, 20, 25], [0.9, 0, -1.4, -2.0, -1.6, 0])                # and hangs like a U: it fell in a straight line from the corner to a point in the middle
        return D
    if name == "mouth-part-later": return (lips * corner * J)[:, None] * [0, -3.4, 0.5] + (lips * corner * (1 - J))[:, None] * [0, 1.4, 0.3]
    if FACE_G and name == "mouth-corner-puller":                                              # her smile: the pull spreads into the cheek, which lifts as one round shape, with no groove beside the mouth
        return both(P, lambda q: pull(q, (27, -64, 88), (19, 18, 25), (1.6, 5.2, -1.6)) + pull(q, (38, -32, 78), (20, 17, 26), (0.5, 3.4, 1.9)) + pull(q, (33, -14, 82), (17, 9, 16), (0, 1.0, 0.5)))        # small, and up more than out: twice this, and drawn wide, looked uncanny
    if FACE_G and name == "mouth-retraction": return both(P, lambda q: pull(q, (28, -65, 88), (24, 19, 27), (5.0, -0.4, -2.9))) + (lips * corner * J)[:, None] * [0, -1.0, 0]
    if name == "mouth-corner-puller":                                                          # a street person's smile is smaller still: a big one looks uncanny
        return (0.6 if WHO else 1.0) * both(P, lambda q: pull(q, (27, -64, 88), (15, 14, 20), (6.6, 8.6, -5.4)) + pull(q, (38, -32, 78), (16, 13, 22), (1.8, 7.4, 4.2)) + pull(q, (33, -14, 82), (15, 6, 14), (0, 2.8, 1.0)) + pull(q, (30, -46, 88), (5, 13, 14), (0.6, 0.4, -1.9)))
    if name == "mouth-elevation": return (lips * (1 - J) * smooth(24 - x, 0, 12))[:, None] * [0, 3.2, 0.4] + both(P, lambda q: pull(q, (17, -44, 95), (9, 9, 12), (0.4, 2.0, 0)))
    if name == "mouth-depression": return both(P, lambda q: pull(q, (27, -65, 88), (13, 12, 20), (0.6, -4.6, -0.6))) + (lips * corner * J)[:, None] * [0, -1.2, 0]
    if name == "mouth-retraction": return both(P, lambda q: pull(q, (28, -65, 88), (17, 13, 22), (6.0, -0.6, -4.4))) + (lips * corner * J)[:, None] * [0, -1.0, 0]
    if name == "mouth-upward-retraction": return both(P, lambda q: pull(q, (27, -62, 88), (15, 13, 20), (4.0, 4.2, -3.2)) + pull(q, (19, -44, 95), (10, 9, 12), (0.8, 2.6, -0.4)))
    if name == "mouth-compression":
        d = lip_line(x) - P[:, 1]; return (lips * np.clip(d, -8, 8) * 0.17)[:, None] * [0, 1, 0] + (lips * out)[:, None] * [0, 0, -1.7]
    if name == "mouth-pursing":
        # oo, w: the ring of muscle draws in. The whole mouth narrows (not just its corners), the lips roll out and stand
        # forward, and what gap there is gathers into a small round hole in the middle.
        d = P[:, 1] - lip_line(x); wide = np.exp(-(((P[:, 1] + 64.5) / 15) ** 2)) * smooth(54 - x, 0, 30) * smooth(P[:, 2], 62, 80)
        D = np.zeros_like(P); D[:, 0] = -np.sign(P[:, 0]) * wide * 9.0 * smooth(x, 0, 30) * np.where(x > 27, np.clip(1.6 - x / 45, 0, 1), 1)
        near = np.exp(-(x / 17) ** 2); D[:, 2] = wide * (2.2 + 4.2 * near * smooth(P[:, 2], 72, 88))
        lip = np.exp(-(d / 9) ** 2) * smooth(P[:, 2], 72, 80); side = np.sign(d)
        D[:, 1] += side * lip * (np.where(d < 0, 0.1, 1.4) * np.clip(1 - (x / 15) ** 2, 0, 1) ** 0.6 - 0.8 * smooth(x, 12, 18) * smooth(27 - x, 0, 5) + 0.9 * near * smooth(np.abs(d), 1.5, 7))
        D[:, 1] -= 0.75 * lip * (lip_line(x) - lip_line(10.0)) * smooth(16 - x, 0, 8)                 # the bow of the lips straightens out
        return D
    if name == "mouth-lip-tuck":                                                             # f, v: the lower lip rolls in under the upper teeth, the upper lip lifts off them
        return (lips * corner * J)[:, None] * [0, 2.6, -4.6] + (lips * corner * (1 - J))[:, None] * [0, 1.9, 0.5]
    if name.startswith("mouth-tongue"): return np.zeros_like(P)                               # nothing of it shows on the skin: see inner()
    raise KeyError(name)


def brow(name, q):
    """On the left side."""
    fade = smooth(q[:, 0], -7, 3)[:, None]
    if name == "down": return fade * (pull(q, (14, 16, 92), (13, 10, 16), (-1.8, -4.6, 0.7)) + pull(q, (34, 19, 86), (17, 10, 18), (-0.6, -3.4, 0.3)) + pull(q, (24, 34, 90), (22, 14, 20), (0, -1.5, 0)))
    if name == "inner-up": return fade * (pull(q, (13, 17, 92), (12, 11, 16), (-0.6, 5.2, 0)) + pull(q, (14, 36, 90), (15, 14, 20), (0, 2.4, 0)))
    return fade * (pull(q, (26, 19, 88), (24, 11, 20), (0, 5.4, 0)) + pull(q, (28, 38, 86), (26, 15, 22), (0, 2.6, 0)) + pull(q, (33, 11, 86), (16, 5, 12), (0, 2.0, 0)))


def nose(name, q):
    if name == "dilatation": return pull(q, (15, -36, 100), (5.5, 6.5, 9), (2.0, 0.3, 0))
    return pull(q, (15, -34, 99), (7, 8, 10), (0.5, 3.0, 0)) + pull(q, (18, -46, 95), (8, 8, 12), (0.3, 2.0, 0)) + pull(q, (10, -8, 95), (6, 9, 9), (0, 1.4, 0.4))


LID = {"closure": (1.0, 1.0), "slit": (0.32, 0.75), "opened-up": (-0.30, -0.10)}
MOUTH = ["mouth-open", "mouth-part-later", "mouth-corner-puller", "mouth-elevation", "mouth-depression", "mouth-retraction", "mouth-upward-retraction", "mouth-compression", "mouth-pursing", "mouth-closed", "mouth-corners-closed", "mouth-lip-tuck", "mouth-tongue-up", "mouth-tongue-out"]
NAMES = MOUTH + ["nose-compression", "neck-platysma"] + ["%s-%s-%s" % (k, s, v) for k, vs in (("eyebrows", ("down", "inner-up", "up")), ("nose", ("dilatation", "elevation")), ("eye", tuple(LID))) for v in vs for s in ("left", "right")]


def move(name, P):
    """The full-strength offset of each point P (n,3) under a unit."""
    if name in MOUTH: return mouth(name, P)
    if name == "nose-compression": return both(P, lambda q: pull(q, (9, -10, 97), (6, 10, 9), (0.2, 1.8, 0.5)) + pull(q, (15, -36, 100), (6, 7, 9), (-1.2, 1.2, 0)))
    if name == "neck-platysma": return both(P, lambda q: pull(q, (26, -138, 36), (8, 26, 20), (2.0, 0, 2.4)) + pull(q, (30, -92, 60), (16, 14, 22), (1.6, -2.4, -0.6)))
    part, side, kind = name.split("-", 2); s = 1 if side == "left" else -1; M = P * [s, 1, 1]
    if part == "eye": return lids(P, s, *LID[kind])[0]
    return (brow(kind, M) if part == "eyebrows" else nose(kind, M)) * [s, 1, 1]


def move_hair(name, kind, H):
    """Offsets of hairs (n,k,3): they ride on their root, and lashes turn with the lid."""
    if kind == "lash" and name.startswith("eye-"):
        s = 1 if "left" in name else -1; own = H[:, 0, 0] * s > 0; D = np.zeros_like(H); D[own] = lash_turn(H[own, 0], H[own], s, *LID[name.split("-", 2)[2]]); return D
    return np.repeat(move(name, H[:, 0])[:, None], H.shape[1], 1)


# ---- teeth, gums and tongue ------------------------------------------------------------
def blob(n=14, m=9):
    a, e = np.meshgrid(np.linspace(0, 2 * np.pi, n, endpoint=False), np.linspace(-np.pi / 2, np.pi / 2, m), indexing="ij"); q = np.arange(n * m).reshape(n, m)
    d = np.stack([np.cos(e) * np.cos(a), np.sin(e), np.cos(e) * np.sin(a)], -1).reshape(-1, 3); f = np.stack([q, np.roll(q, -1, 0), np.roll(np.roll(q, -1, 0), -1, 1), np.roll(q, -1, 1)], -1)[:, :-1].reshape(-1, 4)
    T = np.vstack([f[:, [0, 1, 2]], f[:, [0, 2, 3]]]); c = np.cross(d[T[:, 1]] - d[T[:, 0]], d[T[:, 2]] - d[T[:, 0]])
    return d, T[:, ::-1] if (c * d[T].mean(1)).sum() < 0 else T


TONGUE = 24 * 13                                                                              # its points: the last ones teeth() gives


def inner(name, P, jaw):
    """The same for the teeth, gums and tongue."""
    D = np.zeros_like(P)
    if name == "mouth-open": D = turn(P, 13.0) * jaw[:, None]
    if name == "mouth-pursing": D = jaw[:, None] * [0, -2.6, -1.6]                               # rounded lips stand up in front of the lower teeth
    if name.startswith("mouth-tongue"):
        q = P[-TONGUE:]; tip = smooth(q[:, 2], 56, 82)[:, None] * [[0, 6.4, 1.5]] if name == "mouth-tongue-up" else smooth(q[:, 2], 50, 80)[:, None] * [[0, 4.4, 12.5]]      # l, n, t, d: up behind the teeth. th: out between them
        if name == "mouth-tongue-out": tip[:, 1] -= (q[:, 1] + 70.6) * 0.45 * smooth(q[:, 2], 62, 80)                       # and flat
        D[-TONGUE:] = tip
    return D


def teeth():
    """Head-space vertices, normals, triangles, colours (sRGB), and which hang from the jaw."""
    fine, plain = blob(36, 19), blob(16, 9); out = []; lean = []
    for row, wide, y0, tall, z0, rx, rz in ((0, (9.1, 6.7, 7.7, 7.2, 7.0, 10.0), -60.4, (11.8, 10.6, 11.9, 10.4, 9.6, 8.9), 63.5, 28.4, 26.5), (1, (5.4, 5.9, 6.8, 7.0, 7.1, 10.4), -69.4, (8.8, 8.8, 9.6, 8.4, 8.0, 7.6), 63.5, 26.3, 23.8)):
        t = np.linspace(0, np.pi / 2, 400); C = np.column_stack([rx * np.sin(t), z0 + rz * np.cos(t)]); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(C, axis=0), axis=1))]; at = 0.0
        for w, h in zip(wide, tall):
            d, T = fine if at < 28 else plain
            mid = at + w / 2; at += w; a = np.interp(mid, s, t); x, z = rx * np.sin(a), z0 + rz * np.cos(a); f = np.arctan2(rz * np.sin(a), rx * np.cos(a)); n = np.array([np.sin(f), 0, np.cos(f)]); g = np.array([np.cos(f), 0, -np.sin(f)])
            q = np.sign(d) * np.abs(d) ** np.array([0.46, 0.46, 0.72]); taper = 1 - 0.16 * smooth(q[:, 1] * (1 if row == 0 else -1), -0.6, 1.0)                       # narrower at the gum
            y = y0 + (h - 8.4) / 2 * (0 if row == 0 else -1); V = np.array([x, y, z]) + g * (q[:, :1] * taper[:, None] * w * 0.545) + np.array([0, 1, 0]) * (q[:, 1:2] * h / 2) + n * (q[:, 2:] * 2.0 * (1 - 0.35 * (q[:, 1:2] * (-1 if row == 0 else 1)).clip(0)))
            k = [0.6, 1.0, 1.9, 1.6, 1.3, 1.1][list(wide).index(w)] * (1 if row == 0 else 0.7); tip = smooth(-q[:, 1] * (1 if row == 0 else -1), 0.1, 1.0)      # biting edges: corners rounded, the outer one more; the eye tooth comes to a point
            V[:, 1] += (1 if row == 0 else -1) * tip * k * np.abs(q[:, 0] + 0.12) ** 2.2
            root = smooth(q[:, 1] * (1 if row == 0 else -1), 0.2, 1.0)[:, None]; col = np.array([0.71, 0.665, 0.60]) * (1 - root) + np.array([0.63, 0.55, 0.45]) * root
            col = col * (1 - 0.42 * smooth(np.abs(q[:, :1]), 0.86, 0.99)) * (0.93 + 0.02 * np.sin(7.3 * mid + 3 * row)) * (1 - 0.32 * smooth(mid, 9, 32))      # shade between teeth, and no two quite the same white
            col = col * [0.96, 0.955, 0.955] * (1 - (0.52 if row == 0 else 0.55) * smooth(q[:, 1] * (1 if row == 0 else -1), -0.55, 0.75))[:, None]                       # off-white, and in the lip's shade toward the gum
            for m in (1, -1): out.append((V * [m, 1, 1], T[:, ::m], col, row)); lean.append(np.tile(n * [m, 0, 1], (len(V), 1)))
        M = 160; a = np.linspace(-1.45, 1.45, M); along = np.interp(np.abs(a), t, s); joint = np.r_[0, np.cumsum(wide)]; gap = np.abs(along[:, None] - joint).min(1); up = 1 if row == 0 else -1; r = 8; b = np.linspace(0, 2 * np.pi, r, endpoint=False)                 # the gum
        ring = np.stack([np.column_stack([(rx + 3.0 * np.cos(k)) * np.sin(a), y0 + up * (4.9 - 1.7 * np.exp(-(gap / 1.5) ** 2) * (up * np.sin(k) < 0.1)) + 3.6 * np.sin(k), z0 + (rz + 3.0 * np.cos(k)) * np.cos(a)]) for k in b], 1).reshape(-1, 3)
        i = np.arange((M - 1) * r).reshape(M - 1, r); j = np.roll(i, -1, 1); G = np.vstack([np.stack([i, i + r, j], -1).reshape(-1, 3), np.stack([j, i + r, j + r], -1).reshape(-1, 3)])
        c = ring.reshape(M, r, 3).mean(1).repeat(r, 0); fn = np.cross(ring[G[:, 1]] - ring[G[:, 0]], ring[G[:, 2]] - ring[G[:, 0]])
        out.append((ring, G if (fn * (ring - c)[G].mean(1)).sum() > 0 else G[:, ::-1], np.tile([0.60, 0.30, 0.29], (len(ring), 1)), row)); lean.append(np.zeros((len(ring), 3)))
    d, T = blob(24, 13); V = d * [15.5, 4.6, 21] + [0, -70.6, 62]; V[:, 1] -= 1.6 * np.exp(-(V[:, 0] / 3.0) ** 2) * (d[:, 1] > 0); out.append((V, T, np.tile([0.62, 0.30, 0.28], (len(V), 1)), 1)); lean.append(np.zeros((len(V), 3)))
    VV, TT, CC, LL, n = [], [], [], [], 0
    for v, t, c, l in out: VV.append(v); TT.append(t + n); CC.append(c); LL.append(np.full(len(v), l)); n += len(v)
    VV, TT = np.vstack(VV), np.vstack(TT); deep = np.clip((VV[:, 2] - 48) / 32, 0.30 if WOMAN else 0.10, 1)[:, None]                                              # the mouth is dark further in
    N = normals(VV, TT) + 1.4 * np.vstack(lean); N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-9                                        # a row of teeth takes the light as one curve
    return VV, N, TT, np.vstack(CC) * deep ** 0.7, np.concatenate(LL).astype(float)
