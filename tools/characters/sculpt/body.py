"""Teo's body, sculpted from nothing: trunk, then muscle by muscle, hands and feet.

    python body.py out.npz [grid mm]      (head.npz beside it is added if given as a third argument)

Sizes come from the same 37 measured men as the head (ANSUR II): stature
1800, shoulders 417 between the bone tips and 495 over the muscle, chest 283
wide, waist 306, hips 337, crotch 878, knee 506, hand 196 x 88, foot 276 x
101. Floor is y = 0. He stands with his arms 40 degrees out, the pose the
skin is bound in.
"""
import math
import sys
import time

import numpy as np

import head
from person import WOMAN
from field import CARVE, Sculpt, Skin, as_distance, evaluate, grid, relax, surface

EYES = 1684.0                          # the head's own zero, above the floor
U = np.array([0.643, -0.766, 0.0])     # down the arm
N = np.array([0.766, 0.643, 0.0])      # out of the arm's outer side (the back of the hand)
Z = np.array([0.0, 0.0, 1.0])          # forward (the thumb side)
SHOULDER = np.array([171.0, 1443.0, -24.0] if WOMAN else [184.0, 1441.0, -22.0])
WRIST = 565.0
NAILS, JOINTS = [], {}                 # filled by hand() and muscles(): (middle, axes, radii); finger joints by name

TRUNK = np.array([                     # y, front, back, half width, widest at z, squareness front, back
    [1560,  78, -112, 150, -20, 2.2, 2.3],
    [1400,  86, -115, 145, -20, 2.2, 2.3],
    [1323, 101, -117, 141, -14, 2.3, 2.4],
    [1250, 100, -108, 137, -10, 2.4, 2.4],
    [1180,  95,  -99, 134,  -6, 2.4, 2.4],
    [1096,  88,  -95, 139,  -4, 2.3, 2.4],
    [1040,  85, -100, 147,  -8, 2.2, 2.3],
    [ 960,  80, -112, 155, -10, 2.2, 2.2],
    [ 890,  74, -116, 158, -10, 2.2, 2.2],
    [ 700,  70, -110, 150, -10, 2.2, 2.2]], float)

if WOMAN:                              # the ribs narrow to a waist above the navel, then widen to the hips
    TRUNK = np.array([
        [1560,  62,  -98, 128, -20, 2.2, 2.3],
        [1400,  70, -103, 128, -20, 2.2, 2.3],
        [1323,  83, -107, 131, -14, 2.2, 2.3],
        [1250,  83,  -99, 125, -10, 2.2, 2.3],
        [1185,  80,  -88, 116,  -6, 2.2, 2.3],
        [1140,  79,  -84, 113,  -4, 2.2, 2.3],
        [1096,  83,  -89, 122,  -4, 2.2, 2.3],
        [1040,  85, -103, 142,  -8, 2.2, 2.3],
        [ 960,  79, -118, 160, -10, 2.2, 2.2],
        [ 890,  73, -122, 172, -10, 2.2, 2.2],
        [ 700,  66, -112, 158, -10, 2.2, 2.2]], float)


class Slim:
    """Passes shapes on to a sculpt, drawn in along the limb they sit on: her arms and legs are Teo's anatomy at her sizes."""
    def __init__(self, s, by): self.s, self.by = s, by
    def ball(self, at, radii, **k):
        p, q = self.by(np.asarray(at, float)); self.s.ball(p, np.broadcast_to(np.asarray(radii, float), 3) * q, **k)
    def tube(self, pts, **k):
        out = []
        for p in pts: at, q = self.by(np.asarray(p[:3], float)); out.append((*at, p[3] * q))
        self.s.tube(out, **k)
    def plane(self, *a, **k): self.s.plane(*a, **k)


ARM = ([-40, 0, 90, 200, 300, 380, 500, 570], [0.92, 0.94, 0.95, 0.96, 0.98, 0.98, 1.03, 1.02])      # how much thinner than his, down the arm
LEG = ([0, 70, 200, 330, 420, 505, 600, 760, 900], [0.97, 1.02, 1.05, 1.08, 1.08, 1.06, 1.07, 1.13, 1.14])      # and up the leg: only the thighs are fuller


