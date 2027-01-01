"""Teo's clothes, cut to his body and draped by a cloth simulation: tee, jeans, bomber.

Each garment starts as a loose shell around the sculpt (the body's distance
field, blurred so muscle doesn't print through, pushed out by the garment's
own ease), is cut at its neckline, cuffs and hems, given a little more cloth
than it needs, and then hangs on him under gravity: the folds are the
simulation's, not painted.

    blender -b --factory-startup --python-use-system-env -P clothes.py -- game.npz out.npz tee,jeans,bomber
"""
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh
import bpy
import numpy as np
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

import body as B
from field import grid, normals, relax, surface
from gamemesh import arrays, make
from groom import smooth
from pack import BONES
from person import WOMAN

S = 0.01                                                              # scene units: 1 = 10 cm, so the solver's collision distances behave


def arm(P):
    """Along the arm from the shoulder, forward, and out of its outer side (mm), either arm."""
    x = np.abs(P[..., 0]) - B.SHOULDER[0]; y = P[..., 1] - B.SHOULDER[1]
    return x * B.U[0] + y * B.U[1], P[..., 2] - B.SHOULDER[2], x * B.N[0] + y * B.N[1]


def clip(V, F, f, extra=None):
    """Keeps the part of a mesh where f > 0, cutting triangles exactly along f = 0."""
    keep = f > 0; k = keep[F]; n = k.sum(1); out = [F[n == 3]]; new, V2 = {}, [V]; base = len(V)
    def mid(a, b):
        key = (min(a, b), max(a, b))
        if key not in new:
            t = f[a] / (f[a] - f[b]); new[key] = base + len(new); V2.append((V[a] + (V[b] - V[a]) * t)[None])
        return new[key]
    tris = []
    for t in F[(n == 1) | (n == 2)]:
        s = keep[t]
        i = int(np.argmax(s)) if s.sum() == 1 else int(np.argmin(s))
        a, b, c = t[i], t[(i + 1) % 3], t[(i + 2) % 3]
        if s.sum() == 1: tris.append((a, mid(a, b), mid(a, c)))
        else: p, q = mid(a, b), mid(a, c); tris += [(p, b, c), (p, c, q)]
    F = np.vstack(out + ([np.array(tris)] if tris else [])); V = np.vstack(V2)
    u, inv = np.unique(F, return_inverse=True)
    return V[u], inv.reshape(-1, 3)


def tidy(V, F, tiny=2.2):
    """Welds the slivers cutting leaves, keeps the biggest piece(s)."""
    o = make("t", V, F.astype(np.int32)); bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=tiny); bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=0.5)
    bmesh.ops.triangulate(bm, faces=bm.faces); bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    seen, parts = set(), []
    for v in bm.verts:
        if v in seen: continue
        st, p = [v], [v]; seen.add(v)
        while st:
            for e in st.pop().link_edges:
                w = e.other_vert(e.verts[0]) if e.verts[0] in seen and e.verts[1] not in seen else e.verts[0]
                if w not in seen: seen.add(w); st.append(w); p.append(w)
        parts.append(p)
    parts.sort(key=len); big = len(parts[-1])
    bmesh.ops.delete(bm, geom=[v for p in parts if len(p) < 0.2 * big for v in p], context="VERTS")
    bm.to_mesh(o.data); bm.free(); V, F = arrays(o); bpy.data.objects.remove(o)
    return V, F


class Body:
    def __init__(self, file):
        G = np.load(file); self.V, self.T = G["v"], G["t"]; self.N = normals(self.V, self.T); self.tree = cKDTree(self.V)

    def field(self, lo, hi, h, blur):
        d, ax = grid(lo, hi, h); X = np.stack(np.meshgrid(*ax, indexing="ij"), -1).reshape(-1, 3).astype(float)
        r, i = self.tree.query(X, k=3, workers=-1)
        s = ((X[:, None] - self.V[i]) * self.N[i]).sum(2); near = r[:, 0] < 25
        sd = np.where(near, np.median(s, axis=1), np.sign(s[:, 0]) * r[:, 0])
        d = np.clip(sd, -60, 90).reshape(d.shape).astype(np.float32)
        return gaussian_filter(d, blur / h), ax


def shell(body, lo, hi, h, blur, ease, slit=None):
    d, ax = body.field(lo, hi, h, blur); P = np.stack(np.meshgrid(*ax, indexing="ij"), -1)
    d = gaussian_filter(d - ease(P).astype(np.float32), 0.6)
    if slit: d = np.maximum(d, np.minimum(9 - np.abs(P[..., 0]), slit - P[..., 1]).astype(np.float32))      # the legs parted below this height, where thighs meet and would be wrapped as one
    d[[0, -1]] = 5; d[:, [0, -1]] = 5; d[:, :, [0, -1]] = 5
    V, F = surface(d, lo, h)
    return relax(V, F, 12), F


