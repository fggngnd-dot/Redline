"""The people of the street: who each one is, and the smooth bends that make one body and face into another.

Teo and Mara are sculpted from nothing (head.py, body.py). Everyone here starts from one of those two sculpts, keeps its
pores, lids, ears, hands and bones, and is pulled into someone else by the fields below: a face from FACE's sliders, a
build from Shape, then their own skin, hair and clothes. Every field is smooth over centimetres, so nothing it carries
(skin, eyeballs, lashes, cloth) comes apart, and one set of body and cloth textures fits everybody of the same sex.

Head positions are mm round the eyes, as in head.py; body positions mm above the floor of a person 1800 tall.
"""
import numpy as np


def smooth(v, a, b):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def evened(V, SV, SF, reach=34):
    """The edges of the cloth SV, SF (neck, hem, cuffs) drawn to a clean curve, and the garment made from it taken along, fading out over reach mm."""
    from scipy.spatial import cKDTree
    e = np.sort(np.vstack([SF[:, [0, 1]], SF[:, [1, 2]], SF[:, [2, 0]]]), 1); u, n = np.unique(e, axis=0, return_counts=True); u = u[n == 1]; rim = np.unique(u); at = np.full(len(SV), -1); at[rim] = np.arange(len(rim)); a, b = at[u].T; m = len(rim); P = SV[rim].astype(float); was = P.copy()
    deg = np.maximum(np.bincount(a, minlength=m) + np.bincount(b, minlength=m), 1)[:, None]
    for _ in range(120):
        for f in (0.60, -0.606): S = np.zeros_like(P); np.add.at(S, a, P[b]); np.add.at(S, b, P[a]); P = P + f * (S / deg - P)
    d, i = cKDTree(was).query(V, k=6); w = 1 / (d + 1.0) ** 2; w /= w.sum(1, keepdims=True); t = np.clip(1 - d[:, 0] / reach, 0, 1); return V + ((P - was)[i] * w[..., None]).sum(1) * (t * t * (3 - 2 * t))[:, None]


# ---- faces ------------------------------------------------------------------------
# What each slider does at +1: soft pushes (centre, reach, move), mm, both sides alike. -1 does the opposite.
FACE = dict(
    nose_wide=[((11.5, -35, 100), (6.5, 8, 11), (2.6, 0, 0)), ((7, -29, 110), (6, 7, 8), (0.9, 0, 0))],
    nose_long=[((0, -34, 104), (15, 12, 22), (0, -3.0, 0.4))],
    nose_out=[((0, -28, 110), (12, 13, 16), (0, 0, 2.6))],
    nose_up=[((0, -33, 111), (9, 8, 10), (0, 1.9, 0.5))],
    bridge=[((0, -7, 100), (9, 15, 16), (0, 0, 2.4))],                         # height of the bridge
    bridge_wide=[((7, -9, 95), (6, 15, 10), (1.5, 0, 0.3))],
    lip_up=[((0, -58.5, 99), (20, 5.5, 14), (0, 1.5, 0.5)), ((0, -60.5, 99), (20, 8, 14), (0, 0, 1.2))],
    lip_low=[((0, -72, 97), (19, 6, 14), (0, -1.6, 0.8)), ((0, -70.5, 97), (19, 8, 14), (0, 0, 1.2))],
    mouth_wide=[((22, -65.5, 86), (13, 13, 18), (2.4, 0, -0.5))],
    corners=[((25, -65.5, 84), (9, 9, 15), (0, 1.3, 0))],
    jaw_wide=[((50, -64, 20), (24, 32, 42), (4.0, 0, 0)), ((34, -88, 52), (22, 22, 30), (2.0, 0, 0))],
    jaw_low=[((38, -92, 45), (36, 24, 50), (0, -3.4, 0))],
    chin_long=[((0, -104, 80), (34, 24, 40), (0, -4.4, 0))],
    chin_out=[((0, -97, 92), (18, 16, 24), (0, 0, 3.4))],
    chin_wide=[((15, -98, 84), (13, 14, 22), (2.6, 0, 0))],
    cheek_full=[((40, -44, 55), (22, 24, 30), (2.2, 0, 2.0))],
    cheek_bone=[((54, -20, 52), (18, 14, 28), (2.0, 0, 0.8))],
    brow_out=[((22, 15, 96), (26, 9, 16), (0, -0.6, 1.8))],
    brow_high=[((32, 17, 88), (22, 10, 18), (0, 2.2, 0))],
    forehead=[((0, 48, 98), (52, 26, 34), (0, 0, 3.0))],
    face_wide=[((68, -14, 24), (30, 60, 56), (3.0, 0, 0))],
    face_long=[((0, -118, 58), (78, 42, 90), (0, -4.6, 0)), ((0, -66, 84), (62, 26, 60), (0, -1.7, 0)), ((0, 74, 70), (70, 36, 80), (0, 2.2, 0))],      # long and narrow or short and round: what tells people apart from across the street
    jaw_square=[((55, -72, 14), (20, 24, 34), (3.4, -2.4, 0)), ((30, -100, 70), (18, 16, 30), (2.4, -0.6, 0))],
    temples=[((62, 26, 48), (18, 30, 34), (2.6, 0, 1.2))],
    nose_tip=[((0, -30, 113), (10, 9, 10), (0, 0, 1.6)), ((5, -31, 110), (6, 7, 8), (1.1, -0.4, 0))],                                             # a round, soft tip; - a fine one
    philtrum=[((0, -64, 94), (30, 18, 26), (0, -2.0, 0))],
    mouth_low=[((0, -65, 92), (32, 17, 26), (0, -2.4, 0))],
    muzzle=[((0, -62, 94), (28, 22, 24), (0, 0, 2.8))],
    mouth_back=[((0, -61, 94), (30, 14, 30), (0, 0, -2.4)), ((21, -62, 87), (12, 12, 20), (-0.6, 0, -2.1))],                                  # both lips and the line between them, set back and wrapped round the teeth
    mouth_back_low=[((0, -73.5, 95), (22, 6.5, 16), (0, 0, -2.4))],                                                                            # the lower one a little more
    mouth_area=[((0, -64, 93), (33, 22, 32), (0, 0, -2.4)), ((23, -65, 86), (15, 17, 22), (-0.4, 0, -1.4))],                                  # all of it, with the skin round the lips: as full as before, further back
    chin_back=[((0, -99, 88), (32, 22, 34), (0, 0.8, -2.4)), ((25, -96, 72), (20, 20, 26), (-0.4, 0.5, -1.3))],                                 # the chin and the jaw beside it, together: no dent, no point
    chin_slim=[((24, -98, 78), (15, 18, 26), (-2.4, 0, -1.4)), ((40, -92, 52), (18, 20, 28), (-1.5, 0.3, -0.6))],                               # narrower and rounder from corner to corner: seen at an angle, the width is what sticks out
    chin_soft=[((0, -98, 92), (24, 11, 22), (0, 0, -1.6)), ((0, -83, 92), (20, 7, 22), (0, 0, 0.5))],                                           # the ball of the chin eased into the dip under the lip
    chin_round=[((0, -112, 84), (32, 14, 26), (0, 2.6, -2.8)), ((24, -108, 66), (18, 14, 26), (-0.6, 1.6, -1.2))],                              # the square lower corner of the profile taken off, and the chin shorter with it
    chin_up=[((0, -109, 76), (40, 20, 46), (0, 4.0, 0))],                                                                                       # a shorter chin: its underside lifted, the jawline behind it with it
    ears_out=[((80, 0, -14), (13, 36, 26), (3.6, 0, 0))],
    ears_big=[((79, 26, -14), (13, 18, 24), (0.6, 3.2, 0)), ((79, -24, -14), (12, 14, 20), (0, -3.0, 0))],
    # what weight and years do
    fat=[((44, -56, 40), (26, 30, 36), (4.6, -1.0, 2.6)), ((27, -96, 48), (32, 20, 36), (1.6, -5.2, 2.4)), ((60, -30, 20), (24, 34, 40), (3.0, 0, 0)), ((0, -112, 50), (30, 14, 30), (0, -6.0, 3.0))],
    jowl=[((37, -84, 58), (13, 14, 22), (1.6, -3.4, 1.0)), ((24, -60, 86), (9, 12, 14), (0, -0.8, 0.8))],
    sag=[((40, -34, 66), (20, 20, 24), (0, -1.8, -0.8)), ((0, -58.5, 98), (20, 5, 14), (0, -0.6, -1.5)), ((0, -72, 96), (19, 5, 14), (0, 0.6, -1.4)), ((34, 15, 86), (22, 8, 16), (0, -1.5, 0))],
    lean=[((38, -44, 58), (18, 22, 26), (-1.6, 0, -1.7)), ((46, -66, 26), (22, 26, 34), (-2.4, 0, 0))],
    bags=[((29, -14.5, 89), (11, 4.5, 10), (0, -0.5, 1.2))],
)
EYE = np.array([31.7, 0.0, 76.0])
BOLD, SOFT = 1.45, ("corners", "cheek_bone", "fat", "jowl", "sag", "lean", "bags", "nose_out", "nose_long", "ears_out", "mouth_back", "mouth_back_low", "mouth_area", "chin_back", "chin_slim", "chin_soft", "chin_round", "chin_up")      # bones differ more than the first drafts did, or half the street looks related; what vvslov calls heavy stays mild


