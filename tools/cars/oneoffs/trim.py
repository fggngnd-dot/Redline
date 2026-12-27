"""Trim skins: real material panels laid over a model's own cabin surfaces (detail raise, round 3).

A handed-over car's cabin is often one dark plain colour over big surfaces: the dash, the console, the door
cards, the seat shells. A trim panel is a copy of a region of that surface, cut cleanly to the region, finely
divided so it can carry a material's pattern in its vertex colours (leather grain, suede nap, carbon twill, carpet
fibre), lifted a millimetre or two off the surface it covers, its edge closed down to the surface (which reads as
the panel's seam), and stitched: a row of thread dashes a few millimetres in from the edge, following it.

  skin(P, N, T, tris, inside, mat, ...)   one panel over triangles `tris` of a mesh, cut to `inside(points)`
  seam_stitch(P, N, T, tris, ...)         stitching along a surface's own creases (a seat's panel seams)
"""
import numpy as np
from kit import Part, look, PLAIN, METAL, PAINT


def _hash(i, j, k):
    h = (i * 73856093) ^ (j * 19349663) ^ (k * 83492791)
    h = (h ^ (h >> 13)) * 1274126177
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def vnoise(P, f):
    """Value noise in 0..1 at points P (n, 3), cell size 1/f."""
    Q = np.asarray(P, float) * f; I = np.floor(Q).astype(np.int64); F = Q - I; F = F * F * (3 - 2 * F)
    out = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (F[:, 0] if dx else 1 - F[:, 0]) * (F[:, 1] if dy else 1 - F[:, 1]) * (F[:, 2] if dz else 1 - F[:, 2])
                out = out + w * _hash(I[:, 0] + dx, I[:, 1] + dy, I[:, 2] + dz)
    return out


# --- materials: (look, colour of each vertex from its position and normal) ---
def leather(base, rough=0.0):
    """Leather: a fixed colour in the shaders' satin coat (paint, uv -1 -1): a soft sheen, never weathered."""
    b = np.asarray(base, float)
    return look(PAINT, tuple(b), -1.0, -1.0), lambda P, N: b * (0.90 + 0.14 * vnoise(P, 60.0)[:, None] + 0.05 * vnoise(P, 11.0)[:, None])


def suede(base):
    b = np.asarray(base, float)
    return look(PLAIN, tuple(b)), lambda P, N: b * (0.90 + 0.18 * vnoise(P, 70.0)[:, None] + 0.04 * vnoise(P, 23.0)[:, None])


def carpet(base):
    b = np.asarray(base, float)
    return look(PLAIN, tuple(b)), lambda P, N: b * (0.90 + 0.16 * vnoise(P, 55.0)[:, None] + 0.04 * vnoise(P, 9.0)[:, None])


def carbon(tow=0.015, a=(0.060, 0.062, 0.068), b=(0.170, 0.174, 0.184), rough=0.22):
    """2x2 twill: tows `tow` wide; every other pair of tows passes over, stepping one each row, so the weave's
    diagonal shows. Woven in the panel's own plane: u, v from the normal."""
    A, B = np.asarray(a, float), np.asarray(b, float)
    def col(P, N):
        n = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        ref = np.where(np.abs(n[:, 1:2]) < 0.8, np.array([[0.0, 1.0, 0.0]]), np.array([[0.0, 0.0, 1.0]]))
        u = np.cross(ref, n); u /= np.maximum(np.linalg.norm(u, axis=1, keepdims=True), 1e-9); v = np.cross(n, u)
        pu, pv = (P * u).sum(1) / tow, (P * v).sum(1) / tow
        i, j = np.floor(pu).astype(np.int64), np.floor(pv).astype(np.int64)
        warp = ((i - j) % 4) < 2
        f = np.where(warp, pu - i, pv - j)          # across the tow: its rounded crown catches the light
        crown = 1.0 - (2 * f - 1) ** 2
        t = np.where(warp, 0.25, 0.85)[:, None] * (0.55 + 0.45 * crown[:, None])
        return A + (B - A) * t
    return look(PAINT, tuple(B), -1.0, -2.0), col   # a fixed colour under a full clear coat (uv.y -2: cabin gloss)