# ---- the patterns -----------------------------------------------------------------
def neckline(P, front, back, half):
    """Height of a crew neck's edge by where it is round the neck: + is above it (cut away)."""
    z, x = P[:, 2], np.abs(P[:, 0])
    y = back + (front - back) * smooth(z, half, 66)                     # stays high round the sides of the neck, dips at the throat
    return np.where(x < 125, P[:, 1] - y, -50.0)


RISE = 45.0                                                             # her jeans sit at the waist, this much above where his do


def lower(y):
    """Heights on her high-waisted jeans as heights on his, so pockets, fly, band and belt land where they should."""
    return y - RISE * smooth(y, 780, 940) if WOMAN else y


def top(b):
    """Her fitted top: ribbed knit, long sleeves, a scooped neck."""
    def ease(P):
        l, f, o = arm(P); y = P[..., 1]; sl = (l > 40) & (np.abs(P[..., 0]) > 178)
        return np.where(sl, 4.5 + 2.5 * smooth(l, 380, 520), 4.5 + 2.0 * smooth(1240 - y, 0, 90) - 1.0 * smooth(y, 1470, 1510))
    V, F = shell(b, (-640, 890, -210), (640, 1600, 200), 7.0, 15, ease)
    V, F = clip(V, F, V[:, 1] - 962 - 6 * np.cos(np.arctan2(V[:, 0], V[:, 2]) * 2))
    l, _, _ = arm(V); V, F = clip(V, F, np.where(np.abs(V[:, 0]) > 250, 553 - l, 50))
    x, t = np.abs(V[:, 0]), smooth(V[:, 2], -34, 34); edge = 1521 * (1 - t) + t * (1424 + 94 * np.clip(x / 92, 0, 1.2) ** 2.4)      # a round scoop, high at the nape
    V, F = clip(V, F, np.where(x < 125, edge - V[:, 1], 50.0))
    return tidy(V, F)


def slim_jeans(b):
    """Hers: high at the waist, close on the hip and thigh, straight from the knee."""
    def ease(P):
        y = P[..., 1]
        return 3.0 + 2.5 * smooth(900 - y, 0, 160) + 9 * smooth(620 - y, 0, 200) + 5 * smooth(300 - y, 0, 130)
    V, F = shell(b, (-280, 30, -215), (280, 1120, 170), 8.0, 10, ease, slit=838)
    V, F = clip(V, F, 1008 + RISE + 8 * smooth(-V[:, 2], -40, 80) - V[:, 1])
    V, F = clip(V, F, V[:, 1] - 54 - 0.22 * (V[:, 2] + 20))
    return tidy(V, F)


def tee(b):
    def ease(P):
        l, f, o = arm(P); y = P[..., 1]; sl = (l > 40) & (np.abs(P[..., 0]) > 195)
        return np.where(sl, 9 + 13 * smooth(l, 60, 210), 7 + 13 * smooth(1330 - y, 0, 220) - 3 * smooth(y, 1480, 1520))
    V, F = shell(b, (-430, 850, -210), (430, 1600, 200), 8.0, 13, ease)
    V, F = clip(V, F, V[:, 1] - 905 - 6 * np.cos(np.arctan2(V[:, 0], V[:, 2]) * 2))
    l, _, _ = arm(V); V, F = clip(V, F, np.where(np.abs(V[:, 0]) > 190, 205 - l, 50))
    V, F = clip(V, F, -neckline(V, 1474, 1532, -6))
    return tidy(V, F)


def jeans(b):
    def ease(P):
        y, x = P[..., 1], np.abs(P[..., 0])
        return 3.5 + 8 * smooth(960 - y, 0, 160) + 9 * smooth(560 - y, 0, 170) + 7 * smooth(230 - y, 0, 130)
    V, F = shell(b, (-280, 30, -215), (280, 1075, 170), 8.0, 11, ease)
    V, F = clip(V, F, 1008 + 10 * smooth(-V[:, 2], -40, 80) - V[:, 1])
    V, F = clip(V, F, V[:, 1] - 52 - 0.22 * (V[:, 2] + 20))
    return tidy(V, F)