def pushes(V, spec, seam=None):
    """The face's sliders, all laid on the unbent sculpt at once."""
    out = V.copy(); shut = 1 - np.exp(-((V[:, 1] - np.interp(np.abs(V[:, 0]), *seam)) / 3.2) ** 2) if seam is not None else 1.0      # fuller lips grow away from the line where they meet: it stays shut
    for name, much in spec.items():
        much = much * (1.0 if name in SOFT else BOLD)
        for at, reach, move in FACE.get(name, ()):
            for s in ((1,) if at[0] == 0 else (1, -1)):
                q = (V - np.array(at, float) * [s, 1, 1]) / reach; by = np.exp(-(q * q).sum(1))[:, None] * (np.array(move, float) * [s, 1, 1] * much)
                if reach[1] < 6.5 and -76 < at[1] < -56: by[:, 1] *= shut
                out += by
    return out


def eyes(V, spec, ball=False):
    """Moves, tilts and opens the eyes. Ball, lids and lashes go together: only `open` slides the lids over the ball, which
    stays as round as it was (ball=True: these points are the eyeball's own)."""
    apart, tilt, wide, fold = (spec.get(k, 0.0) * by for k, by in (("eyes_apart", 1.6), ("eyes_tilt", 1.3), ("eyes_open", 1.25), ("eyes_fold", 1.0)))
    out = V.copy()
    for s in (1, -1):
        d = V - EYE * [s, 1, 1]; r = np.linalg.norm(d, axis=1); near = np.exp(-(r / 27) ** 4)
        if wide and not ball:                                                  # + wider open, - narrower: along the ball, fading out toward brow and cheek
            hold = (1 - smooth(r, 14.5, 21)) * smooth(d[:, 2], 0, 5); el = np.arctan2(d[:, 1], np.hypot(d[:, 0], d[:, 2])); mid = np.radians(-4.0)
            by = (el - mid) * (0.20 * wide) * hold * np.exp(-((np.degrees(el) - np.degrees(mid)) / 32) ** 2); h = np.hypot(d[:, 0], d[:, 2]); e2 = el + by; R = np.hypot(h, d[:, 1]); k = np.cos(e2) * R / np.maximum(h, 1e-6)
            out += np.column_stack([d[:, 0] * (k - 1), np.sin(e2) * R - d[:, 1], d[:, 2] * (k - 1)])
        if not ball:                                                           # a lid slid over the clear dome of the eye rides over it, or the dome cuts through in scallops
            q = out - EYE * [s, 1, 1]; rr = np.linalg.norm(q, axis=1); off = np.arccos(np.clip(q[:, 2] / np.maximum(rr, 1e-6), -1, 1)); need = 12.05 + 0.95 * np.clip(1 - (off / 0.543) ** 2, 0, 1) + 0.45
            out += q * (np.where((rr > 10.5) & (rr < need) & (off < 1.1), need / np.maximum(rr, 1e-6), 1.0) - 1)[:, None]
        if fold and not ball:                                                  # the upper lid's fold hangs lower and fuller, as in many East Asian eyes: no deep crease, and the inner corner covered
            for at, reach, move in (((30, 9.5, 89), (18, 4.5, 9), (0, -0.7, 2.0)), ((34, 15, 88), (18, 6, 12), (0, 0, 1.6)), ((17, 0.5, 88), (4.5, 6, 7), (1.0, -0.4, 0.9))):
                q = (V - np.array(at) * [s, 1, 1]) / reach; out += fold * np.exp(-(q * q).sum(1))[:, None] * (np.array(move) * [s, 1, 1])
        if tilt: a = np.radians(3.0 * tilt) * s * near; c, q = np.cos(a), np.sin(a); out[:, 0] += d[:, 0] * (c - 1) - d[:, 1] * q; out[:, 1] += d[:, 0] * q + d[:, 1] * (c - 1)
        out[:, 0] += s * 1.5 * apart * near
    return out


IRIS = dict(brown=(0.056, 0.024, 0.010), dark=(0.040, 0.017, 0.008), hazel=(0.075, 0.055, 0.022), blue=(0.085, 0.105, 0.115), green=(0.060, 0.075, 0.045))


