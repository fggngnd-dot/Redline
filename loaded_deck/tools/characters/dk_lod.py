"""Lighter versions of finished garments, for people a few metres away.

The outer cloth only (no linings, which thinned cloth would let through, and no tiny trims), thinned by moving
points onto their neighbours. A point is only ever dropped, never moved or blended, so
every one that stays keeps its exact place, normal, texture and hold on the body.
Seams between pieces only shorten along themselves, so they never open and the
texture never jumps across them."""

import heapq

import numpy as np

SHARE = 0.26                                           # of the outer triangles that stay
FLOOR = 180                                            # never fewer than this, except for things that start smaller
INSIDE = ("brim", "peak")                              # their undersides are seen from below
EDGED = ("lapel", "collar", "cl", "flap", "welt", "placket", "cuff", "belt")    # these keep their cut edges: that line is what makes them read
LIFT = 0.0035                                          # how far a lapel or pocket stays off the thinned cloth, metres
SKIP = ("cb", "lace", "bow0", "bow1")                  # cuff buttons and shoelaces: smaller than a pixel by then


def _plane(a, b, c):
    n = np.cross(b - a, c - a); l = np.linalg.norm(n)
    if l < 1e-14: return np.zeros((4, 4)), 0.0
    n = n / l
    q = np.append(n, -n @ a)
    return np.outer(q, q) * l * 0.5, l * 0.5


