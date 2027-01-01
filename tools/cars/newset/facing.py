"""(From the "redline-49" vehicles handover, tools/cars/reworked/facing.py, 12-24; convert.py calls face_out.)

Turns inside-out parts the right way round by looking at the vehicle, and doubles sheets seen from both sides.

The game draws only the front of a triangle. Blender's own pictures show both sides, so a part built
inside out looks fine there and is see-through in the game: only its far wall is drawn. Here thousands
of sight lines go into the vehicle from all round, from under it and from its seats, and every shell
(connected surface) is turned to face whoever sees it.
"""
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

REACH = 0.05  # how far round a spot seen from behind a sheet is doubled, m
LIDS = ("door", "hood", "trunk", "window", "tailgate")


def shells(P, T):
    """(the shell each triangle is on, how many, whether each is closed and holds a negative volume)."""
    _, same = np.unique(np.round(P, 5), axis=0, return_inverse=True); t = same.reshape(-1)[T]; n = int(t.max()) + 1
    _, label = connected_components(coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), (n, n)), directed=False)
    who = np.unique(label[t[:, 0]], return_inverse=True)[1].reshape(-1); k = int(who.max()) + 1
    q = P[T].astype(float); count = np.bincount(who, minlength=k)
    middle = np.stack([np.bincount(who, q[:, :, a].mean(1), k) / count for a in range(3)], 1)
    q -= middle[who][:, None]
    volume = np.bincount(who, np.einsum("ij,ij->i", q[:, 0], np.cross(q[:, 1], q[:, 2])) / 6, k)
    area = np.bincount(who, np.linalg.norm(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]), axis=1) / 2, k)
    edge = np.sort(np.concatenate([t[:, :2], t[:, 1:], t[:, [2, 0]]]), 1).astype(np.int64)  # closed: nearly every edge has two triangles
    _, inv, uses = np.unique(edge[:, 0] * n + edge[:, 1], return_inverse=True, return_counts=True)
    loose = np.bincount(np.tile(who, 3), uses[inv.reshape(-1)] == 1, k) / (3 * count)
    return who, k, (volume < -1e-4 * area ** 1.5) & (loose < 0.05) & (count >= 4)