def years(k, age, woman=False):
    """What the years leave in the skin, cut into the sculpt as head.creases does (k: field.Skin). Nothing before 38."""
    a = np.clip((age - 38) / 34.0, 0, 1.15)
    if a <= 0: return
    L = k.line; soft = 0.55 if woman else 0.85                                 # the lines round the mouth: any deeper and the low sun draws them as cuts
    for y, d in ((36, 0.5), (44, 0.75), (52, 0.8), (60, 0.5)):                  # brow
        L([(-40, y + 1.5, 100, 1.3, 0.0), (-25, y - 0.8, 104, 1.5, d * a * 0.62), (-8, y + 1.4, 106, 1.5, 0.4 * d * a), (9, y + 0.5, 106, 1.5, 0.62 * d * a), (26, y - 1.2, 104, 1.5, 0.5 * d * a), (41, y + 1.2, 100, 1.4, 0.0)], both=False)
    for y0, y1, d in ((3.5, 10, 0.5), (0.5, 3.0, 0.6), (-2.5, -3.5, 0.6), (-6, -10.5, 0.5)):      # crow's feet
        L([(52, y0, 72, 0.8, 0.0), (57, 0.6 * y0 + 0.4 * y1, 67, 1.0, d * a), (65, y1, 58, 1.0, 0.0)])
    L([(19, -9.5, 87, 1.0, 0.0), (27, -14.0, 88, 1.3, 0.75 * a), (37, -13.8, 85, 1.3, 0.65 * a), (46, -9, 78, 1.0, 0.0)])        # under the eyes
    L([(20, -16, 88, 1.4, 0.0), (29, -20.5, 87, 1.8, 0.60 * a), (40, -20, 80, 1.6, 0.0)])
    L([(18, -36, 96, 2.6, 0.2 * a), (24, -45, 92, 3.0, 1.25 * a * soft), (29.5, -56, 87, 3.2, 1.20 * a * soft), (32, -67, 82, 3.0, 0.2 * a)])    # nose to mouth
    L([(27, -70, 83, 1.6, 0.15 * a), (29, -79, 80, 2.2, 0.85 * a * soft), (28.5, -88, 79, 2.4, 0.0)])                                  # corner of the mouth down
    L([(6.5, 10, 98, 1.2, 0.0), (7.4, 18, 99, 1.4, 0.65 * a), (6.4, 27, 100, 1.2, 0.0)])                                       # frown
    for x, d in ((4, 0.32), (9, 0.42), (14, 0.36), (19, 0.26)): L([(x, -48.5, 104 - 0.35 * x, 0.8, 0.0), (x + 0.6, -53, 103 - 0.4 * x, 0.8, d * a * soft), (x + 0.4, -57, 101 - 0.45 * x, 0.7, 0.0)])     # over the lip
    for y, z, d in ((-112, 48, 0.5), (-124, 36, 0.75), (-137, 34, 0.7)):                                                           # rings round the throat
        L([(-34, y + 9, z - 24, 1.8, 0.0), (-17, y + 1, z - 4, 2.2, d * a), (0, y - 2, z + 4, 2.2, d * a), (17, y + 1.5, z - 4, 2.2, d * a), (34, y + 9, z - 24, 1.8, 0.0)], both=False)


# ---- builds -----------------------------------------------------------------------
class Shape:
    """A person's build as one smooth field over the 1800-tall body: weight, muscle, shoulders, hips. Skin, cloth, hair and
    joints all go through move(), so what fitted Teo or Mara fits them."""

    def __init__(self, spec, woman, B):
        self.s, self.woman, self.B = spec, woman, B; g = lambda k: float(spec.get(k, 0.0))                                   # noqa: E731
        fat, mus = g("fat"), g("muscle"); f = np.array
        y = f([780, 870, 930, 985, 1050, 1110, 1170, 1240, 1320, 1400, 1450, 1500])
        hip, belly, chest = g("hips"), g("belly"), g("chest")
        wide = fat * f([.10, .115, .125, .15, .19, .20, .185, .14, .10, .06, .03, 0]) + belly * f([0, .01, .04, .08, .12, .13, .11, .06, .02, 0, 0, 0]) + hip * f([.07, .08, .07, .04, .01, 0, 0, 0, 0, 0, 0, 0]) + (mus * 0.6 + chest) * f([0, 0, 0, 0, 0, .01, .03, .06, .07, .05, .02, 0])
        front = fat * f([.06, .12, .22, .34, .42, .42, .36, .24, .16, .08, .03, 0]) + belly * f([0, .08, .24, .44, .60, .62, .50, .26, .08, 0, 0, 0]) + (mus * 0.6 + chest) * f([0, 0, 0, 0, 0, 0, .02, .07, .11, .06, .02, 0])
        back = fat * f([.13, .18, .17, .15, .16, .17, .17, .15, .12, .08, .04, 0]) + hip * f([.09, .11, .08, .03, 0, 0, 0, 0, 0, 0, 0, 0]) + mus * f([0, 0, 0, 0, 0, .01, .03, .05, .06, .04, .02, 0])
        self.y, self.wide, self.front, self.back = y, wide, front, back
        self.leg = fat * f([.03, .05, .09, .12, .14, .17, .20, .21]) + mus * f([.02, .03, .07, .05, .03, .07, .09, .08]) + g("legs") * f([.02, .06, .10, .09, .08, .11, .14, .14]); self.ly = f([90, 170, 340, 440, 505, 600, 720, 860])
        self.arm = fat * f([.24, .24, .20, .13, .10, .03, 0]) + mus * f([.13, .15, .11, .08, .08, .02, 0]) + g("arms") * f([.10, .10, .10, .08, .08, .04, 0]); self.al = f([20, 90, 200, 300, 380, 520, 560])
        self.shoulder = g("shoulders") * 13.0 + 5.0 * mus + 4.0 * max(fat, 0); self.neck = 0.07 * fat + 0.07 * mus + 0.06 * g("neck"); self.bust = g("bust"); self.head = g("head")

    def move(self, P, span=False):
        """span: cloth that hangs across both legs (a skirt, a long coat). It widens evenly from the middle, where the legs themselves each grow about their own bone."""
        from scipy.interpolate import PchipInterpolator as Even
        P = np.asarray(P, float); shape = P.shape; P = P.reshape(-1, 3); B = self.B; x, y, z = P.T; ax, s = np.abs(x), np.where(x < 0, -1.0, 1.0)
        S = B.SHOULDER; along = (ax - S[0]) * B.U[0] + (y - S[1]) * B.U[1]; across = (ax - S[0]) * B.N[0] + (y - S[1]) * B.N[1]; ahead = z - S[2]
        at = lambda ys, v, q: Even(ys, v)(np.clip(q, ys[0], ys[-1]))                                                         # noqa: E731
        onarm = smooth(along, -15, 105) * smooth(ax, S[0] - 45, S[0] + 25) * smooth(y, 560, 760)
        if span: onarm = onarm * smooth(y, 760, 900)                                                                      # the sides of a wide hem are not sleeves
        # the trunk, about a line down its middle
        zc = -8.0; k = np.where(z > zc, at(self.y, self.front, y), at(self.y, self.back, y)); t = smooth(y, 740, 880) * (1 - smooth(y, 1440, 1525))
        dome = np.exp(-(ax / 150) ** 2)                                                                                       # a belly is round: it stands out in the middle
        dx = ax * at(self.y, self.wide, y); dz = (z - zc) * k * (0.45 + 0.65 * dome)
        dx, dz = dx * t, dz * t
        if self.bust: q = np.exp(-(((ax - 72) / 48) ** 2 + ((y - 1318) / 58) ** 2)) * smooth(z, 0, 60); dz = dz + 20 * self.bust * q
        out_ = self.shoulder * smooth(ax, 40, S[0]) * smooth(y, 1250, 1400) * (1 - smooth(y, 1475, 1530) * (1 - smooth(ax, 70, 150)))
        dx = dx + out_
        # each leg, about its own bone, which moves out so the thighs have room
        lx = np.interp(y, [70, 505, 860], [107, 100, 100]); lz = np.interp(y, [70, 505, 860], [-26, 2, -5]); kl = at(self.ly, self.leg, y); onleg = (1 - smooth(y, 760, 880)) * smooth(y, 75, 150)
        room = np.interp(y, [90, 505, 860], [0, 0.45, 0.85]) * at(self.ly, self.leg, y) * 78
        lxd = np.maximum((ax - lx) * kl + room, -0.92 * ax); lzd = (z - lz) * kl
        if span: lxd = np.where(ax < lx, room * ax / lx, lxd)
        dx, dz = dx * (1 - onleg) + lxd * onleg, dz * (1 - onleg) + lzd * onleg
        # the arm, carried out whole by the shoulder it hangs from, then thickened about its bone
        carry = self.shoulder + S[0] * np.interp(S[1] - 40, self.y, self.wide) * 0.55; ka = at(self.al, self.arm, along)
        axd = carry + across * ka * B.N[0]; ayd = across * ka * B.N[1]; azd = ahead * ka
        dx = dx * (1 - onarm) + axd * onarm; dz = dz * (1 - onarm) + azd * onarm; dy = ayd * onarm
        nk = smooth(y, 1475, 1525) * (1 - smooth(y, 1585, 1625)) * (1 - smooth(ax, 85, 130)); dx = dx + ax * self.neck * nk * 1.6; dz = dz + (z + 14) * self.neck * nk * 1.6
        out = P + np.column_stack([s * dx, dy, dz])
        if self.head: out += self.head * smooth(y, 1520, 1610)[:, None] * (1 - smooth(ax, 100, 150))[:, None] * (P - [0, 1575, -14])                       # short people's heads are bigger for their height
        return out.reshape(shape)

    def carry(self, V, N, span=False):
        """Points and their normals through the field."""
        J = np.stack([(self.move(V + e * 0.5, span) - self.move(V - e * 0.5, span)) for e in np.eye(3)], -1); n = np.einsum("nji,nj->ni", np.linalg.inv(J), N)
        return self.move(V, span), n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)


