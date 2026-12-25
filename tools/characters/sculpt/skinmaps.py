"""Teo's skin, painted texel by texel onto the game mesh: colour, normals and
AO/roughness, taken from the full sculpt (millions of triangles) and from
where each spot is on the body. No photos: every pore, freckle and shaved
hair comes from the functions below.

    python skinmaps.py head.npz body.npz game.npz outfolder [size]
"""
import math
import os
import sys
import time

import numpy as np
from scipy.spatial import cKDTree

import body as B
import face
import groom
from bake import Chart, cells, mix, noise, occlusion, unit
from field import Sculpt, normals, sewn
from groom import smooth
from head import EYE, LOWER, UPPER
import people
from person import FACE_C, FACE_D, FACE_E, FACE_F, FACE_G, WHO, WOMAN

EYES = B.EYES
SHORT = bool(WHO) and (WHO["hair"]["style"] == "crop" or WHO["hair"]["style"] == "coils" and WHO["hair"]["length"] < 10)       # hair the scalp shows through
LOCS = bool(WHO) and WHO["hair"]["style"] == "locs"; LOOSE = bool(WHO) and WHO["hair"]["style"] in ("locs", "curls", "coils")      # cords and curls: their shade is broken up and moves, so little of it is painted; and nobody combed a parting into them
CHARTS = ["face", "scalp", "body", "limbs", "hands"]


class High:
    """The full sculpt, to look up the true surface near any spot."""
    def __init__(self, head, body):
        H, D = np.load(head), np.load(body)
        hv, bv = H["head_v"] + [0, EYES, 0], D["body_v"] + [0, EYES, 0]
        hn, bn = normals(hv, H["head_f"]), normals(bv, D["body_f"])
        hk, bk = hv[:, 1] > EYES - 152, bv[:, 1] < EYES - 146
        self.V = np.vstack([hv[hk], bv[bk]]); self.N = np.vstack([hn[hk], bn[bk]])
        self.R = np.vstack([(H["rest"] - H["head_v"])[hk], np.zeros((bk.sum(), 3))])          # to the unbent head
        self.pit = np.concatenate([self.hollow(hv, H["head_f"], hn)[hk], self.hollow(bv, D["body_f"], bn)[bk]])
        self.tree = cKDTree(self.V)

    @staticmethod
    def hollow(V, F, N):
        """How sunk each point is below its surroundings (mm): creases, corners of the eye."""
        import scipy.sparse as sp
        e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); n = len(V)
        A = sp.coo_matrix((np.ones(len(e), np.float32), (e[:, 0], e[:, 1])), (n, n)).tocsr(); A = A + A.T
        W = sp.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
        S = V.astype(np.float32)
        for _ in range(26): S = 0.5 * (S + W @ S)
        return ((S - V) * N).sum(1)

    def at(self, P, N):
        d, i = self.tree.query(P, k=6, workers=-1)
        w = 1 / (d + 0.08) ** 2 * np.clip((self.N[i] * N[:, None]).sum(2) + 0.1, 0.002, 1)
        w /= w.sum(1, keepdims=True); w = w[..., None]
        return unit((self.N[i] * w).sum(1)), (self.R[i] * w).sum(1), (self.pit[i] * w[..., 0]).sum(1)


def hands(A, back, onarm):
    """Folds across each finger joint and veins over the back of the hand, 0..1 each (A: the left side, mm)."""
    folds, veins = np.zeros(len(A)), np.zeros(len(A)); J = B.JOINTS; wob = 1.1 * (noise(A * 0.01, 26.0, 2, 121) - 0.5)
    for f in range(1, 6):
        for j, rows, wide in ((1, (-3.4, 0.6, 4.6), 0.55), (2, (-4.4, -2.0, 0.2, 2.5, 4.9), 0.60), (3, (-2.2, 0.0, 2.3), 0.45)):
            if f == 1 and j == 1: continue
            q = J["f%d-%d" % (f, j)]; way = unit((J["f%d-%d" % (f, j + 1)] - J["f%d-%d" % (f, j - 1 if j > 1 else j)])[None])[0]
            d = A - q; s = d @ way; r = np.linalg.norm(d - s[:, None] * way, axis=1); m = (r < 17) & (np.abs(s) < 9)
            if not m.any(): continue
            across = np.cross(way, B.N); across /= np.linalg.norm(across); t = d[m] @ across; reach = np.exp(-(t / (8.5 if j == 1 else 6.0)) ** 4) * (0.45 if j == 1 else 1.0)
            for k, at in enumerate(rows):                                                    # each fold bows round the joint, the middle ones deepest
                bow = at * (1 - 0.010 * t ** 2) + wob[m] + 0.5 * np.sin(t * 0.55 + k * 2.1 + f)
                folds[m] = np.maximum(folds[m], reach * (1 - 0.10 * abs(at)) * np.exp(-((s[m] - bow) / wide) ** 2))
    O = HAND(0, 0, 0); O, ax = np.array(O), np.array([np.array(HAND(*e)) - O for e in np.eye(3)]); u = (A - O) @ ax.T; m = (u[:, 0] > -45) & (u[:, 0] < 100) & (np.abs(u[:, 1]) < 50) & (back > 0) & (onarm > 0.5)
    for path in ([(-40, -14), (-12, -12), (16, -9), (40, -15), (62, -22), (82, -22)], [(16, -9), (34, 1), (56, -2), (78, -4)], [(-36, 16), (-6, 19), (22, 21), (46, 17), (70, 18), (86, 17)], [(34, 1), (46, 17)], [(40, -15), (58, -34), (72, -38)]):
        path = np.array(path, float); best = np.full(m.sum(), 1e9); g = u[m, :2] + 5.0 * np.column_stack([noise(A[m] * 0.01, 5.0, 2, 122), noise(A[m] * 0.01, 5.0, 2, 123)]) - 2.5
        for a, b in zip(path[:-1], path[1:]):
            e = b - a; t = np.clip((g - a) @ e / (e @ e), 0, 1); best = np.minimum(best, np.linalg.norm(g - a - t[:, None] * e, axis=1))
        ends = smooth(u[m, 0], -45, -20) * (1 - smooth(u[m, 0], 66, 88)); veins[m] = np.maximum(veins[m], ends * np.exp(-(best / 1.7) ** 2))
    return folds * smooth(back, 0.0, 0.6) * onarm, veins * smooth(back, 0.2, 0.7)