def limb(p):
    t = (p - SHOULDER) @ U
    if p[0] > 150 and t > -45 and p[1] > 700:
        axis = SHOULDER + U * t; k = np.interp(t, *ARM); return axis + (p - axis) * k, k
    k = np.interp(p[1], *LEG); x = np.interp(p[1], [0, 95, 500, 900], [101, 100, 94, 98]); was = np.interp(p[1], [0, 95, 500, 900], [107, 107, 100, 98])
    return np.array([x + (p[0] - was) * k, p[1], (p[2] + 8) * k - 8 if p[1] > 95 else p[2] * 0.97]), k      # the knees come in under wider hips


def torso_woman(s):
    """Smooth over the muscle, from the collarbones to the hips."""
    b, t = s.ball, s.tube
    t([(0, 1444, -36, 44), (90, 1449, -36, 42), (142, 1441, -29, 37), (174, 1430, -24, 31)], k=36)               # the shoulder girdle
    b((62, 1366, 52), (62, 46, 30), k=40, turn=(-10, 28, 8))
    t([(74, 1376, 46, 28), (116, 1392, 28, 26), (158, 1405, 2, 20)], k=36)                                       # chest running out to the arm
    t([(66, 1398, 56, 20), (70, 1350, 70, 32), (72, 1306, 76, 43)], k=34)                                        # breast: a slope from above, full below
    b((72, 1297, 80), (55, 48, 42), k=16)
    t([(14, 1480, 30, 6.5), (55, 1489, 28, 5.5), (102, 1491, 6, 5.5), (146, 1483, -22, 6.5), (172, 1468, -31, 7)], k=20)   # collarbone
    t([(20, 1640, -60, 11), (24, 1580, -54, 15), (50, 1524, -46, 18), (96, 1494, -40, 18), (140, 1474, -37, 16)], k=36)      # trapezius
    b((80, 1392, -80), (50, 72, 22), k=40, turn=(8, -20, 10))                                                    # shoulder blade
    t([(22, 1450, -78, 24), (74, 1436, -76, 23), (122, 1430, -58, 22)], k=36)
    t([(115, 1370, -48, 24), (107, 1290, -46, 21), (92, 1200, -50, 18), (74, 1110, -62, 13)], k=40)              # lats
    t([(28, 1420, -80, 20), (29, 1290, -78, 20), (30, 1170, -62, 20), (30, 1080, -62, 19), (26, 990, -84, 15)], k=34)   # beside the spine
    b((30, 1200, 68), (32, 80, 14), k=34); b((28, 1080, 68), (34, 56, 16), k=34)                                 # belly, one soft plane
    t([(108, 1078, 2, 20), (122, 1030, -2, 24), (126, 990, 4, 20)], k=44)                                        # over the hip bone
    b((110, 1030, 34), (11, 20, 12), k=36)


def trunk(X, Y, Zz):
    from scipy.interpolate import PchipInterpolator
    o = np.argsort(TRUNK[:, 0]); y = np.clip(Y, 700, 1560)
    fr, ba, ha, mi, pf, pb = (PchipInterpolator(TRUNK[o, 0], TRUNK[o, c])(y).astype(np.float32)[None, :, None] for c in range(1, 7))
    x = np.abs(X)[:, None, None] / ha
    z = Zz[None, None, :] - mi
    ahead = z > 0
    z = np.where(ahead, z / (fr - mi), -z / (mi - ba))
    p = np.where(ahead, pf, pb)
    g = (x ** p + z ** p) ** (1 / p)
    end = np.maximum(np.maximum(Y - 1370, 0) / 125, np.maximum(955 - Y, 0) / 85)[None, :, None]
    return ((g ** 2.3 + end ** 2.3) ** (1 / 2.3) - 1).astype(np.float32)


def A(t, f=0.0, o=0.0, r=None):
    """On the arm: t mm down from the shoulder joint, f forward, o outward."""
    p = SHOULDER + U * t + Z * f + N * o
    return tuple(p) if r is None else (*p, r)


