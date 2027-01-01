"""Hats, glasses and bags for the street's people, made for whoever wears them while they are packed: a hat is laid over
their own skull and hair, glasses sit on their own nose and ears, a strap runs over the clothes they have on.
Everything is dyed vertex by vertex over five small tiling materials (knit, twill, leather, straw, gloss):

    python extras.py kitfolder [size]                      paints the materials
"""
import os
import sys

import numpy as np
from scipy.ndimage import gaussian_filter, gaussian_filter1d
from scipy.spatial import cKDTree

from field import normals, spline
from groom import smooth

TAU, EYES = 2 * np.pi, 1684.0
C = np.array([0.0, 1712.0, 5.0])                                                  # the middle of the skull, in the sculpt
TILE = dict(knit=36.0, twill=24.0, leather=60.0, straw=40.0, gloss=100.0, felt=80.0)         # mm across one tile
HATS = ("beanie", "cap", "flatcap", "bucket", "fedora", "sunhat")
AZ = np.linspace(0, TAU, 96, endpoint=False)                                      # 0 = straight ahead, a quarter turn = the left ear
EL = np.radians(np.linspace(-45, 90, 91))


def way(az, el):
    az, el = np.broadcast_arrays(az, el); return np.stack([np.sin(az) * np.cos(el), np.sin(el), np.cos(az) * np.cos(el)], -1)


def sheet(P, close_u=False, flip=False):
    """Triangles over a grid of points (n, m, 3)."""
    n, m = P.shape[:2]; q = np.arange(n * m).reshape(n, m); a = np.vstack([q, q[:1]]) if close_u else q
    f = np.stack([a[:-1, :-1], a[1:, :-1], a[1:, 1:], a[:-1, 1:]], -1).reshape(-1, 4); T = np.vstack([f[:, [0, 1, 2]], f[:, [0, 2, 3]]]); return T[:, ::-1] if flip else T


def piece(name, mat, V, T, uv, col, W, out):
    """One finished part. uv: mm across the surface, per vertex."""
    e = V[T]; T = T[np.linalg.norm(np.cross(e[:, 1] - e[:, 0], e[:, 2] - e[:, 0]), axis=1) > 1e-6]
    out.append((name, mat, V, normals(V, T), np.asarray(uv, float) / TILE[mat], W, T, np.clip(np.broadcast_to(np.asarray(col, float), (len(V), 3)), 0, 1)))


def rigid(n, bone, bones):
    W = np.zeros((n, len(bones))); W[:, bones.index(bone)] = 1; return W


# ---- hats --------------------------------------------------------------------------
class Skull:
    """How far the head reaches from C in every direction, ears left out, with room for the hair."""
    def __init__(self, V, hair):
        H = V[(V[:, 1] > 1640) & ~((np.abs(V[:, 0]) > 74) & (V[:, 1] < 1726) & (V[:, 2] < 6) & (V[:, 2] > -48))] - C; r = np.linalg.norm(H, axis=1); t = cKDTree(H / r[:, None]); d = way(AZ[:, None], EL[None])
        R = r[t.query(d.reshape(-1, 3), k=6)[1]].max(1).reshape(len(AZ), len(EL)); self.bare = np.apply_along_axis(lambda a: gaussian_filter1d(a, 2.0, mode="wrap"), 0, gaussian_filter1d(R, 1.5, axis=1, mode="nearest")); self.r = self.bare + hair

    def at(self, az, el, grid=None):
        g = self.r if grid is None else grid; i = np.mod(az, TAU) / TAU * len(AZ); j = np.clip((el - EL[0]) / (EL[1] - EL[0]), 0, len(EL) - 1.001); a, b = np.floor(i).astype(int) % len(AZ), j.astype(int); u, v = i - np.floor(i), j - b; c = (a + 1) % len(AZ)
        return (g[a, b] * (1 - u) + g[c, b] * u) * (1 - v) + (g[a, b + 1] * (1 - u) + g[c, b + 1] * u) * v


def rim_of(kind, az):
    """The height of the hat's edge round the head."""
    f, s, b = dict(beanie=(1741, 1702, 1672), cap=(1744, 1729, 1700), flatcap=(1746, 1729, 1696), bucket=(1742, 1729, 1702), fedora=(1744, 1731, 1708), sunhat=(1746, 1731, 1704))[kind]
    c = np.cos(az); return s + np.where(c > 0, (f - s) * c ** 2, (b - s) * c ** 2)


