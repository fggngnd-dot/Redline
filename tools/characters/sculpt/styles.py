"""Hairstyles for the people of the street (people.py), beside Teo's sweep and Mara's long hair in groom.py: tight coils,
loose curls, a bob, hair tied back in a bun, a short crop, and beards. Every strand starts on the scalp and has its own way."""
import numpy as np

import groom
from groom import smooth, unit
from person import WHO

HAIR = WHO["hair"] if WHO else {}
BEARD = (WHO.get("beard") or {}) if WHO else {}
CENTRE = np.array([0.0, 28.0, -12.0])                                         # the middle of the skull


def frame(d):
    """Two directions square to each d."""
    a = unit(np.cross(d, np.where(np.abs(d[:, 1:2]) < 0.8, [[0, 1.0, 0]], [[1.0, 0, 0]]))); return a, np.cross(d, a)


def off_scalp(g, q, least):
    hit = g.tree.query(q, workers=-1)[1]; h = ((q - g.V[hit]) * g.N[hit]).sum(1); near = np.linalg.norm(q - g.V[hit], axis=1) < 25
    return q + g.N[hit] * (np.clip(least - h, 0, 8) * near)[:, None]


def tone_of(rng, clump, n, by=0.12):
    groom.scalp_hair.tone = (1 + by * rng.normal(size=clump.max() + 1).clip(-1.6, 1.6)[clump] + 0.05 * rng.normal(size=n))[:, None]


