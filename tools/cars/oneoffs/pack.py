"""Game packs for the one-offs (RLCARPK3), baked shadows, distance models and the .blend.

RLCARPK3 is RLCARPK2 (game/src/MeshPack.cpp) made about three times smaller, because these cars carry
~20 times the triangles of a street car: positions are 16-bit steps across the mesh's own box (under
0.1 mm), normals are octahedral 16-bit pairs, colours 8-bit; every stream is stored as differences,
split into byte planes, then deflated.

  "RLCARPK3", u32 meshes; each: u32 name length, name, u32 vertices, u32 indices, f32x3 box min,
  f32x3 box size, u32 packed size, deflated [pos u16 x|y|z, normal u16 a|b, colour u8 r|g|b,
  material u8, uv u32(f32 bits) u|v, index u32], each stream difference coded and byte planed.
"""
import copy, os, struct, zlib
from render import *
from kit import *


def _planes(a, kind):
    a = np.asarray(a).astype(kind); d = np.diff(a, prepend=np.zeros(1, a.dtype)).astype(kind)  # wraps, on purpose
    n = d.dtype.itemsize; return d.view(np.uint8).reshape(-1, n).T.tobytes()


def _oct(N):
    n = N / np.maximum(np.abs(N).sum(1, keepdims=True), 1e-9); x, y = n[:, 0].copy(), n[:, 1].copy(); s = lambda v: np.where(v >= 0, 1., -1.); b = n[:, 2] < 0
    u, v = np.where(b, (1 - np.abs(y)) * s(x), x), np.where(b, (1 - np.abs(x)) * s(y), y); return [np.round((np.clip(q, -1, 1) * .5 + .5) * 65535).astype(np.uint16) for q in (u, v)]


def write(path, meshes):
    with open(path, "wb") as f:
        f.write(b"RLCARPK3" + struct.pack("<I", len(meshes)))
        for name, part in meshes.items():
            P, N, C, M, U, T = part.arrays(); lo = P.min(0).astype("<f4"); ex = np.maximum(P.max(0) - lo, 1e-6).astype("<f4"); Q = np.clip(np.round((P - lo) / ex * 65535), 0, 65535)
            # slivers that collapse to nothing once the points are stored as 16-bit steps (hems, bolt edges): drop them
            Pq = Q * (ex / 65535) + lo; fq = np.cross(Pq[T[:, 1]] - Pq[T[:, 0]], Pq[T[:, 2]] - Pq[T[:, 0]]); T = T[np.linalg.norm(fq, axis=1) >= 2e-12]
            # and every face wound the way its points' normals face (a hem strip turned the wrong way would be culled)
            Pq = Q * (ex / 65535) + lo; fq = np.cross(Pq[T[:, 1]] - Pq[T[:, 0]], Pq[T[:, 2]] - Pq[T[:, 0]]); fl = np.einsum("ij,ij->i", fq, N[T].sum(1)) < 0; T = T.copy(); T[fl] = T[fl][:, [0, 2, 1]]
            raw = b"".join([_planes(Q[:, k], "<u2") for k in range(3)] + [_planes(o, "<u2") for o in _oct(N)] + [_planes(np.round(np.clip(C[:, k], 0, 1) * 255), "u1") for k in range(3)]
                           + [_planes(M, "u1")] + [_planes(U[:, k].astype("<f4").view("<u4"), "<u4") for k in range(2)] + [_planes(T.ravel(), "<u4")])
            z = zlib.compress(raw, 9); b = name.encode(); f.write(struct.pack("<I", len(b)) + b + struct.pack("<II", len(P), T.size) + lo.tobytes() + ex.tobytes() + struct.pack("<I", len(z)) + z)


