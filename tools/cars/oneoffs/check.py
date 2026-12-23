"""Fit checks on a built car: what gets too close to the steering wheel, the wheels, the ground, or pokes through the skin."""
from car import *


def near(P, T, n=3):
    """Points spread over triangles, so big flat faces count too."""
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]; L = np.maximum.reduce([np.linalg.norm(a - b, axis=1), np.linalg.norm(b - c, axis=1), np.linalg.norm(a - c, axis=1)]); out = [P[np.unique(T)]]
    big = L > .02; a, b, c, L = a[big], b[big], c[big], L[big]
    for k, m in ((.08, 6), (.4, 24), (9, 70)):
        s = L <= k; 
        if s.any():
            u, v = [q.ravel() for q in np.meshgrid(np.arange(m + 1) / m, np.arange(m + 1) / m)]; w = u + v <= 1.0001; u, v = u[w][:, None, None], v[w][:, None, None]; out.append((a[s] + u * (b[s] - a[s]) + v * (c[s] - a[s])).reshape(-1, 3))
        a, b, c, L = a[~s], b[~s], c[~s], L[~s]
    return np.concatenate(out)


def fit(c, M, W, verbose=True):
    S = c.S; bad = []; col = lambda ch: tuple(np.round(ch[2][0], 2))
    ctr = np.array(S["cab"]["wheel"]); ax = np.array(c.hinge["steering"]["axis"]); r = S.get("steer", {}).get("r", .20)
    for k, p in M.items():
        if k in ("steering", "mid", "far"): continue
        for ch in p.ch:
            if abs(ch[0][:, 0] - ctr[0]).min() > r + .05 or abs(ch[0][:, 2] - ctr[2]).min() > .4: 
                if ch[0][:, 0].min() > ctr[0] + r + .05 or ch[0][:, 0].max() < ctr[0] - r - .05: continue
            q = near(ch[0], ch[5]) - ctr; h = q @ ax; rad = np.linalg.norm(q - h[:, None] * ax, axis=1); hit = np.hypot(rad - r, h) < .022
            if hit.any(): g = q[hit].mean(0) + ctr; bad.append(("steering wheel", k, len(ch[5]), int(hit.sum()), ch[3][0], col(ch), np.round(g, 2).tolist()))
            pokes = (rad < r - .02) & (h > -.002) & (h < .28)
            if pokes.any(): g = q[pokes].mean(0) + ctr; bad.append(("driver's hands", k, len(ch[5]), int(pokes.sum()), ch[3][0], col(ch), np.round(g, 2).tolist()))
    for f, z, t, R, w in (("front", S["zf"], S["trf"], S["R"], S["tw"]), ("rear", S["zr"], S["trr"], S.get("Rr", S["R"]), S.get("twr", S["tw"]))):
        for k, p in M.items():
            for ch in p.ch:
                q = ch[0]; h = (np.hypot(q[:, 1] - R, q[:, 2] - z) < R - .004) & (np.abs(q[:, 0] - t / 2) < w / 2 - .01) & (np.hypot(q[:, 1] - R, q[:, 2] - z) > S["rim"] * .5)
                if h.any(): bad.append((f + " tyre", k, len(ch[5]), int(h.sum()), ch[3][0], col(ch), np.round(q[h].mean(0), 2).tolist()))
    lo = min(p.arrays()[0][:, 1].min() for p in M.values() if p.tris()); 
    if lo < .06: bad.append(("ground", "-", 0, 0, 0, 0, round(float(lo), 3)))
    for ch in M["body"].ch:  # the engine and cabin under the hood line
        q = ch[0]; e = q[(np.abs(q[:, 2] - (S["L"] / 2 - S.get("engine", dict(d=0))["d"])) < .5) & (np.abs(q[:, 0]) < .2)]
    if verbose:
        for b in bad: print("   !", *b)
    return bad
