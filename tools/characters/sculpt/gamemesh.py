"""The mesh the game moves: the sculpts reduced to where detail matters, joined
at the neck, cut into texture charts and bound to Redline's 52 bones.

    blender -b --factory-startup --python-use-system-env -P gamemesh.py -- head.npz body.npz out.npz
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh
import bpy
import numpy as np

import body as B
from groom import smooth

EYES = B.EYES
CUT = 1684.0 - 150.0                                          # where head and body meet
HEAD_TRIS, BODY_TRIS = 52000, 62000
CHARTS = ["face", "scalp", "body", "limbs", "hands"]          # one texture each


def make(name, V, F):
    me = bpy.data.meshes.new(name); k = F.shape[1]
    me.vertices.add(len(V)); me.vertices.foreach_set("co", V.astype(np.float32).ravel())
    me.loops.add(F.size); me.loops.foreach_set("vertex_index", F.astype(np.int32).ravel())
    me.polygons.add(len(F)); me.polygons.foreach_set("loop_start", np.arange(0, F.size, k, dtype=np.int32))
    me.update(calc_edges=True); me.validate()
    o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o)
    return o


def arrays(o):
    me = o.data; V = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", V)
    me.calc_loop_triangles(); T = np.empty(len(me.loop_triangles) * 3, np.int32); me.loop_triangles.foreach_get("vertices", T)
    return V.reshape(-1, 3).astype(float), T.reshape(-1, 3)


def reduce(o, tris, weight):
    """Collapses edges down to `tris`, sparing what `weight` marks (1 = keep)."""
    g = o.vertex_groups.new(name="keep")
    q = np.round(np.clip(weight, 0, 1) * 20).astype(int)
    for lv in np.unique(q):
        g.add(np.where(q == lv)[0].tolist(), 1 - lv / 20, "REPLACE")
    m = o.modifiers.new("d", "DECIMATE"); m.ratio = tris / len(o.data.polygons); m.vertex_group = "keep"; m.vertex_group_factor = 6.0
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier="d")


def cut(o, y, keep_above):
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, y, 0), plane_no=(0, 1, 0), dist=0.02,
                           clear_inner=keep_above, clear_outer=not keep_above)
    bm.to_mesh(o.data); bm.free()


def biggest(o):
    """Drops loose bits (specks inside the ear, the eye's inner wall)."""
    bm = bmesh.new(); bm.from_mesh(o.data); seen, parts = set(), []
    for v in bm.verts:
        if v in seen: continue
        st, part = [v], [v]; seen.add(v)
        while st:
            for e in st.pop().link_edges:
                for w in e.verts:
                    if w not in seen: seen.add(w); st.append(w); part.append(w)
        parts.append(part)
    parts.sort(key=len)
    print("parts", [len(p) for p in parts[-4:]])
    bmesh.ops.delete(bm, geom=[v for p in parts[:-1] for v in p], context="VERTS")
    bm.to_mesh(o.data); bm.free()


def unwrap(V, T, lab, up=None, margin=0.004):
    """UVs per triangle corner; seams where labels meet. up: a direction per
    vertex that should run up the texture (cloth grain), else packed any way round."""
    ob = make("chart", V, T.astype(np.int32)); me = ob.data
    assert len(me.polygons) == len(T)
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
    for e in bm.edges:
        if len(e.link_faces) == 2 and lab[e.link_faces[0].index] != lab[e.link_faces[1].index]: e.seam = True
    bm.to_mesh(me); bm.free(); me.uv_layers.new(name="uv")
    bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.unwrap(method="ANGLE_BASED", margin=margin); bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale()
    if up is not None:
        import scipy.sparse as sp
        from scipy.sparse.csgraph import connected_components
        bpy.ops.object.mode_set(mode="OBJECT"); uv = np.empty(len(T) * 6, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); uv = uv.reshape(-1, 3, 2).astype(float)
        E = np.sort(np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1); tri = np.tile(np.arange(len(T)), 3); o = np.lexsort((E[:, 1], E[:, 0]))
        same = (E[o][1:] == E[o][:-1]).all(1); pa, pb = tri[o][1:][same], tri[o][:-1][same]; k = lab[pa] == lab[pb]
        _, isl = connected_components(sp.coo_matrix((np.ones(k.sum()), (pa[k], pb[k])), (len(T),) * 2))
        e1, e2 = V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]; d1, d2 = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]; g = up[T].mean(1)
        a11, a12, a22 = (e1 * e1).sum(1), (e1 * e2).sum(1), (e2 * e2).sum(1); b1, b2 = (g * e1).sum(1), (g * e2).sum(1); D = np.maximum(a11 * a22 - a12 ** 2, 1e-9)
        s, t = (b1 * a22 - b2 * a12) / D, (b2 * a11 - b1 * a12) / D; w = d1 * s[:, None] + d2 * t[:, None]; ar = np.sqrt(D)[:, None]
        for i in range(isl.max() + 1):
            m = isl == i; q = (w[m] * ar[m]).sum(0); q = q / max(np.linalg.norm(q), 1e-12); uv[m] = uv[m] @ np.array([[q[1], q[0]], [-q[0], q[1]]])
        me.uv_layers[0].data.foreach_set("uv", uv.astype(np.float32).ravel()); bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.select_all(action="SELECT")
    bpy.ops.uv.pack_islands(margin=margin, rotate=up is None); bpy.ops.object.mode_set(mode="OBJECT")
    uv = np.empty(len(T) * 6, np.float32); me.uv_layers[0].data.foreach_get("uv", uv); bpy.data.objects.remove(ob)
    return uv.reshape(-1, 3, 2)


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    H, D = np.load(a[0]), np.load(a[1])
    V, F, P = H["head_v"], H["head_f"], H["rest"]
    h = make("head", V + [0, EYES, 0], F)
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
    face = smooth(z, 30, 70) * smooth(y, -125, -95) * (1 - smooth(y, 45, 80))
    eye = np.exp(-(((x - 31) / 20) ** 2 + (y / 14) ** 2)) * (z > 50); mouth = np.exp(-((x / 32) ** 2 + ((y + 58) / 22) ** 2)) * (z > 60)
    ear = (x > 66) * (np.abs(y) < 45) * (np.abs(z + 15) < 34)
    reduce(h, HEAD_TRIS, 0.1 + 0.4 * face + 0.5 * np.maximum(eye, mouth) + 0.3 * ear)
    biggest(h); cut(h, CUT + 2, True)
    V = D["body_v"] + [0, EYES, 0]
    b = make("body", V, D["body_f"])
    along = (np.abs(V[:, 0]) - B.SHOULDER[0]) * B.U[0] + (V[:, 1] - B.SHOULDER[1]) * B.U[1]
    hand = (along > 540) & (np.abs(V[:, 0]) > 300)
    joint = np.exp(-((along - 300) / 60) ** 2) * (np.abs(V[:, 0]) > 250) + np.exp(-((V[:, 1] - 500) / 70) ** 2)
    reduce(b, BODY_TRIS, 0.15 + 0.75 * hand + 0.25 * joint + 0.1 * (V[:, 1] < 90))
    biggest(b); cut(b, CUT - 2, False)
    # sew them together
    bm = bmesh.new(); bm.from_mesh(h.data); bm.from_mesh(b.data)
    rim = [e for e in bm.edges if e.is_boundary and abs(e.verts[0].co.y - CUT) < 3 and abs(e.verts[1].co.y - CUT) < 3]
    r = bmesh.ops.bridge_loops(bm, edges=rim)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    print("sewn", len(r["faces"]), "open edges", sum(e.is_boundary for e in bm.edges))
    me = bpy.data.meshes.new("teo"); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("teo", me); bpy.context.scene.collection.objects.link(o)
    V, T = arrays(o)
    # ---- texture charts: a label per triangle; seams run where labels meet
    c = V[T].mean(1); N = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]); N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    sx = np.sign(c[:, 0]); ax = np.abs(c[:, 0]); yy = c[:, 1]; hy = yy - EYES
    along = (ax - B.SHOULDER[0]) * B.U[0] + (yy - B.SHOULDER[1]) * B.U[1]
    out = (ax - B.SHOULDER[0]) * B.N[0] + (yy - B.SHOULDER[1]) * B.N[1]
    arm = (along > 25) & (ax > 172) & (yy < 1500)
    ishand = arm & (along > 556)
    leg = (~arm) & (yy < 880)
    ishead = (hy > -118) & (~arm)
    isface = ishead & (c[:, 2] > 4) & (hy < 78)
    lab = np.zeros(len(T), int)
    lab[~(arm | leg | ishead)] = np.where(c[~(arm | leg | ishead), 2] > -20, 1, 2)                      # trunk front, back
    side = (sx > 0).astype(int)
    lab[leg] = (10 + 2 * side + (c[:, 2] > 0))[leg]
    foot = leg & (yy < 95); lab[foot] = (20 + 2 * side + (N[:, 1] < -0.6))[foot]
    lab[arm] = (30 + 2 * side + (c[:, 2] > -22))[arm]
    import face
    from scipy.spatial import cKDTree
    q = c - [0, EYES, 0]; q = q + (H["rest"] - H["head_v"])[cKDTree(H["head_v"]).query(q)[1]]
    # hands: back and palm part along the sides of each finger, however it bends, so every finger gets a full strip of its own on both
    from field import Sculpt
    s_ = Sculpt(); B.muscles(s_); _, d_ax = B.hand(s_); A = c[ishand] * [1, 1, 1]; A[:, 0] = np.abs(A[:, 0]); over = (out + 0.17 * (along - 565))[ishand]; best = np.full(len(A), 1e9); above = over.copy()
    for f in range(1, 6):
        up0 = np.asarray(B.NAILS[-1][1])[:, 1] if f == 1 else np.asarray(d_ax, float)
        for j in range(2 if f == 1 else 1, 4):
            p0, p1 = B.JOINTS["f%d-%d" % (f, j)], B.JOINTS["f%d-%d" % (f, j + 1)]; w = p1 - p0; n = np.linalg.norm(w); w = w / n; up = up0 - w * (up0 @ w); up /= np.linalg.norm(up)
            t = (A - p0) @ w; r = np.linalg.norm(A - p0 - np.clip(t, 0, n)[:, None] * w, axis=1); k = (r < best) & (r < 15) & ((t > (0 if f == 1 else 8)) | (j > 1)); above[k] = ((A - p0) @ up)[k]; best[k] = r[k]
    lab[ishand] = 40 + 2 * side[ishand] + (above < 0)
    lab[ishead] = (50 + side)[ishead]
    lab[isface] = 60; lab[ishead & (face.inside(q) > 0.5)] = 61                                      # the mouth's lining, a piece of its own
    chart = np.select([lab >= 60, (lab >= 50) & (lab < 60), (lab >= 40) & (lab < 50), lab >= 10], [0, 1, 4, 3], 2)
    # tidy the borders: a triangle surrounded by another chart joins it
    E = np.sort(np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1); tri = np.tile(np.arange(len(T)), 3)
    o_ = np.lexsort((E[:, 1], E[:, 0])); same = (E[o_][1:] == E[o_][:-1]).all(1)
    pa, pb = tri[o_][1:][same], tri[o_][:-1][same]
    for _ in range(6):
        diff = np.bincount(np.r_[pa, pb], np.r_[lab[pa] != lab[pb], lab[pa] != lab[pb]].astype(float), len(T))
        flip = diff >= 2
        new = lab.copy(); m = flip[pa] & (lab[pa] != lab[pb]); new[pa[m]] = lab[pb[m]]
        lab = new
    chart = np.select([lab >= 60, (lab >= 50) & (lab < 60), (lab >= 40) & (lab < 50), lab >= 10], [0, 1, 4, 3], 2)
    UV = np.zeros((len(T) * 3, 2), np.float32)
    for k, nm in enumerate(CHARTS):                                                                    # each chart unwrapped as a mesh of its own
        m = np.where(chart == k)[0]
        used, inv = np.unique(T[m], return_inverse=True)
        UV.reshape(-1, 3, 2)[m] = unwrap(V[used], inv.reshape(-1, 3), lab[m])
        t3 = UV.reshape(-1, 3, 2)[chart == k]; e1, e2 = t3[:, 1] - t3[:, 0], t3[:, 2] - t3[:, 0]; S = 0.5 * (e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]); A2 = np.abs(S)
        A3 = 0.5 * np.linalg.norm(np.cross(V[T[chart == k, 1]] - V[T[chart == k, 0]], V[T[chart == k, 2]] - V[T[chart == k, 0]]), axis=1)
        print("flipped", min((S > 0).sum(), (S < 0).sum()), end="  ")
        print("%-6s %6d triangles, fills %.0f%%, %.1f px/mm at 2048" % (nm, (chart == k).sum(), 100 * A2.sum(), 2048 * math.sqrt(A2.sum() / A3.sum())))
    np.savez(a[2], v=V, t=T, uv=UV.reshape(-1, 3, 2), chart=chart, label=lab)
    try:                                                                                               # a picture of the layout, to check by eye
        from PIL import Image, ImageDraw
        im = Image.new("RGB", (700 * len(CHARTS), 700), "white"); d = ImageDraw.Draw(im)
        for t, k in zip(UV.reshape(-1, 3, 2), chart): d.polygon([(700 * k + 700 * p[0], 700 - 700 * p[1]) for p in t], outline=(40, 60, 90))
        im.save(a[2].replace(".npz", "-uv.png"))
    except ImportError: pass
    print("verts", len(V), "tris", len(T))


if __name__ == "__main__": main()
