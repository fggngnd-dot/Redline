"""Teo's head, sculpted from nothing: skull and face mass, then every feature.

    python head.py out.npz [grid mm]

Sizes come from the men in the US Army's ANSUR II survey who are Teo's age,
height and weight (37 of them, averages): head 201 long, 153 wide, 576
round, cheekbones 140, chin to nose root 123, pupils 63 apart, ear 63 x 35,
neck 383 round. y = 0 is the pupil line, z = 0 the ear hole.
"""
import os
import sys
import time

import numpy as np

import people
from person import FACE_B, FACE_C, FACE_D, FACE_E, FACE_G, WHO, WOMAN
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
    [-15,  96.0, -84, 67.5,   8, 2.12, 2.1],
    [-35,  97.0, -70, 62.0,  10, 2.04, 2.1],
    [-55,  97.0, -58, 55.0,  12, 1.98, 2.1],
    [-75,  95.0, -50, 47.5,  14, 1.92, 2.1],
    [-95,  94.0, -45, 41.0,  16, 1.80, 2.1],
    [-115, 90.0, -40, 38.0,  18, 1.80, 2.1],
    [-200, 86.0, -40, 34.0,  18, 1.80, 2.1],
], float)
if WOMAN:                              # an upright, rounded forehead, a face that narrows evenly to a small chin
    SLICES = np.array([
        [130,  98.0, -98, 76.0, -14, 2.25, 2.1],
        [ 62,  98.5, -98, 76.0, -14, 2.25, 2.1],
        [ 40, 100.0, -98, 75.0, -12, 2.28, 2.1],
        [ 22,  98.5, -97, 72.5,  -8, 2.32, 2.1],
        [  5,  94.0, -93, 69.5,   0, 2.32, 2.1],
        [-15,  94.0, -84, 66.5,   8, 2.12, 2.1],
        [-35,  95.0, -70, 61.5,  10, 2.04, 2.1],
        [-55,  95.0, -58, 54.0,  12, 1.98, 2.1],
        [-75,  93.0, -50, 45.0,  14, 1.92, 2.1],
        [-95,  91.0, -45, 37.0,  16, 1.80, 2.1],
        [-115, 87.0, -40, 34.0,  18, 1.80, 2.1],
        [-200, 82.0, -40, 31.0,  18, 1.80, 2.1],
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
UPPER = [(-65, -8), (-53, 0), (-33, 8.0), (-8, 11.0), (15, 11.2), (44, 7.4), (76, -1)]
LOWER = [(-65, -8), (-53, -12.5), (-28, -18.0), (0, -21), (26, -20.0), (52, -12.5), (76, -1)]

if WOMAN:                              # a little wider open, and the outer corner a touch higher
    UPPER = [(-65, -8), (-53, 0.6), (-33, 9.8), (-8, 13.4), (15, 13.7), (44, 10.2), (76, 2.5)]
    LOWER = [(-65, -8), (-53, -12.0), (-28, -16.2), (0, -18.0), (26, -16.4), (52, -9.0), (76, 2.5)]


def build_woman():
    """The same order as Teo's face (build, below), each piece in her own size."""
    s = Sculpt()
    b, t = s.ball, s.tube
    s.plane((0, -111, 90), (0.16, -1.0, -0.40), k=14)
    t([(54, -14, 0, 8), (49.5, -34, 6, 9), (44, -52, 13, 9.5), (36.5, -70, 25, 9.5), (26, -86, 50, 9), (14.5, -97, 75, 8.5), (0, -100.5, 82, 8.5)], k=20)
    b((0, -97, 84.5), (13.5, 11, 11.5), k=14)                              # chin: small, round
    t([(0, -99, 70, 8), (0, -104, 52, 11), (0, -112, 36, 13)], k=20)       # the soft floor under it
    b((32, -1, 92), (19, 12.5, 13), k=17, mode=CARVE, turn=(0, 20, 0))     # eye socket
    b((16.5, -1, 97), (5.0, 8, 7.0), k=9, mode=CARVE)
    t([(6, 14.5, 91.5, 4.4), (18, 17.5, 91.5, 4.8), (32, 19.0, 85.5, 5.0), (45, 14.5, 73.5, 4.6), (52, 4, 63, 4.0)], k=14)      # a light brow, no ridge
    b((76, 20, 45), (6, 32, 32), k=38, mode=CARVE)                         # temple
    b((36, -24, 56), (20, 20, 20), k=26)                                   # cheeks, soft from the bone to the jaw
    b((34, -48, 49), (17, 30, 22), k=34)
    b((0, -57, 83.0), (26, 18, 13.5), k=15)                                # muzzle
    # ---- nose: narrow, a straight low bridge, a small tip that turns up a little
    t([(0, 9, 90.5, 5.2), (0, -3, 95.2, 4.2), (0, -12, 100.4, 3.9), (0, -22, 106.2, 4.0), (0, -28.5, 110.2, 4.3)], k=9)
    t([(4.0, 4, 88, 4.6), (6.6, -12, 91.5, 5.8), (8, -24, 95.5, 6.2)], k=16)
    t([(0, -2, 88, 6.0), (0, -13, 93.5, 6.6), (0, -24, 98.5, 6.8), (0, -30, 102, 6.0)], k=8)
    b((1.3, -29.4, 110.4), (4.0, 4.1, 4.4), k=9)                         # tip
    t([(5.4, -30.2, 105.6, 2.8), (8.4, -33.0, 101.6, 2.8), (10.2, -35.6, 97.6, 2.7), (9.9, -37.6, 94.6, 2.4)], k=9.0)
    t([(3.8, -35.4, 107.2, 2.3), (7.6, -38.1, 103.2, 2.1), (9.9, -39.7, 98.6, 2.0), (9.4, -40.7, 95.0, 2.0)], k=6.5)
    t([(0, -34.2, 109.4, 3.3), (0, -36.2, 105.8, 2.8), (0, -37.9, 101.2, 2.8), (0, -39.8, 96.5, 3.8)], k=6.5)
    t([(5.8, -41.4, 101.8, 1.4), (6.7, -41.6, 98.6, 1.6)], k=3.4, mode=CARVE)
    t([(6.5, -39.8, 100.8, 1.8), (6.1, -35, 100.2, 1.9), (5.0, -30.5, 99.6, 1.4)], k=2.6, mode=CARVE)
    # ---- eyes
    b(EYE + [0, 0.8, -1.6], (16.4, 13.8, 14.9), k=11)
    t([(20, 12.5, 88.8, 3.2), (33, 14.0, 87.6, 4.2), (44, 10.0, 80.5, 3.9), (51, 2.0, 71.5, 2.6)], k=9)
    return s


def build():
    if WOMAN: return build_woman()
    s = Sculpt()
    b, t = s.ball, s.tube
    # A soft join pushes the skin out by a sixth of its k wherever two shapes
    # lie flush, so every extra pad swells the face. The slices carry the
    # cheeks; only what truly stands proud of them is added here.
    # ---- jaw: trim the mass to the jaw line, then the bone itself
    s.plane((0, -113, 90), (0.16, -1.0, -0.40), k=12)
    t([(56, -14, 0, 9), (51.5, -34, 6, 10), (46, -52, 13, 11), (39.5, -71, 24, 11), (29.5, -88, 49, 10.5), (18, -99, 76, 10), (0, -103, 84, 10)], k=18)
    b((0, -99, 87.5), (17, 11.5, 12), k=12)                               # chin
    # ---- brow and orbits
    b((32, -1, 93), (19, 12.5, 14), k=16, mode=CARVE, turn=(0, 20, 0))    # eye socket
    b((16.5, -1, 98), (5.0, 8, 7.5), k=9, mode=CARVE)                     # beside the nose root
    t([(6, 13.5, 95, 5.4), (18, 15.5, 94, 6.2), (32, 16.5, 87.5, 6.2), (45, 12, 75, 5.6), (52, 3, 64, 4.5)], k=12)
    b((0, 14, 93.5), (11, 9, 7.5), k=12)                                  # glabella
    b((76, 20, 45), (7, 32, 32), k=36, mode=CARVE)                      # temple hollow
    # ---- cheeks: one low, broad bone, no shelf
    b((36, -24, 57), (20, 20, 20), k=24)
    b((35, -50, 49), (17, 30, 22), k=32)                                  # the soft cheek itself: full from the bone down to the jaw, so no hollow and no shelf
    b((0, -58, 84.5), (27, 18, 14.0), k=14)                               # muzzle: teeth behind the lips
    # ---- nose
    t([(0, 9, 93.0, 5.6), (0, -3, 98.2, 4.7), (0, -12, 104.0, 4.6), (0, -22, 109.6, 4.7), (0, -29, 112.6, 5.0)], k=9)
    t([(4.5, 4, 90, 5), (7.5, -12, 94, 6.4), (9, -24, 98, 6.8)], k=16)      # its side walls
    t([(0, -2, 90, 6.5), (0, -13, 96, 7.4), (0, -24, 101, 7.6), (0, -30, 104, 6.5)], k=8)      # what the bridge stands on
    b((2.3, -30.4, 112.7), (4.3, 4.5, 4.9), k=7.5)                          # the two domes of the tip
    t([(7.2, -29.5, 107.5, 3.6), (10.4, -32.0, 103.0, 3.6), (11.9, -34.6, 98.6, 3.5), (11.4, -37.2, 95.0, 2.9)], k=7.5)  # wings
    t([(4.6, -35.9, 109.2, 2.7), (8.9, -38.2, 104.8, 2.6), (11.4, -39.9, 99.4, 2.4), (10.7, -41.0, 95.2, 2.3)], k=7)     # their lower rim
    t([(0, -34.6, 111.2, 3.7), (0, -36.2, 107.0, 3.1), (0, -37.7, 102.0, 3.0), (0, -39.6, 97.0, 4.0)], k=6.5)            # columella
    t([(6.3, -41.6, 102.6, 1.5), (7.2, -41.8, 99.0, 1.8)], k=3.6, mode=CARVE)
    t([(6.9, -39.8, 101.2, 2.0), (6.4, -35, 100.6, 2.1), (5.2, -30.5, 100.0, 1.6)], k=2.8, mode=CARVE)  # nostril
    # ---- eyes: lids are a shell over the eyeball
    b(EYE + [0, 0.8, -1.6], (16.4, 13.6, 14.9), k=11)
    t([(20, 11.0, 90.5, 3.6), (33, 11.8, 89.0, 4.6), (44, 8.0, 81.5, 4.2), (51, 1.0, 72, 2.6)], k=8)                      # fold above the lid
    return s


def eyes_and_mouth(s):
    """The openings: cut last, so their edges stay crisp."""
    t, b = s.tube, s.ball
    # lips: body of the upper and lower, then the line between them
    up = [(0, -60.9, 98.4, 3.7), (5.5, -60.4, 98.0, 3.7), (12, -61.4, 95.6, 3.4), (18.5, -63.5, 90.2, 2.8), (25, -66.0, 82.0, 1.6)]
    lo = [(0, -69.2, 97.0, 5.0), (7, -69.1, 96.3, 5.0), (13.5, -68.6, 93.4, 4.4), (19, -67.7, 88.4, 3.0), (25, -66.7, 81.8, 1.5)]
    if WOMAN:                                                             # fuller, a clear bow, a soft lower lip
        up = [(0, -60.4, 97.4, 4.2), (5.5, -59.8, 97.2, 4.3), (12, -61.0, 94.6, 3.9), (18.5, -63.4, 89.0, 2.9), (25, -65.6, 80.6, 1.2)]
        lo = [(0, -69.9, 96.0, 5.6), (7, -69.8, 95.4, 5.6), (13.5, -69.1, 92.4, 4.9), (19, -67.7, 87.4, 3.1), (25, -66.2, 80.4, 1.1)]
    b((0, -82 if WOMAN else -81, 104), (15, 4.0, 5), k=8, mode=CARVE)                       # dip under the lower lip
    t(up, k=6.0)
    t(lo, k=6.0)
    # eyelids: open the shell between the two edges
    U, L = spline(UPPER, 10), spline(LOWER, 10)
    n = 80
    ui, li = (np.array([np.interp(np.linspace(0, 1, n), np.linspace(0, 1, len(C)), C[:, c]) for c in (0, 1)]).T for C in (U, L))
    return ui, li


# The line between the lips: dips under the cupid's bow, lifts, then turns down
# into the corners.
LIP_X, LIP_Y = np.linspace(0, 25, 26), None
_q = spline([(0, -65.5, 0), (5.5, -64.5, 0), (11.5, -64.0, 0), (18.5, -64.9, 0), (25, -66.3, 0)], 20)
LIP_Y = np.interp(LIP_X, _q[:, 0], _q[:, 1])

# Other men from the same sculpt: soft pushes (centre, reach, move), mm, both
# sides alike. TEO_FACE picks one; A is the sculpt as it stands.
FACES = {
    "A": [],
    "B": [((50, -70, 22), (22, 30, 34), (-1.8, 1.2, 0)), ((34, -88, 56), (34, 28, 36), (-1.5, 1.6, -0.6)), ((0, -100, 92), (26, 20, 28), (0, 2.0, -2.6)),      # the one in the game: an ordinary, light jaw and chin
          ((24, 16, 92), (24, 9, 18), (0, 0.3, 0.9)), ((0, -12, 108), (9, 11, 16), (0, 0, 1.6)), ((0, -30, 110), (17, 11, 18), (0.9, 0, 0.6))],
    "C": [((52, -62, 18), (20, 26, 34), (-2.6, 1.0, 0)), ((42, -44, 58), (16, 18, 24), (-1.6, 0, -2.2)), ((0, -100, 88), (34, 22, 34), (0, -3.4, 1.0)),      # lean: long nose, hollow cheeks
          ((0, -30, 112), (13, 12, 16), (0, -1.6, 2.6)), ((0, -10, 106), (9, 13, 14), (0, 0, 1.9)), ((44, -14, 66), (14, 10, 18), (1.0, 0.5, 0.8))],
}


HER = [  # soft pushes, as in FACES: her upper lip and chin are shorter than the sculpt's, her jaw closes in sooner
    ((0, -64, 90), (40, 20, 40), (0, 2.2, 0)), ((0, -104, 70), (60, 24, 60), (0, 4.6, 0)), ((50, -66, 18), (24, 30, 36), (-1.5, 1.5, 0)),
    ((25, -65, 84), (15, 12, 24), (-0.2, 1.9, 0)),                           # the corners of her mouth lift a little
    ((33, -61, 80), (7.5, 15, 16), (0.2, 0, 2.3)),                             # and the cheek runs smoothly into them, with no dent beside the mouth
    ((0, -30, 109), (12, 11, 15), (0, -0.4, -1.6)), ((9, -38, 98), (6, 6, 9), (-0.8, 0, 0)), ((0, -98, 86), (17, 13, 18), (0, 0.6, -1.5)),      # a shorter nose, a lighter chin
    ((38, -88, 45), (20, 18, 30), (-1.6, 1.4, 0)),                           # and a slimmer jaw beside it
]


HER_B = [  # MARA_FACE=B (A is her first face): quieter lips on a flatter mouth, a finer nose tip
    ((0, -71, 98), (21, 6, 15), (0, 1.7, -2.3)), ((0, -59, 99), (21, 6, 15), (0, 0, -1.0)),          # the lips stand less far out, the lower a little behind the upper
    ((0, -78.5, 94), (17, 5, 14), (0, 0, 1.2)),                                                        # and the dip under them is shallower
    ((19, -53, 91), (10, 9, 14), (0, 0, -1.6)),                                                        # no pad beside the philtrum
    ((25, -57, 88), (8, 9, 14), (0, 0, -0.9)),                                                         # the slope from lip to cheek has no shelf
    ((9.8, -39.5, 99), (4.6, 4.5, 8), (-0.7, 1.7, 0)), ((0, -37, 106), (4.5, 5, 8), (0, -0.2, 0)),     # the wings' rims arch up and round off: the nose was cut straight across underneath
    ((9.5, -26.5, 103), (5, 6, 7), (-0.8, 0, -0.2)),                                                 # a dip between the tip and the wing
]


HER_C = [  # MARA_FACE=C, on top of B
    ((0, -64, 96), (18, 13, 20), (0, 0, -1.7)), ((25, -69, 85), (6, 6, 12), (0, 0, 1.5)),              # the mouth sits back, and the lower lip runs out into the cheek where it broke off
    ((0, -55.5, 99), (17, 5, 14), (0, 0, -0.6)), ((0, -73, 96), (17, 4, 14), (0, 0.9, -0.5)),        # no roll above the upper lip, a slimmer lower one
    ((0, -65, 97), (5, 4, 12), (0, 0.7, 0)), ((25, -65, 84), (9, 8, 16), (0, -0.6, 0.0)), ((0, -77, 92), (22, 5, 16), (0, 0, 1.0)),                                                         # level corners, no smirk
    ((12.5, -22, 100), (4, 6, 6), (-1.7, 0, 0)), ((9.5, -26.5, 103), (5, 6, 7), (0.5, 0, 0.1)), ((0, -27, 114), (8, 6, 9), (0, 0, -0.9)),      # the nose was widest above its wings, which set the tip off like a block
    ((30, -15, 86), (13, 5.5, 12), (0, 0, 1.4)),                                                       # half the hollow under the eye
]


HER_D = [  # MARA_FACE=D, on top of C: at the mouth her jaw was 100 mm wide, three quarters of her cheekbones; it is 94 now, nearer the seven tenths usual in women
    ((48, -65, 26), (28, 30, 48), (-3.2, 0.6, 0)), ((24, -92, 76), (13, 14, 20), (-1.6, 0.4, 0)),
    ((0, -73, 96), (19, 4.5, 14), (0, 1.0, -0.6)), ((0, -56.5, 98), (18, 4, 14), (0, -0.4, -0.2)),        # slimmer lips, mostly the lower
]


HER_E = [  # MARA_FACE=E, on top of D: only the lids. The crease is half as deep, and the hollow under the brow shallower
    ((24, 6.8, 91), (5.5, 1.7, 8), (0, 0, 0.45)), ((32, 7.9, 91), (5.5, 1.7, 8), (0, 0, 0.6)), ((40, 6.3, 86), (5.5, 1.7, 8), (0, 0, 0.5)), ((32, 10.5, 88), (15, 4, 9), (0, 0, 0.7)),
]


HER_G = [  # MARA_FACE=G: the lips of A again, on the mouth of F (as far back, as level): what B, C and D took off them, and a little more on the upper one
    ((0, -71, 98), (21, 6, 15), (0, -1.3, 1.5)), ((0, -59, 99), (21, 6, 15), (0, 0, 0.7)),
    ((0, -73, 96), (18, 4.3, 14), (0, -1.9, 1.3)), ((0, -57.5, 98), (19, 5, 14), (0, 2.7, 2.1)), ((0, -65, 97), (5, 4, 12), (0, -0.6, 0)),
]


def another(V, ball=False):
    if WHO: return people.eyes(people.pushes(settled(V), WHO["face"], seam()), WHO["face"], ball)      # one of the street's people: their own face over his or hers
    return settled(V)


def seam():
    """Where the base's lips meet: x, height."""
    x = np.linspace(0, 27, 28); S = settled(np.column_stack([x, np.interp(x, LIP_X, LIP_Y), 97 - 0.02 * x * x])); return S[:, 0], S[:, 1]


def settled(V):
    """Teo's face, or Mara's."""
    out = V.copy()
    if WOMAN:
        for at, reach, move in HER + HER_B * FACE_B + HER_C * FACE_C + HER_D * FACE_D + HER_E * FACE_E + HER_G * FACE_G:
            for s in ((1,) if at[0] == 0 else (1, -1)):
                q = (V - np.array(at) * [s, 1, 1]) / reach; out += np.exp(-(q * q).sum(1))[:, None] * (np.array(move, float) * [s, 1, 1])
        if FACE_B:                                                              # the tip was as wide in front as at the wings: it now tapers
            t = np.clip((V[:, 2] - 97) / 16, 0, 1); out[:, 0] -= V[:, 0] * 0.24 * t * t * (3 - 2 * t) * np.exp(-((V[:, 1] + 31) / 11) ** 2)
        return out
    for at, reach, move in FACES["B" if WHO else os.environ.get("TEO_FACE", "A")]:
        for s in ((1,) if at[0] == 0 else (1, -1)):
            q = (V - np.array(at) * [s, 1, 1]) / reach
            m = np.tile(np.array(move, float) * [s, 1, 1], (len(V), 1))
            if at[0] == 0: m[:, 0] *= np.tanh(V[:, 0] / 8)
            out += np.exp(-(q * q).sum(1))[:, None] * m
    return out


EYE_GROW = 0.20 if WOMAN else 0.08      # an eye is the same size in everyone, so in a smaller head it takes more room


def eye_room(P, s):
    """How much the eye on side s, its lids and lashes are grown here: 0.08 at the eye, fading out before the brow and the nose."""
    return EYE_GROW * np.exp(-(((P - EYE * [s, 1, 1]) / [27, 20, 26]) ** 2).sum(-1) ** 2)


def warp(V, ball=False):
    """What makes him one man and not a mirror: small bends, all under 2 mm."""
    V = another(np.asarray(V, float), ball)
    x, y, z = V.T.copy()
    face = 1 / (1 + np.exp(-(z - 55) / 9))
    low = np.exp(-((y + 36) / 26) ** 2)
    out = V.copy()
    for s in (1, -1):                                                                        # lifelike eye size (28 mm corner to corner): ball, lids and lashes grow together
        out += (V - EYE * [s, 1, 1]) * [1, 1, 0.35] * eye_room(V, s)[:, None]
    out[:, 0] += face * (0.6 * low * np.exp(-(x / 22) ** 2) + 0.9 * np.exp(-((y + 100) / 22) ** 2))         # nose and chin off line
    out[:, 1] += face * (0.5 * np.exp(-((y - 16) / 11) ** 2) * np.tanh(x / 14)                               # one brow higher
                         - 0.25 * (not FACE_C) * np.exp(-((y + 65) / 9) ** 2) * np.tanh(x / 12)                              # mouth tilts
                         + 0.5 * np.exp(-(y / 9) ** 2) * np.tanh(x / 14))
    out[:, 0] += 0.8 * np.exp(-((y + 70) / 30) ** 2) * np.exp(-((x - 58) / 18) ** 2)                         # left jaw a touch wider
    return out


def ear(s):
    """The ear, lying in its own plane, tipped back and out from the head."""
    O = np.array([69.6, 2.0, -9.0])
    back, up, out = np.array([0.25, -0.06, -0.96]), np.array([0.10, 0.985, -0.14]), None
    back /= np.linalg.norm(back)
    up = up - back * (up @ back); up /= np.linalg.norm(up)
    out = np.cross(up, back) * -1.0
    if out[0] < 0: out = -out
    P = lambda a, u, o, r: (*(O + back * a + up * u + out * o), r)     # noqa: E731  (backwards, up, outwards)
    T = np.column_stack([out, up, back])                                  # thin, tall, deep
    s.ball(O + back * 10 + up * 4 + out * 0.6, (4.0, 28.5, 18), k=5, turn=T)                                    # the plate it is made from
    s.tube([P(2, 3, 4, 2.4), P(-1, 14, 4.5, 2.8), P(3, 26, 4.5, 3.0), P(12, 32.5, 4.8, 3.2), P(21, 29, 5, 3.2), P(26, 18, 5, 3.0),
            P(26, 5, 4.5, 2.7), P(22, -8, 4, 2.5), P(16, -18, 3, 2.8)], k=2.6)                                        # helix
    s.ball(O + back * 8 + up * -22.5 + out * 2.0, (3.4, 7.6, 6.6), k=6, turn=T)                                 # lobe
    s.tube([P(10, 22, 3.5, 2.0), P(16, 12, 5.0, 2.8), P(17.5, 0, 5.5, 3.0), P(13.5, -11, 4.8, 2.8), P(9, -15, 4.5, 2.8)], k=3)  # antihelix
    s.tube([P(4, 13, 2.6, 1.6), P(11, 13, 3.6, 2.0), P(16, 10, 4.6, 2.4)], k=3)
    s.ball(O + back * -1.5 + up * -6 + out * 5.0, (3.0, 6.4, 4.2), k=3, turn=(0, 25, 0))                              # tragus
    s.ball(O + back * 7.5 + up * -1 + out * 6.6, (6.4, 10.0, 7.2), k=3.5, mode=CARVE, turn=T)               # the bowl
    s.ball(O + back * 11.5 + up * 22 + out * 6.6, (2.6, 4.6, 5.8), k=3, mode=CARVE, turn=T)
    s.tube([P(20, 24, 7.4, 1.3), P(21.8, 13, 8.0, 1.7), P(21.4, 0, 7.6, 1.5), P(18, -10, 6.8, 1.0)], k=2.4, mode=CARVE)  # groove inside the rim


def neck(s):
    b, t = s.ball, s.tube
    if WOMAN:                                                              # slim, smooth, no Adam's apple
        t([(0, -40, -20, 41), (0, -80, -17, 41), (0, -120, -15, 43.5), (0, -160, -17, 47), (0, -205, -22, 54)], k=20)
        t([(58, -24, -26, 5.5), (47, -60, -14, 8), (34, -105, 3, 8), (20, -150, 20, 6.5), (10, -182, 31, 5)], k=28)
        t([(0, -108, 36, 13), (0, -124, 29, 13.5), (0, -145, 25, 13.5), (0, -180, 24, 12)], k=26)
        t([(17, -20, -62, 10), (20, -44, -60, 11.5), (25, -104, -54, 15), (50, -160, -46, 18), (98, -190, -40, 18)], k=36)
        return
    t([(0, -40, -20, 44), (0, -80, -16, 46), (0, -120, -12, 50), (0, -160, -14, 54), (0, -205, -20, 60)], k=20)
    t([(60, -24, -26, 6), (50, -60, -13, 9.5), (37, -105, 7, 10), (22, -150, 26, 8.5), (11, -182, 37, 6.5)], k=26)  # sternomastoid
    t([(0, -108, 42, 15), (0, -124, 35, 15), (0, -145, 31, 15), (0, -180, 30, 14)], k=24)                      # windpipe
    b((0, -132, 44), (6, 8, 7), k=10)                                                                                    # Adam's apple
    t([(18, -20, -62, 11), (22, -44, -60, 13), (28, -104, -54, 19), (56, -160, -46, 24), (104, -188, -40, 24)], k=34)   # trapezius


def creases(V, F):
    """Folds and edges worked into the skin."""
    k = Skin(V, F)
    L = k.line
    k.dab((26.5, -65.5, 87), 3.5, -0.4)                                                                           # the corner tucks in
    L([(0, -56.6, 107, 1.3, -0.05), (4.8, -55.6, 107, 1.3, -0.22), (13, -58.2, 102, 1.3, -0.16), (19.5, -62.3, 95, 1.2, -0.06), (25, -65.3, 90, 0.8, 0)])   # raised lip border
    L([(0, -45.5, 106, 3.0, 0.25), (0, -55, 106, 3.2, 0.45)], both=False)                                          # philtrum
    L([(4.0, -45, 105, 2.0, -0.1), (4.8, -54.5, 106, 2.2, -0.35)])
    L([(14.6, -28.0, 100, 1.4, 0.3), (17.0, -33, 97, 1.6, 0.8), (16.6, -38.5, 96, 1.6, 0.9), (13.8, -42, 98, 1.6, 0.35)])   # behind the wing
    y_ = 0.35 if WOMAN else 1.0                                                                                    # a young woman's folds are only just there
    L([(19, -37, 95, 3.4, 0.15 * y_), (24, -45, 92, 4.6, 0.30 * y_), (29.5, -56, 87, 5.0, 0.22 * y_), (32, -66, 82, 5.0, 0.0)])   # smile fold
    L([(0, -80, 104, 6.0, 0.4), (12, -79, 101, 6, 0.3), (20, -76, 94, 4, 0.2)])                                # under the lower lip
    if not WOMAN: L([(0, -94, 101, 2.4, 0.2), (0, -102, 101, 3.2, 0.25), (0, -108, 98, 2.4, 0.1)], both=False)                  # faint cleft
    L([(18.5, 4.0, 87, 1.2, 0.0), (24, 6.8, 91, 1.2, 0.9), (32, 7.9, 91, 1.2, 1.2), (40, 6.3, 86, 1.2, 1.0), (47, 1.9, 78, 1.2, 0.6), (53, -3, 72, 1.6, 0.0)])  # lid crease
    L([(17, -5, 86, 1.6, 0.3), (22, -12.0, 87, 3.0, 0.45 * y_), (30, -16.0, 87, 3.4, 0.25 * y_), (38, -17, 83, 3.0, 0.1 * y_)])   # tear trough
    L([(17.0, -2.0, 86, 1.1, 0.5), (19, -1.6, 86, 1.0, 0.2)])                                                  # inner corner
    if WOMAN: return k.done()
    # what thirty-odd years leave: faint lines on the brow, beside and under the eyes
    for y, d in ((40, 0.08), (49, 0.10), (59, 0.06)):
        L([(-37, y + 1.5, 100, 1.5, 0.0), (-24, y - 0.6, 104, 1.5, d), (-8, y + 1.2, 106, 1.5, 0.7 * d), (9, y + 0.6, 106, 1.5, d), (25, y - 1.0, 104, 1.5, 0.8 * d), (38, y + 1.2, 100, 1.5, 0.0)], both=False)
    for y0, y1, d in ((2.5, 7.0, 0.08), (-1.5, -1.0, 0.09), (-5.0, -8.5, 0.07)):
        L([(55, y0, 70, 0.8, 0.0), (59, 0.5 * (y0 + y1), 66, 0.8, d), (65, y1, 58, 0.8, 0.0)])
    L([(20, -9.5, 87, 0.8, 0.0), (28, -12.4, 88, 0.8, 0.22), (38, -11.6, 85, 0.8, 0.18), (46, -8, 78, 0.8, 0.0)])
    L([(7, 12, 98, 1.0, 0.0), (7.6, 18, 99, 1.0, 0.07), (6.6, 25, 100, 1.0, 0.0)])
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
        gap = np.minimum(gap, 4.2 * np.clip((x + 15.2) / 8.0, 0, None) ** 0.85 - np.abs(y + 1.9) - 0.6 * (x < -15.2))      # the inner corner narrows to a point, where the side of the nose would end it square
        gap = np.where(z < 0, -10, gap)
        cut = np.maximum(np.maximum(-gap, EYE_R - 4 - r), r - 17.5)                                # negative in the opening
        shell = r - (EYE_R + 0.15)                                           # the eyeball's own room
        sub = d[np.ix_(jx, iy, ix)]
        kk = 1.1
        a, bb = -sub, np.minimum(cut, shell)
        hh = np.maximum(kk - np.abs(a - bb), 0) / kk
        d[np.ix_(jx, iy, ix)] = -(np.minimum(a, bb) - hh ** 3 * kk / 6)
    return d


CARUNCLE = [(lid(-66, -7.8, 15.9), 2.0), (lid(-61, -7.0, 14.8), 2.3), (lid(-58, -3.0, 14.2), 1.8), (lid(-56, -8.0, 13.7), 2.3), (lid(-52, -2.0, 12.9), 1.7), (lid(-51, -7.0, 12.6), 2.0), (lid(-46, -3.0, 11.6), 1.3), (lid(-46, -10.5, 11.6), 1.3)]     # the pink flesh that fills the inner corner up to the lids, and the fold where it meets the eye


def caruncle(d, ax):
    X, Y, Z = ax
    for at, r in CARUNCLE:
        for s in (1, -1):
            g = [np.where(np.abs(A - c) < r + 3)[0] for A, c in zip((X, Y, Z), at * [s, 1, 1])]; x, y, z = np.meshgrid(*[A[i] for A, i in zip((X, Y, Z), g)], indexing="ij")
            q = np.sqrt((x - at[0] * s) ** 2 + (y - at[1]) ** 2 + (z - at[2]) ** 2) - r; g = np.ix_(*g); a = d[g]
            h = np.maximum(1.8 - np.abs(a - q), 0) / 1.8; d[g] = np.minimum(a, q) - h ** 3 * 0.3
    return d


def mouth_cut(d, ax):
    """Parts the lips by a hair and hollows the mouth behind them."""
    X, Y, Z = ax; jx, iy, iz = np.where(np.abs(X) < 32)[0], np.where(np.abs(Y + 64) < 26)[0], np.where((Z > 38) & (Z < 116))[0]
    x, y, z = np.meshgrid(X[jx], Y[iy], Z[iz], indexing="ij"); a = np.abs(x)
    line = np.interp(a, LIP_X, LIP_Y)
    half = 0.50 * np.clip(1 - (a / 24.6) ** 6, 0, 1) - np.clip((a - 23.6) / 2.0, 0, 1)      # wide enough for the grid right up to the corner, and no groove past it
    slit = np.maximum(np.abs(y - line) - half, 74 - z)
    q = np.sqrt((x / 23.5) ** 2 + ((y + 65) / 14.5) ** 2 + ((z - 70) / 21.5) ** 2); room = (q - 1) * 14
    cut = np.minimum(slit, room); g = np.ix_(jx, iy, iz); sub = d[g]; kk = 0.8
    hh = np.maximum(kk - np.abs(-sub - cut), 0) / kk
    d[g] = -(np.minimum(-sub, cut) - hh ** 3 * kk / 6)
    return d


def settle(P):
    """Evens out the skin beside the chin. The dip under the lower lip belongs to the middle of the face; the sculpt's ran on
    out to the jaw, 8 mm deep with the chin standing over it, and in the sun it was a dark patch beside the mouth."""
    from scipy.ndimage import gaussian_filter, map_coordinates
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]; Z0, top, n = 22.0, -50, 55; th, r = np.degrees(np.arctan2(x, z - Z0)), np.hypot(x, z - Z0)
    i = np.where((y > top - n) & (y < top) & (th < 80) & (z > Z0))[0]; a, c = (top - y[i]).astype(int), th[i].astype(int)      # the face unrolled: a row each mm down, a column each degree round
    M = np.zeros((n, 80)); np.maximum.at(M, (a, c), r[i]); D = np.zeros_like(M)
    for q in range(80):                                                        # down each column: a string pulled tight from the cheek to the jaw
        col = M[:, q]; hull = []
        for k in np.where(col > 0)[0]:
            while len(hull) > 1 and (col[hull[-1]] - col[hull[-2]]) * (k - hull[-2]) <= (col[k] - col[hull[-2]]) * (hull[-1] - hull[-2]): hull.pop()
            hull.append(k)
        if hull: D[:, q] = np.where(col > 0, np.interp(np.arange(n), hull, col[hull]) - col, 0)
    ramp = lambda v, lo, hi: (lambda t: t * t * (3 - 2 * t))(np.clip((v - lo) / (hi - lo), 0, 1))                       # noqa: E731
    q = np.arange(80.0); down = top - np.arange(float(n))[:, None]
    D = gaussian_filter(D * (0.22 + 0.78 * ramp(q, 9, 24)) * (1 - ramp(q, 40, 60)) * ramp(down, -103, -95), (3.0, 3.5), mode="nearest")      # little of it in the middle, where the dip is his own, and none under the jaw
    d = 0.72 * map_coordinates(D, [top - y[i] - 0.5, th[i] - 0.5], order=1, mode="nearest") * ramp(r[i], M[a, c] - 6, M[a, c] - 3)      # (the skin, not the mouth behind it)
    d *= 1 - ramp(y[i] + 0.25 * np.maximum(th[i] - 16, 0), -79, -66) * (1 - ramp(th[i], 24, 46))                                                            # the lips stay as they are
    Q = P.copy(); s = 1 + d / np.maximum(r[i], 1); Q[i, 0] *= s; Q[i, 2] = Z0 + (P[i, 2] - Z0) * s; print("filled beside the chin: up to %.1f mm" % d.max())
    return Q


def main(out, h=0.8, lo=(-100, -195, -112), hi=(100, 124, 134)):
    t0 = time.time()
    d, ax = grid(lo, hi, h)
    d = as_distance(base(*ax), h)
    s = build(); ui, li = eyes_and_mouth(s); ear(s); neck(s)
    evaluate(d, *lo, h, 0, *s.packed())
    d = mouth_cut(caruncle(lid_cut(d, ax, lo, h, ui, li), ax), ax)
    d[:, 0, :] = np.maximum(d[:, 0, :], 1.0)
    V, F = surface(d, lo, h)
    P = creases(settle(relax(V, F)), F)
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