def torso(s):
    b, t = s.ball, s.tube
    # ---- chest, shoulders, neck
    t([(0, 1440, -34, 52), (100, 1446, -34, 50), (154, 1435, -26, 44), (188, 1425, -22, 38)], k=34)              # the shoulder girdle
    b((66, 1356, 66), (70, 52, 36), k=34, turn=(-10, 28, 8))                                               # chest muscle
    t([(80, 1370, 58, 34), (124, 1388, 38, 32), (170, 1403, 8, 25)], k=34)                                 # running out to the arm
    t([(16, 1480, 37, 8), (60, 1488, 34, 7), (110, 1490, 10, 7), (158, 1482, -20, 8), (186, 1466, -30, 9)], k=22)   # collarbone
    t([(22, 1640, -60, 13), (28, 1580, -54, 19), (56, 1524, -46, 24), (104, 1490, -40, 22), (152, 1470, -36, 19)], k=34)      # trapezius over the shoulder
    b((88, 1392, -88), (54, 74, 24), k=36, turn=(8, -20, 10))                                              # shoulder blade
    t([(24, 1450, -86, 28), (80, 1436, -84, 27), (132, 1428, -62, 26)], k=34)                              # upper back
    t([(128, 1370, -50, 31), (122, 1290, -48, 28), (109, 1200, -56, 24), (86, 1110, -70, 16)], k=36)       # lats
    t([(30, 1420, -92, 24), (32, 1290, -92, 24), (34, 1170, -78, 25), (34, 1080, -76, 23), (28, 990, -90, 16)], k=30)   # beside the spine
    for y, r in ((1262, 23), (1213, 23), (1163, 23)):
        b((31, y, 82), (31, r + 3, 15), k=19)                                                                  # stomach
    b((30, 1090, 76), (30, 54, 14), k=22)
    t([(114, 1100, 8, 28), (121, 1054, 4, 25), (120, 1020, 12, 17)], k=40)                                # flank over the hip bone
    b((118, 1030, 32), (11, 20, 12), k=30)                                                                 # hip bone
    for i in range(4):
        t([(110 + 4 * i, 1296 - 26 * i, 58 - 6 * i, 7), (128 + i, 1310 - 26 * i, 24 - 4 * i, 8)], k=26)   # ribs' finger muscles