def bomber(b):
    def ease(P):
        l, f, o = arm(P); y = P[..., 1]; sl = (l > 40) & (np.abs(P[..., 0]) > 195)
        body = 9 + 21 * smooth(1400 - y, 0, 240) - 4 * smooth(1010 - y, 0, 50) - 3 * smooth(y, 1500, 1540)
        if WOMAN: return np.where(sl, 9 + 11 * smooth(l, 60, 280) - 13 * smooth(l, 490, 535), 8 + 13 * smooth(1400 - y, 0, 240) + 9 * smooth(P[..., 2], 20, 70) * smooth(1430 - y, 0, 90) - 3 * smooth(1010 - y, 0, 50) - 2 * smooth(y, 1500, 1540))      # hers is cut closer
        return np.where(sl, 10 + 16 * smooth(l, 60, 280) - 19 * smooth(l, 490, 535), body)
    V, F = shell(b, (-660, 900, -240), (660, 1600, 230), 8.0, 16, ease)
    V, F = clip(V, F, V[:, 1] - 938)
    l, _, _ = arm(V); V, F = clip(V, F, np.where(np.abs(V[:, 0]) > 300, 566 - l, 50))
    V, F = clip(V, F, -neckline(V, 1500, 1560, 0))
    gap = 10 + 22 * smooth(1500 - V[:, 1], 0, 420)                      # worn open: the fronts part toward the hem
    V, F = clip(V, F, np.where(V[:, 2] > 0, np.abs(V[:, 0]) - gap, 50))
    return tidy(V, F)


GARMENTS = dict(                                                         # extra cloth, bend stiffness, weight, frames, held where (0..1)
    tee=dict(make=tee, extra=0.014, bend=0.9, mass=0.20, frames=64, tension=14,
             hold=lambda P: np.maximum(smooth(P[:, 1], 1490, 1515), 0.5 * smooth(P[:, 1], 1462, 1476) * (P[:, 2] > 20) * (np.abs(P[:, 0]) < 90))),
    jeans=dict(make=jeans, extra=0.012, bend=24.0, mass=0.45, frames=50, tension=30,
               hold=lambda P: smooth(P[:, 1], 960, 985)),
    bomber=dict(make=bomber, extra=0.030, bend=4.5, mass=0.32, frames=72, tension=20,
                hold=lambda P: np.maximum.reduce([smooth(P[:, 1], 1500, 1525), smooth(arm(P)[0], 520, 545) * (np.abs(P[:, 0]) > 300), 0.6 * smooth(-P[:, 1], -985, -950)])))

if WOMAN:
    GARMENTS = dict(
        tee=dict(make=top, extra=0.006, bend=1.4, mass=0.22, frames=60, tension=16,
                 hold=lambda P: np.maximum.reduce([smooth(P[:, 1], 1478, 1505), 0.6 * smooth(P[:, 1], 1412, 1426) * (P[:, 2] > 20) * (np.abs(P[:, 0]) < 90), smooth(arm(P)[0], 505, 535) * (np.abs(P[:, 0]) > 250), 0.6 * smooth(-P[:, 1], -1000, -970)])),
        jeans=dict(make=slim_jeans, extra=0.008, bend=24.0, mass=0.45, frames=50, tension=30, hold=lambda P: smooth(P[:, 1], 960 + RISE, 985 + RISE)),
        bomber=dict(GARMENTS["bomber"], extra=0.022))


DOWN = 30.0                                                               # degrees the arms come down while the cloth falls: from 40 out to 10


def turns(t):
    """Each bone's move at t (0 as sculpted .. 1 arms down): 4x4 in sculpt mm."""
    M = np.tile(np.eye(4), (len(BONES), 1, 1))
    for s, side in ((1, "L"), (-1, "R")):
        a = np.radians(-DOWN * t * s); R = np.eye(4); R[:2, :2] = [[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]]
        c = B.SHOULDER * [s, 1, 1] + [0, 10, 0]; R[:3, 3] = c - R[:3, :3] @ c
        for i, n in enumerate(BONES):
            if n in ("UpperArm" + side, "ForeArm" + side, "Hand" + side) or (n[0] == "f" and n[-1] == side): M[i] = R
    return M


def posed(V, W, t, back=False):
    """Moves points with their bones, or (back) to where they must be sculpted to end up at V."""
    A = np.einsum("nb,bij->nij", W, turns(t))
    if back: A = np.linalg.inv(A)
    return np.einsum("nij,nj->ni", A[:, :3, :3], V) + A[:, :3, 3]