def read(path):
    """Reads a pack back (for the checks): {name: (P, N, C, M, U, T)}."""
    d = open(path, "rb").read(); assert d[:8] == b"RLCARPK3"; at = 12; out = {}
    for _ in range(struct.unpack_from("<I", d, 8)[0]):
        n, = struct.unpack_from("<I", d, at); nm = d[at + 4:at + 4 + n].decode(); at += 4 + n; nv, ni = struct.unpack_from("<II", d, at); lo, ex = np.frombuffer(d, "<f4", 3, at + 8), np.frombuffer(d, "<f4", 3, at + 20); z, = struct.unpack_from("<I", d, at + 32); raw = np.frombuffer(zlib.decompress(d[at + 36:at + 36 + z]), np.uint8); at += 36 + z; p = 0
        def take(cnt, kind):
            nonlocal p
            s = np.dtype(kind).itemsize; a = raw[p:p + cnt * s].reshape(s, cnt).T.copy().view(kind).ravel(); p += cnt * s; return np.cumsum(a, dtype=kind)
        P = np.stack([take(nv, "<u2") for _ in range(3)], 1) / 65535 * ex + lo; u, v = [take(nv, "<u2") / 65535 * 2 - 1 for _ in range(2)]; w = 1 - np.abs(u) - np.abs(v); t = np.maximum(-w, 0); N = unit(np.c_[u - np.where(u >= 0, t, -t), v - np.where(v >= 0, t, -t), w])
        C = np.stack([take(nv, "u1") for _ in range(3)], 1) / 255; M = take(nv, "u1"); U = np.stack([take(nv, "<u4").view("<f4") for _ in range(2)], 1); T = take(ni, "<u4").reshape(-1, 3); assert p == len(raw); out[nm] = (P, N, C, M, U, T)
    return out


def merge(name, parts): o = Part(name); [o.ext(p) for p in parts]; return o