# ---- who they are -----------------------------------------------------------------
# skin: how much of the light base skin's red, green and blue comes back (linear, 1 = the base). hair: linear colour, grey 0..1.
def tone(depth, warm=0.0, rosy=0.0):
    """Skin from 0 (very fair) to 1 (very dark), measured skin's own path: blue goes first, then green, red last."""
    d = np.interp(depth, [0, .15, .3, .45, .6, .8, 1], [0, .18, .42, .70, 1.02, 1.52, 2.15])
    g = np.exp(-d * np.array([0.74, 0.86, 0.95])); return tuple(g * [1 + 0.05 * rosy, 1 + 0.03 * warm - 0.05 * rosy, 1 - 0.10 * warm])


def tint(who):
    """What multiplies the base sculpt's own skin paint to make this person's skin (linear)."""
    light = np.array([0.50, 0.30, 0.215]); base = np.array([0.395, 0.226, 0.152] if who["base"] == "mara" else [0.340, 0.187, 0.118])
    return np.array(who["skin"]) * light / base


BLACK, DARK, BROWN = (0.018, 0.013, 0.011), (0.045, 0.029, 0.021), (0.105, 0.068, 0.046)

PEOPLE = {
    # brow: (inner ends up mm, arch up mm, thickness)
    # The first six: as unlike each other, and unlike Teo and Mara, as six neighbours are.
    "otis": dict(base="teo", wear=dict(top=[("shirt", (0.42, 0.50, 0.58))], legs=("chinos", (0.17, 0.125, 0.085)), shoes=("derby", (0.13, 0.065, 0.030))), age=63, height=1.77, kg=101, skin=tone(.80, .4), iris=IRIS["dark"],
                 face=dict(nose_wide=1.3, nose_long=0.2, bridge=-0.7, bridge_wide=0.8, lip_up=0.9, lip_low=0.9, mouth_wide=0.7, fat=0.62, jowl=0.8, sag=0.45, bags=0.7, jaw_wide=0.4, brow_out=0.3, face_wide=0.8, face_long=-0.6, nose_tip=0.9, temples=-0.4, ears_big=0.6, eyes_open=-0.2, muzzle=0.3, corners=0.7),
                 body=dict(fat=0.75, belly=0.65, shoulders=0.4, neck=0.6), hair=dict(style="coils", length=5, recede=0.75, colour=DARK, grey=0.80), beard=dict(kind="full", length=5.5, grey=0.9)),
    "wen": dict(base="mara", wear=dict(top=[("sweater", (0.62, 0.53, 0.40))], legs=("jeans", (0.75, 0.80, 0.90))), age=25, height=1.62, kg=51, skin=tone(.16, .55), brow=(-0.4, 0.2, 0.9), iris=IRIS["brown"],
                face=dict(eyes_fold=1.9, eyes_open=-0.45, eyes_tilt=1.7, bridge=-1.7, bridge_wide=0.7, nose_wide=0.5, nose_out=-1.1, nose_long=-0.5, corners=1.3, brow_out=-0.9, brow_high=0.5, cheek_full=1.0, face_wide=1.3, chin_long=-0.9, jaw_wide=-0.5, chin_wide=-0.4, lip_up=-0.35, lip_low=-0.2, mouth_wide=-0.4, forehead=0.2, face_long=-0.8, nose_tip=0.3, jaw_square=-0.5),
                body=dict(fat=-0.28, hips=-0.4, bust=-0.4), hair=dict(style="bob", drop=-72, tuck=1.0, colour=BLACK, wave=0.12, grey=0)),
    "marcus": dict(base="teo", wear=dict(top=[("hoodie", (0.055, 0.060, 0.070))], legs=("jeans", (0.55, 0.55, 0.60))), age=23, height=1.87, kg=80, skin=tone(.93, .2), iris=(0.026, 0.012, 0.007),
                   face=dict(nose_wide=1.0, bridge=-0.4, bridge_wide=0.3, lip_up=1.1, lip_low=1.0, mouth_wide=0.4, lean=0.45, jaw_wide=-0.6, chin_long=0.35, chin_wide=-0.3, face_wide=-0.4, forehead=0.5, muzzle=0.8, eyes_open=0.25, eyes_tilt=0.4, brow_out=-0.7, eyes_apart=0.6, corners=0.8, face_long=1.0, jaw_square=-0.6, temples=-0.6, nose_tip=0.4),
                   body=dict(fat=-0.30, muscle=0.35, shoulders=0.35), hair=dict(style="coils", length=24, fade=1.0, colour=BLACK, grey=0), beard=dict(kind="none")),
    "rosa": dict(base="mara", wear=dict(top=[("crew", (0.60, 0.57, 0.52)), ("cardigan", (0.16, 0.055, 0.070))], legs=("chinos", (0.050, 0.055, 0.080))), age=56, height=1.58, kg=76, skin=tone(.40, .5), brow=(-0.4, 0.4, 1.0), iris=(0.045, 0.022, 0.012),
                 face=dict(fat=1.0, jowl=0.6, sag=0.45, bags=0.5, corners=1.7, jaw_wide=-0.6, chin_out=-0.5, nose_wide=0.6, nose_long=0.6, nose_out=0.5, bridge=0.3, lip_up=-0.4, lip_low=-0.2, cheek_full=0.7, face_wide=0.9, chin_long=-0.4, eyes_open=-0.75, eyes_tilt=0.6, brow_out=0.2, brow_high=0.5, ears_big=0.4, face_long=-0.2, nose_tip=0.8, philtrum=0.7, eyes_apart=-0.6),
                 body=dict(fat=0.95, belly=0.35, hips=0.5, bust=0.7), hair=dict(style="bun", colour=DARK, grey=0.38)),
    "dale": dict(base="teo", wear=dict(top=[("flannel", (1, 1, 1))], legs=("jeans", (1, 1, 1)), shoes=("work", (0.40, 0.23, 0.10))), age=44, height=1.79, kg=92, skin=tone(.18, 0, .6), brow=(0, -1, 1.1), iris=(0.085, 0.105, 0.115),
                 face=dict(nose_long=0.4, nose_out=0.5, nose_wide=0.1, bridge=0.5, lip_up=-0.8, lip_low=-0.5, fat=0.30, jaw_wide=0.7, chin_wide=0.7, chin_out=0.3, brow_out=0.7, brow_high=-0.4, face_wide=0.4, eyes_open=-0.2, eyes_apart=-0.4, forehead=0.4, bags=0.3, ears_out=0.6, corners=0.6, jaw_square=1.0, face_long=0.3, philtrum=0.4, nose_tip=-0.4),
                 body=dict(fat=0.42, belly=0.30, muscle=0.4, shoulders=0.5, arms=0.4), hair=dict(style="crop", length=5, recede=0.5, colour=(0.105, 0.058, 0.035), grey=0.02), beard=dict(kind="full", length=13, colour=(0.115, 0.062, 0.036), grey=0.03)),
    "imani": dict(base="mara", wear=dict(top=[("crew", (0.46, 0.25, 0.045))], legs=("jeans", (1, 1, 1))), age=33, height=1.74, kg=66, skin=tone(.66, .5), brow=(-0.3, 0.7, 1.0), iris=(0.040, 0.019, 0.010),
                  face=dict(nose_wide=1.1, bridge=-0.5, nose_up=0.3, lip_up=0.75, lip_low=0.8, mouth_wide=0.5, cheek_bone=0.4, face_wide=0.2, chin_long=0.2, forehead=0.5, eyes_open=0.15, eyes_tilt=1.2, eyes_apart=0.3, muzzle=0.4, corners=1.3, face_long=0.9, jaw_square=-0.7, temples=-0.4, nose_tip=0.7, jaw_wide=-0.4),
                  body=dict(fat=0.12, hips=0.6, muscle=0.2, bust=0.2), hair=dict(style="curls", length=92, colour=(0.030, 0.018, 0.013), grey=0)),
}