def hat(kind, colour, V, hair, bones, out):
    """Builds it and gives back what presses the hair down: P, all of a strand's points -> the same points kept under it."""
    low = kind == "watch"; kind = "beanie" if low else kind; dark = np.asarray(colour) * 0.72; sk = Skull(V, hair); n, m = len(AZ), 30      # a watch cap: a beanie pulled down close, no slack on top
    yr = rim_of(kind, AZ); rows = C[1] + sk.r * np.sin(EL)[None]; e0 = np.array([np.interp(y, row, EL) for y, row in zip(yr, rows)]); e0 = gaussian_filter1d(e0, 2, mode="wrap")
    s = np.linspace(0, 1, m); el = e0[:, None] + (np.pi / 2 - e0[:, None]) * s; az = np.repeat(AZ[:, None], m, 1); base = sk.at(az, el) + 2.5; D = way(az, el); P = C + D * base[..., None]
    flat_out = np.stack([np.sin(az), 0 * az, np.cos(az)], -1); up = np.array([0, 1.0, 0]); front = np.maximum(np.cos(az), 0)
    if kind == "beanie":
        P += D * (3 + (0 if low else 9) * smooth(s, 0.45, 1.0))[None, :, None] + up * ((-3 if low else 12) * smooth(s, 0.6, 1.0))[None, :, None] - np.array([0, 0, 1.0]) * ((0 if low else 9) * smooth(s, 0.6, 1.0))[None, :, None]; P += D * (0.8 * np.sin(az * 9 + 3 * s) * smooth(s, 0.35, 0.8))[..., None]
    if kind == "cap":
        P += D * (1.5 + 8 * np.sin(np.pi * np.minimum(s * 0.62, 1)))[None, :, None] + D * (9 * front ** 1.5 * bell(s, 0.42, 0.26))[..., None]; seam = np.abs(np.mod(az / TAU * 6 + 0.0 + 0.5, 1) - 0.5) * TAU / 6 * 80 * np.cos(el); P -= D * (0.9 * np.exp(-(seam / 1.6) ** 2) * (s < 0.98))[..., None]
    if kind == "flatcap":
        P += flat_out * ((13 - 3 * front) * bell(s, 0.24, 0.20))[..., None]; P[..., 1] = np.where(True, P[..., 1] - 7 * smooth(s, 0.4, 1.0)[None] * (0.3 + 0.7 * front), 0); P[..., 2] += 15 * bell(s, 0.42, 0.28)[None] * front; P += D * 3
        P += D * (1.3 * np.sin(az * 5 + 4 * s) * bell(s, 0.25, 0.2))[..., None]
    if kind == "bucket":
        rr = np.hypot(P[..., 0], P[..., 2] - C[2]); top = P[..., 1].max() - 9; r0 = rr[:, :1] + 4; h = np.clip(s / 0.55, 0, 1); q = np.clip((s - 0.55) / 0.45, 0, 1); rad = np.where(s < 0.55, r0 * (1 - 0.15 * h), r0 * 0.85 * (1 - q)); y = np.where(s < 0.55, P[:, :1, 1] + (top - P[:, :1, 1]) * h, top + 11 * np.sin(q * np.pi / 2)); rad = gaussian_filter1d(np.maximum(rad, np.where(s < 0.55, 0, 0)), 0.9, axis=1, mode="nearest"); y = gaussian_filter1d(y, 0.9, axis=1, mode="nearest"); need = rr + 2.5; rad = np.where(s < 0.3, np.maximum(rad, need), rad); P = np.stack([np.sin(az) * rad, y, C[2] + np.cos(az) * rad], -1)
    if kind in ("fedora", "sunhat"):
        rr = np.hypot(P[..., 0], P[..., 2] - C[2]); high = 20 if kind == "fedora" else 0; top = P[..., 1].max() + high; r0 = rr[:, :1] + 3; h = np.clip(s / 0.6, 0, 1); q = np.clip((s - 0.6) / 0.4, 0, 1); slope = 0.15 if kind == "fedora" else 0.13; rad = np.where(s < 0.6, r0 * (1 - slope * h), r0 * (1 - slope) * (1 - q)); y = np.where(s < 0.6, P[:, :1, 1] + (top - P[:, :1, 1]) * h, top + 3 * np.sin(q * np.pi / 2))
        rad = gaussian_filter1d(rad, 1.5, axis=1, mode="nearest"); y = gaussian_filter1d(y, 1.5, axis=1, mode="nearest"); rad = np.where(s < 0.35, np.maximum(rad, rr + 2), rad); P = np.stack([np.sin(az) * rad, y, C[2] + np.cos(az) * rad], -1)
        if kind == "fedora":                                                         # the crease along the top and the two pinches at the front
            t = smooth(P[..., 1], top - 45, top); P[..., 1] -= 19 * t * np.exp(-(P[..., 0] / 17) ** 2) * smooth(P[..., 2], -78, -30) - 6 * t * smooth(P[..., 2], 10, 70); pin = t * np.exp(-((P[..., 2] - 52) / 20) ** 2); P[..., 0] *= 1 - 0.22 * pin
    P[:, -1] = P[:, -1].mean(0); W1 = lambda k: rigid(k, "Head", bones)                                                            # noqa: E731
    mat = dict(beanie="knit", cap="twill", flatcap="twill", bucket="twill", fedora="felt", sunhat="straw")[kind]
    length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=1), axis=2).mean(0))]; round_ = TAU * 88
    def grid_uv(k, along): return np.stack([np.repeat(np.linspace(0, 1, n + 1)[:, None], k, 1) * np.round(round_ / TILE[mat]) * TILE[mat], np.repeat(along[None], n + 1, 0)], -1).reshape(-1, 2)
    wrap = lambda G: np.vstack([G, G[:1]])                                                                                      # noqa: E731
    shade = np.ones((n, m)) * (0.80 + 0.20 * smooth(s, 0.0, 0.12))[None]
    if kind == "cap": shade *= 1 - 0.22 * np.exp(-(seam / 1.8) ** 2) * (s < 0.98)
    if kind == "flatcap": shade *= 1 - 0.15 * np.exp(-((np.abs(P[..., 0]) - 0) / 1.6) ** 2)
    G = wrap(P); piece("hat", mat, G.reshape(-1, 3), sheet(G), grid_uv(m, length), (wrap(shade)[..., None] * colour).reshape(-1, 3), W1((n + 1) * m), out)
    # inside: what is seen when looking up under the edge
    I = np.stack([P[:, 0], P[:, 0] - flat_out[:, 0] * 2.2 - up * 0.5, P[:, 0] - flat_out[:, 0] * 3.0 + up * 14], 1); G = wrap(I); piece("lining", mat, G.reshape(-1, 3), sheet(G, flip=True), grid_uv(3, np.array([0, 3, 17.0])), dark, W1((n + 1) * 3), out)
    edge = P[:, 0]
    if kind == "beanie":                                                              # the turned-up cuff
        t = np.linspace(0, 1, 12); k = np.minimum((t * 13).astype(int), 12); prof = 5.5 * np.sqrt(np.clip(1 - np.abs(2 * t - 1) ** 6, 0, 1)); e1 = e0[:, None] + np.radians(29) * t; a1 = np.repeat(AZ[:, None], 12, 1); Q = C + way(a1, e1) * (sk.at(a1, e1) + 4.5 + prof)[..., None]; G = wrap(Q); piece("cuff", mat, G.reshape(-1, 3), sheet(G), grid_uv(12, t * 46), np.asarray(colour) * 0.94, W1((n + 1) * 12), out)
    if kind in ("fedora", "sunhat"):                                                  # its band
        t = np.linspace(0, 1, 6); y0 = edge[:, 1]; w = 24 if kind == "fedora" else 18; j = np.clip((length / length[-1]), 0, 1); rows_ = [np.stack([np.interp(length[0] + 1.5 + q * w, length, P[i, :, c]) for c in range(3)]) for q in t for i in range(n)]; Q = np.array(rows_).reshape(6, n, 3).transpose(1, 0, 2); Q = Q + flat_out[:, :1] * (1.6 * np.sqrt(np.clip(1 - np.abs(2 * t - 1) ** 8, 0, 1)))[None, :, None]; G = wrap(Q); piece("band", "twill", G.reshape(-1, 3), sheet(G), np.stack([np.repeat(np.linspace(0, round_, n + 1)[:, None], 6, 1), np.repeat((t * w)[None], n + 1, 0)], -1).reshape(-1, 2), (0.03, 0.027, 0.025) if kind == "fedora" else dark * 0.3, W1((n + 1) * 6), out)
    if kind != "beanie":                                                              # visor or brim
        visor = kind in ("cap", "flatcap"); half = np.radians(66 if kind == "cap" else 60); a2 = np.linspace(-half, half, 61) if visor else np.r_[AZ, TAU]; k = 14
        E0 = np.stack([np.interp(np.mod(a2, TAU), np.r_[AZ, TAU], np.r_[edge[:, c], edge[0, c]]) for c in range(3)], -1); E0 = E0 + up * (3 if visor else 1.5); o = np.stack([np.sin(a2), 0 * a2, np.cos(a2)], -1); t = np.linspace(0, 1, k)
        if visor:                                                                     # it reaches forward, not outward, and curves down at both sides
            reach = (72 if kind == "cap" else 46) * np.sqrt(np.clip(1 - (a2 / half) ** 2, 0, 1)) ** (0.9 if kind == "cap" else 1.1); dirn = np.stack([0.25 * np.sin(a2), 0 * a2, np.ones(len(a2))], -1); Q = E0[:, None] + dirn[:, None] * (reach[:, None] * t)[..., None]; bend = (0.0042 if kind == "cap" else 0.0030) * Q[..., 0] ** 2; bend0 = bend[:, :1]; Q[..., 1] -= (bend - bend0) + (0.22 if kind == "cap" else 0.34) * reach[:, None] * t + (10 if kind == "cap" else 5) * t * smooth(np.abs(Q[..., 0]), 15, 70)
        else:
            w, drop, curl = dict(bucket=(48, 0.75, 0.0), fedora=(56, 0.10, 0.0), sunhat=(92, 0.20, 0.0016))[kind]; Q = E0[:, None] + o[:, None] * (w * t)[None, :, None]; Q[..., 1] -= drop * w * t + curl * (w * t) ** 2
            if kind == "fedora": Q[..., 1] += (9 * np.sin(a2)[:, None] ** 2 - 9 * np.maximum(np.cos(a2), 0)[:, None] ** 2 + 6 * np.maximum(-np.cos(a2), 0)[:, None] ** 2) * t ** 1.6
            if kind == "sunhat": Q[..., 1] += 5 * np.sin(a2 * 3 + 0.6)[:, None] * t ** 2
        th = 2.6 if visor else 2.0; under = Q[:, ::-1] - up * th; full = np.concatenate([Q, under], 1); full = np.concatenate([full, full[:, :1]], 1); arc = np.r_[0, np.cumsum(np.linalg.norm(np.diff(full, axis=1), axis=2).mean(0))]; cc = np.where(np.arange(2 * k + 1) < k, 1.0, 0.80)
        stitch = 1 - 0.13 * (np.isin(np.arange(2 * k + 1) % 3, (1,)) & (np.arange(2 * k + 1) < k)) * (kind in ("cap", "bucket")); uv = np.stack([np.repeat((a2 * 100)[:, None], 2 * k + 1, 1), np.repeat(arc[None], len(a2), 0)], -1).reshape(-1, 2)
        col = np.repeat((cc * stitch)[None, :, None] * np.asarray(colour), len(a2), 0).reshape(-1, 3); T = sheet(full); V_ = full.reshape(-1, 3); T = T if normals(V_, T)[k // 2 + (len(a2) // 2) * (2 * k + 1), 1] > 0 else T[:, ::-1]; piece("brim", mat, V_, T, uv, col, W1(len(V_)), out)
    if kind == "cap": q = P[0, -1]; b = way(np.linspace(0, TAU, 13)[:, None], np.linspace(0, np.pi / 2, 5)[None]) * [6, 3.5, 6] + q - [0, 0.6, 0]; piece("button", mat, b.reshape(-1, 3), sheet(b), b.reshape(-1, 3)[:, [0, 2]], colour, W1(65), out)

    def press(H):
        """Hair under the hat lies flat against the head; what comes out below its edge springs back within a few centimetres."""
        d = H - C; r = np.linalg.norm(d, axis=-1); d = d / np.maximum(r, 1e-6)[..., None]; a = np.arctan2(d[..., 0], d[..., 2]); e = np.arcsin(np.clip(d[..., 1], -1, 1)); lim = np.interp(np.mod(a, TAU), np.r_[AZ, TAU], np.r_[e0, e0[0]]); below = np.maximum(lim - e, 0) * 90
        most = sk.at(a, e) + 0.6 + 1.0 * np.maximum(below - 2, 0); least = np.minimum(r, sk.at(a, e, sk.bare) + 0.5); r2 = np.where(below < 70, np.maximum(np.minimum(r, most), least), r); hidden = (e > lim + 0.07).all(1); return C + d * r2[..., None], ~hidden
    return press


def bell(v, at, w):
    return np.exp(-((v - at) / w) ** 2)


# ---- glasses -----------------------------------------------------------------------
def tube(P, r, U=None, k=8, tall=1.0, closed=False):
    """A rod along P; tall: how much higher than it is thick."""
    P = np.asarray(P, float); T = np.gradient(P, axis=0) if not closed else np.roll(P, -1, 0) - np.roll(P, 1, 0); T /= np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9); U = np.tile([0, 0, 1.0], (len(P), 1)) if U is None else np.broadcast_to(U, P.shape); A = np.cross(T, U); A /= np.maximum(np.linalg.norm(A, axis=1, keepdims=True), 1e-9); B_ = np.cross(A, T)
    a = np.linspace(0, TAU, k + 1); r = np.broadcast_to(r, len(P))[:, None, None]; Q = P[:, None] + r * (np.cos(a)[None, :, None] * A[:, None] * tall + np.sin(a)[None, :, None] * B_[:, None]); Q = np.vstack([Q, Q[:1]]) if closed else np.concatenate([Q[:1] * 0 + P[0], Q, Q[-1:] * 0 + P[-1]]); F = sheet(Q); V = Q.reshape(-1, 3)
    if np.einsum("ij,ij->i", normals(V, F), V - np.repeat(np.vstack([P, P[:1]]) if closed else np.vstack([P[:1], P, P[-1:]]), k + 1, 0)).mean() < 0: F = F[:, ::-1]
    return V, F


