"""From finished garments to the game's pack: which body points each vertex rides
on, what covers what, edges with real thickness, and the painted atlases."""

import os

import bpy
import mathutils
import numpy as np

import dk_body as B
import dk_cut as C
import dk_dress as DR
import dk_drape as D
import dk_paint as PT
from dk_form import sm

V3 = mathutils.Vector
# Who may be worn over whom: a higher number goes over a lower one.
LEVEL = dict(shoes=0, tabi=0, pumps=0, shirt=1, blouse=1, trousers=2, worktrousers=2, skirt=2, dress=2, tie=3, bowtie=3, waistcoat=4,
             jacket=5, barman=5, student=5, workshirt=5, raincoat=6, raincoat_w=6, fedora=9, cap=9)
# How far inside its own edge a garment is trusted to hide what is under it (metres).
MARGIN = dict(tie=0.007, bowtie=0.006, trousers=0.014, worktrousers=0.018, skirt=0.014, waistcoat=0.014, jacket=0.026, barman=0.026, raincoat=0.035, raincoat_w=0.035)
TUBES = ("skirt", "dress", "raincoat", "raincoat_w")
# How many rings of cloth inside an open edge get a lining where people see far in: up a skirt's
# back when someone sits, up a wide sleeve when they reach.
SEEN_INSIDE = {("skirt", "skirt"): 18, ("dress", "body"): 14, ("raincoat", "body"): 15, ("raincoat_w", "body"): 17,
               ("raincoat", "sleeve"): 7, ("raincoat_w", "sleeve"): 7, ("workshirt", "sleeve"): 11, ("workshirt", "body"): 6, ("worktrousers", "leg"): 3}
KIND_LOOSE = dict(raincoat=0.65, raincoat_w=0.65, skirt=0.6, dress=0.12, jacket=0.18, barman=0.12, student=0.10, workshirt=0.25, tie=0.30)


def faces_open(sw):
    """Open border edges of a welded mesh, and how many rings of faces each face is from them."""
    F = sw.F
    n = len(F)
    e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 3]], F[:, [3, 0]]])
    fid = np.tile(np.arange(n), 4)
    ok = e[:, 0] != e[:, 1]
    key = np.sort(e, 1)
    k = key[:, 0].astype(np.int64) * len(sw.P) + key[:, 1]
    _u, inv, cnt = np.unique(k, return_inverse=True, return_counts=True)
    border = ok & (cnt[inv] == 1)
    ring = np.full(n, 99)
    pts = np.zeros(len(sw.P), bool); pts[e[border].ravel()] = True
    for r in range(1, 30):
        hit = pts[F].any(1) & (ring == 99)
        ring[hit] = r
        pts[F[hit].ravel()] = True
        if not hit.any(): break
    return e[border], fid[border], ring


class Built:
    """One garment, ready to be written: outer points with anchors, then edges and facings."""