# ---- the rest of the street ---------------------------------------------------------
# One line each. The ancestry sets where a face starts, the name's own dice move every slider a little, the years do the rest.
# They wear the scalp and eye paint of one of the first six (matched for hair and skin), dyed: two texture sets fewer each.
LOOKS = dict(
    african=dict(nose_wide=1.1, bridge=-0.5, lip_up=0.9, lip_low=0.85, muzzle=0.5, forehead=0.4),
    mixed=dict(nose_wide=0.6, bridge=-0.2, lip_up=0.45, lip_low=0.45, muzzle=0.2),
    eastern=dict(eyes_fold=1.6, eyes_tilt=1.1, eyes_open=-0.2, bridge=-1.3, bridge_wide=0.5, nose_wide=0.4, nose_out=-0.7, face_wide=0.9, cheek_full=0.6, brow_out=-0.7),
    southern=dict(nose_out=0.5, nose_wide=0.4, bridge=0.4, lip_low=0.3, brow_out=0.2, eyes_open=0.3),
    latin=dict(nose_wide=0.5, bridge=0.0, lip_low=0.3, face_wide=0.4, cheek_full=0.3),
    european=dict(nose_wide=-0.2, bridge=0.4, lip_up=-0.35, lip_low=-0.25, nose_long=0.2))
DICE = dict(nose_wide=.45, nose_long=.6, nose_out=.5, nose_up=.45, bridge=.5, bridge_wide=.4, lip_up=.4, lip_low=.4, mouth_wide=.6, jaw_wide=.55, jaw_low=.4, chin_long=.55, chin_out=.45, chin_wide=.5, cheek_full=.45, brow_out=.45, brow_high=.45,
            face_long=.75, jaw_square=.6, temples=.5, nose_tip=.55, philtrum=.5, forehead=.45, face_wide=.75, mouth_low=.4, muzzle=.3, ears_out=.4, ears_big=.4, eyes_apart=.55, eyes_tilt=.5, eyes_open=.22)


def street(name, base, look, age, height, kg, depth, warm, hair, wear, beard=None, face=None, eyes="brown", **body):
    import zlib
    rng = np.random.default_rng(zlib.crc32(name.encode())); woman = base == "mara"; f = {k: s * float(np.clip(rng.normal(), -1.7, 1.7)) for k, s in DICE.items()}
    for k, v in LOOKS[look].items(): f[k] = f.get(k, 0) + v
    old = np.clip((age - 38) / 34, 0, 1); lean = (kg / height ** 2 - (21.5 if woman else 24.0)) / 9.0                        # weight for their height: - thin, + heavy
    for k, v in dict(corners=1.3 if woman else 0.7, jaw_wide=-0.4 if woman else 0.0, fat=np.clip(lean, 0, 1.1), lean=np.clip(-lean * 1.3, 0, 0.7), jowl=0.7 * old, sag=0.5 * old, bags=0.55 * old, ears_big=0.4 * old).items(): f[k] = f.get(k, 0) + float(v)
    f["eyes_open"] -= 0.55 * old; f["corners"] += (0.5 if woman else 0.2) * old                                               # lids come down with the years; the mouth stays kind
    for k, v in (face or {}).items(): f[k] = f.get(k, 0) + v
    b = dict(fat=float(np.clip(lean * 0.95, -0.4, 1.0)), belly=float(np.clip(lean * 0.6 + 0.2 * old, 0, 0.8)), shoulders=0.0 if woman else float(rng.uniform(-0.1, 0.4)), hips=float(rng.uniform(-0.3, 0.5)) if woman else 0.0, bust=float(rng.uniform(-0.4, 0.4) + 0.4 * max(lean, 0)) if woman else 0.0); b.update(body)
    light = hair.get("grey", 0) > 0.3; short = hair["style"] in ("crop", "coils") and hair.get("length", 9) < 10; own = ("rosa" if light else "imani" if hair["style"] in ("curls", "locs", "coils") else "wen") if woman else ("otis" if light else "dale" if hair.get("recede", 0) > 0.3 else "marcus")
    who = dict(base=base, wear=wear, age=age, height=height, kg=kg, skin=tone(depth, warm), iris=IRIS[eyes], brow=(-0.4, 0.4, 1.0) if woman else (0, 0, 1), face=f, body=b, hair=dict(dict(grey=0), **hair), scalp=None if hair.get("bald") or name == "mei" or own == "marcus" and hair["style"] == "crop" and max(hair["colour"]) > 0.05 else own, eye=dict(brown="wen", dark="otis", blue="dale").get(eyes))
    if not woman: who["beard"] = beard or dict(kind="none")
    return who