def weights(name, X, F, BV, BW):
    """The body's weights, borrowed by the cloth lying over it and evened out."""
    import scipy.sparse as sp
    ok = BW[:, [i for i, q in enumerate(BONES) if (q[:4] in ("Foot", "ToeL", "ToeR") if name in ("jeans", "bunker") else q[0] == "f")]].sum(1) < 0.05; src = np.where(ok)[0]
    d, i = cKDTree(BV[src]).query(X, k=12); w = 1 / (d + 4) ** 2; W = (BW[src[i]] * (w / w.sum(1, keepdims=True))[..., None]).sum(1)
    e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); A = sp.coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (len(X),) * 2).tocsr(); A = ((A + A.T) > 0).astype(float); L = sp.diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
    for _ in range(18): W = 0.4 * W + 0.6 * (L @ W)
    top = np.sort(W, 1)[:, -4:-3]; W[W < top] = 0; return W / W.sum(1, keepdims=True)                                # four bones each, as the game keeps


def animate(o, V, W, last):
    """Shape keys that carry a mesh from the sculpted pose to arms down by frame `last`."""
    o.shape_key_add(name="rest"); steps = 5
    for k in range(1, steps + 1):
        q = o.shape_key_add(name="p%d" % k); q.data.foreach_set("co", (posed(V, W, k / steps) * S).astype(np.float32).ravel()); f0 = 4 + (last - 4) * (k - 1) / steps; f1 = 4 + (last - 4) * k / steps; f2 = f1 + (last - 4) / steps
        for f, v in ((f0, 0.0), (f1, 1.0)) + (((f2, 0.0),) if k < steps else ()): q.value = v; q.keyframe_insert("value", frame=f)
    act = o.data.shape_keys.animation_data.action
    curves = act.fcurves if hasattr(act, "fcurves") else [c for l in act.layers for st in l.strips for bag in st.channelbags for c in bag.fcurves]
    for c in curves:
        for p in c.keyframe_points: p.interpolation = "LINEAR"


def drape(name, V, F, W, colliders):
    g = GARMENTS[name]; sc = bpy.context.scene
    o = make(name, V * S, F.astype(np.int32)); vg = o.vertex_groups.new(name="hold")
    w = np.clip(g["hold"](V), 0, 1)
    for i in np.where(w > 0.02)[0]: vg.add([int(i)], float(w[i]), "REPLACE")
    arms = name not in ("jeans", "skirt", "shorts", "bunker"); last = 30
    if arms: animate(o, V, W, last)
    for k, (cv, cf, cw) in enumerate(colliders):
        c = make("solid%d" % k, cv * S, cf.astype(np.int32))
        if arms: animate(c, cv, cw, last)
        c.modifiers.new("c", "COLLISION"); c.collision.thickness_outer = 0.022; c.collision.cloth_friction = 12; c.collision.damping = 0.6
    m = o.modifiers.new("cloth", "CLOTH"); s = m.settings
    s.quality = 9; s.mass = g["mass"]; s.air_damping = 1.5
    s.tension_stiffness = s.compression_stiffness = g["tension"]; s.shear_stiffness = g["tension"] * 0.5; s.bending_stiffness = g["bend"]
    s.tension_damping = s.compression_damping = 12; s.shear_damping = 8; s.bending_damping = 0.8
    s.shrink_min = -g["extra"]; s.vertex_group_mass = "hold"; s.pin_stiffness = 4.0
    m.collision_settings.distance_min = 0.022; m.collision_settings.use_self_collision = True; m.collision_settings.self_distance_min = 0.028; m.collision_settings.collision_quality = 4
    m.point_cache.frame_start = 1; m.point_cache.frame_end = g["frames"]
    sc.gravity = (0, -9.81, 0); sc.frame_start, sc.frame_end = 1, g["frames"]; t0 = time.time()
    for f in range(1, g["frames"] + 1): sc.frame_set(f)
    ev = o.evaluated_get(bpy.context.evaluated_depsgraph_get()); me = ev.to_mesh()
    out = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", out); out = out.reshape(-1, 3).astype(float) / S; ev.to_mesh_clear()
    mv = np.linalg.norm(out - V, axis=1); print("%-7s %d vertices, %.0f s, moved %.1f mm on average, %.1f at most" % (name, len(V), time.time() - t0, mv.mean(), mv.max()), flush=True)
    for x in list(bpy.data.objects): bpy.data.objects.remove(x)
    return posed(out, W, 1.0, back=True) if arms else out


def rims(F):
    """The open edges as (from, to) pairs."""
    e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); k = np.sort(e, 1)
    _, i, n = np.unique(k, axis=0, return_index=True, return_counts=True)
    return e[i[n == 1]]