def flatten(g):
    """All of a garment's vertices and triangles, with facings and edge thickness."""
    b = Built(); b.g = g
    main = D.Sewn(g.main)
    P, N, piece, s, t, F = [], [], [], [], [], []
    src, off = [], 0                                   # src: outer vertex each vertex came from
    lining_flag, inner = [], []
    all_open = {}
    e, fid, ring = faces_open(main)
    nm = main.normals()
    foff = np.cumsum([0] + [p.ok.sum() for p in g.main])
    pieces = g.main + g.trims
    grid_of = []
    fold = np.zeros(len(main.P), bool)                 # deep folds under the arm show the cloth's back: line them
    if any(p.name.startswith("sleeve") for p in g.main):
        near = DR.by_armhole(main, 0.11) > 0
        seam = DR.by_armhole(main, 0.01) > 0.99
        fold = near & (main.P[:, 1] < main.P[seam, 1].max() - 0.05)
    for pi, p in enumerate(pieces):
        r, c = p.P.shape[:2]
        if pi < len(g.main):
            sw, n = main, nm
            ids = main.id[main.off[pi]:main.off[pi] + r * c]
            rg = ring[foff[pi]:foff[pi + 1]]
            deep = max(p.lining, SEEN_INSIDE.get((g.name, p.name.rstrip("R")), 0))
        else:
            sw = D.Sewn([p]); n = sw.normals()
            ids = sw.id
            e2, f2, rg = faces_open(sw)
            deep = p.lining or (99 if p.name.startswith(("collar", "cs", "cl", "lapel", "cuff", "neckband", "nb")) else 0)
        Q = D.quads(p)
        base = off
        P.append(p.P.reshape(-1, 3)); N.append(n[ids]); piece.append(np.full(r * c, pi))
        ss, tt = np.meshgrid(p.s, p.t)
        s.append(ss.ravel()); t.append(tt.ravel()); src.append(base + np.arange(r * c)); inner.append(np.zeros(r * c, bool))
        F.append(base + Q)
        grid_of.append((base, r, c))
        off += r * c
        if p.info.get("norim"):
            continue
        # Which of this piece's quads touch an open edge, and along which side.
        qe = [(0, 1), (1, 2), (2, 3), (3, 0)]
        G = ids[Q]
        border_pairs = set()
        bb = e if pi < len(g.main) else e2
        for x, y in bb: border_pairs.add((int(x), int(y)))
        rims = [(i, a, b_) for i in range(len(Q)) if rg[i] == 1 for a, b_ in qe if (int(G[i, a]), int(G[i, b_])) in border_pairs]
        lin = rg <= max(deep, 0)
        fo = fold[ids] if pi < len(g.main) else np.zeros(r * c, bool)
        lin |= fo[Q].all(1)
        need = np.zeros(r * c, bool)
        need[Q[lin].ravel()] = True
        for i, a, b_ in rims: need[[Q[i, a], Q[i, b_]]] = True
        if need.any():
            k = np.nonzero(need)[0]
            m = np.full(r * c, -1); m[k] = off + np.arange(len(k))
            th = p.thick
            P.append(p.P.reshape(-1, 3)[k] - n[ids][k] * th); N.append(-n[ids][k]); piece.append(np.full(len(k), pi))
            s.append(ss.ravel()[k]); t.append(tt.ravel()[k]); src.append(base + k); inner.append(np.ones(len(k), bool))
            off += len(k)
            F.append(m[Q[lin]][:, [0, 3, 2, 1]])         # turned over, but split along the same diagonal as the cloth
            # The cut edge itself: its own points, facing outwards.
            if rims:
                a = np.array([Q[i, x] for i, x, _y in rims]); b2 = np.array([Q[i, y] for i, _x, y in rims])
                pa, pb = p.P.reshape(-1, 3)[a], p.P.reshape(-1, 3)[b2]
                na = n[ids]
                d = np.cross(pb - pa, na[a] + na[b2]); d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
                acc = np.zeros((r * c, 3)); np.add.at(acc, a, d); np.add.at(acc, b2, d)
                j = np.unique(np.concatenate([a, b2])); mo = np.full(r * c, -1); mo[j] = off + np.arange(len(j)); mi = mo + len(j)
                out = acc[j] / np.maximum(np.linalg.norm(acc[j], axis=1, keepdims=True), 1e-9)
                pj = p.P.reshape(-1, 3)[j]
                P += [pj, pj - na[j] * th]
                nn = out + 0.35 * na[j], out - 0.35 * na[j]
                N += [q / np.linalg.norm(q, axis=1, keepdims=True) for q in nn]
                piece.append(np.full(2 * len(j), pi)); s += [ss.ravel()[j]] * 2; t += [tt.ravel()[j]] * 2
                src += [base + j] * 2; inner += [np.zeros(len(j), bool), np.ones(len(j), bool)]
                off += 2 * len(j)
                F.append(np.stack([mo[a], mi[a], mi[b2], mo[b2]], 1))
    b.P, b.N, b.piece = np.vstack(P), np.vstack(N), np.concatenate(piece)
    b.s, b.t, b.src, b.inner = np.concatenate(s), np.concatenate(t), np.concatenate(src), np.concatenate(inner)
    F = np.vstack(F)
    T = np.vstack([F[:, [0, 1, 2]], F[:, [0, 2, 3]]])
    a = np.linalg.norm(np.cross(b.P[T[:, 1]] - b.P[T[:, 0]], b.P[T[:, 2]] - b.P[T[:, 0]]), axis=1)
    b.T = T[a > 1e-9]
    b.pieces, b.grid_of, b.main_sewn, b.main_open = pieces, grid_of, main, e
    return b


# ---------------------------------------------------------------- riding on the body

def bary(p, a, b, c):
    v0, v1, v2 = b - a, c - a, p - a
    d00, d01, d11 = v0 @ v0, v0 @ v1, v1 @ v1
    d20, d21 = v2 @ v0, v2 @ v1
    den = max(d00 * d11 - d01 * d01, 1e-18)
    v = (d11 * d20 - d01 * d21) / den; w = (d00 * d21 - d01 * d20) / den
    q = np.clip([1 - v - w, v, w], 0, 1)
    return q / q.sum()


def ride(points, V, T, tree):
    """For each point the body triangle under it: vertices and shares."""
    ids, w = np.zeros((len(points), 3), int), np.zeros((len(points), 3))
    for i, p in enumerate(points):
        loc, _n, k, _d = tree.find_nearest(V3(p))
        ids[i] = T[k]; w[i] = bary(np.array(loc), *V[T[k]])
    return ids, w