def top(kind, colour, legs="jeans", tint=(1, 1, 1), **more): return dict(top=[(kind, colour)], legs=(legs, tint), **more)


INK, NAVY, STONE, CREAM, OLIVE, WINE, SKY, MOSS, RUST, WHITE, CHAR, KHAKI, PLUM, TEAL, SAND, ROSE = (0.020, 0.020, 0.023), (0.022, 0.034, 0.080), (0.30, 0.29, 0.27), (0.66, 0.60, 0.48), (0.090, 0.095, 0.045), (0.170, 0.020, 0.030), (0.30, 0.43, 0.58), (0.07, 0.13, 0.07), (0.33, 0.10, 0.040), (0.74, 0.73, 0.70), (0.075, 0.078, 0.085), (0.30, 0.225, 0.130), (0.13, 0.045, 0.11), (0.03, 0.16, 0.17), (0.45, 0.35, 0.22), (0.56, 0.25, 0.26)
CAMEL = (0.36, 0.215, 0.105)
JET, TAN, OXBLOOD, COGNAC, HONEY = (0.018, 0.017, 0.017), (0.24, 0.125, 0.055), (0.095, 0.018, 0.018), (0.17, 0.075, 0.030), (0.42, 0.24, 0.10)
# what is on their feet; whoever isn't named keeps the white trainers
SHOES = dict(wen=("canvas", CREAM), marcus=("runner", CHAR), rosa=("loafer", JET), imani=("canvas", WINE), jamal=("trainers", (0.40, 0.42, 0.46)), lucia=("canvas", WHITE), viktor=("chelsea", JET), amara=("chelsea", COGNAC), walter=("loafer", COGNAC),
             diego=("canvas", NAVY), carmen=("loafer", OXBLOOD), earl=("derby", COGNAC), nadia=("chelsea", TAN), kofi=("runner", TEAL), joan=("chelsea", COGNAC), mike=("work", TAN), tasha=("runner", PLUM), mei=("chelsea", JET), omar=("derby", TAN),
             harold=("derby", JET), denise=("runner", STONE), andre=("work", HONEY), hector=("work", COGNAC), sofia=("chelsea", OXBLOOD), kenji=("canvas", INK), zoe=("canvas", OLIVE), frank=("work", (0.12, 0.065, 0.035)), lorraine=("chelsea", JET),
             samuel=("loafer", JET), emily=("canvas", MOSS), ravi=("derby", OXBLOOD), keisha=("chelsea", (0.075, 0.040, 0.024)), grace=("runner", SKY), ruth=("loafer", NAVY), irene=("derby", JET))
FAIR, CHESTNUT, GINGER, GREYS = (0.250, 0.195, 0.130), (0.075, 0.040, 0.024), (0.18, 0.075, 0.032), 0.75
FADED, BLACKJ, PALE = (1.35, 1.35, 1.30), (0.16, 0.16, 0.18), (1.8, 1.75, 1.65)
layers = lambda under, over, legs="jeans", tint=(1, 1, 1): dict(top=[("crew", under), ("cardigan", over)], legs=(legs, tint))      # noqa: E731
long_ = lambda c, drop=-150, wave=1.0, **k: dict(style="long", drop=drop, wave=wave, colour=c, **k)                                  # noqa: E731
tied = lambda c, tail=0, **k: dict(style="pony" if tail else "bun", tail=tail, colour=c, **k)                                        # noqa: E731
crop_ = lambda c, length=6, **k: dict(style="crop", length=length, colour=c, **k)                                                   # noqa: E731
coil = lambda length, **k: dict(style="coils", length=length, colour=BLACK, **k)                                                     # noqa: E731
sweep = lambda c, **k: dict(style="sweep", colour=c, **k)                                                                            # noqa: E731
STUB = lambda c=DARK, grey=0: dict(kind="stubble", colour=c, grey=grey)                                                              # noqa: E731
FULL = lambda c=DARK, length=7, grey=0: dict(kind="full", length=length, colour=c, grey=grey)                                       # noqa: E731