def muscles(s):
    if WOMAN: torso_woman(s); s = Slim(s, limb)
    else: torso(s)
    b, t = s.ball, s.tube
    # ---- upper arm
    t([A(0, 0, 0, 40), A(150, -2, 0, 35), A(300, -4, 0, 31)], k=24)
    t([A(-34, -4, 7, 17), A(20, -2, 16, 27), A(85, 0, 15, 24.5), A(150, 2, 11, 9)], k=20)                   # deltoid, outer
    t([A(-26, 26, 2, 16), A(30, 28, 9, 22), A(90, 20, 18, 18), A(145, 6, 16, 8)], k=16)                   # front
    t([A(-26, -28, 3, 16), A(30, -30, 9, 21), A(90, -20, 18, 18), A(145, -4, 16, 8)], k=16)               # back
    t([A(70, 14, -6, 14), A(130, 24, -4, 23), A(190, 27, -2, 26.5), A(245, 20, -1, 18), A(292, 10, -2, 8)], k=11)     # biceps
    t([A(50, -22, -14, 18), A(130, -29, -12, 25.5), A(200, -25, -8, 21), A(270, -20, -2, 11)], k=13)         # triceps, long
    t([A(90, -20, 12, 16), A(150, -22, 16, 20), A(210, -20, 12, 14), A(275, -20, 4, 10)], k=11)            # triceps, outer
    t([A(180, 2, 18, 13), A(240, 6, 18, 14), A(290, 6, 10, 9)], k=11)                                      # brachialis
    b(A(302, -31, 0), (11, 13, 11), k=11)                                                                  # elbow point
    # ---- forearm
    t([A(300, -2, 0, 31), A(400, 0, 0, 26), A(500, 0, 0, 21), A(570, 0, 0, 20)], k=18)
    t([A(228, 10, 22, 9), A(290, 16, 28, 17), A(345, 18, 24, 20), A(430, 14, 13, 13), A(545, 16, 5, 9)], k=13)      # thumb-side muscle
    t([A(292, -2, -24, 14), A(350, 4, -22, 23), A(420, 4, -14, 19), A(500, 2, -8, 12), A(565, 2, -8, 9)], k=13)     # flexors
    t([A(300, -18, 20, 12), A(370, -16, 15, 19), A(450, -12, 9, 14), A(560, -8, 7, 10)], k=12)             # extensors
    t([A(305, -28, -4, 8), A(430, -21, -5, 8), A(560, -17, 4, 9)], k=10)                                   # ulna
    b(A(556, -21, 9), (8.5, 8.5, 8.5), k=8)                                                                # wrist bump
    # ---- hips and legs
    b((78, 930, -70), (74, 84, 56), k=44, turn=(12, -12, 0))                                               # glute
    b((122, 985, -30), (40, 60, 48), k=34)                                                                 # outer hip
    t([(92, 915, -8, 76), (99, 780, -2, 64), (100, 640, 4, 48), (100, 520, 4, 43)], k=30)
    t([(98, 940, 48, 14), (99, 800, 57, 28), (100, 680, 53, 27), (100, 575, 44, 15)], k=18)                # rectus
    t([(138, 880, 6, 26), (140, 760, 14, 33), (131, 640, 18, 28), (122, 555, 26, 13)], k=18)               # vastus, outer
    t([(74, 720, 34, 20), (69, 615, 30, 26), (76, 545, 34, 15)], k=15)                                     # teardrop
    t([(42, 885, -4, 30), (56, 780, -10, 34), (74, 640, -16, 20)], k=24)                                   # adductors
    t([(104, 860, -48, 34), (122, 740, -44, 28), (132, 610, -36, 16), (130, 490, -24, 8)], k=18)           # hamstrings
    t([(80, 800, -50, 30), (72, 680, -44, 24), (70, 570, -34, 13), (74, 480, -20, 8)], k=16)
    b((100, 508, 45), (22, 27, 13), k=12)                                                                  # kneecap
    b((76, 500, 12), (22, 34, 28), k=16); b((125, 498, 10), (20, 34, 28), k=16)
    t([(100, 478, 42, 9), (100, 438, 38, 10), (97, 400, 32, 8)], k=12)                                     # tendon to the shin
    t([(100, 480, 4, 38), (101, 350, 0, 31), (106, 200, -12, 23), (109, 95, -20, 24)], k=22)
    t([(92, 420, 28, 9), (96, 300, 22, 9), (101, 170, 8, 9), (94, 95, -8, 10)], k=10)                      # shin bone
    t([(118, 440, 14, 15), (121, 350, 14, 19), (116, 240, 6, 14), (102, 120, 2, 8)], k=13)
    t([(78, 480, -22, 14), (75, 390, -36, 29), (84, 300, -36, 21), (100, 200, -46, 8), (107, 80, -58, 8.5)], k=14)   # calf, inner
    t([(124, 480, -20, 13), (126, 405, -32, 25), (120, 320, -36, 18), (110, 210, -46, 8), (107, 80, -58, 8.5)], k=14)  # outer
    b((87, 90, -14), (10, 14, 13), k=12); b((133, 76, -24), (9, 14, 12), k=12)                             # ankles
    # ---- foot
    b((107, 34, -42), (31, 36, 33), k=30)
    t([(107, 170, -50, 9), (107, 100, -58, 9), (107, 50, -62, 14)], k=22)                                  # heel cord into the heel
    t([(106, 66, -16, 34), (98, 55, 30, 30), (92, 36, 80, 24), (88, 24, 120, 21)], k=22)
    t([(118, 40, -10, 27), (130, 27, 50, 20), (142, 20, 100, 16)], k=20)
    t([(108, 50, 30, 24), (112, 32, 90, 20), (112, 24, 122, 17)], k=18)
    toes = [((84, 20, 128, 16), (81, 17, 160, 13.5), (83, 15, 188, 13)), ((107, 22, 136, 10.5), (106, 20, 162, 9), (106, 11, 190, 8.6)),
            ((123, 20, 131, 10), (122, 18, 155, 8.5), (121, 10, 180, 8.2)), ((137, 17, 122, 9.5), (136, 15, 144, 8), (134, 9.5, 168, 8)),
            ((150, 14, 110, 9.5), (149, 12.5, 130, 8), (146, 9, 153, 8))]
    for i, p in enumerate(toes):
        t(p, k=6 if i == 0 else 3.6)
        q = np.array(p[2]); b(q[:3] + [0, 0.62 * q[3], 2], (0.74 * q[3], 2.2, 0.72 * q[3]), k=0.8, turn=(16, 0, 0))   # nail
        at = q[:3] + [0, 0.62 * q[3], 2]; at, f = limb(at) if WOMAN else (at, 1.0)
        NAILS.append((at, np.eye(3), (0.74 * q[3] * f, 2.2, 0.72 * q[3] * f)))
    b((58, 2, 40), (30, 19 if WOMAN else 17, 46), k=18, mode=CARVE)                                                         # arch
    s.plane((0, 0, 0), (0, -1, 0), k=7)
    # ---- hollows
    if WOMAN:
        b = s.s.ball
        b((0, 1489, 40), (11, 12, 10), k=20, mode=CARVE); b((84, 1518, 0), (32, 11, 14), k=26, mode=CARVE, turn=(0, 20, 0)); b((178, 1302, -10), (16, 38, 24), k=30, mode=CARVE)
        return
    b((0, 1489, 46), (12, 12, 11), k=20, mode=CARVE)                                                       # notch between the collarbones
    b((92, 1518, 4), (34, 11, 15), k=26, mode=CARVE, turn=(0, 20, 0))                                      # above the collarbone
    b((195, 1300, -8), (18, 40, 26), k=30, mode=CARVE)                                                     # armpit