def fields(shop, g, b):
    """The bone weights and body-to-body movement each outer vertex should have:
    those of the skin under it, evened out over the cloth."""
    W_ = shop.world
    f = shop.form(g.who)
    sex = "female" if g.who == "f" else "male"
    others = [k for k in W_.bodies if k != f.body and all(p.split("*")[0].split("-")[1] == sex for p in k.split("+"))]
    if "delta" not in shop.__dict__: shop.delta = {}
    if g.who not in shop.delta:
        shop.delta[g.who] = np.concatenate([(W_.shape(o) - f.bind) * 0.1 for o in others], 1)      # metres
    dl = shop.delta[g.who]
    W = W_.W / np.maximum(W_.W.sum(1, keepdims=True), 1e-9)
    if g.kind == "hat":                                # a hat is one with the skull
        W = np.zeros_like(W); W[:, 3] = 1
    feat = np.hstack([W, dl])                          # 52 weights, then the movements
    tr = W_.tris
    arm = W_.W[:, [4, 5, 6, 7]].sum(1) + W_.W[:, 18:50].sum(1)
    hand = W_.W[:, 18:50].sum(1)
    at, ht = arm[tr].mean(1) > 0.5, hand[tr].mean(1) > 0.5
    sw = b.main_sewn
    slv = DR.of(sw, "sleeve") if g.kind not in ("hat", "trainers") else np.zeros(len(sw.P), bool)
    out = np.zeros((len(sw.P), feat.shape[1]))
    for m, keep in ((slv, at & ~ht), (~slv, ~at)):
        if not m.any(): continue
        Tk = tr[keep]
        tree = D.bvh(f.Q, Tk)
        ids, w = ride(sw.P[m], f.Q, Tk, tree)
        out[m] = np.einsum("nk,nkd->nd", w, feat[ids])
    e = sw.edges()
    # Legs of trousers must not mix; a skirt must, and evenly.
    y = sw.P[:, 1]
    base = {"hat": 150, "trainers": 5}.get(g.kind, 10)
    tube = g.name in TUBES
    rounds = base + 34 if tube else base            # a skirt goes with the leg behind it, and gives in between
    lam_low = 1 - sm(f.crotch - 0.02, f.crotch + 0.12, y)
    lam_arm = np.zeros(len(y))
    if slv.any():                                      # round the armhole the arm lets go of the cloth gradually
        rounds = max(rounds, base + 45)
        wide = {"raincoat": 0.140, "raincoat_w": 0.115}.get(g.name, 0.075)    # a coat is cut deeper there and has more to fold
        if wide > 0.1: rounds = max(rounds, base + (160 if wide > 0.12 else 110))
        lam_arm = DR.by_armhole(sw, wide)
    for r in range(rounds):
        a, k = np.zeros_like(out), np.zeros(len(out))
        np.add.at(a, e[:, 0], out[e[:, 1]]); np.add.at(a, e[:, 1], out[e[:, 0]])
        np.add.at(k, e.ravel(), 1)
        # The hem has had enough after a while, or knees come through it; the armhole goes on.
        lam = np.full(len(out), 0.5) if r < base else 0.5 * np.maximum(lam_low if tube and r < base + 45 else 0, lam_arm)
        out += (a / np.maximum(k, 1)[:, None] - out) * (lam * (k > 0))[:, None]
    # Everything sewn on moves with the cloth it is sewn to.
    n_out = sum(p.P.shape[0] * p.P.shape[1] for p in b.pieces)
    T_all = np.zeros((n_out, feat.shape[1]))
    oi = np.zeros(n_out, int)
    q = 0
    mt = sw.tris()
    groups = {}
    for pi, p in enumerate(b.pieces):
        r, c = p.P.shape[:2]
        if pi < len(g.main):
            T_all[q:q + r * c] = out[sw.id[sw.off[pi]:sw.off[pi] + r * c]]
        else:
            on_arm = p.name.startswith(("cuff", "cb"))
            if on_arm not in groups:
                ok = slv[mt].all(1) if on_arm else ~slv[mt].any(1)
                groups[on_arm] = (mt[ok], D.bvh(sw.P, mt[ok]))
            Tk, tree = groups[on_arm]
            pts = p.P.reshape(-1, 3)
            if p.info.get("rigid") or p.paint in ("buckle",):
                pts = pts.mean(0, keepdims=True)
            ids, w = ride(pts, sw.P, Tk, tree)
            val = np.einsum("nk,nkd->nd", w, out[ids])
            T_all[q:q + r * c] = val
        q += r * c
    return feat, T_all


POSES = ("stand", "walk1", "walk4", "deal", "sit", "handsup")