def face_out(M, seats, rays=60000, seed=1, double_reach=.06, looks=()):
    """The game draws only the front of a triangle, Blender's renders draw both: a shell built inside out (a strip, a
    bracket, a seat back) shows from here and is see-through in the game. Sight lines go in from all round, from under
    the car, from the seats and from over the open bay (looks); where a shell (welded surface of one chunk) is seen from behind it is given a back of its
    own, in place. Glass is left alone. {name: triangles added}"""
    from mathutils.bvhtree import BVHTree
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    keys = [(k, j) for k, p in M.items() if "glass" not in k for j, ch in enumerate(p.ch) if len(ch[5])]
    if not keys: return {}
    Vs = [M[k].ch[j][0] for k, j in keys]; Ts = [M[k].ch[j][5] for k, j in keys]; st = np.cumsum([0] + [len(v) for v in Vs])
    V = np.concatenate(Vs).astype(float); F = np.concatenate([t + o for t, o in zip(Ts, st)]); n = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    tree = BVHTree.FromPolygons(V.tolist(), F.tolist(), all_triangles=True); r = np.random.default_rng(seed); lo, hi = V.min(0), V.max(0); size = float((hi - lo).max())
    fr = np.zeros(len(F), int); bk = np.zeros(len(F), int); eyes = [np.asarray(q, float) + (0, .65, .05) for q in seats] + [np.asarray(q, float) for q in looks]   # looks: someone at the open bay
    for k in range(rays):
        if eyes and k % 3 == 0: e = eyes[k % len(eyes)] + r.uniform(-.08, .08, 3); d = r.normal(size=3)
        else:
            a, up = r.uniform(0, 2 * np.pi), r.uniform(-.5, 1.3); e = (lo + hi) / 2 + size * np.array([np.cos(a) * np.cos(up), np.sin(up), np.sin(a) * np.cos(up)]); d = r.uniform(lo, hi) - e
        d = d / np.linalg.norm(d); i = tree.ray_cast(e.tolist(), d.tolist())[2]
        if i is not None: (bk if n[i] @ d > 0 else fr)[i] += 1
    did = {}; at = 0
    for (k, j), T in zip(keys, Ts):
        f, b = fr[at:at + len(T)], bk[at:at + len(T)]; at += len(T)
        if not b.any(): continue
        P, N, C, Mm, U, _ = M[k].ch[j]; _, same = np.unique(np.round(P, 5), axis=0, return_inverse=True); t = same.reshape(-1)[T]; nv = int(t.max()) + 1
        _, lab = connected_components(coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), (nv, nv)), directed=False)
        who = np.unique(lab[t[:, 0]], return_inverse=True)[1].reshape(-1); ks = int(who.max()) + 1; F_, B_ = np.bincount(who, f, ks), np.bincount(who, b, ks)
        # A shell is never turned round, only given a back: turning one changes which side the clipping checks
        # (check_swing.depth) take for its inside. The triangles of a shell seen from behind get a second side of
        # their own on the same spot, wound the other way: the game draws one side from each side, and the clipping checks
        # read the pair as a sheet with no thickness, not a 1 mm slab standing out of it.
        turn = np.zeros(len(T), bool)
        seen = (b > 0) & ((B_ >= 3)[who]); both = np.zeros(len(T), bool)
        if seen.any():   # every triangle of the shell within 6 cm of one seen from behind (the rays only sample it)
            from scipy.spatial import cKDTree
            ctr = P[T].mean(1); d_, j_ = cKDTree(ctr[seen]).query(ctr, distance_upper_bound=max(double_reach, 1e-6)); same_shell = np.isfinite(d_)
            both[same_shell] = who[np.flatnonzero(seen)[j_[same_shell]]] == who[same_shell]
        if turn.any() or both.any():
            T2 = T.copy(); T2[turn] = T[turn][:, ::-1]; vs = np.unique(T[turn]); N2 = N.copy(); N2[vs] = -N[vs]   # (a shell's corners are its own: only its triangles use them)
            if both.any():
                own, inv = np.unique(T[both], return_inverse=True); o = len(P)
                P = np.concatenate([P, P[own]]); N2 = np.concatenate([N2, -N[own]]); C = np.concatenate([C, C[own]]); Mm = np.concatenate([Mm, Mm[own]]); U = np.concatenate([U, U[own]])
                T2 = np.concatenate([T2, (inv.reshape(-1, 3) + o)[:, ::-1]])
            M[k].ch[j] = (P, N2, C, Mm, U, T2); did[k] = did.get(k, 0) + int(turn.sum() + both.sum())
    return did


def clean(part):
    """Drops triangles with no area and points any missing normal along its face."""
    P, N, C, M, U, T = part.arrays(); area = lambda T: np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); T = T[np.linalg.norm(area(T), axis=1) > 1e-11]; bad = np.linalg.norm(N, axis=1) < .5
    if bad.any(): f = area(T); A = np.zeros_like(P); [np.add.at(A, T[:, k], f) for k in range(3)]; N = N.copy(); N[bad] = unit(A[bad] + (0, 1e-15, 0))
    used, inv = np.unique(T, return_inverse=True); o = Part(part.name); o.ch = [(P[used], N[used], C[used], M[used], U[used], inv.reshape(-1, 3))]; return o


def _bare(P, T, name):
    me = bpy.data.meshes.new(name); me.vertices.add(len(P)); me.vertices.foreach_set("co", (P @ TO_BL.T).astype(np.float32).ravel()); me.loops.add(T.size); me.loops.foreach_set("vertex_index", T.astype(np.int32).ravel())
    me.polygons.add(len(T)); me.polygons.foreach_set("loop_start", np.arange(0, T.size, 3, dtype=np.int32)); me.update(calc_edges=True); ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob); return ob