def glasses(kind, colour, V, bones, out):
    """round, square, wire, cat (clear, so nothing but the frame is drawn) or sun, aviator (dark lenses)."""
    # half width, half height, how square, thickness, how much taller outside
    hw, hh, sq, th, lift_ = dict(round=(23.5, 22, 2.1, 1.7, 0), square=(26.5, 18.5, 3.6, 2.1, 1), wire=(24.5, 19, 2.6, 0.95, 0), cat=(26, 18, 2.8, 2.0, 5), sun=(27.5, 21.5, 3.2, 2.2, 1.5), aviator=(28.5, 24, 2.5, 1.0, -1))[kind]
    colour = np.asarray(colour, float) * (0.45 if th > 1.5 else 1.0)
    F = V[(V[:, 2] > 20) & (V[:, 1] > 1640) & (V[:, 1] < 1730)]; tree = cKDTree(F[:, :2]); skin = lambda x, y: F[tree.query(np.column_stack([x, y]), k=5)[1], 2].max(1)                    # noqa: E731
    cx, cy = 34.0, EYES - 3.0; a = np.linspace(0, TAU, 56, endpoint=False); co, si = np.cos(a), np.sin(a); x = hw * np.sign(co) * np.abs(co) ** (2 / sq); y = hh * np.sign(si) * np.abs(si) ** (2 / sq)
    y = y + lift_ * np.clip(x / hw, -1, 1) * (y > 0); x = x + (2.5 if kind == "aviator" else 1.0) * np.where(y < 0, -(y / hh) * 1.0 * np.where(x < 0, 1, 0.2), 0); x_, y_ = cx + x, cy + y
    wrap = lambda q: -0.0019 * np.maximum(np.abs(q) - 12, 0) ** 2; tilt = lambda q: 0.10 * (q - cy)                                                          # noqa: E731
    bx = np.linspace(-12, 12, 9); seat = skin(np.zeros(5), np.linspace(cy + 1, cy + 6, 5)).max() + th + 0.6; clear = (skin(x_, y_) + th + 0.8 - wrap(x_) - tilt(y_)).max(); eye = 76 + 13.4 + 5.0; z0 = max(seat - 1, clear, eye); z0 = min(z0, seat + 9)
    loop = np.column_stack([x_, y_, z0 + wrap(x_) + tilt(y_)]); W1 = lambda k: rigid(k, "Head", bones); mats = "gloss"; n = 0                                                                     # noqa: E731
    for s in (1, -1):
        q = loop * [s, 1, 1]; v, f = tube(q, th, k=8, tall=1.25 if th > 1.5 else 1, closed=True); piece("rim" + "LR"[s < 0], mats, v, f, v[:, :2], colour, W1(len(v)), out)
        if kind not in ("sun", "aviator"):                                            # clear: the game draws "lens/" parts as glass (OwnBody.cpp)
            c = q.mean(0) + [0, 0, 0.6]; rings = np.stack([c + (q - c) * t + [0, 0, 1.6 * (1 - t * t)] for t in (0.0, 0.3, 0.6, 0.8, 1.0)], 1); rings = np.vstack([rings, rings[:1]]); v = rings.reshape(-1, 3); f = sheet(rings); f = f if normals(v, f)[:, 2].mean() > 0 else f[:, ::-1]; piece("LENS" + "LR"[s < 0], mats, v, f, v[:, :2], (1, 1, 1), W1(len(v)), out)
        else:
            c = q.mean(0) + [0, 0, 1.5]; rings = np.stack([c + (q - c) * t + [0, 0, 1.2 * (1 - t * t)] for t in (0.0, 0.35, 0.7, 1.0)], 1); rings = np.vstack([rings, rings[:1]]); v = rings.reshape(-1, 3); f = sheet(rings); f = f if normals(v, f)[:, 2].mean() > 0 else f[:, ::-1]; shade = np.interp(v[:, 1], [cy - 24, cy + 24], [1.5, 0.8])[:, None] * np.array([0.0035, 0.0030, 0.0030])
            piece("lens" + "LR"[s < 0], mats, v, f, v[:, :2], shade, W1(len(v)), out); piece("back" + "LR"[s < 0], mats, v - [0, 0, 0.8], f[:, ::-1], v[:, :2], shade, W1(len(v)), out)
        # the arm: from the frame's corner back along the temple, over the ear and down behind it
        side = V[(V[:, 1] > 1670) & (V[:, 1] < 1735) & (np.abs(V[:, 0]) > 35)]; side = side[~((np.abs(side[:, 0]) > 77) & (side[:, 2] < 0))]; st = cKDTree(side[side[:, 0] > 0][:, 1:]); sx = side[side[:, 0] > 0][:, 0]
        corner = loop[np.argmax(loop[:, 0] + 0.35 * loop[:, 1])]; zz = np.linspace(corner[2] - 5, -12, 22); yy = np.interp(zz, [-12, corner[2]], [1706, corner[1]]); wide = sx[st.query(np.column_stack([yy, zz]), k=6)[1]].max(1) + 2.2; xx = np.maximum(gaussian_filter1d(wide, 2, mode="nearest"), np.interp(zz, [-12, 30, corner[2]], [0, 66, corner[0] + 2.5])); xx = gaussian_filter1d(np.maximum(xx, wide), 1.2, mode="nearest")
        path = np.vstack([[corner + [0.5, 0, -1]], np.column_stack([xx, yy, zz]), [[xx[-1] - 1.5, 1702, -24], [xx[-1] - 4.5, 1690, -33], [xx[-1] - 7, 1676, -38]]]); path = spline(path[::2] if len(path) % 2 else np.vstack([path[:-1:2], path[-1:]]), 5); v, f = tube(path * [s, 1, 1], np.interp(np.arange(len(path)), [0, len(path) - 1], [th * 0.85, max(th * 0.75, 0.9)]), U=np.array([s, 0, 0.01]), k=8, tall=1.7 if th > 1.5 else 1.0); piece("arm" + "LR"[s < 0], mats, v, f, v[:, 1:], colour, W1(len(v)), out)
        if th < 1.5:                                                                  # wire frames rest on pads
            px, py = 9.0, cy - 5; pz = skin(np.array([px]), np.array([py]))[0]; b = way(np.linspace(0, TAU, 13)[:, None], np.linspace(-np.pi / 2, np.pi / 2, 7)[None]) * [1.8, 5, 3] + [px * s, py, min(pz + 1.5, z0)]; v = b.reshape(-1, 3); piece("pad" + "LR"[s < 0], mats, v, sheet(b), v[:, :2], (0.55, 0.52, 0.47), W1(len(v)), out)
    i = np.argmin(np.hypot(loop[:, 0] - loop[:, 0].min(), loop[:, 1] - (cy + (5 if th > 1.5 else 7)))); e = loop[i]; hump = 2.5 if th > 1.5 else 4.0; br = [spline(np.array([e, [e[0] * 0.5, e[1] + hump * 0.8, z0 + 0.8], [0, e[1] + hump, max(z0 + 1.2, seat)], [-e[0] * 0.5, e[1] + hump * 0.8, z0 + 0.8], e * [-1, 1, 1]]), 5)]
    if kind == "aviator": i = np.argmin(np.hypot(loop[:, 0] - (cx - 12), loop[:, 1] - (cy + 22))); e = loop[i]; br.append(np.linspace(e, e * [-1, 1, 1], 9))
    for j, b in enumerate(br): v, f = tube(b, th, k=8, tall=1.3 if th > 1.5 else 1); piece("bridge%d" % j, mats, v, f, v[:, :2], colour, W1(len(v)), out)