def fit(points, feat, want, Q, move, M0, Mk, sound, side_leg=None):
    """Three body vertices and shares for each point, chosen so that the cloth lands
    where the wanted weights would put it, in the game's own poses and on the other
    bodies. `move`: poses x bones x 3 x 4, from the draping pose to each pose."""
    used = np.nonzero(sound)[0]
    Wb, Db, Pq = feat[used, :52], feat[used, 52:], Q[used]
    coarse = np.arange(0, len(used), 9)
    pure = []                                          # for every bone, the skin that follows it most purely
    for b in range(52):
        k = np.nonzero(Wb[:, b] > max(0.75 * Wb[:, b].max(), 0.05))[0]
        pure.append(k)
    ids, wt, err = np.zeros((len(points), 3), int), np.zeros((len(points), 3)), np.zeros(len(points))
    for i, p in enumerate(points):
        d = ((Pq - p) ** 2).sum(1)
        w0 = want[i, :52]
        T = (np.einsum("kbrc,c->kbr", move[:, :, :, :3], p) + move[:, :, :, 3]).transpose(1, 0, 2).reshape(52, -1)
        T = T - w0 @ T                                 # metres each bone would take this point from where it belongs
        cs = [np.argpartition(d, 60)[:60], coarse[np.argpartition(d[coarse], 40)[:40]]]
        for b in np.argsort(-w0)[:5]:
            if w0[b] > 0.02 and len(pure[b]):
                k = pure[b]
                cs.append(k[np.argpartition(d[k], min(24, len(k) - 1))[:24]])
        single = ((Wb[::2] @ T) ** 2).sum(1)
        cs.append(2 * np.argpartition(single, 60)[:60])
        if side_leg is not None:                       # a skirt hangs from both legs
            o = np.nonzero(Pq[:, 0] * p[0] < 0)[0]
            cs.append(o[np.argpartition(d[o], 40)[:40]])
        c = np.unique(np.concatenate(cs))
        X = np.hstack([Wb[c] @ T, Db[c] - want[i, 52:], 0.03 * (Wb[c] - w0)])   # looking for a mix that is zero
        G = X @ X.T
        n = np.diag(G)
        den = np.maximum(n[:, None] + n[None] - 2 * G, 1e-15)
        s = np.clip((n[:, None] - G) / den, 0, 1)
        val = n[:, None] * (1 - s) ** 2 + 2 * G * s * (1 - s) + n[None] * s ** 2
        tried = []
        flat = np.argpartition(val.ravel(), 40)[:40]
        a_, b_ = np.divmod(flat, len(c))
        # Also start from the nearest vertices, joined to every other.
        near = np.argsort(n)[:6]
        a_ = np.concatenate([a_, near]); b_ = np.concatenate([b_, val[near].argmin(1)])
        for a, b in zip(a_, b_):
            for _ in range(3):                         # add the best third point, then let it replace the weakest, and again
                gaa, gbb, gab = n[a], n[b], G[a, b]
                e1 = gbb + gaa - 2 * gab
                e2 = n + gaa - 2 * G[a]
                e12 = G[b] - gab - G[a] + gaa
                r1, r2 = gaa - gab, gaa - G[a]
                dt = e1 * e2 - e12 ** 2
                det = np.maximum(dt, 1e-20)
                x = (r1 * e2 - r2 * e12) / det; y = (e1 * r2 - e12 * r1) / det
                z = 1 - x - y
                ok = (x >= 0) & (y >= 0) & (z >= 0) & (dt > 1e-16)
                q = np.where(ok, z * z * gaa + x * x * gbb + y * y * n + 2 * (z * x * gab + z * y * G[a] + x * y * G[b]), np.inf)
                k = int(np.argmin(q))
                if not q[k] < val[a, b]:
                    cand = (val[a, b], (a, b, a), (1 - s[a, b], s[a, b], 0.0))
                    tried.append(cand)
                    break
                cand = (q[k], (a, b, k), (z[k], x[k], y[k]))
                tried.append(cand)
                o = np.argsort([z[k], x[k], y[k]])
                tri = (a, b, k)
                a, b = tri[o[2]], tri[o[1]]
        # The game keeps only the four strongest bones of the mix: judge each candidate by what is left.
        tried = sorted(tried, key=lambda q: q[0])[:90]
        tv, tw = np.array([q[1] for q in tried]), np.array([q[2] for q in tried])
        mix = B.top4(np.einsum("nk,nkb->nb", tw, Wb[c][tv]))
        both = np.vstack([w0[None], mix])
        A = np.einsum("nb,brc->nrc", both, M0)
        q = np.linalg.solve(A[:, :, :3], (p - A[:, :, 3])[..., None])[..., 0]
        A = np.einsum("nb,kbrc->nkrc", both, Mk)
        at = np.einsum("nkrc,nc->nkr", A[..., :3], q) + A[..., 3]
        e = ((at[1:] - at[:1]) ** 2).sum((1, 2)) + ((np.einsum("nk,nkd->nd", tw, Db[c][tv]) - want[i, 52:]) ** 2).sum(1) + (0.012 * (mix - w0) ** 2).sum(1) * 0.012
        k = int(np.argmin(e))
        ids[i] = used[c[tv[k]]]; wt[i] = tw[k]; err[i] = np.sqrt(e[k])
    return ids, wt, err