def thin(b, share=SHARE, poses=None):
    """-> (kept vertex indices of b, triangles into them, their masks)."""
    names = [p.name for p in b.pieces]
    drop = np.array([n.startswith(SKIP) and b.g.kind != "tie" for n in names])
    under = np.array([n.startswith(INSIDE) for n in names])
    edged = np.array([n.startswith(EDGED) for n in names])
    ins, pc = b.inner[b.T], b.piece[b.T[:, 0]]
    out = (~ins.any(1) | under[pc] | (edged[pc] & ~ins.all(1))) & ~drop[b.piece[b.T[:, 0]]]
    F = [list(map(int, t)) for t in b.T[out]]
    P, W, N = b.P, b.W, b.N
    # Points that are one point of the cloth: the main pieces are sewn together, each trim is its own.
    group = np.where(b.piece < len(b.g.main), -1, b.piece)
    key = np.hstack([group[:, None], np.round(P / 1e-5).astype(np.int64)])
    # The sewing itself says which points of the main pieces are one: rounding would miss a few and leave slits.
    sewn = np.full(len(P), -1, np.int64)
    for pi, (o, r, c) in enumerate(b.grid_of[:len(b.g.main)]):
        off = b.main_sewn.off[pi]
        sewn[o:o + r * c] = b.main_sewn.id[off:off + r * c]
    m = group == -1
    key[m, 1] = sewn[b.src[m]]; key[m, 2] = b.inner[m]; key[m, 3] = 0
    _u, weld = np.unique(key, axis=0, return_inverse=True)
    weld = weld.ravel()
    at = np.zeros((weld.max() + 1, 3)); at[weld] = P
    wt = np.zeros((weld.max() + 1, W.shape[1])); wt[weld] = W
    # What covers a point: whatever covers every triangle round it.
    # (Garments only hide what is well inside their own edge, so a triangle's width more does no harm, and
    # stops thinned cloth poking through what is worn over it.)
    cover = np.zeros(weld.max() + 1, np.int64)
    for t, m in zip(b.T[out], b.mask[out]):
        for v in t: cover[weld[v]] |= m
    live = [weld[f[0]] != weld[f[1]] and weld[f[1]] != weld[f[2]] and weld[f[0]] != weld[f[2]] for f in F]
    faces = {}
    Q = np.zeros((len(at), 4, 4)); area = np.zeros(len(at))
    for i, f in enumerate(F):
        if not live[i]: continue
        w = [int(weld[v]) for v in f]
        q, a = _plane(*at[w])
        for v in w:
            faces.setdefault(v, set()).add(i); Q[v] += q; area[v] += a
    # A millimetre matters more on a button than on a back.
    size = np.ones(len(at))
    for pi in range(len(b.g.main), len(b.pieces)):
        m = b.piece == pi
        ext = np.linalg.norm(np.ptp(P[m], axis=0))
        size[weld[m]] = np.clip((0.25 / ext) ** 2, 1, 120) * (3 if edged[pi] else 1)
    posed = posedN = None
    if poses is not None:
        posed = np.zeros((len(poses), len(at), 3)); posedN = np.zeros((len(poses), len(P), 3))
        for j, M in enumerate(poses):
            A = np.einsum("nb,brc->nrc", W, M)
            posed[j, weld] = np.einsum("nrc,nc->nr", A[..., :3], b.bind) + A[..., 3]
            posedN[j] = np.einsum("nrc,nc->nr", A[..., :3], b.bn)
    n0 = sum(live)
    goal = max(int(n0 * share), min(n0, FLOOR))

    def shared(u, v): return faces[u] & faces[v]

    def around(u):
        s = {int(weld[x]) for i in faces[u] for x in F[i]}
        s.discard(u)
        return s
    border = {}

    kind = b.inner[b.T].sum(1)[out]
    kind = np.where(kind == 0, 0, np.where(kind == 3, 2, 1))    # the cloth, its cut edge, its lining

    def edge_open(u, v):
        """An open edge, or the fold where cloth becomes edge or lining: those only shorten along themselves,
        or the outside would slip round the hem into the sleeve."""
        s = shared(u, v)
        return len(s) == 1 or len({int(kind[i]) for i in s}) > 1
    for u in list(faces):
        for v in around(u):
            if u < v and edge_open(u, v):
                border.setdefault(u, set()).add(v); border.setdefault(v, set()).add(u)
                # A wall standing on the open edge keeps hems and necklines in shape.
                i = next(iter(shared(u, v))); w = [int(weld[x]) for x in F[i]]
                n = np.cross(at[w[1]] - at[w[0]], at[w[2]] - at[w[0]]); n /= max(np.linalg.norm(n), 1e-14)
                e = at[v] - at[u]; m = np.cross(e, n); l = np.linalg.norm(m)
                if l > 1e-12:
                    m /= l; q = np.append(m, -m @ at[u]); q = np.outer(q, q) * (e @ e) * 3
                    Q[u] += q; Q[v] += q

    def cost(u, v):
        p = np.append(at[v], 1)
        d = wt[u] - wt[v]
        reach = at[v] - at[u]
        # Joints need their points, and long thin triangles look bad: both cost something even on flat cloth.
        return size[u] * float(p @ Q[u] @ p) + size[u] * area[u] * ((0.03 ** 2) * float(d @ d) + 0.0016 * float(reach @ reach))

    stamp = {}
    heap = []

    def offer(u):
        stamp[u] = stamp.get(u, 0) + 1
        for v in around(u):
            if u in border and v not in border[u]: continue
            heapq.heappush(heap, (cost(u, v), u, v, stamp[u]))
    for u in list(faces): offer(u)

    count = n0
    while heap and count > goal:
        _c, u, v, s = heapq.heappop(heap)
        if stamp.get(u) != s or u not in faces or v not in faces: continue
        both = shared(u, v)
        if not both: continue
        if u in border and v not in border[u]: continue
        ring = around(u) & around(v)
        if len(ring) != len(both): continue            # would pinch the cloth
        # Every side of the seam at u needs its own matching side at v.
        to = {}
        for i in both:
            x = [k for k in F[i] if weld[k] == u][0]; y = [k for k in F[i] if weld[k] == v][0]
            if to.setdefault(x, y) != y: to[x] = None
        rest = faces[u] - both
        ok = True
        for i in rest:
            x = [k for k in F[i] if weld[k] == u][0]
            if to.get(x) is None: ok = False; break
            w = [int(weld[k]) for k in F[i]]
            a0, a1, a2 = at[w]
            n = np.cross(a1 - a0, a2 - a0)
            c0, c1, c2 = at[[v if k == u else k for k in w]]
            m = np.cross(c1 - c0, c2 - c0)
            ln, lm = np.linalg.norm(n), np.linalg.norm(m)
            if lm < 1e-9 or n @ m < 0.45 * ln * lm: ok = False; break
            face = N[F[i]].sum(0)                      # and never turns its back, however many small steps it takes
            if m @ face < 0.3 * lm * np.linalg.norm(face): ok = False; break
            if posed is not None:                      # nor in any of the game's poses
                w = [int(weld[k]) for k in F[i]]; w2 = [v if k == u else k for k in w]
                A = posed[:, w2]; o = posedN[:, F[i]].sum(1)
                mm = np.cross(A[:, 1] - A[:, 0], A[:, 2] - A[:, 0])
                was = posed[:, w]; ww = np.cross(was[:, 1] - was[:, 0], was[:, 2] - was[:, 0])
                if ((np.einsum("ij,ij->i", mm, o) <= 0) & (np.einsum("ij,ij->i", ww, o) > 0)).any(): ok = False; break
            longest = max(np.linalg.norm(c1 - c0), np.linalg.norm(c2 - c1), np.linalg.norm(c0 - c2))
            if lm < 0.10 * longest ** 2: ok = False; break       # a sliver
        if not ok: continue
        near = around(u)
        for i in both:
            live[i] = False; count -= 1
            for k in F[i]: faces[int(weld[k])].discard(i)
        for i in rest:
            F[i] = [to[k] if weld[k] == u else k for k in F[i]]
            faces[v].add(i)
        Q[v] += Q[u]; area[v] += area[u]
        del faces[u]; stamp.pop(u, None)
        if u in border:
            for x in border.pop(u):
                border[x].discard(u)
                if x != v: border[x].add(v); border[v].add(x)
        for x in near:
            if x in faces and not faces[x]: del faces[x]; stamp.pop(x, None); border.pop(x, None)
        for x in near:
            if x in faces: offer(x)
    T = np.array([f for i, f in enumerate(F) if live[i]])
    keep, inv = np.unique(T, return_inverse=True)
    mask = cover[weld[T]]
    return keep, inv.reshape(-1, 3), mask[:, 0] & mask[:, 1] & mask[:, 2]