# ---- bags --------------------------------------------------------------------------
class Worn:
    """The outside of everything they wear on the trunk, to lay a strap on."""
    def __init__(self, parts, bones):
        from mathutils.bvhtree import BVHTree
        arm = [bones.index(b) for b in bones if b[:-1] in ("ForeArm", "Hand", "UpperArm") or (b[0] == "f" and b[-1] in "LR")]; VV, TT, WW, n = [], [], [], 0
        for v, t, w in parts: ok = (w[:, arm].sum(1) < 0.45)[t].all(1); VV.append(v); TT.append(t[ok] + n); WW.append(w); n += len(v)
        self.V, self.W = np.vstack(VV), np.vstack(WW); T = np.vstack(TT); used = np.unique(T); self.used = used; self.near = cKDTree(self.V[used]); self.tree = BVHTree.FromPolygons(self.V.tolist(), T.tolist()); self.arm = arm

    def ray(self, a, d):
        p, n, i, _ = self.tree.ray_cast(tuple(a), tuple(d)); return (np.array(p), np.array(n)) if p is not None else None

    def weights(self, P, k=40, soft=18.0):
        d, i = self.near.query(P, k=k); w = np.exp(-((d - d[:, :1]) / soft) ** 2); w /= w.sum(1, keepdims=True); W = (self.W[self.used[i]] * w[..., None]).sum(1); W[:, self.arm] *= 0.25; return W / W.sum(1, keepdims=True)