def hand(s):
    """The left hand, hanging: l down the hand, a toward the thumb, d out of its back."""
    O = SHOULDER + U * WRIST
    l_ax = U * 0.985 - N * 0.17; l_ax /= np.linalg.norm(l_ax)
    d_ax = np.cross(l_ax, Z); d_ax *= np.sign(d_ax @ N)
    wide, thick = (0.93, 0.87) if WOMAN else (1.0, 1.0)                                                    # a slimmer hand, just as long
    P = lambda l, a, d, r=None: tuple(O + l_ax * l + Z * a * wide + d_ax * d * wide) + (() if r is None else (r,))      # noqa: E731
    if WOMAN: s = Slim(s, lambda p: (p, thick))
    T = np.column_stack([l_ax, d_ax, Z])
    b, t = s.ball, s.tube
    t([P(-30, 0, 0, 20), P(0, 0, 0, 20), P(25, 0, 0, 18)], k=14, flat=(d_ax, 0.82))
    b(P(0, 6, 0), (20, 15, 24), k=14, turn=T)
    fingers = [(94, 27, (48, 28, 22), 8.5, 3), (99, 7, (53, 33, 23), 8.7, 0.5), (93, -13, (49, 31, 23), 8.2, -2), (83, -31, (38, 23, 20), 7.2, -6)]
    for i, (L, a, bones, r, fan) in enumerate(fingers):
        t([P(6, a * 0.42, 1, 11), P(L * 0.55, a * 0.80, 1.0, 9.6), P(L, a, -0.5, r + 0.8)], k=8)          # bone of the palm
        b(P(L - 1, a, 5.2), (8.5, r * 0.80, r * 0.74), k=4, turn=T)                                         # knuckle
        q, ang, pts = np.array([L, a, 0.0]), 0.0, []
        for j, (n, bend) in enumerate(zip(bones, (5 + 1.5 * i, 9 + i, 5))):
            ang += math.radians(bend)
            way = np.array([math.cos(ang), math.sin(math.radians(fan)), -math.sin(ang)])
            up = np.array([math.sin(ang), 0, math.cos(ang)])
            r0, r1 = r * (1.0, 0.93, 0.86)[j], r * (0.95, 0.89, 0.80)[j]
            JOINTS["f%d-%d" % (i + 2, j + 1)] = np.array(P(*q))
            e = q + way * (n - (r1 if j == 2 else 0))
            t([P(*q, r0 * 0.98), P(*(q * 0.5 + e * 0.5), r0 * 0.96), P(*e, r1)], k=5)
            b(P(*(q * 0.5 + e * 0.5 - up * r0 * 0.30)), (n * 0.44, r0 * 0.80, r0 * 0.88), k=6,             # soft pad under each bone
              turn=np.column_stack([T @ np.array([way[0], way[2], way[1]]), T @ np.array([up[0], up[2], 0]), Z]))
            if j < 2:
                b(P(*(e + up * r1 * 0.22)), (r1 * 1.0, r1 * 0.76, r1 * 0.84), k=7, turn=T)                # joint
            else:
                R = np.column_stack([T @ np.array([way[0], way[2], way[1]]), T @ np.array([up[0], up[2], 0]), Z])
                b(P(*(e - way * 1.0 + up * r1 * 0.72)), (r1 * 1.12, 2.0, r1 * 0.86), k=0.7, turn=R)        # nail
                NAILS.append((np.array(P(*(e - way * 1.0 + up * r1 * 0.72))), R, (r1 * 1.12 * thick, 2.0 * thick, r1 * 0.86 * thick)))
                JOINTS["f%d-4" % (i + 2)] = np.array(P(*e))
            q = e
    # thumb
    for j, q in enumerate(((14, 14, -4), (60, 46, -14), (93, 59, -19), (116, 67, -23))): JOINTS["f1-%d" % (j + 1)] = np.array(P(*q))
    t([P(14, 14, -4, 11.5), P(38, 32, -10, 11.8), P(60, 46, -14, 10.6)], k=11)
    t([P(60, 46, -14, 10.4), P(78, 53, -17, 9.0), P(93, 59, -19, 9.5)], k=5)
    t([P(93, 59, -19, 9.3), P(106, 64, -21, 9.2), P(117, 67.5, -23, 7.2)], k=4)
    R = np.column_stack([l_ax * 0.92 + Z * 0.30 - d_ax * 0.2, Z * 0.75 + d_ax * 0.62 - l_ax * 0.1, np.cross(l_ax, Z * 0.75 + d_ax * 0.62)])
    b(P(110, 70.5, -16.5), (8.6, 2.2, 7), k=0.7, turn=R)
    NAILS.append((np.array(P(110, 70.5, -16.5)), R, (8.6 * thick, 2.2 * thick, 7 * thick)))
    b(P(42, 27, -13), (31, 14, 17), k=12, turn=T)                                                         # ball of the thumb
    t([P(56, 40, -11, 7), P(74, 34, -7, 7)], k=13)                                                        # web
    b(P(46, -25, -11), (34, 12, 13), k=12, turn=T)                                                        # heel of the hand
    b(P(82, 0, -9), (12, 9, 34), k=9, turn=T)                                                             # pads under the fingers
    b(P(58, 2, -20), (28, 9, 15), k=11, mode=CARVE, turn=T)                                               # hollow of the palm
    return P, d_ax