def bake(parts, samples=32, dist=.30, others=()):
    """Cycles ambient occlusion at every vertex of the parts, all shut together. {name: ao}"""
    s = bpy.context.scene; s.render.engine = "CYCLES"; s.cycles.samples = samples; s.cycles.use_denoising = False; s.world = s.world or bpy.data.worlds.new("W"); s.world.light_settings.distance = dist
    arr = {k: p.arrays() for k, p in parts.items()}; off = np.cumsum([0] + [len(a[0]) for a in arr.values()]); P = np.concatenate([a[0] for a in arr.values()]); N = np.concatenate([a[1] for a in arr.values()]); T = np.concatenate([a[5] + o for a, o in zip(arr.values(), off)])
    ob = _bare(P, T, "bake"); me = ob.data; me.polygons.foreach_set("use_smooth", np.ones(len(T), bool)); me.normals_split_custom_set_from_vertices((N @ TO_BL.T).tolist()); m = bpy.data.materials.new("bake"); me.materials.append(m)
    oc = [_bare(p.arrays()[0], p.arrays()[5], "occ") for p in others]; a = me.color_attributes.new("AO", "FLOAT_COLOR", "POINT"); me.color_attributes.active_color = a; me.attributes.active_color = a
    for o in [ob] + oc: o.select_set(o is ob)
    bpy.context.view_layer.objects.active = ob; bpy.ops.object.bake(type="AO", target="VERTEX_COLORS"); v = np.zeros(len(P) * 4, np.float32); me.color_attributes["AO"].data.foreach_get("color", v); v = v.reshape(-1, 4)[:, 0].copy()
    for o in [ob] + oc: q = o.data; bpy.data.objects.remove(o, do_unlink=True); bpy.data.meshes.remove(q)
    v = smooth_ao(v, T, P=P, N=N)
    return {k: v[off[i]:off[i + 1]] for i, k in enumerate(arr)}


def smooth_ao(v, T, iters=4, P=None, N=None):
    """The bake's few rays a point leave each point's AO a little off from its neighbours': on a finely divided seat
    cover that reads as streaks and blotches. Averaged a few times with the points it shares a triangle with (only
    within a surface: separate pieces don't share points), so the soft shading stays and the speckle goes."""
    from scipy.sparse import coo_matrix
    if P is not None:
        # unwelded surfaces (a trim skin is cut into triangles of its own) share nothing, so each triangle kept its own
        # noisy value: big panels came out in blocky camouflage. Points at the same place facing the same way are
        # smoothed as one.
        key = np.c_[np.round(P / .0005).astype(np.int64), np.round(unit(N) * 1.5).astype(np.int64)] if N is not None else np.round(P / .0005).astype(np.int64)
        _, w = np.unique(key, axis=0, return_inverse=True); w = w.ravel(); m = w.max() + 1
        cnt = np.bincount(w, minlength=m).astype(np.float32); vw = np.bincount(w, v, minlength=m) / np.maximum(cnt, 1)
        return smooth_ao(vw.astype(np.float32), w[T], iters)[w]
    n = len(v); e = np.r_[T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]; e = np.r_[e, e[:, ::-1]]
    A = coo_matrix((np.ones(len(e), np.float32), (e[:, 0], e[:, 1])), (n, n)).tocsr(); deg = np.asarray(A.sum(1)).ravel()
    for _ in range(iters): v = np.where(deg > 0, (v + A @ v / np.maximum(deg, 1)) * .5, v)
    return v.astype(np.float32)


def shade(part, ao, k=.66):
    P, N, C, M, U, T = part.arrays(); a = 1 - k * (1 - np.clip(ao, 0, 1)); a = np.where(np.isin(M, (EMIT, LAMP, GLASS)), 1, a); a = np.where(M == METAL, .35 + .65 * a, a); a = np.where(M == PAINT, .25 + .75 * a, a)
    o = Part(part.name); o.ch = [(P, N, C * a[:, None], M, U, T)]; return o