def strap(worn, path, out_, half, lift, colour, name, out, mat="twill", W=None, lay=None):
    """A flat strap along path (points) with their outward directions."""
    P = gaussian_filter1d(np.asarray(path, float), 1.6, axis=0, mode="nearest"); N = gaussian_filter1d(np.asarray(out_, float), 2.5, axis=0, mode="nearest"); T = np.gradient(P, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True); N -= T * (N * T).sum(1, keepdims=True); N /= np.linalg.norm(N, axis=1, keepdims=True); S = np.cross(T, N); half = np.broadcast_to(np.ravel(half), len(P)); prof = [(-1, 0), (-1, .7), (-.86, 1), (-.3, 1.05), (.3, 1.05), (.86, 1), (1, .7), (1, 0), (0, -.1), (-1, 0)]
    G = np.stack([P + S * half[:, None] * a + N * (lift * b + 0.6) for a, b in prof], 1); along = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]
    if lay:                                                                          # lifted wherever the cloth stands higher than the line of it, and moved by the cloth right under each edge
        up = np.zeros((len(P), len(prof)))
        for i in range(len(P)):
            for j, (a, b) in enumerate(prof):
                q = worn.ray(G[i, j] + N[i] * 60, -N[i]); up[i, j] = max(0.0, (q[0] - G[i, j]) @ N[i] + 0.9 + lift * max(b, 0)) if q and (q[0] - G[i, j]) @ N[i] > -40 else 0
        up = np.maximum(up, gaussian_filter1d(up.max(1), 1.5)[:, None] * 0.6); G = G + N[:, None] * up[..., None]
    V = G.reshape(-1, 3)
    if lay: one, t = lay; t = np.repeat(t, len(prof), 0); W = worn.weights(V, 16, 9.0) * (1 - t) + one * t
    F = sheet(G); F = F if np.einsum("ij,ij->i", normals(V, F).reshape(G.shape)[:, 3], N).mean() > 0 else F[:, ::-1]
    uv = np.stack([np.array([a for a, _ in prof])[None] * half[:, None], np.repeat(along[:, None], len(prof), 1)], -1).reshape(-1, 2); edge = np.array([.75, .75, .8, 1, 1, .8, .75, .75, .7, .75]); piece(name, mat, V, F, uv, (np.repeat(edge[None], len(P), 0)[..., None] * colour).reshape(-1, 3), W if lay else worn.weights(P)[np.repeat(np.arange(len(P)), len(prof))] if W is None else np.repeat(W, len(prof), 0), out)