def creases(V, F, P):
    k = Skin(V, F); L = k.line
    if WOMAN: return creases_woman(k, P)
    L([(0, 1440, 90, 7, 1.0), (0, 1360, 98, 10, 1.9), (0, 1300, 100, 8, 1.6), (0, 1200, 100, 7, 1.8), (0, 1110, 90, 6, 1.4), (0, 1060, 86, 6, 0)], both=False)  # breastbone, midline
    L([(0, 1430, -115, 14, 0.0), (0, 1360, -118, 13, 1.6), (0, 1260, -118, 12, 2.0), (0, 1140, -100, 12, 2.0), (0, 1060, -98, 12, 1.8), (0, 1000, -110, 12, 0.0)], both=False)       # spine
    L([(0, 1000, -118, 9, 0.0), (0, 960, -128, 7, 5), (0, 920, -125, 5, 9), (0, 880, -115, 5, 7)], both=False)
    L([(10, 1318, 104, 9, 0.0), (50, 1304, 104, 9, 1.6), (95, 1314, 84, 10, 1.5), (126, 1348, 58, 11, 0.0)])                                                   # under the chest
    L([(14, 1290, 104, 9, 0.0), (52, 1240, 98, 11, 1.5), (90, 1186, 78, 13, 0.0)])                                                                            # rib arch
    L([(66, 1270, 92, 9, 0.0), (63, 1160, 92, 9, 1.3), (57, 1090, 86, 10, 0.8), (40, 1010, 78, 11, 0)])                                                       # edge of the stomach muscle
    L([(130, 1040, 40, 12, 0.0), (96, 990, 66, 12, 1.6), (54, 935, 72, 12, 0.0)])                                                                             # groin line
    L([(14, 875, -100, 9, 0), (60, 852, -100, 9, 3.6), (110, 860, -80, 11, 1.8), (145, 885, -50, 12, 0)])                                                      # under the glute
    k.dab((0, 1094, 90), 6.5, -8.5, both=False); k.dab((0, 1094, 90), 14, 2.2, both=False)                                                                    # navel
    k.dab((74, 1326, 100), 10, 0.7); k.dab((74, 1326, 100), 3.4, 1.8)
    L([(*P(2, -16, -14), 1.4, 0.2), (*P(3, 4, -17), 1.4, 1.1), (*P(2, 20, -14), 1.4, 0.2)])     # wrist
    L([(*P(84, 34, -10), 1.6, 0.4), (*P(66, 26, -16), 1.6, 1.3), (*P(40, 8, -18), 1.6, 1.3), (*P(12, 6, -16), 1.6, 0.4)])                                     # round the thumb
    L([(*P(84, 30, -10), 1.5, 0.8), (*P(74, 8, -16), 1.5, 1.2), (*P(66, -26, -16), 1.5, 0.3)])
    L([(*P(84, -42, -8), 1.5, 0.8), (*P(80, -16, -16), 1.5, 1.2), (*P(92, 8, -12), 1.5, 0.4)])
    for a, a0, l1 in ((27, 10, 92), (7, 4, 97), (-13, -4, 91), (-31, -10, 82)):                                                                               # tendons over the hand
        L([(*P(20, a0, 16), 2.2, 0), (*P(l1 * 0.6, a * 0.75, 14), 2.0, -0.9), (*P(l1 - 4, a, 14), 2.4, -0.5)])
    return k.done()