# ---- colour, pores, shine ---------------------------------------------------------
def paint(P, R, N, pit, chart):
    """P: where on the A-posed body (mm, floor 0); R: the same on the unbent head."""
    n = len(P); Q = (P * 0.01).astype(np.float64); H = R - [0, EYES, 0]
    head = smooth(P[:, 1], EYES - 175, EYES - 140) * (np.abs(P[:, 0]) < 130)
    m = groom.masks(H); m = {k: np.asarray(v * (head > 0), np.float32) for k, v in m.items()}
    lips, beard = m["lips"], m["beard"] * smooth(P[:, 1], EYES - 165, EYES - 118)
    if WHO: beard = beard * dict(none=0.0, stubble=1.0, full=2.4)[WHO.get("beard", {}).get("kind", "stubble")]
    ring = np.zeros(n, np.float32)
    if WHO and not WOMAN:                                                                  # the pink runs all the way into the corners, as far as the mouth opens
        gap = np.abs(H[:, 1] - face.lip_line(np.abs(H[:, 0]))); lips = np.maximum(lips, 0.85 * np.exp(-(gap / 1.7) ** 4) * smooth(np.abs(H[:, 0]), 13, 19) * (1 - smooth(np.abs(H[:, 0]), 22.5, 25.0)) * (H[:, 2] > 66) * (head > 0))
    if FACE_F:                                                                             # the upper lip's edge stands up and catches the sun: left the colour of skin, it drew a white bar over her mouth from a few steps away
        near = lambda up: np.asarray(groom.masks(H - [0, up, 0])["lips"] * (head > 0) * (H[:, 1] > -64), np.float32)      # noqa: E731
        lips = np.maximum(lips, 0.75 * near(1.2)); ring = np.maximum(near(2.6), 0.75 * near(4.2)) * (1 - lips)
    big, mid, fine = noise(Q, 2.2, 3, 1), noise(Q, 9.0, 4, 2), noise(Q, 45.0, 3, 3)
    T = (lambda his, hers: hers if WOMAN else his)                                                      # her colour beside his: lighter, warm, rosier lips
    c = mix(np.tile(np.float32(T([0.316, 0.170, 0.106], [0.385, 0.218, 0.146])), (n, 1)), T((0.362, 0.204, 0.130), (0.405, 0.234, 0.158)), smooth(big, 0.3, 0.7))
    c = mix(c, T((0.325, 0.162, 0.098), (0.392, 0.210, 0.138)), (0.55 - 0.25 * (head > 0)) * smooth(mid, 0.35, 0.75))
    # the rest of the body: joints redder and darker, palms and soles pale and pink
    x, y = np.abs(P[:, 0]), P[:, 1]
    along = (x - B.SHOULDER[0]) * B.U[0] + (y - B.SHOULDER[1]) * B.U[1]; out = (x - B.SHOULDER[0]) * B.N[0] + (y - B.SHOULDER[1]) * B.N[1]
    side = np.column_stack([np.sign(P[:, 0]), np.ones(n), np.ones(n)]); A = P * [1, 1, 1]; A[:, 0] = x
    back = (N * side) @ B.N                                                                   # + the back of the arm, - the palm
    onarm = smooth(along, 40, 90) * (x > 190) * (y < 1500)
    rough = np.zeros(n)
    c = mix(c, T((0.300, 0.140, 0.080), (0.365, 0.192, 0.120)), 0.40 * onarm * smooth(along, 230, 420) * smooth(back, -0.4, 0.6))     # sun on the forearms
    knuck = np.zeros(n)
    for k, q in B.JOINTS.items():
        if k[-1] != "4" and k != "f1-1": knuck = np.maximum(knuck, np.exp(-((np.linalg.norm(A - q, axis=1) - 7) / 5.5).clip(0) ** 2))
    knuck *= smooth(back, 0.1, 0.8) * onarm
    folds, veins = hands(A, back, onarm)
    c = mix(c, T((0.335, 0.120, 0.070), (0.395, 0.178, 0.116)), T(0.55, 0.40) * knuck)
    palm = onarm * smooth(along, 550, 575) * smooth(-back, 0.05, 0.55)
    c = mix(c, T((0.470, 0.235, 0.160), (0.54, 0.31, 0.23)), 0.75 * palm); c = mix(c, T((0.46, 0.165, 0.110), (0.52, 0.23, 0.17)), 0.35 * palm * smooth(mid, 0.35, 0.75))
    elbow = np.exp(-(np.linalg.norm(A - (B.SHOULDER + B.U * 302 - B.Z * 31), axis=1) / 24) ** 2)
    knee = np.exp(-(np.linalg.norm(A - [100, 508, 45], axis=1) / 34) ** 2)
    c = mix(c, T((0.255, 0.105, 0.062), (0.390, 0.200, 0.135)), 0.55 * np.clip(elbow + knee, 0, 1))
    nip = np.linalg.norm(A - [74, 1326, 100], axis=1)
    c = mix(c, (0.215, 0.080, 0.055), T(0.8, 0.0) * (1 - smooth(nip + 2.5 * mid, 10, 15)))
    sole = smooth(-N[:, 1], 0.3, 0.8) * (y < 40); c = mix(c, T((0.47, 0.25, 0.17), (0.54, 0.32, 0.24)), 0.7 * sole)
    nail, cuticle, tip = np.zeros(n), np.zeros(n), np.zeros(n)
    for q, ax, r in B.NAILS:
        l = (A - q) @ np.linalg.inv(np.asarray(ax)).T / np.asarray(r)
        rr = np.hypot(l[:, 0], l[:, 2]); on = (np.abs(l[:, 1]) < 2.6) * (l[:, 1] > -0.8); nail = np.maximum(nail, (1 - smooth(rr, 0.86, 0.98)) * on)
        cuticle = np.maximum(cuticle, np.exp(-((rr - 1.02) / 0.10) ** 2) * on); tip = np.maximum(tip, smooth(l[:, 0], 0.62, 0.74) * (rr < 0.98) * on)      # the skin's edge round it, the pale free end
    # the face
    under, eye, scalp, brow, blood = m["under"], m["eye"], m["scalp"], m["brow"], m["blood"]
    c = mix(c, T((0.385, 0.150, 0.092), (0.430, 0.190, 0.130)), blood * (0.38 + 0.40 * smooth(mid, 0.2, 0.8)))
    c = mix(c, T((0.22, 0.095, 0.075), (0.29, 0.148, 0.112)), (0.12 if FACE_C else 0.28) * under); c = mix(c, T((0.24, 0.10, 0.070), (0.31, 0.155, 0.108)), T(0.14, 0.20 if FACE_C else 0.35) * eye)
    c = mix(c, (0.180, 0.104, 0.078), 0.43 * beard * (0.90 + 0.2 * smooth(mid, 0.3, 0.7))); c = mix(c, T((0.070, 0.040, 0.029), (0.115, 0.066, 0.046)), T(0.72, 0.84 if FACE_F else 0.66) * brow)
    if FACE_E:                                                                             # no face is one tone: blood in the cheeks, nose, chin and ears, cooler where the skin is thin round the mouth and eyes
        ax, hy, hz = np.abs(H[:, 0]), H[:, 1], H[:, 2]; front = head * smooth(hz, 20, 50); blot = 0.80 + 0.40 * smooth(mid, 0.2, 0.8)
        flush = (0.31 if FACE_F else 0.40) * np.exp(-((ax - 36) / 19) ** 2 - ((hy + 31 - 0.25 * (ax - 36)) / 15) ** 2) + 0.46 * np.exp(-(ax / 14) ** 2 - ((hy + 33) / 8) ** 2) * (hz > 88) + 0.20 * np.exp(-(ax / 14) ** 2 - ((hy + 94) / 9) ** 2)
        c = mix(c, (0.435, 0.158, 0.112), np.clip(flush * blot, 0, 1) * front)
        cool = (0.45 if FACE_F else 0.75) * np.exp(-((ax / 27) ** 2 + ((hy + 65) / 15) ** 2) ** 2) * (1 - lips) * (hz > 60) + 0.85 * np.exp(-((ax - 32) / 19) ** 2 - ((hy + 4) / 13) ** 2) * (hz > 55) + 0.35 * smooth(-hy, 78, 100) * (1 - smooth(-hy, 108, 125))
        c = mix(c, c * np.float32([0.84, 0.93, 1.02]), np.clip(cool, 0, 1) * front)
        c = mix(c, (0.285, 0.142, 0.110), 0.42 * np.exp(-((ax - 32) / 15) ** 4 - ((hy - 5.5) / 4.2) ** 2) * front)                # the upper lids: thin, a shade darker than the brow above them
    spots = np.zeros(n)                                                                    # freckles and sun marks: small, few, each its own strength
    for scale, seed in ((7.5, 80), (12.0, 84), (17.0, 88)):
        a, _ = cells(Q, scale, seed); own = noise(Q, scale * 0.45, 1, seed)
        spots = np.maximum(spots, (1 - smooth(a, 0.05, 0.13)) * smooth(own, 0.42, 0.80))
    c = mix(c, (0.20, 0.085, 0.045), T(1.0, 0.85 if FACE_G else 0.55) * (0.42 + 0.22 * blood) * spots * (1 - palm) * (1 - lips))
    a, _ = cells(Q, 1.35, 90); mole = (1 - smooth(a, 0.012, 0.020)) * (1 - lips) * (1 - palm); c = mix(c, (0.075, 0.032, 0.020), T(0.85, 0.0) * mole)
    lipc = mix(np.tile(np.float32(T([0.262, 0.112, 0.084], [0.375, 0.128, 0.110])), (n, 1)), T((0.312, 0.140, 0.104), (0.425, 0.165, 0.140)), smooth(mid, 0.3, 0.7))
    if FACE_F: lipc = lipc * np.float32([0.99, 0.93, 0.96] if FACE_G else [0.86, 0.74, 0.76]); c = mix(c, (0.330, 0.150, 0.120) if FACE_G else (0.255, 0.112, 0.084), (0.45 if FACE_G else 0.75) * ring)
    c = c + (lipc - c) * lips[:, None]
    c = mix(c, T((0.330, 0.120, 0.098), (0.42, 0.185, 0.155)), 0.85 * m["pink"]); paint.pink = m["pink"]
    c = mix(c, T((0.46, 0.27, 0.17), (0.46, 0.285, 0.195)), 0.16 * smooth(fine, 0.3, 0.7))
    c = mix(c, T((0.56, 0.315, 0.245), (0.60, 0.34, 0.29)), 0.9 * nail); c = mix(c, (0.62, 0.47, 0.37), 0.75 * tip); c = mix(c, c * [0.50, 0.36, 0.33], 0.7 * cuticle)
    c = mix(c, c * [0.60, 0.42, 0.38], np.clip(pit / 1.1, 0, 1) * 0.55)                                 # blood shows where skin folds
    # pores and the net of fine lines between them, in mm of height
    w = Q + 0.012 * (np.column_stack([noise(Q, 30.0, 2, 20 + k) for k in range(3)]) - 0.5)
    p1, _ = cells(w, 105.0, 30); p2, _ = cells(w, 230.0, 40); _, net = cells(w, 150.0, 50); _, wide = cells(w, 62.0, 60)
    # pores: wide on the nose and the cheeks beside it, hardly there round the eyes
    hx, hy = np.abs(H[:, 0]), H[:, 1]; broad = np.clip(np.exp(-(hx / 15) ** 2 - ((hy + 28) / 19) ** 2) + (0.25 if FACE_G else 0.85) * np.exp(-((hx - 29) / 14) ** 2 - ((hy + 32) / 15) ** 2), 0, 1) * (H[:, 2] > 50) * head
    thin = np.clip(1.25 * np.exp(-((hx - 31) / 21) ** 2 - ((hy + 2) / 13) ** 2), 0, 1) * (H[:, 2] > 45) * head; p0, _ = cells(w, 68.0, 31); p3, _ = cells(w, 175.0, 32)
    pore = smooth(p1, 0.10, 0.42); pore = pore + (smooth(p0, 0.08, 0.40) - pore) * smooth(broad, 0.25, 0.75); pore = pore + (0.6 + 0.4 * smooth(p3, 0.1, 0.45) - pore) * smooth(thin, 0.2, 0.7); tiny = smooth(p2, 0.0, 0.5); net = smooth(net, 0.0, 0.12); wide = smooth(wide, 0.0, 0.10)
    onface = head * (1 - scalp)
    # pores seen as colour too: from a step away the light no longer finds them, the eye still does
    grain = noise(Q, 34.0, 3, 101); patch = noise(Q, 5.0, 3, 102); keep = (1 - lips) * (1 - nail) * (1 - palm)
    c = c * [0.985, 1.045, 1.13]                                                                    # less orange
    ruddy = noise(Q, 11.0, 4, 104) - 0.5; vein = smooth(noise(Q, 60.0, 2, 105), 0.52, 0.80) * blood
    c = c * (1 + (onface * keep)[:, None] * ((0.13 if FACE_G else 0.07) * ruddy[:, None] * [0.25, -1.0, -1.1] + 0.12 * vein[:, None] * [0.10, -1.0, -0.9]))      # blood near the surface comes and goes
    c = c * (1 - T(1.0, 1.05 if FACE_G else 0.55) * (0.20 * onface * (0.6 + 0.8 * blood) + 0.07) * (1 - pore) * keep)[:, None]
    c = c * (1 + keep * T(1.0, 0.95 if FACE_G else 0.5) * (0.36 - 0.17 * onface) * (grain - 0.5))[:, None] * (1 + (keep * T(1.0, 0.75 if FACE_G else 0.4) * (0.13 - 0.07 * onface) * (patch - 0.5))[:, None] * [0.55, 1.0, 1.15])
    c = mix(c, T((0.330, 0.205, 0.120), (0.405, 0.248, 0.160)), 0.30 * onface * smooth(H[:, 1], 22, 40) * keep)                     # the forehead: yellower
    deep = (0.70 + 0.30 * smooth(noise(Q, 9.0, 3, 120), 0.36, 0.68)) if FACE_G else 0.25 + 1.0 * smooth(noise(Q, 9.0, 3, 120), 0.36, 0.68)                                     # some patches open, some nearly closed
    # the face's sheet holds far finer marks than the neck's: they die away before the two meet, or a ragged step runs under the jaw
    close = smooth(H[:, 1] + 0.45 * np.clip(H[:, 2] - 50, 0, None), -113, -84); far = 1 - head * (1 - close) * 0.92
    hgt = onface * (pore * (0.32 + 0.34 * broad) * deep + 0.30 * tiny * (1 - 0.5 * thin) + 0.30 * net) * (1 - 0.35 * thin) + (1 - onface) * (0.75 * wide + 0.35 * net + 0.2 * tiny)
    hgt *= (1 - lips) * (1 - nail) * far * T(1.0, 0.82 if FACE_G else 0.62)                                              # finer skin
    hgt += lips * T(2.4, 0.90) * noise(Q * [T(110, 150) / 14, T(1.0, 1.6), 12 / 14], 14.0, 3, 70)                   # the creases across the lips: his deep, hers fine
    hgt += T(1.6, 1.6 * (1 - (0.80 if FACE_G else 0.65) * onface * close)) * noise(Q, 22.0, 4, 71) * (1 - nail) * (1 - onface * (0.35 + 0.35 * thin))
    hgt = hgt * (1 - 0.5 * folds) - 2.6 * folds + T(4.5, 1.2) * veins                                      # the knuckles' folds, the veins over the back of the hand
    c = mix(c, c * [0.62, 0.50, 0.48], 0.75 * folds); c = mix(c, c * [0.80, 0.95, 1.12], T(0.55, 0.25) * veins)
    # the forehead's own lines: shallow, broken, never quite level
    wave = H[:, 1] + 2.2 * np.sin(H[:, 0] / 19.0) + 5.0 * (noise(Q, 3.0, 2, 111) - 0.5) - 0.0022 * H[:, 0] ** 2
    fold = np.zeros(n)
    for at, deep in ((33.0, 0.7), (41.5, 1.0), (50.0, 0.8), (58.0, 0.5)): fold = np.maximum(fold, deep * (0.8 * np.exp(-((wave - at) / 2.3) ** 2) + 0.2 * np.exp(-((wave - at) / 0.9) ** 2)))
    fold *= T(1.0, 0.0) * onface * (H[:, 2] > 55) * (1 - smooth(np.abs(H[:, 0]), 30, 46)) * smooth(noise(Q, 4.0, 2, 112), 0.15, 0.65)
    hgt -= 2.1 * fold; c = c * (1 - 0.045 * fold)[:, None]
    # the shadow of each shaved hair under the skin: what stubble looks like once the hairs are finer than a pixel
    dot, _ = cells(Q, 88.0, 113); c = mix(c, (0.075, 0.052, 0.045), 0.55 * beard * (1 - smooth(dot, 0.10, 0.34)))
    hgt = hgt * (0.115 + 0.235 * onface * (0.45 + 0.55 * far)) + 0.30 * nail - 0.22 * cuticle
    rough = 0.55 + 0.22 * smooth(mid, 0.2, 0.8) + 0.34 * (noise(Q, 34.0, 3, 103) - 0.5) - (0.02 if FACE_G else -0.06 if FACE_F else 0.10) * lips + 0.16 * ring + 0.05 * (1 - head)
    oil = np.clip(np.exp(-(H[:, 0] / 16) ** 2) * (H[:, 1] > -48) * (H[:, 2] > 70) + 0.6 * np.exp(-((H[:, 1] - 45) / 22) ** 2) * (H[:, 2] > 60), 0, 1) * head
    rough -= 0.10 * oil; rough += 0.05 * (1 - pore) * onface; rough = rough * (1 - nail) + 0.30 * nail
    rough -= 0.22 * m["pink"]
    off = H * [1, 1, 1]; off[:, 0] = np.abs(off[:, 0]); off = np.linalg.norm(off - EYE, axis=1)               # the lids' wet edge against the eye: pink, and shaded by the lashes
    e = H * [1, 1, 1]; e[:, 0] = np.abs(e[:, 0]); e = e - EYE; az = np.degrees(np.arctan2(e[:, 0], e[:, 2])); el = np.degrees(np.arctan2(e[:, 1], np.hypot(e[:, 0], e[:, 2])))
    rim = np.exp(-((el - np.interp(az, *np.transpose(LOWER)) + 2.0) / 5.5) ** 2) * smooth(az, 5, 30) * (1 - smooth(az, 88, 102)) * (1 - smooth(off, 16.0, 18.0)) * head; paint.rim = rim; c = mix(c, T((0.205, 0.124, 0.100), (0.225, 0.135, 0.108)), 0.84 * rim)      # the outer half of the lower lid's rim, which faces the sky
    down = 1 - smooth(H[:, 1], -4.0, 0.0); edge = (1 - smooth(off, 13.0 + 0.3 * down, 14.6 + 0.5 * down)) * (H[:, 2] > 66) * head * (1 - m["pink"]); c = mix(c, T((0.220, 0.130, 0.106), (0.235, 0.138, 0.112)), 0.85 * edge); hgt = hgt * (1 - 0.8 * edge); rough = rough * (1 - edge) + 0.42 * edge
    ROOT, much = (0.013, 0.008, 0.006), 1.0
    if WHO:                                                                                    # one of the street's people: their own tone over the paint, less of it where skin is thin or keeps its pink
        g = people.tint(WHO); less = np.clip(1 - 0.10 * lips - 0.55 * wet_of(H, head) - 0.5 * m["pink"], 0.2, 1)[:, None]; c = c * g[None] ** less
        dark = float(np.clip(1.1 - g.mean(), 0, 1)); c = mix(c, c.mean(1, keepdims=True) * [1.52, 0.80, 0.68], 0.85 * dark * lips); c = mix(c, c * [0.50, 0.40, 0.40], lips * min(1.0, dark * 1.6))      # darker skin, browner lips
        if WHO["age"] > 50: c = mix(c, c * [0.72, 0.60, 0.55], np.clip((WHO["age"] - 50) / 25, 0, 1) * 0.38 * onface * smooth(noise(Q, 19.0, 2, 131), 0.77, 0.87))      # sun spots of a long life
        h = WHO["hair"]; ROOT = tuple(np.array(h["colour"]) * 0.30 * (1 + 3.0 * h["grey"])); much = 0.72 - 0.25 * h["grey"] if SHORT and WHO.get("scalp") != "marcus" else 0.95 - 0.35 * h["grey"]      # (those who share Marcus's scalp match it at the seam)
    c = mix(c, (0.060, 0.030, 0.024), 0.50 * edge * smooth(H[:, 1], 1.0, 4.0))                                    # the lashes' roots darken the upper edge
    if WHO and WHO["hair"]["style"] in ("coils", "crop"): c = mix(c, ROOT, much * scalp ** (1.5 if WOMAN else 1.0))                      # it stands up: seen from the front the skin between the hairs is dark right to the hairline
    elif LOCS: c = mix(c, ROOT, much * 0.92 * smooth(scalp, 0.05, 0.85))                                              # the scalp shows between the rows, and fades out in fine hairs
    else: c = mix(c, ROOT, much * (smooth(scalp, 0.10, 0.95) ** 1.2 if WHO and WHO["hair"]["style"] in ("bun", "pony") else 1) * (0.99 - 0.04 * m["side"] - 0.26 * m["burn"]) * scalp ** (0.55 + 1.45 * m["side"] * (1 - 0.6 * smooth(H[:, 1], 30, 62)) * (1 - 0.75 * m["corner"]) * (1 - 0.8 * m["fan"])))                                        # last, so no skin tone shows through the hair
    paint.cover = scalp ** 1.5 * head; rough = rough * (1 - paint.cover) + 0.96 * paint.cover                      # under the hair hardly any sky gets in, and the scalp doesn't shine through the partings
    paint.part = groom.parted(H) * head if WOMAN and not LOOSE and not (WHO and WHO["hair"]["style"] in ("bun", "pony")) else np.zeros(n); c = mix(c, (0.270, 0.156, 0.112), (0.36 if FACE_F else 0.14 if FACE_D else 0.34) * paint.part); paint.cover = paint.cover * (1 - (0.15 if FACE_D else 0.50) * paint.part)      # skin shows along her parting
    hole = np.abs(H - [0, 0, 0]); at, to = np.array([7.0, -41.0, 100.8]), np.array([6.3, -34, 100.4]); hole[:, 1] = H[:, 1]; hole[:, 2] = H[:, 2]      # up the nostrils it is dark
    k = np.clip(((hole - at) @ (to - at)) / ((to - at) @ (to - at)), 0, 1)[:, None]; hole = (1 - smooth(np.linalg.norm(hole - at - k * (to - at), axis=1), T(2.3, 1.7), T(3.5, 2.7))) * head; paint.hole = hole
    beneath = smooth(-H[:, 1], 35.5, 38.5) * (1 - smooth(-H[:, 1], 43.0, 46.0)) * (1 - smooth(np.abs(H[:, 0]), 11, 15)) * smooth(H[:, 2], 92, 96) * head; hgt = hgt * (1 - 0.8 * beneath)         # under the nose the skin is smooth
    q = np.abs(H - [0, 0, 0]); q[:, 1:] = H[:, 1:]; at, to = np.array([3.5, -40.5, 97.5]), np.array([10.5, -40.0, 95.5]); k = np.clip(((q - at) @ (to - at)) / ((to - at) @ (to - at)), 0, 1)[:, None]
    paint.sill = (1 - smooth(np.linalg.norm(q - at - k * (to - at), axis=1), 2.4, 6.0)) * head; c = mix(c, (0.150, 0.062, 0.046), T(0.45, 0.22) * paint.sill)      # the nostrils' back sill, under the nose: the shadow map is too coarse to keep the sun off it
    c = mix(c, T((0.045, 0.018, 0.014), (0.115, 0.046, 0.036)), T(0.90, 0.75) * hole); rough = rough * (1 - hole) + 0.85 * hole
    seam = np.exp(-((H[:, 1] - face.lip_line(np.abs(H[:, 0]))) / 0.7) ** 2) * (1 - smooth(np.abs(H[:, 0]), 21, 26)) * (H[:, 2] > 70) * head     # where the lips meet no light gets in: dark and dull
    wet = face.inside(H) * head * (1 - smooth(np.abs(H[:, 0]), 20.5, 24.5) * (np.abs(H[:, 1] - face.lip_line(np.abs(H[:, 0]))) < 4.5)); c = mix(c, (0.200, 0.050, 0.042), wet); hgt = hgt * (1 - wet) + 0.1 * wet * mid; rough = rough * (1 - wet) + 0.42 * wet
    c = mix(c, (0.050, 0.018, 0.015), 0.62 * seam * (1 - 0.85 * smooth(np.abs(H[:, 0]), 14, 24))); rough = rough * (1 - seam) + 0.90 * seam
    return np.clip(c, 0.004, 0.95), hgt, rough