def _subdivide(A, B, C, NA, NB, NC, h, cap=400000):
    """Halves triangles across their longest edge until no edge is longer than h (a long thin triangle becomes
    a row of pieces, not thousands of slivers)."""
    out = []
    while len(A):
        lab, lbc, lca = np.linalg.norm(B - A, axis=1), np.linalg.norm(C - B, axis=1), np.linalg.norm(A - C, axis=1)
        L = np.maximum(np.maximum(lab, lbc), lca); big = L > h
        out.append((A[~big], B[~big], C[~big], NA[~big], NB[~big], NC[~big]))
        A, B, C, NA, NB, NC, lab, lbc, lca = (x[big] for x in (A, B, C, NA, NB, NC, lab, lbc, lca))
        if not len(A) or sum(len(o[0]) for o in out) + 2 * len(A) > cap:
            out.append((A, B, C, NA, NB, NC)); break
        # rotate each triangle so its longest edge is A-B
        r1 = (lbc >= lab) & (lbc >= lca); r2 = (lca >= lab) & (lca >= lbc) & ~r1
        for r, (pa, pb, pc) in ((r1, (1, 2, 0)), (r2, (2, 0, 1))):
            V = [A[r], B[r], C[r]]; W = [NA[r], NB[r], NC[r]]
            A[r], B[r], C[r] = V[pa], V[pb], V[pc]; NA[r], NB[r], NC[r] = W[pa], W[pb], W[pc]
        mab, nmab = (A + B) / 2, (NA + NB) / 2
        A, B, C, NA, NB, NC = (np.concatenate(x) for x in ((A, mab), (mab, B), (C, C), (NA, nmab), (nmab, NB), (NC, NC)))
    return tuple(np.concatenate([o[k] for o in out]) for k in range(6))


def _clip(A, B, C, NA, NB, NC, ax, v, keep_above):
    """Cuts triangles exactly along the plane P[ax] = v, keeping the side above (or below) it."""
    V = np.stack([A, B, C], 1); W = np.stack([NA, NB, NC], 1)
    d = (V[:, :, ax] - v) * (1 if keep_above else -1); inn = d >= 0; k = inn.sum(1)
    outs = [(V[k == 3], W[k == 3])]
    for want in (1, 2):
        s = k == want
        if not s.any(): continue
        Vs, Ws, ds, ins = V[s], W[s], d[s], inn[s]
        # rotate so the odd one out is first: for 1 in, the inside vertex; for 2 in, the outside one
        odd = np.argmax(ins if want == 1 else ~ins, 1)
        r = (odd[:, None] + np.arange(3)[None]) % 3
        Vs = np.take_along_axis(Vs, r[:, :, None], 1); Ws = np.take_along_axis(Ws, r[:, :, None], 1); ds = np.take_along_axis(ds, r, 1)
        t1 = (ds[:, 0] / (ds[:, 0] - ds[:, 1]))[:, None]; t2 = (ds[:, 0] / (ds[:, 0] - ds[:, 2]))[:, None]
        p1 = Vs[:, 0] + (Vs[:, 1] - Vs[:, 0]) * t1; p2 = Vs[:, 0] + (Vs[:, 2] - Vs[:, 0]) * t2
        n1 = Ws[:, 0] + (Ws[:, 1] - Ws[:, 0]) * t1; n2 = Ws[:, 0] + (Ws[:, 2] - Ws[:, 0]) * t2
        if want == 1:
            outs.append((np.stack([Vs[:, 0], p1, p2], 1), np.stack([Ws[:, 0], n1, n2], 1)))
        else:
            outs.append((np.stack([p1, Vs[:, 1], Vs[:, 2]], 1), np.stack([n1, Ws[:, 1], Ws[:, 2]], 1)))
            outs.append((np.stack([p1, Vs[:, 2], p2], 1), np.stack([n1, Ws[:, 2], n2], 1)))
    V = np.concatenate([o[0] for o in outs]); W = np.concatenate([o[1] for o in outs])
    return V[:, 0], V[:, 1], V[:, 2], W[:, 0], W[:, 1], W[:, 2]