def creases_woman(k, P):
    L = k.line
    L([(0, 1430, 76, 8, 0.4), (0, 1360, 84, 11, 1.2), (0, 1300, 84, 9, 1.0), (0, 1200, 84, 9, 0.9), (0, 1130, 84, 7, 0.8), (0, 1070, 84, 6, 0)], both=False)
    L([(0, 1430, -108, 14, 0.0), (0, 1360, -110, 13, 1.4), (0, 1260, -106, 12, 2.0), (0, 1140, -86, 12, 2.6), (0, 1060, -92, 12, 2.0), (0, 1000, -106, 12, 0.0)], both=False)
    L([(0, 1000, -118, 9, 0.0), (0, 960, -128, 7, 5), (0, 920, -125, 5, 9), (0, 880, -115, 5, 7)], both=False)
    L([(14, 875, -100, 9, 0), (60, 850, -100, 9, 3.0), (110, 858, -80, 11, 1.5), (145, 885, -50, 12, 0)])
    L([(126, 1040, 36, 12, 0.0), (92, 990, 60, 13, 0.9), (54, 935, 68, 12, 0.0)])
    k.dab((0, 1096, 84), 5.5, -7.0, both=False); k.dab((0, 1096, 84), 13, 1.8, both=False)
    L([(*P(2, -16, -14), 1.4, 0.2), (*P(3, 4, -17), 1.4, 0.9), (*P(2, 20, -14), 1.4, 0.2)])
    L([(*P(84, 34, -10), 1.6, 0.4), (*P(66, 26, -16), 1.6, 1.1), (*P(40, 8, -18), 1.6, 1.1), (*P(12, 6, -16), 1.6, 0.4)])
    L([(*P(84, 30, -10), 1.5, 0.7), (*P(74, 8, -16), 1.5, 1.0), (*P(66, -26, -16), 1.5, 0.3)])
    L([(*P(84, -42, -8), 1.5, 0.7), (*P(80, -16, -16), 1.5, 1.0), (*P(92, 8, -12), 1.5, 0.4)])
    for a, a0, l1 in ((27, 10, 92), (7, 4, 97), (-13, -4, 91), (-31, -10, 82)):
        L([(*P(20, a0, 16), 2.2, 0), (*P(l1 * 0.6, a * 0.75, 14), 2.0, -0.4), (*P(l1 - 4, a, 14), 2.4, -0.25)])
    return k.done()