def views(parts, rays, seats=(), seed=1):
    """(front hits, back hits) of every triangle of parts [(P, T, name), ...], glass left out. Half the sight
    lines see it with its doors and lids off, and a third as many again see the lids alone: the underside of an open hood."""
    import bpy  # noqa: F401 (it brings mathutils)
    from mathutils.bvhtree import BVHTree
    V = np.concatenate([p[0] for p in parts]).astype(float); start = np.cumsum([0] + [len(p[0]) for p in parts])
    F = np.concatenate([p[1] + s for p, s in zip(parts, start)]); part = np.repeat(np.arange(len(parts)), [len(p[1]) for p in parts])
    n = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    clear = np.array(["glass" in p[2].split("/")[-1] for p in parts])[part]; lid = np.array([p[2].startswith(LIDS) for p in parts])[part]
    front, back = np.zeros(len(F), np.int32), np.zeros(len(F), np.int32); lo, hi = V.min(0), V.max(0); size = (hi - lo).max(); r = np.random.default_rng(seed)
    points = V.tolist()
    for keep in (~clear, ~clear & ~lid, ~clear & lid) if lid.any() else (~clear,):
        which = np.flatnonzero(keep)
        if not len(which):
            continue
        tree = BVHTree.FromPolygons(points, F[which].tolist(), all_triangles=True)
        alone = bool(lid[which].all()); near = V[F[which]].reshape(-1, 3) if alone else V
        lo, hi = near.min(0), near.max(0)
        for k in range(rays if not lid.any() else rays // 3 if alone else rays // 2):
            if len(seats) and k % 4 == 0 and not alone:  # someone in a seat, looking about
                eye = np.asarray(seats[k // 4 % len(seats)]) + (0, 0.65, 0.05) + r.uniform(-0.1, 0.1, 3); aim = r.normal(size=3)
            else:
                a, up = r.uniform(0, 2 * np.pi), r.uniform(-1.3 if alone else -0.25, 1.3)
                eye = (lo + hi) / 2 + size * np.array([np.cos(a) * np.cos(up), np.sin(up), np.sin(a) * np.cos(up)]); aim = r.uniform(lo, hi) - eye
            aim = aim / np.linalg.norm(aim); i = tree.ray_cast(eye.tolist(), aim.tolist())[2]
            if i is not None:
                i = which[i]; (back if n[i] @ aim > 0 else front)[i] += 1
    return front, back


class Lining:
    """Every surface of the car, to ask whether another one already lies where a sheet's second side would go."""

    def __init__(self, parts):
        from mathutils import Vector
        from mathutils.bvhtree import BVHTree
        V = np.concatenate([p[0] for p in parts]).astype(float); start = np.cumsum([0] + [len(p[0]) for p in parts])
        F = np.concatenate([p[1] + s for p, s in zip(parts, start)])
        q = V[F]; n = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
        self.n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        self.tree = BVHTree.FromPolygons([Vector(p) for p in V], F.tolist(), all_triangles=True, epsilon=0.0)
        self.Vector = Vector

    def covers(self, P, T, idx, off=0.001, near=0.0015):
        """Those of triangles idx whose second side (off behind, facing back) would lie on another surface facing
        that way, within near of it."""
        q = P[T[idx]].astype(float); n = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        out = []
        for k, (c, d) in enumerate(zip(q.mean(1) - off * n, n)):
            for loc, nrm, j, dist in self.tree.find_nearest_range(self.Vector(c), near):
                if self.n[j] @ -d > 0.9:
                    v = c - np.array(loc)
                    if np.linalg.norm(v - (v @ d) * d) < 2e-4:
                        out.append(idx[k]); break
        return np.array(out, int)


def face_out(pieces, rays=120000, seats=(), double=True, whole=()):
    """Turns or doubles what needs it in pieces {name: (origin, [(P, N, T, material), ...])}, in place. {what: triangles}
    A material with "from" in it gets there which old corner each new one is a copy of."""
    parts = [(P, T, n + "/" + m["name"], n, i) for n, (_, pr) in pieces.items() for i, (P, _, T, m) in enumerate(pr) if len(T)]
    front, back = views(parts, rays, seats); at = 0; did = {}
    lining = Lining(parts)
    for P, T, _, n, i in parts:
        f, b = front[at:at + len(T)], back[at:at + len(T)]; at += len(T)
        _, N, _, m = pieces[n][1][i]
        who, k, hollow = shells(P, T); f, b = np.bincount(who, f, k), np.bincount(who, b, k); seen = f + b
        share = b / np.maximum(seen, 1)
        turn = np.where(seen >= 4, share > 0.65, hollow)[who]
        # What is still seen from behind after that is a sheet with two visible sides: that part of it is doubled.
        wrong = (np.where(turn, front[at - len(T):at], back[at - len(T):at]) > 0) & (np.minimum(f, b) >= 3)[who]
        both = np.zeros(len(T), bool)
        # (Pieces named in `whole` are doubled all over by their caller: convert.py's two_sided, for what swings open.)
        if double and wrong.any() and "glass" not in m["name"] and not n.startswith(tuple(whole)):
            c = P[T].mean(1); both = cKDTree(c[wrong]).query(c, distance_upper_bound=REACH)[0] < REACH
            # Not where a lining already covers that side (a carpet laid on the body shell inside the cabin): a second
            # side 1 mm off would lie on the lining and the two would flicker (the Branchia's tan carpet behind the
            # seats, speckled with the shell's red and black in the showroom, 12-25).
            if both.any():
                covered = lining.covers(P, T, np.where(both)[0])
                both[covered] = False
                if covered.any():
                    did["kept off a lining: " + m["name"]] = did.get("kept off a lining: " + m["name"], 0) + int(len(covered))
        if turn.any() or both.any():
            T2 = T.copy(); T2[turn] = T[turn][:, ::-1]
            # Turned and doubled triangles get corners of their own, so that no other keeps a wrong normal. The second
            # side stands 1 mm off the first: in the same place, each shades the other and the paint bakes blotchy.
            own, inv = np.unique(T2[turn], return_inverse=True); P2, N2 = [P, P[own]], [N, -N[own]]; T2[turn] = inv.reshape(-1, 3) + len(P)
            allP, allN = np.concatenate(P2), np.concatenate(N2); source = np.r_[np.arange(len(P)), own]; own, inv = np.unique(T2[both], return_inverse=True)
            if "from" in m:
                m["from"] = np.r_[source, source[own]]
            pieces[n][1][i] = (np.concatenate([allP, allP[own] - 0.001 * allN[own]]), np.concatenate([allN, -allN[own]]), np.concatenate([T2, inv.reshape(-1, 3)[:, ::-1] + len(allP)]), m)
            for w, c in (("turned ", turn), ("doubled ", both)):
                if c.any():
                    did[w + m["name"]] = did.get(w + m["name"], 0) + int(c.sum())
    return did


def panes_out(pieces, seats=(), rays=40):
    """Window glass is a single sheet, and the game draws its front only: every pane is turned to face the open air,
    in place. It looks which side of a pane sees more of it past everything solid; where both see as much (an open
    car's windscreen) the front is the side away from the seats. The triangles turned."""
    import bpy  # noqa: F401 (it brings mathutils)
    from mathutils.bvhtree import BVHTree
    prims = [(n, i, "glass" in m["name"]) for n, (_, pr) in pieces.items() for i, (_, _, T, m) in enumerate(pr) if len(T)]
    solid = [pieces[n][1][i] for n, i, clear in prims if not clear]
    if not solid:
        return 0
    start = np.cumsum([0] + [len(p[0]) for p in solid])
    tree = BVHTree.FromPolygons(np.concatenate([p[0] for p in solid]).tolist(), np.concatenate([p[2] + s for p, s in zip(solid, start)]).tolist(), all_triangles=True)
    r = np.random.default_rng(4); eyes = np.asarray(seats, float).reshape(-1, 3) + (0, 0.65, 0.05); turned = 0

    def sky(at, way):  # the share of the sight lines from a spot, all round a direction, that meet nothing
        d = r.normal(size=(rays, 3)); d /= np.linalg.norm(d, axis=1)[:, None]; d[d @ way < 0] *= -1
        return np.mean([tree.ray_cast((at + 0.004 * way).tolist(), q.tolist())[0] is None for q in d])

    for n, i, clear in prims:
        if not clear:
            continue
        P, N, T, m = pieces[n][1][i]; who, k, _ = shells(P, T); q = P[T].astype(float)
        g = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]) / 2; area = np.linalg.norm(g, axis=1); flip = np.zeros(k, bool)
        for s in range(k):
            mine = np.flatnonzero(who == s); size = area[mine].sum(); net = g[mine].sum(0)
            if size < 0.002 or np.linalg.norm(net) < 0.5 * size:  # a speck, or a pane with both its faces
                continue
            some = r.choice(mine, 10, p=area[mine] / size); ways = [g[t] / area[t] for t in some]
            ahead, behind = (np.mean([sky(q[t].mean(0), f * w) for t, w in zip(some, ways)]) for f in (1, -1))
            flip[s] = behind > ahead
            if len(eyes) and size > 0.05 and (flip[s] or abs(ahead - behind) < 0.12):  # (nor does a window behind a shutter turn in)
                c = (q[mine].mean(1) * area[mine][:, None]).sum(0) / size
                flip[s] = net @ (c - eyes[np.argmin(np.linalg.norm(eyes - c, axis=1))]) < 0
        turn = flip[who]
        if turn.any():
            T2 = T.copy(); own, inv = np.unique(T[turn][:, ::-1], return_inverse=True); T2[turn] = inv.reshape(-1, 3) + len(P)
            pieces[n][1][i] = (np.concatenate([P, P[own]]), np.concatenate([N, -N[own]]), T2, m); turned += int(turn.sum())
    return turned


def tyre_faces_out(prims, centre):
    """The share of the tread's area, on the outside of the wheel (a rough far wheel has few faces: then its outer half), that faces outward."""
    q = np.concatenate([P[T] for P, _, T, _ in prims]) - centre
    r = np.hypot(q[:, :, 1], q[:, :, 2]); tread = r.min(1) > 0.97 * r.max()
    if tread.sum() < 24:
        tread = np.hypot(q.mean(1)[:, 1], q.mean(1)[:, 2]) > 0.8 * r.max()
    n = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])[tread]; m = q.mean(1)[tread]
    out = (n[:, 1] * m[:, 1] + n[:, 2] * m[:, 2]) / np.maximum(np.hypot(m[:, 1], m[:, 2]), 1e-9)
    return float(np.clip(out, 0, None).sum() / max(np.abs(out).sum(), 1e-12))