for n_, *row in (
    ("jamal", "teo", "mixed", 29, 1.80, 79, .62, .4, coil(9, fade=1.0), top("polo", TEAL, "chinos", KHAKI), FULL(BLACK, 4)),
    ("lucia", "mara", "latin", 27, 1.65, 59, .36, .5, long_(DARK), top("crew", WHITE)),
    ("viktor", "teo", "european", 36, 1.83, 84, .20, .3, crop_(CHESTNUT, 8), top("coat", CHAR, "jeans", BLACKJ), STUB(CHESTNUT)),
    ("amara", "mara", "african", 24, 1.70, 60, .80, .2, dict(style="locs", locs=1, length=170, colour=BLACK), top("crew", RUST)),
    ("walter", "teo", "african", 71, 1.76, 80, .78, .3, coil(4, recede=1.0, grey=.9), top("polo", CREAM, "chinos", CHAR), STUB(DARK, .8)),
    ("irene", "mara", "european", 68, 1.60, 63, .22, .2, long_(BROWN, -70, .3, tuck=.8, grey=.8), layers(SKY, STONE, "chinos", NAVY), None, dict(corners=1.8, philtrum=-0.3)),
    ("diego", "teo", "latin", 26, 1.74, 76, .38, .5, sweep(BLACK), top("crew", WINE, "shorts", STONE), STUB(BLACK)),
    ("carmen", "mara", "latin", 62, 1.57, 72, .42, .5, tied(DARK, grey=.45), top("blouse", ROSE, "skirt", NAVY)),
    ("earl", "teo", "african", 66, 1.79, 90, .92, .2, coil(3, bald=.9, recede=.9, grey=.85), top("shirt", SAND, "chinos", OLIVE), FULL(DARK, 4, .8)),
    ("nadia", "mara", "southern", 31, 1.67, 58, .33, .5, long_(BLACK, -175, .6), top("blouse", WHITE, "skirt", TEAL)),
    ("kofi", "teo", "african", 27, 1.73, 72, .93, .2, coil(3), top("crew", SKY, "shorts", NAVY)),
    ("joan", "mara", "european", 59, 1.66, 60, .15, .1, long_(FAIR, -85, .4, tuck=.7, grey=.35), top("coat", CAMEL, "jeans", (.7, .7, .75))),
    ("mike", "teo", "european", 41, 1.81, 98, .24, .3, crop_(BROWN, 5, recede=.6), top("polo", NAVY, "chinos", KHAKI), STUB(BROWN)),
    ("tasha", "mara", "mixed", 28, 1.64, 66, .58, .4, tied(BLACK, 190), top("crew", PLUM, "shorts", KHAKI)),
    ("isaiah", "teo", "african", 20, 1.80, 70, .92, .1, dict(style="locs", locs=1, length=75, colour=BLACK), top("hoodie", RUST, "jeans", BLACKJ)),
    ("mei", "mara", "eastern", 34, 1.66, 57, .22, .6, tied(BLACK, 230), top("coat", WINE, "jeans", BLACKJ)),
    ("omar", "teo", "southern", 33, 1.78, 77, .42, .5, sweep(BLACK), top("shirt", WHITE, "chinos", NAVY), FULL(BLACK, 8)),
    ("grace", "mara", "african", 30, 1.61, 57, .94, .1, coil(16), layers(CREAM, OLIVE)),
    ("harold", "teo", "european", 73, 1.75, 74, .16, .1, crop_(BROWN, 8, recede=1.0, bald=.7, grey=.95), top("coat", CAMEL, "chinos", CHAR), None, None, "blue"),
    ("denise", "mara", "mixed", 57, 1.63, 74, .60, .4, coil(12, grey=.45), top("sweater", WINE, "chinos", INK)),
    ("andre", "teo", "mixed", 35, 1.88, 93, .62, .4, coil(2.5), top("crew", CHAR), FULL(BLACK, 6)),
    ("aaliyah", "mara", "mixed", 22, 1.65, 70, .63, .4, dict(style="curls", length=120, colour=CHESTNUT), top("crew", WHITE, "shorts", OLIVE)),
    ("hector", "teo", "latin", 48, 1.72, 85, .55, .5, crop_(BLACK, 7, grey=.2), top("plaidb", WHITE), dict(kind="stubble", colour=BLACK, grey=.3)),
    ("sofia", "mara", "european", 26, 1.68, 58, .28, .4, long_(CHESTNUT, -165, 1.2), top("sweater", ROSE, "skirt", CREAM), None, None, "hazel"),
    ("kenji", "teo", "eastern", 30, 1.74, 70, .24, .6, sweep(BLACK), top("crew", INK, "chinos", STONE)),
    ("ruth", "mara", "european", 70, 1.62, 82, .24, .2, tied(BROWN, grey=.9), layers(WHITE, PLUM, "chinos", CHAR)),
    ("terrell", "teo", "african", 32, 1.82, 88, .80, .3, coil(6, fade=.8), top("hoodie", STONE), FULL(BLACK, 3)),
    ("zoe", "mara", "african", 25, 1.67, 72, .78, .3, dict(style="curls", length=70, colour=BLACK), top("blouse", RUST)),
    ("frank", "teo", "european", 64, 1.78, 91, .26, .3, crop_(BROWN, 6, recede=.8, grey=.8), top("plaidg", WHITE, "chinos", OLIVE), FULL(BROWN, 9, .8)),
    ("lorraine", "mara", "african", 61, 1.64, 73, .93, .1, coil(8, grey=.6), top("blouse", PLUM, "skirt", CHAR)),
    ("samuel", "teo", "african", 65, 1.80, 84, .82, .3, crop_(BLACK, 3, bald=1.0, recede=1.0, grey=.7), top("polo", WINE, "chinos", INK), dict(kind="full", length=5, colour=DARK, grey=.85)),
    ("emily", "mara", "european", 29, 1.66, 77, .20, .1, long_((0.215, 0.180, 0.138), -130, .9), top("crew", MOSS, "jeans", FADED), None, None, "green"),
    ("ravi", "teo", "southern", 45, 1.86, 101, .40, .5, crop_(BLACK, 9, grey=.15), top("shirt", ROSE, "chinos", CHAR), FULL(BLACK, 5, .15)),
    ("keisha", "mara", "african", 36, 1.60, 61, .80, .3, dict(style="locs", locs=1, length=110, colour=CHESTNUT), top("sweater", SAND, "jeans", BLACKJ)),
): PEOPLE[n_] = street(n_, *row)

for who_ in PEOPLE.values():                                                   # head height by sex and stature (ANSUR II means): the base sculpts' heads are right at 1.80 m and 1.76 m
    tall = who_["height"] * 1000; real = 218 + 0.06 * (tall - 1629) if who_["base"] == "mara" else 232 + 0.06 * (tall - 1756); who_["body"].setdefault("head", float(np.clip(real / (231 / 1800 * tall) - 1, 0, 0.055) + 0.022))
    if who_["base"] == "mara":                                                 # Mara is an athlete: most women's shoulders and upper arms are narrower than hers
        b_ = who_["body"]; b_["shoulders"] = b_.get("shoulders", 0.0) - 0.75; b_["arms"] = b_.get("arms", 0.0) - 0.8
    else: who_["body"]["shoulders"] = who_["body"].get("shoulders", 0.0) - 0.35
MOUTH = dict(otis=(0.63, 1.6), wen=(1.34, 0.64), marcus=(1.76, 1.68), rosa=(1.11, 1.55), dale=(0, 0), imani=(1.74, 2.02), jamal=(0.24, 1.79), lucia=(1.75, 2.2), viktor=(0.37, 0.93), amara=(2.6, 2.18), walter=(1.6, 2.2), irene=(2.39, 0.82), diego=(0.04, 1.24), carmen=(1.46, 1.91), earl=(0.58, 1.29), nadia=(1.12, 1.61), kofi=(1.33, 2.2), joan=(0.12, 1.14), mike=(0.21, 0.12), tasha=(1.22, 2.2), isaiah=(1.39, 1.11), mei=(1.53, 1.28), omar=(0.39, 0.88), grace=(2.48, 1.63), harold=(0, 0), denise=(1.13, 0.38), andre=(1.02, 1.72), aaliyah=(0.78, 1.02), hector=(0.1, 0.42), sofia=(2.34, 1.46), kenji=(0, 0.59), ruth=(1.05, 2.2), terrell=(1.56, 1.12), zoe=(2.53, 2.2), frank=(0, 0.38), lorraine=(2.01, 2.16), samuel=(1.38, 2.2), emily=(1.58, 0.33), ravi=(0.09, 1.47), keisha=(2.51, 2.2))      # how far each upper and lower lip sits back, from measured profiles: lips just in front of the line from nose to chin
GOLD, STEEL, TORTOISE = (0.45, 0.32, 0.13), (0.30, 0.30, 0.31), (0.075, 0.034, 0.014)
# what else they have with them, about half of them something
EXTRAS = dict(wen=dict(glasses=("round", JET), bag=("backpack", OLIVE)), otis=dict(glasses=("square", TORTOISE)), marcus=dict(hat=("beanie", OLIVE)), dale=dict(hat=("cap", (0.10, 0.055, 0.030))), rosa=dict(bag=("crossbody", COGNAC)),
              imani=dict(bag=("crossbody", TAN)), jamal=dict(bag=("messenger", CHAR)), lucia=dict(glasses=("sun", JET), bag=("crossbody", OXBLOOD)), walter=dict(hat=("fedora", (0.115, 0.075, 0.045)), glasses=("wire", GOLD)), irene=dict(glasses=("cat", OXBLOOD)),
              diego=dict(hat=("cap", INK)), carmen=dict(hat=("sunhat", (0.50, 0.38, 0.22))), earl=dict(glasses=("wire", STEEL)), nadia=dict(bag=("crossbody", COGNAC)), kofi=dict(bag=("backpack", NAVY)), mike=dict(glasses=("aviator", GOLD)),
              tasha=dict(hat=("cap", STONE)), isaiah=dict(hat=("beanie", CHAR)), omar=dict(bag=("messenger", (0.12, 0.075, 0.040))), harold=dict(hat=("flatcap", CHAR), glasses=("wire", GOLD)), denise=dict(glasses=("square", OXBLOOD)), aaliyah=dict(hat=("bucket", KHAKI)),
              sofia=dict(glasses=("sun", TORTOISE)), kenji=dict(glasses=("square", JET), bag=("backpack", CHAR)), ruth=dict(glasses=("round", TORTOISE)), terrell=dict(hat=("cap", NAVY)), zoe=dict(glasses=("round", GOLD)), frank=dict(hat=("flatcap", (0.13, 0.10, 0.065))),
              samuel=dict(hat=("fedora", CHAR)), emily=dict(hat=("beanie", WINE), bag=("backpack", TAN)), ravi=dict(glasses=("square", JET)), grace=dict(bag=("crossbody", JET)), keisha=dict(glasses=("cat", JET)))