def coils(g, n, rng, points=24):
    """Tightly coiled hair: each strand a small spring standing out from the head; many of them make the soft, matt outline."""
    R, N, P = g.scatter("roots", n, rng); L = float(HAIR["length"]); fade = HAIR.get("fade", 0.0); edge = g.M["scalp"][g.tree.query(R)[1]]
    high = smooth(P[:, 1], 46, 90); long = L * (1 - fade * (1 - high) * (1 - 2.2 / L)); long = np.maximum(long * (0.35 + 0.65 * smooth(edge, 0.15, 0.95)), 1.4) * rng.uniform(0.72, 1.06, n)
    way = unit(unit(R - CENTRE) * (0.35 + 0.35 * min(L / 30, 1)) + N * 0.6 + 0.20 * rng.normal(size=(n, 3))); a, b = frame(way)
    r = np.minimum(1.15 * rng.uniform(0.7, 1.3, n), 0.30 * long + 0.15); pitch = 3.6 * rng.uniform(0.8, 1.25, n); ph = 6.283 * rng.random(n); spin = rng.choice([-1, 1], n)
    t = np.linspace(0, 1, points)[None]; turns = np.minimum(long / pitch, (points - 1) / 5.0)[:, None]; an = ph[:, None] + spin[:, None] * 6.283 * turns * t; rr = r[:, None] * smooth(t, 0, 0.18)
    k = max(20, n // 60); c = rng.choice(n, k, replace=False); who = groom.cKDTree(R[c]).query(R)[1]                       # small tufts lean together
    lean = 0.13 * unit(rng.normal(size=(k, 3)))[who]
    pts = R[:, None] - N[:, None] * 0.4 + (way[:, None] + lean[:, None] * t[..., None]) * (long[:, None] * t)[..., None] + (rr * np.cos(an))[..., None] * a[:, None] + (rr * np.sin(an))[..., None] * b[:, None]
    tone_of(rng, who, n, 0.09); return pts, 0.040


def curls(g, n, rng, points=34):
    """Loose ringlets: locks of a few dozen hairs that share one spiral, lifted off the head by those under them, falling with their weight."""
    R, N, P = g.scatter("roots", n, rng); L = float(HAIR["length"]); loc = HAIR.get("locs", 0); k = 240 if loc else max(60, n // 55); c = rng.choice(n, k, replace=False); who = groom.cKDTree(R[c]).query(R + rng.normal(0, 0.2 if loc else 1.0, (n, 3)))[1]
    r, nn = R[c], N[c]; edge = g.M["scalp"][g.tree.query(r)[1]]; long = L * rng.uniform(0.70, 1.12, k) * (0.62 + 0.38 * smooth(edge, 0.2, 0.9)) * (1 + 0.18 * smooth(-r[:, 2], 0, 70))
    M = points; d = unit(nn * (0.35 if loc else 0.75) + unit(r - CENTRE) * (0.2 if loc else 0.6) + (np.array([0, -0.15, 0]) if loc else 0) + 0.30 * rng.normal(size=(k, 3))); d[:, 2] -= (1.9 if loc else 0.55) * smooth(r[:, 2], -10 if loc else 25, 45 if loc else 70); d[:, 0] += (0.7 * np.sign(r[:, 0]) * smooth(r[:, 2], 0, 50) if loc else 0); 
    if loc:                                                                    # heavy cords lie down from the root: over the crown they part to the sides and back, never up
        top = smooth(r[:, 1], 50, 85); d[:, 0] += 0.8 * top * np.where(r[:, 0] < 0, -1, 1); d[:, 2] -= 0.35 * top; d[:, 1] = np.minimum(d[:, 1], 0.12 * np.hypot(d[:, 0], d[:, 2]))
    d = unit(d); q = r - nn * 0.4; path = np.zeros((k, M, 3)); path[:, 0] = q; h = (long / (M - 1))[:, None]
    for i in range(1, M):
        t = i / (M - 1); q = q + d * h; q = off_scalp(g, q, 1.0 + (3.5 if loc else 9) * smooth(t, 0, 0.4))
        front = smooth(q[:, 2], 22, 60) * smooth(62 - q[:, 1], 0, 30); s = np.where(r[:, 0] < 0, -1.0, 1.0); q[:, 0] += s * front * np.clip(78 - s * q[:, 0], 0, 9.0 if loc else 3.2); q[:, 2] -= 1.0 * front      # never across the face
        path[:, i] = q; d = unit(d + np.column_stack([np.zeros(k), np.full(k, -0.34 if loc else -0.085), np.zeros(k)]) * ((0.6 + 1.2 * t) if not loc else (0.25 + 1.6 * t) * (1 - 0.6 * smooth(q[:, 2], 0, 40) * smooth(q[:, 1], 55, 75))[:, None]) + 0.035 * rng.normal(size=(k, 3)))
    rad = rng.uniform(3.2, 6.2, k); pitch = rng.uniform(14, 23, k); ph = 6.283 * rng.random(k); spin = rng.choice([-1, 1], k)
    if loc: rad = rng.uniform(2.6, 3.5, k); pitch = rng.uniform(11, 16, k)                 # matted into cords as thick as a pencil
    t = np.linspace(0, 1, M)[None]; s_mm = t * long[who][:, None]; G = path[who]; T = np.gradient(G, axis=1); T = T / np.maximum(np.linalg.norm(T, axis=2, keepdims=True), 1e-9)
    up = unit(np.cross(T[:, 0], [0.31, 0.2, 0.93])); A = up[:, None] - T * (up[:, None] * T).sum(2, keepdims=True); A = A / np.maximum(np.linalg.norm(A, axis=2, keepdims=True), 1e-6); Bn = np.cross(T, A)
    own = 6.283 * rng.random(n) if loc else rng.normal(0, 0.55, n); an = (ph[who] + own)[:, None] + spin[who][:, None] * 6.283 * s_mm / pitch[who][:, None]; stray = rng.random(n) < (0.015 if loc else 0.07); rr = (rad[who] * rng.uniform(0.75, 1.15, n) * np.where(stray, 1.7, 1.0))[:, None] * smooth(s_mm, 0, 20) * (np.sqrt(np.clip((1 - t) * 14, 0.05, 1)) if loc else 1)
    pull = (0.04 if loc else 0.30) + (0.96 if loc else 0.70) * (1 - (smooth(s_mm, 1.5, 15) if loc else smooth(t, 0.0, 0.35))); pts = G + (R - r[who])[:, None] * pull[..., None] + (rr * np.cos(an))[..., None] * A + (rr * np.sin(an))[..., None] * Bn
    cut = (1 - 0.25 * rng.random(n) ** 2)[:, None]; at = t * cut * (M - 1); j = np.minimum(at.astype(int), M - 2); f = (at - j)[..., None]; i = np.arange(n)[:, None]; pts = pts[i, j] * (1 - f) + pts[i, j + 1] * f
    if loc:                                                                    # the hairline itself is fine short hairs smoothed back to the first row of cords, too short to be gathered in
        rim = g.M["scalp"][g.tree.query(R)[1]]; baby = rng.random(n) < 0.75 * (1 - smooth(rim, 0.25, 0.80)); m = int(baby.sum()); Rb, Nb = R[baby], N[baby]; to = unit(CENTRE + [0, 45, -30] - Rb) + 0.28 * rng.normal(size=(m, 3)); to = unit(to - Nb * (to * Nb).sum(1, keepdims=True))
        far = rng.uniform(5, 15, m)[:, None] * t; B = Rb[:, None] + to[:, None] * far[..., None] + Nb[:, None] * (0.25 + 0.9 * np.sin(3.1 * t) * rng.uniform(0.3, 1, (m, 1)))[..., None]
        for i in range(1, M): B[:, i] = off_scalp(g, B[:, i], 0.35)
        pts[baby] = B
    pts[:, 0] = R - N * 0.4; tone_of(rng, who, n, 0.15); return pts, 0.044


def bun(g, n, rng, points=30):
    """Combed back over the head and wound into a bun behind the crown, or (tail: mm) tied there and let hang; short new hairs loose along the hairline."""
    R, N, P = g.scatter("roots", n, rng); knot = np.array([0.0, 44.0, -101.0]); mid = knot + [0, 5.0, -17.0]; big = np.array([27.0, 25.0, 20.0]); edge = g.M["scalp"][g.tree.query(R)[1]]
    k = max(60, n // 45); c = rng.choice(n, k, replace=False); who = groom.cKDTree(R[c]).query(R)[1]; aim = knot + rng.normal(0, 1, (n, 3)) * [7, 6, 2]; tail = float(HAIR.get("tail", 0)); M = 74 + int(tail / 5.2); h = 5.2; q = R - N * 0.4; path = np.zeros((n, M, 3)); path[:, 0] = q
    d = unit(aim - R); d = unit(d - N * (d * N).sum(1, keepdims=True) + N * 0.25); inside = np.zeros(n, bool); age = np.zeros(n); axis = unit(np.array([[0.12, 0.25, 1.0]]) + 0.16 * rng.normal(size=(n, 3))); layer = rng.uniform(0.72, 1.0, n) ** 0.5
    height = 0.7 + 4.5 * rng.random(n) * smooth(np.linalg.norm(R - knot, axis=1), 170, 30) + 1.6 * rng.random(k)[who]
    for i in range(1, M):
        q = q + d * h; hit = g.tree.query(q, workers=-1)[1]; nn = g.N[hit]; above = ((q - g.V[hit]) * nn).sum(1)
        out = ~inside; q = q + nn * (np.where(out, height * smooth(i * h, 0, 26) + 0.5 - above, 0).clip(-2.2, 4))[:, None]
        to = aim - q; far = np.linalg.norm(to, axis=1); inside |= far < 13; way = unit(to - nn * (to * nn).sum(1, keepdims=True) * smooth(far, 15, 45)[:, None])
        e = (q - mid) / big; ln = np.linalg.norm(e, axis=1, keepdims=True); age += inside; round_ = unit(np.cross(axis, e)); fix = -(ln - layer[:, None]) * unit(e) * 0.8; wind = unit(round_ + fix)
        if tail: wind = unit(np.column_stack([0.10 * axis[:, 0] * 6 * np.exp(-age / 6), np.full(n, -1.0), -1.5 * np.exp(-age / 3.5) + 0.10]) + 0.05 * rng.normal(size=(n, 3)))
        d = np.where(inside[:, None], unit(d * 0.45 + wind * 0.8), unit(d * 0.55 + way * 0.55)); path[:, i] = q
    baby = rng.random(n) < 0.22 * (1 - smooth(edge, 0.25, 0.75)); steps = np.where(baby, rng.uniform(2, 7, n), np.argmax(np.linalg.norm(path - mid, axis=2) < 24, axis=1) + (tail / h * rng.uniform(0.82, 1.0, n) if tail else rng.uniform(14, 40, n))).clip(2, M - 1.01)
    t = np.linspace(0, 1, points)[None]; at = t * steps[:, None]; j = np.minimum(at.astype(int), M - 2); f = (at - j)[..., None]; i = np.arange(n)[:, None]; pts = path[i, j] * (1 - f) + path[i, j + 1] * f
    pts = pts + (0.8 * baby)[:, None, None] * rng.normal(size=(n, 1, 3)) * (t[..., None] ** 2) * 6; pts[:, 0] = R - N * 0.4; tone_of(rng, who, n, 0.13); return pts, 0.044


def crop(g, n, rng, points=7):
    """Clipped short all over, a little longer on top, lying the way it grows."""
    R, N, P = g.scatter("roots", n, rng); L = float(HAIR["length"]); top = smooth(P[:, 1], 48, 88); edge = g.M["scalp"][g.tree.query(R)[1]]
    long = (0.55 + 1.0 * top) * L * rng.uniform(0.75, 1.1, n) * (0.5 + 0.5 * smooth(edge, 0.2, 0.9)); away = unit(R - groom.CROWN)
    comb = top[:, None] * (0.6 * away + [0.10, 0, 0.6]) + (1 - top[:, None]) * [0, -1.0, 0.12]; comb = unit(comb - N * (comb * N).sum(1, keepdims=True)); wild = rng.normal(size=(n, 3)); d = unit(N * 0.62 + comb * 0.8 + 0.20 * wild)
    t = np.linspace(0, 1, points)[None, :, None]; pts = R[:, None] - N[:, None] * 0.3 + d[:, None] * long[:, None, None] * t + (comb - 0.5 * N)[:, None] * (0.22 * long)[:, None, None] * t * t
    groom.scalp_hair.tone = (1 + 0.08 * rng.normal(size=n))[:, None]; return pts, 0.042


def beard(g, n, rng, points=9):
    """A full beard and moustache: longest on the chin, short up the cheeks, coiled or wavy with the hair of the head."""
    R, N, P = g.scatter("beard", n, rng); L = float(BEARD["length"]); x, y = np.abs(P[:, 0]), P[:, 1]; edge = g.M["beard"][g.tree.query(R)[1]]
    lip = (y > -69) & (x < 30) & (P[:, 2] > 66); long = L * (0.42 + 0.58 * np.exp(-(x / 34) ** 2) * smooth(-y, 70, 92)) * (0.35 + 0.65 * smooth(edge, 0.1, 0.7)); long = np.where(lip, np.minimum(0.55 * L + 2.0, 8.0), long) * rng.uniform(0.7, 1.1, n)
    long = np.where(lip, np.minimum(long, 1.0 + 0.95 * np.clip(y + 58 + 0.16 * x, 0, None)), long)                       # the moustache is trimmed at the lip
    s = np.sign(P[:, 0]); down = np.column_stack([np.where(lip, 0.75 * s * smooth(x, 1, 12), 0.10 * s), np.full(n, -1.0), np.where(lip, 0.1, 0.28)]); down = unit(down - N * (down * N).sum(1, keepdims=True)); d = unit(N * np.where(lip, 0.35, 0.55)[:, None] + down * 0.85 + 0.20 * rng.normal(size=(n, 3)))
    t = np.linspace(0, 1, points)[None]; pts = R[:, None] - N[:, None] * 0.3 + d[:, None] * (long[:, None] * t)[..., None] + (np.array([0, -1.0, 0]) - 0.4 * N)[:, None] * (0.22 * long[:, None] * t * t)[..., None]
    a, b = frame(d); curl = 1.0 if HAIR.get("style") == "coils" else 0.45; an = 6.283 * (rng.random(n)[:, None] + t * (long / 7.5).clip(0.2, 1.6)[:, None]); rr = curl * 0.10 * np.minimum(long, 9)[:, None] * smooth(t, 0, 0.3)
    pts = pts + (rr * np.cos(an))[..., None] * a[:, None] + (rr * np.sin(an))[..., None] * b[:, None]; hit = g.tree.query(pts[:, 1:].reshape(-1, 3), workers=-1)[1]; q = pts[:, 1:].reshape(-1, 3); h = ((q - g.V[hit]) * g.N[hit]).sum(1); pts[:, 1:] = (q + g.N[hit] * np.clip(0.5 - h, 0, 3)[:, None]).reshape(n, points - 1, 3)
    return pts, 0.048


def colours(rng, n, base, grey, vary):
    """Each hair's own colour; `grey` of them have lost theirs."""
    c = np.array(base) * (1 + vary * rng.normal(size=(n, 1)).clip(-2, 2)) * (1 + 0.05 * rng.normal(size=(n, 3))); m = np.clip(grey + 0.26 * rng.normal(size=n), 0, 1)[:, None] if grey > 0 else 0.0            # by degrees: pure white beside pure dark read as salt from a few steps away
    return c + (np.array([0.30, 0.29, 0.275]) * rng.uniform(0.75, 1.15, (n, 1)) - c) * m


STYLES = dict(coils=coils, curls=curls, locs=curls, bun=bun, pony=bun, crop=crop)