def settle(V, F):
    """Hems are double cloth, stitched: their edge runs smooth where a single layer would fray into waves."""
    import scipy.sparse as sp
    n = len(V); e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]])
    A = sp.coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (n, n)).tocsr(); A = ((A + A.T) > 0).astype(float); W = sp.diags(1 / np.asarray(A.sum(1)).ravel()) @ A
    r = rims(F); R = sp.coo_matrix((np.ones(len(r)), (r[:, 0], r[:, 1])), (n, n)).tocsr(); R = ((R + R.T) > 0).astype(float); deg = np.asarray(R.sum(1)).ravel(); on = deg > 0
    RW = sp.diags(1 / np.maximum(deg, 1)) @ R; far = cKDTree(V[on]).query(V)[0]; near = np.exp(-(far / 13) ** 2)[:, None]
    for _ in range(30): V = np.where(on[:, None], V + 0.5 * (RW @ V - V), V + 0.45 * near * (W @ V - V))
    return relax(V, F, 3)


def clear(V, F, under, gap=3.5, reach=45.0):
    """Lifts cloth off what it is worn over, wherever the simulation let the lower layer through."""
    for q, (U, G) in enumerate(under * 4):
        if len(G) == 0: continue
        n = normals(U, G); d, i = cKDTree(U).query(V); out = ((V - U[i]) * n[i]).sum(1); need = np.where((d < reach) & (out > -30), np.maximum(gap - out, 0), 0)
        N = normals(V, F); need = np.where((N * n[i]).sum(1) > 0.2, need, 0); push = n[i] * need[:, None]
        V = V + push; V = np.where((need > 0)[:, None], V, V + 0.5 * (relax(V, F, 1) - V)) if q < len(under) * 3 else V
    return V


def slim(V, F, body, gap=13.0):
    """The shoulders and upper sleeves of a jacket taken in: draped with the arms out, they stood in humps once the arms came down."""
    U, G = body; n = normals(U, G); d, i = cKDTree(U).query(V); out = ((V - U[i]) * n[i]).sum(1)
    x, y = np.abs(V[:, 0]), V[:, 1]; up = lambda v, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((v - a) / (b - a), 0, 1))                  # noqa: E731
    m = up(x, 118, 190) * up(y, 1130, 1300)
    by = 0.62 * m * np.maximum(out - gap, 0) * (d < 80)
    return relax(V - n[i] * by[:, None], F, 1)


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    b = Body(a[0]); low = make("low", b.V, b.T); m = low.modifiers.new("d", "DECIMATE"); m.ratio = 0.22
    bpy.context.view_layer.objects.active = low; bpy.ops.object.modifier_apply(modifier="d"); solid = arrays(low); bpy.data.objects.remove(low)
    BW = np.load(a[0].replace(".npz", "-weights.npy")).astype(float); lw = BW[cKDTree(b.V).query(solid[0])[1]]; solid = (*solid, lw)
    foot = lambda n, s: np.tile(np.eye(len(BONES))[BONES.index("Foot" + s)], (n, 1))                          # noqa: E731
    K = np.load(a[3]); s = make("s", K["shoe_v"], K["shoe_f"]); m = s.modifiers.new("d", "DECIMATE"); m.ratio = 0.02
    bpy.context.view_layer.objects.active = s; bpy.ops.object.modifier_apply(modifier="d"); v, f = arrays(s); bpy.data.objects.remove(s); shoes = [(v, f, foot(len(v), "L")), (v * [-1, 1, 1], f[:, ::-1], foot(len(v), "R"))]
    out = dict(np.load(a[1])) if os.path.exists(a[1]) else {}
    for n in a[2].split(","):
        V, F = GARMENTS[n]["make"](b); print(n, len(V), "vertices", len(F), "triangles", flush=True)
        col = [solid] + shoes + ([(out[q + "_v"], out[q + "_f"], out[q + "_w"]) for q in ("tee", "jeans")] if n == "bomber" else [(out["jeans_v"], out["jeans_f"], out["jeans_w"])] if n == "tee" and "jeans_v" in out else [])
        W = weights(n, V, F, b.V, BW); X = settle(drape(n, V, F, W, col), F); out[n + "_w"] = W
        if n == "bomber": X = slim(X, F, (b.V, b.T))
        X = clear(X, F, [(b.V, b.T)] + [(out[q + "_v"], out[q + "_f"]) for q in dict(tee=["jeans"], bomber=["jeans", "tee"]).get(n, []) if q + "_v" in out])
        out[n + "_cut"] = V; out[n + "_v"] = X; out[n + "_f"] = F
        np.savez(a[1], **out)


if __name__ == "__main__": main()