def pouch(size, power=5.0, n=56, m=28):
    """A soft box: x wide, y high, z deep, all from -1 to 1 times size, with its uv."""
    u, v = np.linspace(-np.pi, np.pi, n + 1), np.linspace(-np.pi / 2, np.pi / 2, m); f = lambda c: np.sign(c) * np.abs(c) ** (2 / power)                                                     # noqa: E731
    U, V = np.meshgrid(u, v, indexing="ij"); return np.stack([size[0] * f(np.sin(U)) * f(np.cos(V)), size[1] * f(np.sin(V)), size[2] * f(np.cos(U)) * f(np.cos(V))], -1)


def bag(kind, colour, worn, bones, out, belly=0.0):
    colour = np.asarray(colour, float); dark = colour * 0.55
    if kind == "backpack":
        w, h, dp = 138.0, 205.0, 58.0; mid = np.array([0, 1268.0, 0]); B = pouch((w, h, dp)); p = B.reshape(-1, 3); yy = p[:, 1] / h; p[:, 0] *= 1 - 0.10 * smooth(yy, 0.2, 1); p[:, 2] *= 1 - 0.28 * smooth(yy, 0.0, 1) - 0.0 * yy
        g = np.stack(np.meshgrid(np.linspace(-w, w, 13), np.linspace(-h, h, 17), indexing="ij"), -1).reshape(-1, 2); hit = [worn.ray((x, mid[1] + y, -500), (0, 0, 1)) for x, y in g]; back = np.array([q[0][2] if q else -90.0 for q in hit]); tree = cKDTree(g); d, i = tree.query(p[:, :2], k=6); q = 1 / (d + 6); q /= q.sum(1, keepdims=True); rest = (back[i] * q).sum(1); flat = np.percentile(back, 8)
        inner = smooth(p[:, 2] / dp, -0.2, 0.9); z = np.where(True, (flat - 2 * dp * 0.92 + (p[:, 2] + dp)) * (1 - inner) + inner * (rest * 0.75 + flat * 0.25 - 1.5 - (dp - p[:, 2]) * 0.6), 0); V = np.column_stack([p[:, 0], mid[1] + p[:, 1] - 3 * smooth(-p[:, 2], 0, dp), z]); T = sheet(B)
        T = T if np.einsum("ij,ij->i", normals(V, T), V - V.mean(0)).mean() > 0 else T[:, ::-1]; one = np.zeros((len(V), len(bones))); one[:, bones.index("Chest")] = 0.7; one[:, bones.index("Spine1")] = 0.3
        out_y = V[:, 1] - mid[1]; seam = np.exp(-((np.abs(p[:, 0]) - w * 0.90) / 3) ** 2) * 0.35 + 0.30 * np.exp(-((out_y - 118 + 0.0016 * p[:, 0] ** 2) / 2.2) ** 2) * (p[:, 2] < 0); piece("bag", "twill", V, T, V[:, :2], (1 - seam)[:, None] * colour, one, out)
        # a pocket on the outside, a grab handle, two shoulder straps
        K = pouch((98, 72, 20)); k = K.reshape(-1, 3).copy(); zb = V[:, 2].min(); face = V[V[:, 2] < flat - dp]; t2 = cKDTree(face[:, :2]); at = np.column_stack([k[:, 0], mid[1] - 88 + k[:, 1]]); sit = face[t2.query(at, k=5)[1], 2].mean(1); kv = np.column_stack([at, sit - 8 + k[:, 2]]); T2 = sheet(K); T2 = T2 if np.einsum("ij,ij->i", normals(kv, T2), kv - kv.mean(0)).mean() > 0 else T2[:, ::-1]; zipl = 0.45 * np.exp(-((k[:, 1] - 48) / 2.2) ** 2); piece("pocket", "twill", kv, T2, kv[:, :2], (1 - zipl)[:, None] * colour * 0.92, np.repeat(one[:1], len(kv), 0), out)
        hd = spline(np.array([[-28, mid[1] + h - 8, flat - 30], [-20, mid[1] + h + 20, flat - 28], [20, mid[1] + h + 20, flat - 28], [28, mid[1] + h - 8, flat - 30]]), 6); v, f = tube(hd, 4.5, U=np.array([0, 0, 1.0]), tall=0.7); piece("handle", "twill", v, f, v[:, :2], dark, np.repeat(one[:1], len(v), 0), out)
        for s in (1, -1):
            P, N = [], []
            for a in np.radians(np.linspace(150, -38, 60)):                                                                       # from the top of the bag over the shoulder and down the chest
                x = s * np.interp(np.degrees(a), [-38, 20, 90, 150], [128, 104, 84, 62]); c = np.array([x, 1372, -28.0]); d = np.array([0, np.sin(a), np.cos(a)]); q = worn.ray(c + d * 420, -d)
                if q: P.append(q[0]); N.append(d)
            low = P[-1]; end = np.array([s * (w - 8), mid[1] - h * 0.62, flat - 12])
            for t in np.linspace(0.08, 1, 26):                                                                                      # then back under the arm to its foot
                a = np.interp(t, [0, 1], [np.arctan2(low[2] + 20, abs(low[0])), np.radians(-62)]); y = low[1] + (end[1] - low[1]) * t; d = np.array([s * np.cos(a), 0, np.sin(a)]); q = worn.ray(np.array([0, y, -20.0]) + d * 420, -d)
                if q: P.append(q[0]); N.append(d)
            P.append(end); N.append(N[-1]); P.insert(0, np.array([s * 52, mid[1] + h * 0.88, flat - 10])); N.insert(0, np.array([0, .7, -.7])); P = np.array(P); wide = np.interp(np.linspace(0, 1, len(P)), [0, .1, .55, .68, 1], [20, 24, 23, 10, 10]); W = worn.weights(gaussian_filter1d(P, 1.6, axis=0, mode="nearest")); t = np.r_[np.linspace(1, 0, 6), np.zeros(len(P) - 12), np.linspace(0, 1, 6)][:, None]; strap(worn, P, N, wide[:, None], 6.0, dark, "strap" + "LR"[s < 0], out, W=W * (1 - t) + one[:1] * t)
        return
    # one strap across the body: over the left shoulder, down to the right hip
    big = kind == "messenger"; size = (128, 98, 27) if big else (92, 66, 24); mat = "twill" if big else "leather"; P, N = [], []; hip = np.array([-122.0, 950, -118]) if big else np.array([-108.0, 985, 95]); hipd = np.array([hip[0], 0, hip[2] + 10]); hipd /= np.linalg.norm(hipd); q = worn.ray(np.array([0, hip[1], -10.0]) + hipd * 500, -hipd); at = q[0]; face = np.array([hipd[0], 0, hipd[2]])
    side = np.cross([0, 1.0, 0], face); one = np.zeros((1, len(bones))); one[0, bones.index("Pelvis")] = 1; B = pouch(size, 6.0 if big else 4.5); p = B.reshape(-1, 3); o = at + face * (size[2] * 0.9 + 3); V = o + side * p[:, :1] + np.array([0, 1.0, 0]) * p[:, 1:2] + face * p[:, 2:3]; T = sheet(B); T = T if np.einsum("ij,ij->i", normals(V, T), V - V.mean(0)).mean() > 0 else T[:, ::-1]
    near = np.array([worn.ray(v + face * 200, -face) is not None for v in V[::1]]); piece("bag", mat, V, T, p[:, :2], colour * (1 - 0.2 * smooth(-p[:, 2:3], 0, size[2])), np.repeat(one, len(V), 0), out)
    # the flap: over the top and most of the way down the front, with its fastening
    t, u = np.linspace(0, 1, 22), np.linspace(-1, 1, 25); prof = spline(np.array([[size[1] * 0.80, -size[2] * 0.75], [size[1] + 2.0, -size[2] * 0.25], [size[1] * 0.96, size[2] * 0.72], [size[1] * 0.55, size[2] + 2.4], [size[1] * 0.0, size[2] + 3.0], [-size[1] * (0.45 if big else 0.30), size[2] + 3.0]]), 5); G = np.stack([o + side * (size[0] * 1.015 * x) + np.array([0, 1.0, 0]) * (prof[:, :1] + (0 if big else 22) * np.where(np.arange(len(prof)) > 18, 1, 0)[:, None] * x * x) + face * (prof[:, 1:2] - size[2] * 0.55 * smooth(abs(x), 0.86, 1.0) * smooth(prof[:, 1:2], 0, size[2])) for x in u], 0); G2 = G - 0; v = G2.reshape(-1, 3); f = sheet(G2); f = f if np.einsum("ij,ij->i", normals(v, f), v - o).mean() > 0 else f[:, ::-1]; al = np.r_[0, np.cumsum(np.linalg.norm(np.diff(prof, axis=0), axis=1))]
    uv = np.stack([np.repeat((u * size[0])[:, None], len(prof), 1), np.repeat(al[None], len(u), 0)], -1).reshape(-1, 2); rim = np.maximum(np.exp(-((np.abs(uv[:, 0]) - size[0] * .93) / 2.5) ** 2), np.exp(-((uv[:, 1] - al[-1] + 6) / 2.5) ** 2)); piece("flap", mat, np.vstack([v, v - np.tile(face * 1.6, (len(v), 1))]), np.vstack([f, f[:, ::-1] + len(v)]), np.vstack([uv, uv]), np.repeat((1.06 - 0.35 * rim)[None], 2, 0).reshape(-1, 1) * colour, np.repeat(one, 2 * len(v), 0), out)
    b = way(np.linspace(0, TAU, 17)[:, None], np.linspace(-np.pi / 2, np.pi / 2, 7)[None]) * ([9, 6, 3] if not big else [15, 9, 3]); v = o + side * b.reshape(-1, 3)[:, :1] + np.array([0, 1.0, 0]) * (b.reshape(-1, 3)[:, 1:2] - size[1] * (0.18 if not big else 0.33)) + face * (b.reshape(-1, 3)[:, 2:] + size[2] + 4.0); f = sheet(b); f = f if np.einsum("ij,ij->i", normals(v, f), v - v.mean(0)).mean() > 0 else f[:, ::-1]; piece("clasp", "gloss", v, f, b.reshape(-1, 3)[:, :2], (0.42, 0.33, 0.16) if not big else dark, np.repeat(one, len(v), 0), out)
    # the strap: up from the bag's near end across the chest, over the left shoulder, down across the back to its other end
    turn = lambda p: np.degrees(np.arctan2(-p[0], p[2] + 10))                                                                   # noqa: E731      (0 = front, 90 = the right side, 180 = back)
    ends = [o + side * (size[0] * sg * 0.95) + np.array([0, size[1] * 0.80, 0]) - face * size[2] * 0.4 for sg in (1, -1)]; f0, f1 = [np.mod(turn(e) + 60, 360) - 60 for e in ends]; (f0, e0), (f1, e1) = sorted([(f0, ends[0]), (f1, ends[1])], key=lambda q: q[0])

    def across(a0, y0, a1, y1, n):
        for t in np.linspace(0, 1, n):
            a = np.radians(a0 + (a1 - a0) * t); y = y0 + (y1 - y0) * t; d = np.array([-np.sin(a), 0, np.cos(a)]); q = worn.ray(np.array([0, y, -10.0]) + d * 500, -d)
            if q: P.append(q[0]); N.append(d)
    x = 76.0; over = []
    for a in np.radians(np.linspace(22, 152, 30)):
        d = np.array([0.18, np.sin(a), np.cos(a)]); d /= np.linalg.norm(d); q = worn.ray(np.array([x, 1385, -25.0]) + d * 420, -d)
        if q: over.append((q[0], d))
    across(f0 + 2, e0[1] + 6, turn(over[0][0]) + 3, over[0][0][1] - 8, 48); P += [q[0] for q in over]; N += [q[1] for q in over]; across(np.mod(turn(over[-1][0]), 360) - 3, over[-1][0][1] - 8, f1 - 2, e1[1] + 6, 48)
    P, N = np.array([e0] + P + [e1]), np.array([N[0]] + N + [N[-1]]); n = len(P); t = np.clip(1 - np.minimum(np.arange(n), n - 1 - np.arange(n)) / 7.0, 0, 1)[:, None]; strap(worn, P, N, 17.0 if big else 7.0, 2.6, dark if big else colour * 0.85, "strap", out, mat=mat, lay=(one, t))