def _unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def skin(P, N, T, tris, inside, mat, h=0.006, lift=0.0015, stitch=None, inset=0.006, edge=0.55, mark_cabin=True, planes=()):
    """One trim panel over triangles `tris` (indices into T) of a mesh (P, N, T), cut to inside(points) -> bool.
    mat = (look, colour function). stitch = thread colour or None. Returns a Part (empty if nothing is left)."""
    lk, colf = mat; out = Part("trim")
    if len(tris) == 0: return out
    t = T[tris]
    A, B, C, NA, NB, NC = _subdivide(P[t[:, 0]], P[t[:, 1]], P[t[:, 2]], N[t[:, 0]], N[t[:, 1]], N[t[:, 2]], h)
    for ax, v, above in planes:   # exact cuts: clean straight panel edges
        A, B, C, NA, NB, NC = _clip(A, B, C, NA, NB, NC, ax, v, above)
    ar = np.linalg.norm(np.cross(B - A, C - A), axis=1); ok = ar > 1e-10
    A, B, C, NA, NB, NC = A[ok], B[ok], C[ok], NA[ok], NB[ok], NC[ok]
    cen = (A + B + C) / 3; keep = inside(cen)
    A, B, C, NA, NB, NC, cen = A[keep], B[keep], C[keep], NA[keep], NB[keep], NC[keep], cen[keep]
    if not len(A): return out
    fn = _unit(np.cross(B - A, C - A)); NA, NB, NC = (_unit(n_) for n_ in (NA, NB, NC))
    # the panel faces the way the surface does
    flip = (fn * (NA + NB + NC)).sum(1) < 0; B[flip], C[flip] = C[flip].copy(), B[flip].copy(); NB[flip], NC[flip] = NC[flip].copy(), NB[flip].copy()
    fn = _unit(np.cross(B - A, C - A))
    V = np.concatenate([A + NA * lift, B + NB * lift, C + NC * lift]); VN = np.concatenate([NA, NB, NC])
    n = len(A); TT = np.stack([np.arange(n), np.arange(n, 2 * n), np.arange(2 * n, 3 * n)], 1)
    uv = (lk[2], lk[3] if lk[3] < -0.5 else (-1.0 if mark_cabin else lk[3]))
    out.raw(V, VN, TT, lk, col=np.clip(colf(V, VN), 0, 1), uv=np.tile(uv, (len(V), 1)))
    # --- the edge: edges with nothing of the panel beyond them ---
    from scipy.spatial import cKDTree
    kd = cKDTree(cen); hs = h * 0.5
    E0 = np.concatenate([A, B, C]); E1 = np.concatenate([B, C, A]); EN = np.concatenate([fn, fn, fn]); EC = np.concatenate([cen, cen, cen])
    mid = (E0 + E1) / 2; e = _unit(E1 - E0); perp = _unit(np.cross(EN, e)); perp *= np.sign(((EC - mid) * perp).sum(1))[:, None]
    probe = mid - perp * hs * 0.6
    d, _ = kd.query(probe)
    L = np.linalg.norm(E1 - E0, axis=1)
    bnd = (~inside(probe) | (d > h * 0.75)) & (L > 1e-5)
    if bnd.any():
        a, b, nn = E0[bnd], E1[bnd], EN[bnd]; m_ = len(a)
        # the closed edge, down to the surface: a darker band
        W = np.concatenate([a + nn * lift, b + nn * lift, b - nn * 0.0004, a - nn * 0.0004]); WN = np.concatenate([-perp[bnd]] * 4)
        WT = np.concatenate([np.stack([np.arange(m_), np.arange(m_, 2 * m_), np.arange(2 * m_, 3 * m_)], 1),
                             np.stack([np.arange(m_), np.arange(2 * m_, 3 * m_), np.arange(3 * m_, 4 * m_)], 1)])
        wc = np.clip(colf(W, np.concatenate([nn] * 4)) * edge, 0, 1)
        out.raw(W, WN, WT, lk, col=wc, uv=np.tile(uv, (len(W), 1)))
        if stitch is not None:
            q = (a + b) / 2 + perp[bnd] * inset + nn * (lift + 0.0004); ok = inside(q) & (kd.query(q)[0] < h)
            dl = np.minimum(L[bnd] * 0.55, 0.006)
            stitches(out, q[ok], e[bnd][ok], nn[ok], dl[ok], stitch)
    return out


def stitches(out, q, e, n, dl, col, w=0.0011, ht=0.0005):
    """Thread dashes centred at q along e, lying on surfaces of normal n, each dl long."""
    if not len(q): return
    s = _unit(np.cross(n, e)); m_ = len(q); hl = (dl / 2)[:, None]
    c = [q - e * hl - s * w / 2, q + e * hl - s * w / 2, q + e * hl + s * w / 2, q - e * hl + s * w / 2]
    top = [p + n * ht for p in c]
    V = np.concatenate(c + top); VN = np.concatenate([n] * 4 + [n] * 4)
    idx = lambda k: np.arange(m_) + k * m_  # noqa: E731
    faces = [(4, 5, 6), (4, 6, 7), (0, 1, 5), (0, 5, 4), (1, 2, 6), (1, 6, 5), (2, 3, 7), (2, 7, 6), (3, 0, 4), (3, 4, 7)]
    TT = np.concatenate([np.stack([idx(a), idx(b), idx(c_)], 1) for a, b, c_ in faces])
    lk = look(PLAIN, tuple(col))
    out.raw(V, VN, TT, lk, col=np.tile(col, (len(V), 1)), uv=np.tile((0.0, -1.0), (len(V), 1)))


