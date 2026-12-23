"""Game packs for the one-offs (RLCARPK3), baked shadows, distance models and the .blend.

RLCARPK3 is RLCARPK2 (game/src/MeshPack.cpp) made about three times smaller, because these cars carry
~20 times the triangles of a street car: positions are 16-bit steps across the mesh's own box (under
0.1 mm), normals are octahedral 16-bit pairs, colours 8-bit; every stream is stored as differences,
split into byte planes, then deflated.

  "RLCARPK3", u32 meshes; each: u32 name length, name, u32 vertices, u32 indices, f32x3 box min,
  f32x3 box size, u32 packed size, deflated [pos u16 x|y|z, normal u16 a|b, colour u8 r|g|b,
  material u8, uv u32(f32 bits) u|v, index u32], each stream difference coded and byte planed.
"""
import copy, os, struct, sys, zlib
from render import *
from kit import *


def write(path, meshes):
    """(In tools/cars/repair_pack.py, which mends each mesh on the way: closed-up triangles, faces shaded from behind.)"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")); from repair_pack import write_small_pack
    write_small_pack(path, {k: dict(zip(("P", "N", "C", "M", "UV", "T"), p.arrays())) for k, p in meshes.items()})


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


def clean(part):
    """Drops triangles with no area and points any missing normal along its face."""
    P, N, C, M, U, T = part.arrays(); area = lambda T: np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); T = T[np.linalg.norm(area(T), axis=1) > 1e-11]; bad = np.linalg.norm(N, axis=1) < .5
    if bad.any(): f = area(T); A = np.zeros_like(P); [np.add.at(A, T[:, k], f) for k in range(3)]; N = N.copy(); N[bad] = unit(A[bad] + (0, 1e-15, 0))
    used, inv = np.unique(T, return_inverse=True); o = Part(part.name); o.ch = [(P[used], N[used], C[used], M[used], U[used], inv.reshape(-1, 3))]; return o


def face_out(parts, seats):
    """Turns what was built inside out to face whoever sees it, from outside and from the seats (tools/cars/reworked/facing.py). {name: part}"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "reworked")); import facing
    A = {k: p.arrays() for k, p in parts.items()}; pieces = {}
    for k, (P, N, C, M, U, T) in A.items():
        clear = M[T[:, 0]] == GLASS; pieces[k] = (None, [(P, N, T[w], {"name": n, "from": np.arange(len(P))}) for n, w in (("solid", ~clear), ("glass", clear)) if w.any()])
    glass = {k: [q for q in pr if q[3]["name"] == "glass"] for k, (_, pr) in pieces.items()}  # built right: an outer face, and an inner one that faces the cabin
    for _, pr in pieces.values(): pr[:] = [q for q in pr if q[3]["name"] != "glass"]
    did = facing.face_out(pieces, seats=seats); out = {}
    for k, (_, prims) in pieces.items():
        prims = prims + glass[k]; o = out[k] = Part(parts[k].name); _, _, C, M, U, _ = A[k]
        for P, N, T, m in prims: used, inv = np.unique(T, return_inverse=True); f = m["from"][used]; o.ch.append((P[used], N[used], C[f], M[f], U[f], inv.reshape(-1, 3)))
    print("  faced:", did, flush=True); return out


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
    return {k: v[off[i]:off[i + 1]] for i, k in enumerate(arr)}


def single(part):
    """Drops a triangle that lies exactly on another of the same look, facing the same way: a panel built twice shades itself blotchy."""
    P, N, C, M, U, T = part.arrays()
    if not len(T): return part
    _, at = np.unique(np.round(P, 4), axis=0, return_inverse=True); t = at.reshape(-1)[T]; first = t.argmin(1)[:, None]; t = np.take_along_axis(t, (first + np.arange(3)) % 3, 1)
    _, keep = np.unique(np.c_[t, M[T[:, 0]], np.round(C[T[:, 0]] * 255).astype(int)], axis=0, return_index=True)
    if len(keep) == len(T): return part
    print("  %s: dropped %d triangles built twice" % (part.name, len(T) - len(keep)), flush=True); used, inv = np.unique(T[np.sort(keep)], return_inverse=True)
    o = Part(part.name); o.ch = [(P[used], N[used], C[used], M[used], U[used], inv.reshape(-1, 3))]; return o


def even(parts, ao, near=.025):
    """Evens the baked shadows on paint, in place. A corner tucked under another panel (a fender behind its arch lip) is dark, and drags
    the visible paint beside it dark with it: it takes the shade of its open neighbours. Then the bake's grain is averaged out, not its edges."""
    from mathutils.bvhtree import BVHTree
    from scipy.spatial import cKDTree
    arr = {k: p.arrays() for k, p in parts.items()}; off = np.cumsum([0] + [len(a[0]) for a in arr.values()]); V = np.concatenate([a[0] for a in arr.values()]).astype(float)
    tree = BVHTree.FromPolygons(V.tolist(), np.concatenate([a[5] + o for a, o in zip(arr.values(), off)]).tolist(), all_triangles=True)
    for k, (P, N, C, M, U, T) in arr.items():
        w = np.flatnonzero(M == PAINT)
        if len(w) < 8: continue
        p, n, v = P[w].astype(float), N[w].astype(float), ao[k][w].astype(float)
        under = np.array([tree.ray_cast((a + .001 * b).tolist(), b.tolist(), near)[0] is not None for a, b in zip(p, n)]); free = np.flatnonzero(~under)
        def mean(at, reach, count, straight, apart):  # of the open paint round each corner that faces the same way
            d, i = cKDTree(p[free]).query(p[at], count, distance_upper_bound=reach); ok = np.isfinite(d); j = free[np.where(ok, i, 0)]
            ok &= (np.einsum("ijk,ik->ij", n[j], n[at]) > straight) & (np.abs(v[j] - v[at][:, None]) < apart); g = ok * np.exp(-(np.where(ok, d, 0) / (.5 * reach)) ** 2)
            return np.where(g.sum(1) > 0, (g * v[j]).sum(1) / np.maximum(g.sum(1), 1e-9), v[at])
        if len(free) and under.any(): u = np.flatnonzero(under); v[u] = np.maximum(v[u], mean(u, .15, 24, .8, 9))
        if len(free): v = mean(np.arange(len(w)), .05, 32, .85, .3)
        ao[k][w] = v
    return ao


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