def anchor(shop, g, b):
    f = shop.form(g.who)
    feat, want = fields(shop, g, b)
    n = len(want)
    first = np.zeros(len(b.P), int) - 1
    # Outer points come piece by piece; facings follow each piece, so map through src.
    outer = np.concatenate([np.arange(o, o + r * c) for o, r, c in b.grid_of])
    pos = {int(v): k for k, v in enumerate(outer)}
    # Welded points share an anchor, so seams never open.
    P = b.P[outer]
    key = np.round(np.hstack([P, want[:, :52].dot(np.arange(1, 53))[:, None] * 0.01]) / 2e-4).astype(np.int64)
    _u, idx, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.ravel()
    ps = shop.world.bodies[f.body]["poses"]
    hom = lambda M: np.concatenate([M, np.tile([[[0, 0, 0, 1.0]]], (len(M), 1, 1))], 1)
    back = np.linalg.inv(hom(f.M))
    move = np.array([(hom(ps[k]) @ back)[:, :3] for k in POSES])
    want = np.hstack([B.top4(want[:, :52]), want[:, 52:]])
    ids, w, err = fit(P[idx], feat, want[idx], f.Q, move, f.M, np.array([ps[k] for k in POSES]),
                      np.abs(shop.world.W.sum(1) - 1) < 0.01,  # the game mixes the raw weights, and a few skin points' do not add up to 1
                      side_leg=True if g.name in TUBES else None)
    m = np.array([inv[pos[int(k)]] for k in b.src])
    b.ids, b.w = ids[m], w[m]
    sums = shop.world.W
    full = np.einsum("nk,nkb->nb", b.w, sums[b.ids])
    b.W = B.top4(full)
    M = f.M
    b.bind = B.unskin(b.P, b.W, M)
    b.bn = B.unskin_normals(b.N, b.W, M)
    # Written for the pack's own shape (the men's reference body): the loader adds the difference back.
    ref = shop.form("m").bind
    b.pos = b.bind - np.einsum("nk,nkd->nd", b.w, (f.bind - ref)[b.ids])
    print("  %-12s %6d points, anchors within %.2f / %.2f mm-ish (middle / worst 1%%)" % (g.name, len(idx), np.median(err) * 1e3, np.percentile(err, 99) * 1e3), flush=True)


# ---------------------------------------------------------------- what hides what