def seam_stitch(P, N, T, tris, col, crease=28.0, inset=0.005, lift=0.0006, double=True, min_len=0.0, max_turn=180.0,
                min_run=0.0, fcol=None, valley_run=0.35):
    """Stitching along a surface's own seams: the edges where two of its faces meet at more than `crease` degrees
    (a seat's panels, a bolster's welt), a row each side (twin-needle) a few millimetres in. min_len drops the short
    edges (a seam's corners, where a coarse model's edges fan round and the dashes went loopy); max_turn drops seam
    edges sharper than that (a cover's folded corner rather than a sewn seam). min_run drops runs shorter than that;
    with fcol (a colour per triangle of tris) a VALLEY between faces of one colour shorter than valley_run is
    left bare: a pleat pressed into one panel, not a sewn seam (loose dashes in the middle of a dark insert)."""
    out = Part("stitch")
    t = T[tris]; A, B, C = P[t[:, 0]], P[t[:, 1]], P[t[:, 2]]; fn = _unit(np.cross(B - A, C - A))
    # edges keyed by their rounded end points (0.05 mm), either way round
    def key(p):
        q = np.round(p * 2e4).astype(np.int64) + 200000
        return (q[:, 0] * 400000 + q[:, 1]) * 400000 + q[:, 2]
    ea = np.concatenate([A, B, C]); eb = np.concatenate([B, C, A]); en = np.concatenate([fn, fn, fn]); ec = np.concatenate([(A + B + C) / 3] * 3)
    ka, kb = key(ea), key(eb)
    K = np.stack([np.minimum(ka, kb), np.maximum(ka, kb)], 1)
    order = np.lexsort(K.T[::-1]); Ks = K[order]
    same = np.all(Ks[1:] == Ks[:-1], 1)
    i0, i1 = order[:-1][same], order[1:][same]
    cosang = (en[i0] * en[i1]).sum(1)
    sharp = (cosang < np.cos(np.radians(crease))) & (cosang > np.cos(np.radians(max_turn)))
    if min_len > 0:
        sharp &= np.linalg.norm(eb[i0] - ea[i0], axis=1) > min_len
    if min_run > 0 and sharp.any():
        # only seams that run on: a crease edge on its own in the middle of a panel (a fold of the model's mesh, not a
        # seam) left a short loose dash there. Sharp edges joined end to end; runs shorter than min_run dropped.
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        ks = np.where(sharp)[0]
        ka_s, kb_s = ka[i0[ks]], kb[i0[ks]]
        nodes, inv = np.unique(np.r_[ka_s, kb_s], return_inverse=True)
        a_, b_ = inv[:len(ks)], inv[len(ks):]
        # a run is a chain of edges through points where exactly two sharp edges meet: a fold that touches a real
        # seam (a pleat line ending on the panel border) is still its own short run
        deg = np.bincount(np.r_[a_, b_], minlength=len(nodes))
        e = np.arange(len(ks))
        inc = np.r_[a_, b_]
        ein = np.r_[e, e]
        mid = deg[inc] == 2
        order = np.argsort(inc[mid], kind="stable")
        pairs = ein[mid][order].reshape(-1, 2)          # the two edges at each chain point
        g = coo_matrix((np.ones(len(pairs)), (pairs[:, 0], pairs[:, 1])), (len(ks), len(ks)))
        _, lab = connected_components(g, directed=False)
        Ls = np.linalg.norm(eb[i0[ks]] - ea[i0[ks]], axis=1)
        run = np.bincount(lab, Ls, minlength=lab.max() + 1)
        drop = run[lab] < min_run
        if fcol is not None:
            fc = np.concatenate([fcol, fcol, fcol])
            mid_e = (ea[i0[ks]] + eb[i0[ks]]) / 2
            valley = ((ec[i1[ks]] - mid_e) * en[i0[ks]]).sum(1) > 0
            one_col = np.abs(fc[i0[ks]] - fc[i1[ks]]).max(1) < .03
            drop |= valley & one_col & (run[lab] < valley_run)
        sharp[ks[drop]] = False
    q_all, e_all, n_all, d_all = [], [], [], []
    for i in (i0[sharp], i1[sharp]) if double else (i0[sharp],):
        a, b, nn = ea[i], eb[i], en[i]; mid = (a + b) / 2; e = _unit(b - a); L = np.linalg.norm(b - a, axis=1)
        perp = _unit(np.cross(nn, e)); perp *= np.sign(((ec[i] - mid) * perp).sum(1))[:, None]
        # long edges carry several dashes
        for frac in (0.25, 0.75):
            ok = L > 0.012 if frac == 0.25 else L > 0.0
            fr = np.where(L > 0.012, frac, 0.5)
            q = a + (b - a) * fr[:, None] + perp * inset + nn * lift
            q_all.append(q[ok]); e_all.append(e[ok]); n_all.append(nn[ok]); d_all.append(np.minimum(L[ok] * 0.4, 0.006))
    if q_all:
        q, e, nn, dl = (np.concatenate(x) for x in (q_all, e_all, n_all, d_all))
        # one dash per 9 mm along a seam at most (edges shorter than that would crowd)
        good = dl > 0.0015
        stitches(out, q[good], e[good], nn[good], dl[good], col)
    return out