def wet_of(H, head):
    return face.inside(H) * head


def strokes(c, idx, tree, hairs, colour, strength, n):
    """Draws short hairs into the colour: shaved stubble, the clipped sides, brow roots."""
    flat = c.reshape(-1, 3)
    pts = np.linspace(0, 1, 9)[None, :, None] * (hairs[:, -1] - hairs[:, 0])[:, None] + hairs[:, 0][:, None]
    d, j = tree.query(pts.reshape(-1, 3), workers=-1)
    ok = d < 1.0; px = np.unique(np.stack([np.repeat(np.arange(len(hairs)), 9)[ok], idx[j[ok]]], 1), axis=0)[:, 1]
    count = np.bincount(px, minlength=n * n); k = (1 - (1 - strength) ** count)[:, None]
    flat[:] = flat * (1 - k) + np.float32(colour) * k


def INK(usual, what):
    """The colour hairs are drawn into the skin with."""
    if not WHO: return usual
    h = {**WHO["hair"], **(WHO.get("beard", {}) if what == "beard" else {})}; return tuple(np.array(h["colour"]) * 0.45 * (1 + 2.2 * h.get("grey", 0)))


def main():
    global HAND
    a = sys.argv[1:]; size = int(a[4]) if len(a) > 4 else 2048
    t0 = time.time(); s = Sculpt(); B.muscles(s); HAND, _ = B.hand(s)                                            # nails and joints
    G = np.load(a[2]); V, T, UV, C = G["v"], G["t"], G["uv"].astype(np.float64), G["chart"]
    Nv = normals(V, T)
    if WOMAN: H, D = np.load(a[0]), np.load(a[1]); Nv = sewn(V, Nv, (H["head_v"], H["head_f"]), (D["body_v"], D["body_f"]), EYES, EYES - 149)
    high = High(a[0], a[1]); print("sculpt read %.0f s" % (time.time() - t0))
    aofile = a[2].replace(".npz", "-ao.npy")
    if os.path.exists(aofile) and len(np.load(aofile)) == len(V): ao = np.load(aofile)
    else: ao = occlusion(V, T, Nv); np.save(aofile, ao); print("occlusion %.0f s" % (time.time() - t0))
    H = np.load(a[0]); hairs, _ = groom.grow(H["rest"], H["head_v"], H["head_f"], scalp=30000)
    lift = lambda q: q + [0, EYES, 0]                                                                  # noqa: E731
    # skin under the edge of the hair is in its shade: how many hairs pass close over each spot
    over = lift(hairs["scalp"][0][..., :3]).reshape(-1, 3); near = V[:, 1] > EYES - 80; under = np.zeros(len(V))
    under[near] = 1 - np.exp(-cKDTree(over).query_ball_point(V[near], 5.0, return_length=True, workers=-1) / 26.0); print("hair shade %.0f s, mean %.2f" % (time.time() - t0, under[near].mean()))
    # and hair that hangs clear of the forehead still stands between it and the sky: how much of it lies up and out from each spot
    cast = np.zeros(len(V)); front = near & (V[:, 2] > 20); look = V[front] + Nv[front] * 7 + [0, 7, 0]
    cast[front] = 1 - np.exp(-cKDTree(over).query_ball_point(look, 8.5, return_length=True, workers=-1) / 55.0); print("cast shade %.0f s, mean %.2f" % (time.time() - t0, cast[front].mean()))
    os.makedirs(a[3], exist_ok=True)
    for ci, name in enumerate(CHARTS):
        if name not in os.environ.get("CHARTS", name).split(","): continue                          # CHARTS=face,scalp paints only those
        m = C == ci; k = Chart(V, T[m], UV[m], Nv, size); P = k.P
        hn, dr, pit = high.at(P, k.N)
        col, hgt, rough = paint(P, P + dr, hn, pit, name); tn = k.tangent(hgt, hn)
        if name in ("face", "scalp"): dim = np.clip(k.of(under), 0, 1) * (0.45 if SHORT else 0.22 if LOCS else 0.6 if LOOSE else 1.0) * (1 - 0.65 * paint.part) * (1 - 0.6 * (WHO["hair"].get("grey", 0) if WHO and WOMAN else 0)) * (np.clip(paint.cover, 0, 1) ** 0.8 if WHO and WHO["hair"]["style"] in ("bun", "pony") else 1); grey = col.mean(1, keepdims=True) * [1.24, 0.95, 0.81]; col = (col + (grey - col) * 0.60 * smooth(dim, 0, 0.6)[:, None]) * (1 - 0.78 * dim[:, None] ** 1.25); rough = rough * (1 - dim) + 0.96 * dim; paint.cover = np.maximum(paint.cover, dim)     # and it doesn't shine
        fall = np.clip(k.of(cast), 0, 1) * (0.35 if LOOSE else 1.0) * (1 - paint.cover) if name in ("face", "scalp") else np.zeros(len(P)); col = col * (1 - fall[:, None] * [0.47, 0.48, 0.485])
        if name == "face" and not WOMAN and not LOCS: col = col * (1 - 0.62 * (smooth(dim, 0.12, 0.62) * smooth(P[:, 2], 30, 50) * smooth(P[:, 0], 6, 28))[:, None])                 # in the notch over his left temple no sun gets in: without this, skin glares through the gap (all along the front it drew a straight line)
        img = k.image(col)
        shade = k.of(ao) * (1 - 0.35 * fall) * (1 - 0.65 * np.clip(pit / 0.9, 0, 1)) * (1 - 0.65 * paint.cover)
        shade = shade * (1 - 0.55 * paint.rim) * (1 - (0.30 if WOMAN else 0.80) * paint.sill)                                                 # that rim is a ledge under the lashes: less sun reaches it
        if name == "face":                                                                     # shut lips and the mouth behind them: no light
            q = P + dr - [0, EYES, 0]; lid = (1 - smooth(np.abs(q[:, 0]), 18.0, 24.0)) * (q[:, 2] > 60) * (np.abs(q[:, 1] + 65) < 12)
            eye = q * [1, 1, 1]; eye[:, 0] = np.abs(eye[:, 0]); ball = np.linalg.norm(eye - EYE, axis=1); shade = shade * (1 - 0.30 * (1 - smooth(ball, 13.6, 15.4)) * (q[:, 2] > 60))        # the lids' edges sit under brow and lash
            seam = np.exp(-((q[:, 1] - face.lip_line(np.abs(q[:, 0]))) / 1.4) ** 2); wasn = shade; shade = shade * (1 - 0.97 * lid * np.maximum(seam, face.inside(q)))
            if WOMAN:                                                                          # the backs of her lips are wet, dark red skin, not the shader's black: that fades in behind the teeth
                back = face.inside(q); mid_ = (1 - smooth(np.abs(q[:, 0]), 22.5, 25.0)) * (q[:, 2] > 56) * (np.abs(q[:, 1] + 65) < 14); near = np.maximum(seam, back) * mid_; front = smooth(q[:, 2], 58, 72)
                shade = np.maximum(shade, np.minimum(wasn, 0.62) * front * smooth(near, 0.0, 0.15)); shade = np.maximum(shade, 0.50 * front * smooth(near, 0.05, 0.4))
                ends = smooth(np.abs(q[:, 0]), 15, 22) * smooth(near, 0.15, 0.6); dark = np.maximum(np.maximum(0.80 * back, 0.55 * seam * lid * (1 - back)), 0.95 * ends)
                col = col * (1 - dark[:, None] * mid_[:, None] * [0.88, 1.0, 1.0]); rough = np.maximum(rough, 0.80 * np.maximum(back, ends) * mid_)
        if name == "face" and WOMAN:                                                           # her nostrils: soft shade that deepens into the hole, never the shader's flat black, and none of it round the wings
            low = (np.abs(q[:, 0]) < 22) & (q[:, 2] > 76) & (q[:, 1] < -24) & (q[:, 1] > -50); up = smooth(0.62 - shade, 0.0, 0.42) * low * (1 - smooth(np.abs(q[:, 0]), 10.5, 13.0)); up = np.maximum(up, paint.hole * low)
            shade = np.where(low, np.maximum(shade, 0.60 - 0.12 * up), shade); col = col * (1 - 0.90 * up[:, None] * [0.92, 0.97, 0.98])
        h = P + dr - [0, EYES, 0]; deep = (np.abs(h[:, 0]) < 40) & (h[:, 2] > 45) & (h[:, 1] < -18) & (h[:, 1] > -92) if name == "face" else np.zeros(len(P), bool)
        shade = np.where(deep, shade, np.maximum(shade, 0.48))                                 # under 0.45 the shader takes it for the inside of the mouth or a nostril: no crease of the ear, armpit or knuckle may go there
        if FACE_F and name in ("face", "scalp"): hid = smooth(paint.cover, 0.55, 0.85); shade = shade * (1 - hid) + np.minimum(shade, 0.23 + 0.04 * paint.part) * hid          # but under her hair it may: little sun gets down there, and a low one lit the whole parting white (under 0.2 it would turn the black of a mouth)
        if name == "face":
            # the lids' rims: the surface near the eyeball that doesn't face away from it. They sit in the shade of the nose, brow and lashes, which the
            # sun's shadow map (7 cm a pixel) can't show, so the paint keeps half the sun off; 0.25 stays above what the shader takes for the inside of the mouth
            e = q * [1, 1, 1]; e[:, 0] = np.abs(e[:, 0]); e = e - EYE; far = np.linalg.norm(e, axis=1); nn = k.N * np.column_stack([np.where(q[:, 0] < 0, -1, 1), np.ones(len(q)), np.ones(len(q))])
            ledge = (1 - smooth((nn * e).sum(1) / np.maximum(far, 1e-6), *((0.62, 0.93) if WOMAN else (0.45, 0.80)))) * (1 - smooth(far, *((18.3, 21.0) if WOMAN else (17.0, 19.5)))) * (q[:, 2] > 60)      # hers reaches over the rim's outer edge, which the sun picked out between the lashes
            az = np.degrees(np.arctan2(e[:, 0], e[:, 2])); el = np.degrees(np.arctan2(e[:, 1], np.hypot(e[:, 0], e[:, 2])))
            ledge = ledge * smooth(el - np.interp(az, *np.transpose(LOWER)), -13, -7) * (1 - smooth(el - np.interp(az, *np.transpose(UPPER)), 6, 11))
            nose = 1 - smooth(az, -50, -38); ledge = ledge * (1 - nose * smooth(far, 14.6, 16.4)) * (1 - paint.pink)      # at the inner corner the cheek comes that near the eye too: only the rim itself there
            print("lid rims: %.2f %% of the face" % (100 * ledge.mean()))
            shade = shade * (1 - ledge) + 0.25 * ledge; rough = rough * (1 - ledge) + np.maximum(rough, 0.74) * ledge; tn = tn * (1 - 0.8 * ledge[:, None]) + 0.8 * ledge[:, None] * [0, 0, 1]; tn = tn / np.linalg.norm(tn, axis=1, keepdims=True); shade = np.where(paint.pink > 0, shade * (1 - paint.pink) + np.minimum(shade, 0.36) * paint.pink, shade); col = col * (1 + (-0.25 if WOMAN else 0.35) * ledge)[:, None]; img = k.image(col)
        if name in ("face", "scalp"):
            idx = np.flatnonzero(k.ok); tree = cKDTree(P)
            if "stubble" in hairs: strokes(img, idx, tree, lift(hairs["stubble"][0]), INK((0.045, 0.030, 0.024), "beard"), 0.24, size)
            strokes(img, idx, tree, lift(hairs["scalp"][0][:, [0, 1] if WOMAN else [0, 1, 2]]), INK((0.026, 0.016, 0.011), "hair"), 0.22, size)
            strokes(img, idx, tree, lift(hairs["brow"][0][:, :3]), INK((0.035, 0.021, 0.014), "hair"), 0.10 if WOMAN else 0.22, size)
        k.write(a[3], name, img, tn, shade, rough, 0.9 * np.clip(paint.cover, 0, 1) if name in ("face", "scalp") and WHO and WHO["hair"]["style"] in ("coils", "crop") and WHO["hair"]["grey"] < 0.3 else 0.0)      # roots under standing hair take no glare from the sun: marked as metal, near-black reflects near nothing
        print("%-6s %.0f s, tilt mean %.2f, ao %.2f..%.2f" % (name, time.time() - t0, np.degrees(np.arccos(tn[:, 2])).mean(), shade.min(), shade.max()), flush=True)


main()