def decimate(part, target, tiny=0.):
    """Blender's collapse decimator, look by look, so colours and materials stay put. tiny: drops loose bits smaller than this (m)."""
    out = Part(part.name); P, N, C, M, U, T = part.arrays(); key = np.c_[M, np.round(C * 12).astype(int), np.round(U[:, 0] * 20).astype(int)]; _, g = np.unique(key, axis=0, return_inverse=True); g = g.ravel(); gt = g[T[:, 0]]; J = []
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    for i in np.unique(gt):
        t = T[gt == i]; used, inv = np.unique(t, return_inverse=True); q = Surf(P[used], N[used], inv.reshape(-1, 3)).weld(1e-4); Q, t = q.P, q.T
        if tiny:
            _, lab = connected_components(coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), (len(Q), len(Q))), False); hi = np.full((lab.max() + 1, 3), -9.); lo = -hi; [np.maximum.at(hi[:, k], lab, Q[:, k]) for k in range(3)]; [np.minimum.at(lo[:, k], lab, Q[:, k]) for k in range(3)]; t = t[(np.linalg.norm(hi - lo, axis=1) > tiny)[lab[t[:, 0]]]]
            if len(t) == 0: continue
        J.append((Q, t, look(int(M[used[0]]), C[used].mean(0), *U[used].mean(0))))
    ratio = min(1., target / max(1, sum(len(j[1]) for j in J)))
    for Q, t, lk in J:
        ob = _bare(Q, t, "d"); m = ob.modifiers.new("d", "DECIMATE"); m.ratio = ratio; ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); ev.calc_loop_triangles(); v = np.zeros(len(ev.vertices) * 3); ev.vertices.foreach_get("co", v); tt = np.zeros(len(ev.loop_triangles) * 3, int); ev.loop_triangles.foreach_get("vertices", tt)
        if len(tt): out.add(v.reshape(-1, 3) @ TO_BL, tt.reshape(-1, 3), lk, 50)
        me = ob.data; bpy.data.objects.remove(ob); bpy.data.meshes.remove(me)
    return out


def save_blend(path, M, W, lod, H, S, sets):
    """Every piece a named object turning about its own hinge: doors, hood and trunk open over frames 1-60 and shut by 120; the wheels roll."""
    s = fresh(); s.render.fps = 60; s.frame_start, s.frame_end = 1, 120; G = {}
    def group(n):
        if n not in G: G[n] = bpy.data.collections.new(n); s.collection.children.link(G[n])
        return G[n]
    def put(name, part, g, pivot=(0, 0, 0)):
        o = to_object(part, name, pivot); [c.objects.unlink(o) for c in list(o.users_collection)]; group(g).objects.link(o); o.rotation_mode = "AXIS_ANGLE"; return o
    def turn(o, axis, keys):
        a = TO_BL @ np.asarray(axis, float)
        for f, d in keys: o.rotation_axis_angle = (np.radians(d), *a); o.keyframe_insert("rotation_axis_angle", frame=f)
    for k, p in M.items():
        h = H.get(k.replace("glass_", "").replace("_left", "").replace("_right", "")); r = k.endswith("_right")
        if h is None: put(k, p, "Body"); continue
        pv = np.array(h["pivot"], float) * ((-1, 1, 1) if r else (1, 1, 1)); ax = np.array(h["axis"], float) * ((1, -1, -1) if r else (1, 1, 1)); o = put(k, p, "Moving parts", pv)
        if k != "steering": turn(o, ax, ((1, 0), (50, h["openDegrees"]), (70, h["openDegrees"]), (120, 0)))
        else: turn(o, ax, ((1, 0), (30, 90), (90, -90), (120, 0)))
    for k, (p, c) in sets.items(): o = put(k, p, "Wheels and brakes", c); k.startswith("wheel") and turn(o, (1, 0, 0), ((1, 0), (60, 170), (120, 340)))
    for k, p in lod.items(): put(k, p, "Distance models")
    G["Distance models"].hide_viewport = G["Distance models"].hide_render = True; s.frame_set(1); bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(path), compress=True)