class Cover:
    """The outer surface of a garment, asked whether it hides a point."""

    def __init__(self, g, b):
        sw = b.main_sewn
        F = sw.F
        self.tree = D.bvh(sw.P, np.vstack([F[:, [0, 1, 2]], F[:, [0, 2, 3]]]))
        mid = sw.P[F].mean(1)
        op = np.unique(b.main_open)
        if g.kind == "trainers" or not len(op):
            self.edge = np.full(2 * len(F), 9.0)
        else:
            d = np.concatenate([np.linalg.norm(m[:, None] - sw.P[op][None], axis=2).min(1) for m in np.array_split(mid, max(1, len(mid) // 400))])
            self.edge = np.tile(d, 2)
        self.margin = MARGIN.get(g.name, 0.022)
        slv = DR.of(sw, "sleeve") if g.kind not in ("hat", "trainers") else np.zeros(len(sw.P), bool)
        self.sleeve = np.tile(slv[F].all(1), 2)
        both = np.zeros(len(sw.P), bool)
        if slv.any():
            both[F[~slv[F].all(1)].ravel()] = True     # points of the trunk that are also the sleeve's: the armhole
        self.seam = sw.P[both & slv]
        # A coat's broad collar hides the tips of the collar and lapels under it, even where they would come through.
        self.leaf = None
        lv = [p for p in b.pieces if p.name in ("collar_leaf", "cl")] if g.name.startswith("raincoat") else []
        if lv:
            ls = D.Sewn(lv); lo = np.unique(faces_open(ls)[0]); lf = ls.F
            lm = ls.P[lf].mean(1)
            self.leaf = D.bvh(ls.P, np.vstack([lf[:, [0, 1, 2]], lf[:, [0, 2, 3]]]))
            self.leaf_edge = np.tile(np.linalg.norm(lm[:, None] - ls.P[lo][None], axis=2).min(1), 2)
        self.hem = None
        self.deep = LEVEL.get(g.name, 0) in (1, 2, 4, 5, 6) and g.kind != "hat"
        if g.name in TUBES:
            self.hem = np.percentile(sw.P[:, 1], 0.5) + 0.028
        elif g.name in ("trousers", "worktrousers"):
            self.hem = np.percentile(sw.P[:, 1], 0.5) + 0.06

    def over(self, p, n, reach=0.08, arm=None):
        if self.leaf:
            loc, nn, k, dist = self.leaf.ray_cast(V3(p - n * 0.010), V3(n), 0.05)
            if loc is not None and np.dot(nn, n) > 0.05 and self.leaf_edge[k] > 0.007: return True
        for d in (n, ):
            o = V3(p + d * 0.0002)
            loc, nn, k, dist = self.tree.ray_cast(o, V3(d), reach)
            if loc is not None and np.dot(nn, d) > 0.05 and self.edge[k] > self.margin:
                return True
        # Folds under the arm turn the cloth away from the skin: well inside the garment, the nearest cloth decides.
        loc, nn, k, dist = self.tree.find_nearest(V3(p), 0.06)
        if loc is None or not self.deep: return False
        # A bare arm hanging beside a dress is near its cloth, but not in it: only like covers like without looking.
        # Round the armhole itself, sleeve and trunk hide each other's side.
        same = arm is not None and bool(arm) == bool(self.sleeve[k])
        if not same and len(self.seam): same = ((self.seam - p) ** 2).sum(1).min() < 0.08 ** 2
        return bool((same and self.edge[k] > 0.07) or (self.edge[k] > self.margin + 0.03 and dist < 0.045 and np.dot(nn, np.array(loc) - p) > -0.002))


def masks(shop, built, order):
    """Bit masks of covering garments per triangle, and the skin each garment hides."""
    cov = {k: Cover(b.g, b) for k, b in built.items()}
    for k, b in built.items():
        g = b.g
        b.mask = np.zeros(len(b.T), np.int64)
        arm = np.array([p.name.startswith(("sleeve", "cuff", "cb")) for p in b.pieces])
        outs = [h for h in built if built[h].g.who == g.who and LEVEL[h] > LEVEL[k] and LEVEL[h] < 9 and not (h in ("tie", "bowtie") and k != "shirt")]
        if g.name in ("fedora", "cap"): outs = []
        sn = b.N[b.src]; sp = b.P[b.src]
        n = sn[b.T].mean(1); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        c = sp[b.T].mean(1)
        for h in outs:
            C_ = cov[h]
            on = arm[b.piece[b.T[:, 0]]]
            hit = np.array([C_.over(c[i], n[i], arm=on[i]) for i in range(len(c))])
            for q in range(3):
                j = np.nonzero(hit)[0]
                for i in j:
                    v = sp[b.T[i, q]]
                    hit[i] = C_.over(v, sn[b.T[i, q]], arm=on[i]) or C_.over(v, n[i])
            if C_.hem is not None and h in TUBES:
                hit |= (c[:, 1] > C_.hem - (0.10 if g.name in ("dress", "skirt") else 0)) & (c[:, 1] < shop.form(g.who).waist - 0.03) & ~arm[b.piece[b.T[:, 0]]] & (g.name in ("trousers", "worktrousers", "dress", "skirt", "blouse", "shirt"))
            b.mask |= np.where(hit, 1 << order.index(h), 0)
        print("  %-12s covered: %s" % (k, ", ".join("%s %d%%" % (h, 100 * np.mean(b.mask >> order.index(h) & 1)) for h in outs)), flush=True)
    W = shop.world
    for k, b in built.items():
        g = b.g; f = shop.form(g.who); C_ = cov[k]
        Q = f.Q; nv = D.vertex_normals(Q, W.tris)
        armw = W.W[:, [4, 5, 6, 7]].sum(1) + W.W[:, 18:50].sum(1)
        leg = W.W[:, [8, 9, 10, 11, 12, 13, 50, 51, 0]].sum(1)
        hide = []
        foot = [p for p in g.main if p.name == "upper"]
        for _grp, v, index in W.faces:
            v = np.array(v); c = Q[v].mean(0); n = nv[v].mean(0); n /= max(np.linalg.norm(n), 1e-9)
            if foot:
                i = foot[0].info
                q = Q[v] * [np.sign(c[0]) or 1, 1, 1]
                if c[1] > 0.20 or leg[v].min() < 0.5: continue
                c0, ax, _lat, z0 = i["frame"]
                t = ((q[:, [0, 2]] - c0) @ ax - z0) / i["length"]
                top = np.interp(t, i["top_t"], i["top_y"])
                if ((t > i["throat"] + 0.03) | (q[:, 1] < top - 0.006)).all() and q[:, 1].max() < i["top_y"].max() + 0.03: hide.append(index)
                continue
            if g.kind == "hat":
                continue                               # hats leave the head alone: the hair is the game's business
            on = armw[v].mean() > 0.5
            ok = C_.over(c, n, arm=on) and all(C_.over(Q[a], nv[a], arm=on) or C_.over(Q[a], n) for a in v)
            if not ok and C_.hem is not None:
                ok = C_.hem < Q[v][:, 1].min() and Q[v][:, 1].max() < f.waist - 0.03 and leg[v].min() > 0.6
            if ok: hide.append(index)
        b.hides = hide
        print("  %-12s hides %d skin faces" % (k, len(hide)), flush=True)


# ---------------------------------------------------------------- maps

def occlusion(shop, b, under):
    """How much sky each outer point sees, past its own folds, the body and what is worn under it."""
    f = shop.form(b.g.who)
    keep = ~b.inner[b.T].any(1)
    V, T = [b.P], [b.T[keep]]
    off = len(b.P)
    V.append(f.Q); T.append(shop.world.tris + off); off += len(f.Q)
    for u in under:
        s = shop.get(u).surface(); V.append(s.P); T.append(s.tris() + off); off += len(s.P)
    tree = D.bvh(np.vstack(V), np.vstack(T))
    k = np.arange(20) + 0.5
    ph, cz = k * 2.399963, np.sqrt(1 - k / 20 * 0.96)
    dirs = np.stack([np.sqrt(1 - cz ** 2) * np.cos(ph), np.sqrt(1 - cz ** 2) * np.sin(ph), cz], -1)
    ao = np.ones(len(b.P))
    outer = np.concatenate([np.arange(o, o + r * c) for o, r, c in b.grid_of])
    for i in outer:
        n = b.N[i]
        a = np.cross(n, [0.3, 1, 0.1] if abs(n[1]) < 0.9 else [1, 0, 0]); a /= np.linalg.norm(a); c = np.cross(n, a)
        o = V3(b.P[i] + n * 0.0016)
        s = 0.0
        for d in dirs @ np.stack([a, c, n]):
            h = tree.ray_cast(o, V3(d), 0.07)
            s += 1.0 if h[0] is None else 0.75 * (h[3] / 0.07)
        ao[i] = s / 20
    b.ao = ao


def key_of(g, p):
    return (g.name, p.paint, p.P.shape[:2], tuple(np.round(p.s, 6)), tuple(np.round(p.t, 6)), "liner" in p.info)


def save(path, a, quality=92):
    """a: h x w x 3, 0..1, row 0 at the top."""
    h, w = a.shape[:2]
    im = bpy.data.images.new("out", w, h, alpha=False, float_buffer=False)
    im.colorspace_settings.name = "Non-Color"          # the numbers go in as they are
    px = np.ones((h, w, 4), np.float32); px[..., :3] = np.clip(a[::-1], 0, 1)
    im.pixels.foreach_set(px.ravel())
    sc = bpy.context.scene
    sc.render.image_settings.file_format = "JPEG"
    im.filepath_raw = os.path.abspath(path); im.file_format = "JPEG"
    im.save(quality=quality)
    bpy.data.images.remove(im)


def atlases(shop, built, out):
    """Paints every atlas and gives every vertex its place on it."""
    size = PT.SIZE
    for atlas, names in PT.ATLASES.items():
        rects, aos = {}, {}
        for k in names:
            if k not in built: continue
            b = built[k]
            b.keys = [key_of(b.g, p) for p in b.pieces]
            for p, key, (o, r, c) in zip(b.pieces, b.keys, b.grid_of):
                m = PT.GROW.get(p.paint, 1.5 if p.name.startswith(("collar", "cs", "cl", "lapel")) else 1.0)
                rects.setdefault(key, (p, m, k)); aos.setdefault(key, []).append(b.ao[o:o + r * c].reshape(r, c))
        if not rects: continue
        want = [(key, p.s[-1] * m, p.t[-1] * m) for key, (p, m, _k) in rects.items()] + [("liner", 0.02, 0.02)]
        place, ppm = PT.pack(want)
        print("  atlas %s: %d pieces at %.2f pixels a millimetre" % (atlas, len(rects), ppm / 1000), flush=True)
        alb, nrm, arm = np.full((size, size, 3), 0.5), np.zeros((size, size, 3)), np.zeros((size, size, 3))
        nrm[:] = (0.5, 0.5, 1.0); arm[:] = (1, 0.8, 0)
        for key, (x, y, w, h) in place.items():
            if key == "liner":
                a, n, r_ = np.full((h, w, 3), 0.86), np.full((h, w, 3), (0.5, 0.5, 1.0)), np.full((h, w, 3), (0.9, 0.6, 0.0))
            else:
                p, m, k = rects[key]
                c = PT.Canvas(p, w, h, (k, p.name.rstrip("R"), p.paint))
                PT.paint(c, k)
                ao = c.grid(np.mean(aos[key], 0))
                a = np.clip(c.col, 0.012, 0.97)
                n = PT.normals(c.z, c.ppm)
                r_ = np.stack([np.clip(0.25 + 0.75 * ao, 0, 1), np.clip(c.rough, 0.04, 1), c.metal], -1)
            q = 5
            for img, v in ((alb, a), (nrm, n), (arm, r_)):
                img[y - q:y + h + q, x - q:x + w + q] = PT.spread(v, q)
        for kind, img, ql in (("albedo", alb, 92), ("normal", nrm, 94), ("arm", arm, 90)):
            save(os.path.join(out, "deck64_%s_%s.jpg" % (atlas, kind)), img, ql)
        for k in names:
            if k not in built: continue
            b = built[k]
            b.atlas = atlas
            b.uv = np.zeros((len(b.P), 2))
            for pi, (p, key) in enumerate(zip(b.pieces, b.keys)):
                m = b.piece == pi
                x, y, w, h = place[key]
                u = x + np.clip(b.s[m] / p.s[-1], 0, 1) * w; v = y + np.clip(b.t[m] / max(p.t[-1], 1e-9), 0, 1) * h
                if "liner" in p.info:
                    lx, ly, lw, lh = place["liner"]
                    i = b.inner[m]
                    u, v = np.where(i, lx + lw * 0.5, u), np.where(i, ly + lh * 0.5, v)
                b.uv[m] = np.stack([u / size, 1 - v / size], -1)


# ---------------------------------------------------------------- the files

def looseness(shop, b):
    """How freely each point may swing in the game's cloth motion: nothing above the waist, most at the hem."""
    k = KIND_LOOSE.get(b.g.name, 0.0)
    if not k: return np.zeros(len(b.P))
    f = shop.form(b.g.who); y = b.P[:, 1]
    lo = b.P[:, 1].min()
    if b.g.name == "tie": return k * (1 - sm(lo, f.sh[1] - 0.12, y)) ** 1.5
    arm = np.array([p.name.startswith(("sleeve", "cuff", "cb")) for p in b.pieces])[b.piece]
    return np.where(arm, 0, k * (1 - sm(lo, f.waist - 0.05, y)) ** 1.3)


def write(shop, built, order, out):
    import dk_lod
    lighter = {k + "_far": dk_lod.far(b, [shop.world.bodies[shop.form(b.g.who).body]["poses"][q] for q in POSES]) for k, b in built.items()}    # the same garment, same bit, for a few metres away
    for k, b in [*built.items(), *lighter.items()]:
        loose = looseness(shop, b)
        rows = ["# Loaded Deck garment, made by loaded_deck/tools/characters/make_deck64.py. Do not edit by hand.",
                "# v: position (base-mesh units, on the pack's shape), normal, uv, three body vertices and their shares, looseness",
                "# t: three vertices, then a bitmask of the garments that cover them", "garment %s %s %s %d" % (k, b.g.kind, b.atlas, order.index(b.g.name))]
        for i in range(len(b.P)):
            rows.append("v %.5f %.5f %.5f %.4f %.4f %.4f %.6f %.6f %d %d %d %.5f %.5f %.5f%s" % (
                *b.pos[i], *b.bn[i], *b.uv[i], *b.ids[i], *b.w[i], " %.3f" % loose[i] if loose[i] > 0.02 else ""))
        rows += ["t %d %d %d %d" % (*t, m) for t, m in zip(b.T, b.mask)]
        rows += ["hide " + " ".join(map(str, b.hides[i:i + 24])) for i in range(0, len(b.hides), 24)]
        with open(os.path.join(out, k + ".garment"), "w", newline="\n") as f:
            f.write("\n".join(rows) + "\n")
    d = shop.form("m").bind - shop.world.V
    with open(os.path.join(out, "deck64.target"), "w", newline="\n") as f:
        f.write("# deck64: the body the clothes were cut for, halfway between MakeHuman's asian-male-young and\n# caucasian-male-young (CC0). The loader refits every garment from it to each person.\n")
        for i in np.nonzero(np.abs(d).max(1) > 5e-6)[0]:
            f.write("%d %.5f %.5f %.5f\n" % (i, *d[i]))
    with open(os.path.join(out, "deck64.char"), "w", newline="\n") as f:
        f.write("# Loaded Deck's 1964 wardrobe, made by loaded_deck/tools/characters/make_deck64.py. A wardrobe\n"
                "# only: it has no skin of its own, so nobody is built from it, they only wear its clothes.\n"
                "# Do not edit by hand: change the patterns and rebuild (loaded_deck/docs/WARDROBE.md).\n"
                "name deck64\ntarget deck64.target\n")
        for atlas in PT.ATLASES:
            f.write("wardrobe %s %s\n" % (atlas, " ".join("deck64_%s_%s.jpg" % (atlas, m) for m in ("albedo", "normal", "arm"))))
        for k in order:
            if k in built: f.write("garment %s %s.garment\n" % (k, k))
        for k in order:
            if k in built: f.write("garment %s_far %s_far.garment\n" % (k, k))
    for k, b in lighter.items():
        print("%-17s %6d triangles, was %d" % (k, len(b.T), len(built[b.g.name].T)), flush=True)