def dressed_up(what, V, worn_parts, hair, bones):
    """Everything somebody has besides their clothes. -> parts, and what presses their hair down (or None)."""
    out, press = [], None
    if "glasses" in what: glasses(*what["glasses"], V, bones, out)
    if "hat" in what: press = hat(*what["hat"], V, hair, bones, out)
    if "bag" in what: bag(*what["bag"], Worn(worn_parts, bones), bones, out)
    return out, press


# ---- the materials -------------------------------------------------------------------
def paint(folder, size=512):
    from PIL import Image
    y, x = np.meshgrid(np.arange(size) / size, np.arange(size) / size, indexing="ij"); rng = np.random.default_rng(5); cloud = lambda s: (lambda g: (g - g.min()) / np.ptp(g))(gaussian_filter(rng.normal(size=(size, size)), s, mode="wrap"))                  # noqa: E731
    mats = {}
    k = 8; r = np.abs(np.mod(x * k, 1) - 0.5) * 2; v = np.abs(np.mod(y * k * 1.5 + 0.55 * r, 1) - 0.5) * 2; loop = (1 - r ** 2.2) * (0.45 + 0.55 * (1 - v ** 2)); mats["knit"] = (0.62 + 0.38 * loop + 0.10 * (cloud(1.0) - 0.5), loop * 1.4 + 0.25 * cloud(1.2), 0.95 + 0 * x)
    w = np.mod((x * 24 + y * 24), 1); twist = 1 - np.abs(w - 0.5) * 2; mats["twill"] = (0.80 + 0.20 * twist + 0.12 * (cloud(1.0) - 0.5) + 0.08 * (cloud(20) - 0.5), 0.35 * twist + 0.10 * cloud(1.0), 0.86 + 0 * x)
    p = rng.random((900, 2)); q = np.vstack([p + [i, j] for i in (-1, 0, 1) for j in (-1, 0, 1)]); d, _ = cKDTree(q).query(np.column_stack([x.ravel(), y.ravel()]), k=2); wall = smooth((d[:, 1] - d[:, 0]).reshape(size, size), 0, 0.010); mats["leather"] = (0.86 + 0.14 * wall + 0.12 * (cloud(24) - 0.5), 0.30 * wall, 0.52 + 0.12 * cloud(12) - 0.06 * wall)
    a, b = np.mod(x * 10, 1), np.mod(y * 10, 1); over = np.mod(np.floor(x * 10) + np.floor(y * 10), 2) > 0; reed = np.where(over, np.sin(np.pi * a), np.sin(np.pi * b)); mats["straw"] = (0.62 + 0.38 * reed ** 0.6 + 0.16 * (cloud(6) - 0.5), 0.9 * reed, 0.78 + 0 * x)
    mats["felt"] = (0.90 + 0.16 * (cloud(1.4) - 0.5) + 0.10 * (cloud(16) - 0.5), 0.12 * cloud(1.6) + 0.08 * cloud(4), 0.97 + 0 * x)
    mats["gloss"] = (0.97 + 0 * x, 0 * x, 0.16 + 0.03 * cloud(10))
    for n, (c, h, ro) in mats.items():
        mm = TILE[n] / size; gy, gx = np.gradient(np.pad(h, 1, mode="wrap")); gx, gy = gx[1:-1, 1:-1] / mm, gy[1:-1, 1:-1] / mm; N = np.stack([-gx, gy, np.ones_like(gx)], -1); N /= np.linalg.norm(N, axis=-1, keepdims=True); occ = np.clip(1 - 0.5 * (h.max() - h) / max(np.ptp(h), 1e-6), 0, 1) if np.ptp(h) > 0 else 1 + 0 * x
        for s, im in (("albedo", np.repeat(np.clip(c, 0, 1)[..., None] ** (1 / 2.2), 3, 2)), ("normal", N * 0.5 + 0.5), ("arm", np.stack([occ, ro, 0 * x], -1))): Image.fromarray((np.clip(im, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(folder, "x%s_%s.jpg" % (n, s)), quality=94, subsampling=0)


if __name__ == "__main__": paint(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 512)