def tape(d, ax, lo, h):
    """Runs a tape round her and prints real millimetres beside the survey's averages (85 women)."""
    from scipy.spatial import ConvexHull
    from person import REAL
    from scipy.ndimage import map_coordinates
    def ring(origin, a, b, reach):                                        # the slice through origin spanned by a and b, its hull's length
        g = np.arange(-reach, reach, 1.0); u, v = np.meshgrid(g, g, indexing="ij"); p = np.asarray(origin) + u[..., None] * a + v[..., None] * b
        from scipy.ndimage import label
        q = map_coordinates(d, [(p[..., i] - lo[i]) / h for i in range(3)], order=1, mode="nearest") < 0; m, _ = label(q); q = m == m[len(g) // 2, len(g) // 2]; pts = np.argwhere(q); hull = ConvexHull(pts)
        return hull.area * REAL, np.ptp(pts[:, 0]) * REAL
    X_, Z_ = np.array([1.0, 0, 0]), Z
    rows = [("neck", (0, 1555, -12), X_, Z_, 80, 320), ("chest", (0, 1303, -10), X_, Z_, 160, 888), ("under bust", (0, 1232, -5), X_, Z_, 160, 0), ("waist, narrowest", (0, 1140, 0), X_, Z_, 160, 0), ("waist at navel", (0, 1096, 0), X_, Z_, 170, 786),
            ("hips", (0, 925, -15), X_, Z_, 200, 971), ("thigh", (96, 840, -5), X_, Z_, 92, 576), ("knee", (94, 505, 5), X_, Z_, 80, 0), ("calf", (96, 380, -10), X_, Z_, 80, 357), ("ankle", (101, 120, -25), X_, Z_, 70, 211),
            ("upper arm", A(170), N, Z_, 70, 282), ("forearm", A(350), N, Z_, 60, 255), ("wrist", A(545), N, Z_, 45, 155)]
    for n, o, a, b, reach, want in rows: print("  %-17s %4.0f round, %3.0f wide   survey %s" % (n, *ring(o, a, b, reach), want or "-"))


def main(out, h=2.0, head_file=None):
    t0 = time.time()
    s = Sculpt(); muscles(s); s.origin = np.array([0, EYES, 0]); head.neck(s); s.origin = np.zeros(3)
    P, _ = hand(s)
    from scipy.ndimage import gaussian_filter
    parts, lo, hi = {}, (0, -4, -190), (720, 1600, 215)
    d, ax = grid(lo, hi, h)
    d = as_distance(trunk(*ax), h)
    d = evaluate(np.concatenate([d[1:2], d[1:]]), *lo, h, 0, *s.packed())
    d = np.concatenate([d[:0:-1], d])                                       # the right half
    X = np.concatenate([-ax[0][:0:-1], ax[0]]); ax = [X, ax[1], ax[2]]; lo = (X[0], *lo[1:])
    # skin and fat lie over the muscle: soften it everywhere but the hands, feet, neck and joints
    along = (np.abs(X)[:, None] - SHOULDER[0]) * U[0] + (ax[1][None, :] - SHOULDER[1]) * U[1]
    step = lambda v, a, b: np.clip((v - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((v - a) / (b - a), 0, 1))     # noqa: E731
    y = ax[1][None, :]
    fat = step(y, 110, 260) * (1 - step(y, 1490, 1540)) * (1 - 0.55 * np.exp(-((y - 505) / 55) ** 2))
    arm = (np.abs(X)[:, None] > 200)
    fat = np.where(arm & (y > 700), fat * (1 - 0.5 * np.exp(-((along - 300) / 40) ** 2)) * (1 - step(along, 400, 545)), fat)
    soft = gaussian_filter(d, (11.0 if WOMAN else 7.5) / h) - (3.6 if WOMAN else 2.2)
    d += fat[:, :, None].astype(np.float32) * (0.9 if WOMAN else 0.8) * (soft - d)
    V, F = surface(d, lo, h)
    V = creases(relax(V, F, 4), F, P)
    F = F[(V[F, 1] < 1558).any(1)]
    parts.update(body_v=V, body_f=F)
    # the numbers, against the survey
    def girth(y, x1):
        j = int((y - lo[1]) / h); sl = d[np.abs(ax[0]) < x1, j, :]
        inside = sl < 0
        xs = ax[0][np.abs(ax[0]) < x1][inside.any(1)]; zs = ax[2][inside.any(0)]
        return 2 * xs.max() if len(xs) else 0, np.ptp(zs) if len(zs) else 0
    print("body %.0f s, %d vertices" % (time.time() - t0, len(V)))
    if head_file:
        D = np.load(head_file)
        for n in ("head", "eyel", "eyer"):
            v, f = D[n + "_v"].copy(), D[n + "_f"]
            if n == "head": f = f[(v[f, 1] > -128).any(1)]
            parts[n + "_v"], parts[n + "_f"] = v + [0, EYES, 0], f
    for n in [n for n in parts if n.endswith("_v")]: parts[n] = parts[n] - [0, EYES, 0]
    np.savez(out, **parts)
    for name, y, x1 in (("chest", 1323, 160), ("waist", 1096, 200), ("hip", 932, 200)):
        print(name, "wide %.0f deep %.0f" % girth(y, x1))
    if WOMAN: tape(d, ax, lo, h)


if __name__ == "__main__":
    main(sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 2.0, sys.argv[3] if len(sys.argv) > 3 else None)