def lift(b, keep, T):
    """Thinned cloth cuts corners, and would swallow the lapels and pockets lying on it.
    -> how far to raise each kept point of a trim, in metres."""
    import mathutils.bvhtree
    V = mathutils.Vector
    P, N, piece = b.P[keep], b.N[keep], b.piece[keep]
    up = np.zeros(len(P))
    base = (piece[T[:, 0]] < len(b.g.main)) & ~b.inner[keep][T].any(1)
    shares = [(1, 0, 0), (0, 1, 0), (0, 0, 1), (.5, .5, 0), (0, .5, .5), (.5, 0, .5), (1 / 3, 1 / 3, 1 / 3), (.6, .2, .2), (.2, .6, .2), (.2, .2, .6)]
    for pi in range(len(b.g.main), len(b.pieces)):
        t = T[piece[T[:, 0]] == pi]
        if not len(t) or b.g.kind in ("hat", "trainers"): continue
        if b.pieces[pi].name in ("cuff", "cuffR"): continue        # these go inside a jacket sleeve
        # Off the cloth, and off the trims sewn on before it (a pocket flap, a collar's stand).
        lower = T[base | ((piece[T[:, 0]] >= len(b.g.main)) & (piece[T[:, 0]] < pi))]
        tree = mathutils.bvhtree.BVHTree.FromPolygons((P + N * up[:, None]).tolist(), lower.tolist())
        need = np.zeros(len(P))
        for tri in t:
            for s in shares:
                p, n = np.array(s) @ P[tri], np.array(s) @ N[tri]
                n = n / max(np.linalg.norm(n), 1e-9)
                hit = tree.ray_cast(V(p + n * 0.012), V(-n), 0.012 + LIFT)
                if hit[0] is None or np.dot(hit[1], n) < 0.2: continue
                h = 0.012 + LIFT - hit[3]
                need[tri] = np.maximum(need[tri], h)
        up += np.minimum(need, 0.006)
    return up


class Far:
    """Looks enough like a built garment for dk_export.write."""


def far(b, poses=None):
    keep, T, mask = thin(b, poses=poses)
    q = Far()
    q.g, q.atlas, q.hides, q.pieces = b.g, b.atlas, b.hides, b.pieces
    for k in ("P", "pos", "bn", "uv", "ids", "w", "piece"): setattr(q, k, getattr(b, k)[keep])
    q.T, q.mask = T, mask
    up = lift(b, keep, T)
    n = b.bn[keep] / np.maximum(np.linalg.norm(b.bn[keep], axis=1, keepdims=True), 1e-9)
    q.pos = q.pos + n * up[:, None] * 10               # the base mesh is in decimetres
    return q