for n_, k_ in EXTRAS.items(): PEOPLE[n_]["extras"] = k_
for n_, k_ in SHOES.items(): PEOPLE[n_]["wear"]["shoes"] = k_
AREA = dict(otis=(0.73, 0.44, 2.74), wen=(1.03, 0, 3.69), marcus=(0.73, 0.28, 2.64), rosa=(0.82, 0, 2.77), dale=(0, 1.15, 3.42), imani=(0.77, 0, 3.47), jamal=(0.8, 0.68, 3.33), lucia=(0.95, 0, 3.48), viktor=(0.65, 0, 2.5), amara=(0.88, 0, 3.73), walter=(0.48, 0.37, 1.95), irene=(0.82, 0, 2.54), diego=(0.77, 0.35, 2.77), carmen=(0.86, 0, 3.08), earl=(0.75, 0.34, 2.92), nadia=(0.91, 0, 3.38), kofi=(0.59, 0.47, 2.34), joan=(1.24, 0, 4.37), mike=(0.7, 0.12, 2.4), tasha=(0.67, 0, 2.49), isaiah=(0.91, 0.55, 3.49), mei=(0.95, 0, 3.86), omar=(1.1, 0.59, 4.03), grace=(0.71, 0, 3.25), harold=(0, 0.71, 2.26), denise=(1.26, 0, 4.47), andre=(0.55, 0.29, 2.3), aaliyah=(0.84, 0, 3.87), hector=(1.01, 0.53, 3.66), sofia=(0.68, 0, 2.4), kenji=(0.66, 1.07, 3.46), ruth=(0.87, 0, 2.98), terrell=(0.87, 0.5, 3.27), zoe=(0.65, 0, 2.72), frank=(0.18, 1.31, 2.35), lorraine=(0.75, 0, 3.41), samuel=(0.29, 1.17, 1.3), emily=(1.03, 0, 3.93), ravi=(0.75, 0.36, 2.72), keisha=(0.64, 0, 2.77))      # and then the whole mouth and the chin, from vvslov's notes: lips just ahead of the upright line where the nose met the lip, chin behind it (area, more of the lower lip, chin)
for n_, k_ in MOUTH.items(): a_ = AREA.get(n_, (0, 0, 0)); PEOPLE[n_]["face"].update(mouth_back=k_[0], mouth_back_low=k_[1] + a_[1], mouth_area=a_[0], chin_back=a_[2])
PEOPLE["ruth"]["face"].update(jaw_square=-0.1, jaw_wide=-0.5, chin_long=-0.65, chin_wide=-0.6, chin_back=3.4, fat=0.92)      # the dice gave her the squarest, longest chin of the women
CHIN = dict(otis=(2.28, 0.6, -1.04, 0.97, 0.25), wen=(3.17, 0.34, -1.69, 0.48, 0.25), marcus=(1.68, 0.08, -1.31, 1.3, 0.6), rosa=(2.68, 0.6, -1.9, 0.65, 0.25), dale=(1.31, 0.47, -0.95, 0.98, 0.25), imani=(1.93, 0.08, -1.9, 0.98, 0.59), jamal=(1.16, 0.08, -0.5, 0.74, 0.25), lucia=(1.88, 0.08, -1.46, 0.68, 0.25), viktor=(1.62, 0.08, -0.99, 0.64, 0.25), amara=(2.11, 0.08, -1.9, 0.92, 0.49), walter=(2.17, 0.6, -1.44, 0.71, 0.25), irene=(2.26, 0.22, -1.9, 0.96, 0.52), diego=(1.55, 0.15, -0.8, 1.21, 0.44), carmen=(2.28, 0.33, -1.9, 0.84, 0.25), earl=(1.7, 0.08, -1.08, 0.8, 0.25), nadia=(2.09, 0.08, -1.72, 0.82, 0.38), kofi=(1.7, 0.08, -1.29, 0.86, 0.25), joan=(2.19, 0.08, -1.14, 0.48, 0.25), mike=(1.84, 0.11, -1.39, 1.36, 0.85), tasha=(1.98, 1.27, -1.3, 1.29, 0), isaiah=(1.68, 0.16, -0.93, 1.01, 0.25), mei=(0.8, 0, 0.1, 0.5, 0), omar=(1.55, 0.21, -0.5, 0.86, 0.25), grace=(2.06, 0.08, -1.9, 0.82, 0.33), harold=(1.77, 0.47, -1.33, 0.87, 0.25), denise=(2.9, 0.6, -1.72, 0.59, 0.25), andre=(1.68, 0.08, -1.43, 1.21, 0.41), aaliyah=(1.86, 0.08, -1.42, 0.7, 0.25), hector=(1.59, 0.17, -0.5, 0.9, 0.25), sofia=(2.34, 0.08, -1.6, 0.48, 0.25), kenji=(1.55, 0.26, -0.67, 0.96, 0.25), ruth=(2.21, 0.6, -1.7, 0.82, 0.34), terrell=(1.83, 0.08, -1.13, 0.61, 0.25), zoe=(2.03, 0.41, -1.9, 0.71, 0.25), frank=(1.74, 0.49, -1.18, 1.14, 0.29), lorraine=(2.13, 0.13, -1.9, 0.61, 0.25), samuel=(1.69, 0.49, -0.8, 1.14, 0.35), emily=(2.3, 0.08, -1.9, 1.14, 0.71), ravi=(1.51, 0.08, -0.85, 1.36, 1.2), keisha=(1.64, 0.08, -1.54, 0.6, 0.25))      # chinfit2.py: added to chin_back, then chin_slim, chin_soft, chin_round, chin_up
for n_, c_ in CHIN.items(): f_ = PEOPLE[n_]["face"]; f_.update(chin_back=f_["chin_back"] + c_[0], chin_slim=c_[1], chin_soft=c_[2], chin_round=c_[3], chin_up=c_[4])
import service                                                                 # noqa: E402      police, paramedics, firefighters
service.join(globals())
