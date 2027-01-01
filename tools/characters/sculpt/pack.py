"""Teo as the game loads him: bones, smooth weights, eyes and strands, written
to assets/characters/teo2 (a .char list, one binary .body, the skin maps).

    blender -b --factory-startup --python-use-system-env -P pack.py -- head.npz body.npz game.npz mapsfolder outfolder [clothes.npz]

The skin is bound with the arms 40 degrees out; the bind matrices turn it to
the rig's rest pose (engine/src/physics/Humanoid.cpp: arms straight down), so
at rest every bone sits exactly where the rig puts it.
"""
import math
import os
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Matrix, Vector
from scipy.spatial import cKDTree

import body as B
import face
import groom
from field import Sculpt, normals, sewn
from gamemesh import make
from groom import smooth
from head import EYE, eye_room, warp
import people
import styles
from people import Shape
from person import FACE_E, FACE_F, HEIGHT, NAME, WHO, WOMAN

WARD = os.environ.get("WARDROBE_OF", "teo2")                      # which pack's cloth textures one of the street's people wears
PACK = "teo2" if NAME == "teo" else NAME
SHAPE = Shape(WHO["body"], WOMAN, B) if WHO else None                # the build of one of the street's people

EYES = B.EYES
K = 1.78 / 1.80 / 1000                                          # mm of sculpt -> metres of the 1.78 m rig
CORE = ["Pelvis", "Spine", "Chest", "Head", "UpperArmL", "ForeArmL", "UpperArmR", "ForeArmR", "ThighL", "ShinL", "FootL", "ThighR", "ShinR", "FootR"]
FING = ["f%d-%d" % (f, j) for f in range(1, 6) for j in (1, 2, 3)]
DETAIL = ["Spine1", "Neck", "ClavL", "ClavR", "HandL"] + [f + "L" for f in FING] + ["HandR"] + [f + "R" for f in FING] + ["ToeL", "ToeR"]
BONES = CORE + DETAIL
RIG = dict(Pelvis=(0, .955, 0), Spine=(0, 1.044, -.033), Chest=(0, 1.318, -.054), Head=(0, 1.530, .008), UpperArmL=(.192, 1.423, .015), ForeArmL=(.192, 1.164, .015),
           ThighL=(.112, .949, -.011), ShinL=(.112, .511, -.011), FootL=(.112, .068, -.011))   # where the rig rests its joints, metres


def joints():
    """Each joint in the sculpt (mm), left side and middle."""
    s = Sculpt(); B.muscles(s); B.hand(s)
    J = {}
    lean = dict(Pelvis=5, Spine=-3, Chest=-14, Head=-16)       # he stands straighter than the rig's spine: part of the way each
    for n, dz in lean.items(): J[n] = np.array(RIG[n]) / K + [0, 0, dz]
    J["UpperArmL"] = np.array(B.A(12)); J["ForeArmL"] = np.array(B.A(302, 0)); J["HandL"] = np.array(B.A(562, 2))
    J["ThighL"] = np.array([108.0, .949 / K, -7]); J["ShinL"] = np.array([100.0, 505, 2]); J["FootL"] = np.array([107.0, .068 / K, -26]); J["ToeL"] = np.array([106.0, 22, 120])
    J["ClavL"] = np.array([24.0, 1470, 4]); J["Spine1"], J["Neck"] = J["Spine"], J["Head"]
    for f in range(1, 6):
        for j in (1, 2, 3, 4): J["f%d-%dL" % (f, j)] = B.JOINTS["f%d-%d" % (f, j)]
    for n in [n for n in J if n[-1] == "L"]: J[n[:-1] + "R"] = J[n] * [-1, 1, 1]
    return J


def bind(J):
    """Inverse bind matrices: sculpt mm -> each bone's own space, metres."""
    M = {}
    T = lambda v: Matrix.Translation(Vector(v))                 # noqa: E731
    for n in CORE:
        R = Matrix.Identity(4); S = Matrix.Scale(K, 4)
        end = {"UpperArm": "ForeArm", "ForeArm": "Hand", "Thigh": "Shin", "Shin": "Foot"}.get(n[:-1])
        if end:
            d = Vector(J[end + n[-1]] - J[n]); R = d.normalized().rotation_difference(Vector((0, -1, 0))).to_matrix().to_4x4()
            nxt = end + "L"
            if nxt in RIG:                                      # the rig's own bone length
                want = np.linalg.norm(np.array(RIG[nxt]) - RIG[n[:-1] + "L"]); k = want / (d.length * K)
                S = Matrix.Diagonal((K, K * k, K, 1)); print("%-9s length x %.3f" % (n, k))
        if WOMAN and n == "Head": R = Matrix.Rotation(math.radians(4.5), 4, "X")      # the captured poses carry the chin high; hers is level
        M[n] = S @ R @ T(-J[n])
    par = dict(Spine1="Spine", Neck="Head", ClavL="Chest", ClavR="Chest", HandL="ForeArmL", HandR="ForeArmR", ToeL="FootL", ToeR="FootR")
    for n in DETAIL:
        s = n[-1]
        p = par.get(n) or ("Hand" + s if n[3] == "1" else "f%s-%d%s" % (n[1], int(n[3]) - 1, s))
        o = M[p] @ Vector(J[n]).to_4d()
        M[n] = T(-o.to_3d()) @ M[p]
    return M


def weigh(V, T, J, D):
    """Smooth weights by heat spreading from the bones (Baran and Popovic, 2007; Blender's solver)."""
    o = make("skin", V * 0.01, T)
    ar = bpy.data.objects.new("rig", bpy.data.armatures.new("rig")); bpy.context.scene.collection.objects.link(ar)
    bpy.context.view_layer.objects.active = ar; bpy.ops.object.mode_set(mode="EDIT")
    segs = [("Pelvis", (0, 905, -14), (0, 1030, -14)), ("Spine", (0, 1030, -14), (0, 1120, -12)), ("Spine1", (0, 1120, -12), (0, 1270, -10)), ("Chest", (0, 1270, -10), (0, 1470, -20)),
            ("Neck", (0, 1500, -36), (0, 1590, -30)), ("Head", (0, 1610, -20), (0, 1760, 0))]
    for s, m in (("L", 1), ("R", -1)):
        X = lambda p: tuple(np.asarray(p, float) * [m, 1, 1])    # noqa: E731
        segs += [("Clav" + s, X((30, 1462, -20)), X((160, 1440, -22))), ("UpperArm" + s, X(B.A(12)), X(B.A(296))), ("ForeArm" + s, X(B.A(306)), X(B.A(548))),
                 ("Thigh" + s, X((98, 915, -4)), X((100, 512, 4))), ("Shin" + s, X((100, 498, 4)), X((107, 80, -26))), ("Foot" + s, X((107, 62, -26)), X((106, 26, 112))),
                 ("Toe" + s, X((106, 20, 124)), X((100, 13, 180)))]
        for f in range(1, 6):
            for j in (1, 2, 3): segs.append(("f%d-%d%s" % (f, j, s), X(B.JOINTS["f%d-%d" % (f, j)]), X(B.JOINTS["f%d-%d" % (f, j + 1)])))
            if f > 1: segs.append(("Hand%s.%d" % (s, f), X(np.array(B.A(566)) * 0.8 + B.JOINTS["f%d-1" % f] * 0.2), X(B.JOINTS["f%d-1" % f] * 0.94 + np.array(B.A(566)) * 0.06)))
    for n, a, b in segs:
        e = ar.data.edit_bones.new(n); e.head = Vector(a) * 0.01; e.tail = Vector(b) * 0.01
    bpy.ops.object.mode_set(mode="OBJECT"); bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True); ar.select_set(True); bpy.context.view_layer.objects.active = ar
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    W = np.zeros((len(V), len(BONES))); col = {g.index: BONES.index(g.name.split(".")[0]) for g in o.vertex_groups}
    for v in o.data.vertices:
        for g in v.groups: W[v.index, col[g.group]] += g.weight
    print("unweighted", (W.sum(1) < 1e-4).sum())
    # what the heat can't know: the skull is stiff, the jaw goes with it
    h = V - [0, EYES, 0]; b = BONES.index
    stiff = smooth(h[:, 1] + 0.42 * np.clip(-h[:, 2] - 10, 0, 80) * -1, -122, -84) * (np.abs(V[:, 0]) < 120)
    W /= np.maximum(W.sum(1, keepdims=True), 1e-9); W *= 1 - stiff[:, None]; W[:, b("Head")] += stiff
    # even the weights out along the skin, so nothing steps
    import scipy.sparse as sp
    e = np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]); A = sp.coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (len(V),) * 2).tocsr(); A = ((A + A.T) > 0).astype(float)
    L = sp.diags(1 / np.asarray(A.sum(1)).ravel()) @ A
    along = (np.abs(V[:, 0]) - B.SHOULDER[0]) * B.U[0] + (V[:, 1] - B.SHOULDER[1]) * B.U[1]
    loose = (np.where((along > 556) & (np.abs(V[:, 0]) > 300), 0.25, 1.0) * (1 - stiff))[:, None]
    for _ in range(14): W += 0.6 * loose * (L @ W - W)
    # the skin of the throat gives way to a turn of the head all the way down the neck, not in the few centimetres under the chin, where it pinched into a fold
    W /= np.maximum(W.sum(1, keepdims=True), 1e-9); down = h[:, 1] + 0.45 * np.clip(h[:, 2] - 50, 0, None); follow = smooth(down, -215, -75)
    front = smooth(h[:, 2], 4, 30) * smooth(h[:, 1], -205, -165) * (1 - smooth(down, -92, -78)) * (np.abs(h[:, 0]) < 90); was = W[:, b("Head")].copy(); now = was * (1 - front) + follow * front
    rest = np.maximum(1 - was, 1e-6); W *= np.where(front > 0, (1 - now) / rest, 1.0)[:, None]; W[:, b("Head")] = now
    lost = W.sum(1) < 1e-4
    if lost.any(): W[lost] = W[~lost][cKDTree(V[~lost]).query(V[lost])[1]]
    return W / W.sum(1, keepdims=True)


def four(W):
    i = np.argsort(-W, axis=1)[:, :4]; w = np.take_along_axis(W, i, 1); w[w < 0.004] = 0
    return i.astype(np.uint8), (w / w.sum(1, keepdims=True)).astype(np.float32)


def corners(V, N, W, T, UV):
    """Splits vertices where their texture coordinates part (seams)."""
    key = np.column_stack([T.reshape(-1), np.round(UV.reshape(-1, 2) * 65536).astype(np.int64)])
    u, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    return V[u[:, 0]], N[u[:, 0]], UV.reshape(-1, 2)[first], W[u[:, 0]], inv.reshape(-1, 3), u[:, 0]


def eyeball(side):
    """One mesh: the white, and the clear dome over the iris (the shader paints what is under it)."""
    n, m = 64, 48
    a, e = np.meshgrid(np.linspace(0, 2 * np.pi, n, endpoint=False), np.linspace(0, 1, m) ** 1.25 * np.pi * 0.62, indexing="ij")
    q = np.arange(n * m).reshape(n, m)
    f = np.stack([q, np.roll(q, -1, 0), np.roll(np.roll(q, -1, 0), -1, 1), np.roll(q, -1, 1)], -1)[:, :-1].reshape(-1, 4)
    d = np.stack([np.sin(e) * np.cos(a), np.sin(e) * np.sin(a), np.cos(e)], -1).reshape(-1, 3)
    lim = math.asin(6.2 / 12.0); r = 12.05 + 0.95 * np.clip(1 - (e.ravel() / lim) ** 2, 0, 1)
    P = d * r[:, None]; T = np.vstack([f[:, [0, 1, 2]], f[:, [0, 2, 3]]])
    if np.einsum("ij,ij->i", np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), P[T[:, 0]]).mean() < 0: T = T[:, ::-1]
    V = warp(P + EYE * [side, 1, 1], ball=True) + [0, EYES, 0]
    return V, T, d[:, :2] * [side, 1]                            # where on the eye, in eyeball radii


def neck(P):
    """A stronger neck, 106 mm to 112 mm across: skin, hair and collar all move by the same smooth field; the jaw and chin stay."""
    if WOMAN: return np.array(P, float)
    y = P[..., 1] - EYES; z = P[..., 2]; s = groom.smooth
    w = s(-y, 60, 100) * (1 - s(-y, 128, 185)) * (1 - s(z, 38, 64) * (1 - s(-y, 112, 130))) * (1 - s(np.abs(P[..., 0]), 85, 130))
    Q = np.array(P, float); Q[..., 0] = P[..., 0] * (1 + 0.06 * w); Q[..., 2] = -14 + (z + 14) * (1 + 0.03 * w)
    return Q


def shoulders(V, N, W):
    """Her shoulders fall away from the neck and the deltoid is less full. Skin and clothes move by one field, laid on her with
    the arms hanging, which is how she is seen: right with the arms out, they stood square and padded once the arms came down."""
    V, N, s = np.array(V, float), np.array(N, float), groom.smooth; side = np.where(V[:, 0] < 0, -1.0, 1.0); turn = np.radians(-38.0) * side
    w = sum(W[:, i] for i, n in enumerate(BONES) if n[:-1] in ("UpperArm", "ForeArm", "Hand") or (n[0] == "f" and n[-1] in "LR"))
    c, q = 1 - w + w * np.cos(turn), w * np.sin(turn); A = np.stack([np.stack([c, -q], -1), np.stack([q, c], -1)], -2); back = np.linalg.inv(A)      # the blend the game makes, in the plane of the arms

    def field(P):
        R = P[:, :2] - np.column_stack([side * B.SHOULDER[0], np.full(len(P), B.SHOULDER[1] + 10)])
        h = np.einsum("nij,nj->ni", A, R) - R + P[:, :2]; x, y = np.abs(h[:, 0]), h[:, 1]
        g = np.column_stack([-side * (17.0 * s(x, 135, 200) * s(y, 1270, 1400) if FACE_F else 9.0 * s(x, 135, 200) * s(y, 1290, 1420)), -17.0 * s(x, 100, 180) * s(y, 1350, 1470)]) * (y > 1200)[:, None]
        if FACE_F: g[:, 0] += side * s(x, 95, 140) * (1 - s(x, 185, 215)) * (11.0 * np.exp(-((y - 1322) / 48) ** 2) + 22.0 * np.exp(-((y - 1366) / 34) ** 2)) * (1 - w)            # her side fills the arm's hollow, where a sliver of street showed through
        return np.column_stack([np.einsum("nij,nj->ni", back, g), np.zeros(len(P))])
    M = np.stack([(field(V + e) - field(V - e)) / 2.0 for e in np.eye(3)], -1) + np.eye(3)
    n = np.einsum("nji,nj->ni", np.linalg.inv(M), N)
    return V + field(V), n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)


def toned(P, N):
    """One of the street's people wears the base's body paint in their own tone, vertex by vertex: palms and soles stay paler."""
    x, y = np.abs(P[:, 0]), P[:, 1]; along = (x - B.SHOULDER[0]) * B.U[0] + (y - B.SHOULDER[1]) * B.U[1]; back = (N * np.column_stack([np.sign(P[:, 0]), np.ones(len(P)), np.ones(len(P))])) @ B.N
    pale = np.maximum(smooth(along, 40, 90) * (x > 190) * (y < 1500) * smooth(along, 545, 580) * smooth(-back, 0.0, 0.55), smooth(-N[:, 1], 0.3, 0.8) * (y < 40))[:, None]
    g = people.tint(WHO)[None] ** (1 - 0.55 * pale); return g ** (1 / 2.2)                     # (the shader squares vertex colours with 2.2)


def matched(V, T, UV, C, own, shared, packs):
    """Where the scalp's and the body's pictures meet the face's they are brought to its colour, fading out over a few centimetres, so no edge shows. -> chart: what to multiply each vertex's colour with."""
    from PIL import Image
    read = lambda f: np.asarray(Image.open(f).convert("RGB").reduce(8), np.float32) / 255; out = {}                                     # noqa: E731
    def at(im, k, who):
        m = C == k; c = T[m].reshape(-1); q = UV[m]; q = (0.55 * q + 0.45 * q.mean(1, keepdims=True)).reshape(-1, 2); x = np.clip((q[:, 0] * im.shape[1]).astype(int), 0, im.shape[1] - 1); y = np.clip(((1 - q[:, 1]) * im.shape[0]).astype(int), 0, im.shape[0] - 1); s = np.zeros((len(V), 3)); n = np.bincount(c, minlength=len(V))
        for j in range(3): s[:, j] = np.bincount(c, im[y, x, j], len(V))
        return s[who] / np.maximum(n[who], 1)[:, None]
    face_ = np.unique(T[C == 0]); im0 = read(os.path.join(own, "face_albedo.jpg"))
    for k, f in ((1, os.path.join(packs, WHO["scalp"], "scalp_albedo.jpg") if WHO.get("scalp") else os.path.join(own, "scalp_albedo.jpg")), (2, os.path.join(shared, "body_albedo.jpg"))):
        seam = np.intersect1d(face_, np.unique(T[C == k]))
        if not len(seam): continue
        P = V[seam]; want, have = at(im0, 0, seam), at(read(f), k, seam) * (toned(P, np.tile([0, 0, 1.0], (len(P), 1))) if k > 1 else 1.0); r = np.clip(want / np.maximum(have, 0.02), 0.5, 2.0); t = cKDTree(P); d, i = t.query(P, k=min(40, len(P))); w = np.exp(-(d / 10.0) ** 2); r = (r[i] * w[..., None]).sum(1) / w.sum(1)[:, None]
        d, i = t.query(V, k=min(12, len(P))); w = 1 / (d + 3.0) ** 2; w /= w.sum(1, keepdims=True); fade = np.exp(-(d[:, :1] / (28.0 if k == 1 else 45.0)) ** 2); out[k] = 1 + ((r[i] * w[..., None]).sum(1) - 1) * fade; print("chart %d brought to the face's colour: %.2f..%.2f" % (k, r.min(), r.max()))
    return out


SEWN_ON = {"xband": 0.45, "xbalaclava": 0.45, "xcollar": 0.7, "xlapel": 1.0, "xpocketflap": 0.8, "xbreastpocket": 0.5, "xtie": 0.45, "xstormflap": 0.5, "xvest": 0.65}      # and its heaviest sewn-on pieces, cut from cloth far finer than they need


def sewn_on(name): return next((v for k, v in SEWN_ON.items() if name.split("/")[-1].startswith(k)), 1.0)


def thinner(V, N, uv, W, T, col, loose, share, cloth=False):
    """The same piece with fewer triangles, its texture layout and seams kept: many of the street's people are drawn at once,
    and past arm's length the normal map carries what goes. Edges collapse where the surface is flattest."""
    import bmesh
    if share >= 1 or len(T) < 400: return V, N, uv, W, T, col, loose
    _, i, inv = np.unique(np.round(V, 3), axis=0, return_index=True, return_inverse=True); inv = inv.reshape(-1); F = inv[T]; ok = (F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2]); T, F = T[ok], F[ok]
    me = bpy.data.meshes.new("t"); me.from_pydata(V[i].tolist(), [], F.tolist()); assert len(me.polygons) == len(F); l = me.uv_layers.new(name="uv"); l.data.foreach_set("uv", np.asarray(uv, np.float32)[T].ravel())
    o = bpy.data.objects.new("t", me); bpy.context.scene.collection.objects.link(o); m = o.modifiers.new("d", "DECIMATE"); m.ratio = share
    if cloth:                                                                                 # but not the texture's seams (a plaid would tear there), nor the edges anybody sees: neck and hems
        X = V[i]; neck_ = np.where((X[:, 1] > 1440) & (np.abs(X[:, 0]) < 135) | (X[:, 1] < X[:, 1].min() + 70) & (X[:, 1].min() > 300), 0.85, 0.0); two = np.unique(np.column_stack([inv, np.round(np.asarray(uv) * 8192)]), axis=0)[:, 0].astype(int); neck_[np.bincount(two, minlength=len(i)) > 1] = 0.98; g = o.vertex_groups.new(name="keep")
        for lv in (0.98, 0.85, 0.0): g.add(np.where(neck_ == lv)[0].tolist(), 1 - lv, "REPLACE")
        m.vertex_group = "keep"; m.vertex_group_factor = 8.0
    m.use_collapse_triangulate = True; bpy.context.view_layer.objects.active = o; bpy.ops.object.modifier_apply(modifier="d"); me = o.data
    P = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", P); P = P.reshape(-1, 3); t = np.empty(len(me.loops), np.int32); me.loops.foreach_get("vertex_index", t); t = t.reshape(-1, 3); q = np.empty(len(t) * 6, np.float32); me.uv_layers[0].data.foreach_get("uv", q); q = q.reshape(-1, 2); bpy.data.objects.remove(o)
    u, first, back = np.unique(np.column_stack([t.reshape(-1), np.round(q * 16384).astype(np.int64)]), axis=0, return_index=True, return_inverse=True); at = u[:, 0]; P = P[at].astype(float); q = q[first]; t = back.reshape(-1, 3)
    fn = np.cross(P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]); vn = np.zeros_like(P); [np.add.at(vn, t[:, k], fn) for k in range(3)]; vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-9)
    d, j = cKDTree(np.column_stack([V, 6 * N])).query(np.column_stack([P, 6 * vn]), k=3); w = 1 / (d + 0.05); w /= w.sum(1, keepdims=True); mean = lambda A: (np.asarray(A, float)[j] * w[..., None]).sum(1)        # (facing counts too: cloth has an inner side)             # noqa: E731
    n = mean(N)
    if cloth: d2, j2 = cKDTree(np.column_stack([V, 9 * N])).query(np.column_stack([P, 9 * vn]), k=28); n = (N[j2] / (d2 + 5.0)[..., None]).sum(1)      # the broad folds only: the fine ones are in the normal map, and twice over they glitter
    return P, n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9), q, mean(W), t, mean(np.broadcast_to(np.asarray(col, float), (len(V), 3))), mean(np.broadcast_to(np.asarray(loose, float), len(V))[:, None])[:, 0]


SHOES = ("canvas", "runner", "derby", "loafer", "chelsea", "work")      # footwear.py; one set of pictures for men and women
GARMENTS = ("uniform", "dress", "uniform_s", "jacket", "turnout", "blazer", "bunker", "hoodie", "shirt", "flannel", "plaidb", "plaidg", "polo", "crew", "sweater", "blouse", "cardigan", "coat")
THIN = {"skin:scalp": 0.55, "skin:body": 0.35, "skin:limbs": 0.40, "skin:hands": 0.55, "mouth": 0.5, "laces": 0.25, "shoes": 0.33, "jeans": 0.36, "collar": 1.0, "hood": 0.6, "string": 1.0, "button": 1.0, "uniform": 1.0, "dress": 1.0, "jacket": 1.0, "blazer": 0.62, "turnout": 0.9}      # what each of a street person's pieces keeps


def covered(P, V, F, margin=48):
    """Which points lie under the cloth V, F, further than margin from any of its edges."""
    e = np.sort(np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]), 1); u, n = np.unique(e, axis=0, return_counts=True); rim = np.unique(u[n == 1]); d, i = cKDTree(V).query(P); N = normals(V, F)
    return (d < 60) & (((V[i] - P) * N[i]).sum(1) > -9) & (cKDTree(V[rim]).query(P)[0] > margin + d)


def hung(J, top=330.0, hem=46.0):
    """Trouser legs pressed and hung straight again from mid shin: the flat pattern (its uv) says how far down the leg and how far round each point belongs."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    V, uv, T = np.array(J["v"], float), np.asarray(J["uv"], float), J["t"]; tone = np.asarray(J["col"], float).mean(1); lining = tone < tone.max() * 0.95; e = np.vstack([T[:, :2], T[:, 1:]]); k, lab = connected_components(coo_matrix((np.ones(len(e)), e.T), (len(V),) * 2), False); out = V.copy()
    for g in range(k):
        q = np.nonzero(lab == g)[0]; P = V[q]; mid = (P[:, 1] > 260) & (P[:, 1] < 600)
        if mid.sum() < 50: continue
        M = np.column_stack([uv[q], np.ones(len(q))]); c = np.linalg.lstsq(M[mid], P[mid, 1], rcond=None)[0]; h = M @ c; across = np.array([c[1], -c[0]]) / np.hypot(*c[:2]); u = uv[q] @ across; low = h < 420; bins = np.arange(-30, 430, 12.0); b = np.clip(np.digitize(h, bins), 1, len(bins) - 1)
        ends = np.array([(u[b == n].min(), u[b == n].max()) if (b == n).sum() > 6 else (np.nan, np.nan) for n in range(1, len(bins))]); m = (bins[1:] + bins[:-1]) / 2; ok = np.isfinite(ends[:, 0]); lo, hi = (np.polyval(np.polyfit(m[ok], ends[ok, n], 2), h) for n in (0, 1)); t = np.clip((u - lo) / (hi - lo), 0, 1)
        ring = (h > top - 30) & (h < top + 30); o = np.argsort(t[ring]); a, B = t[ring][o], P[ring][o][:, [0, 2]]; C = np.column_stack([np.ones_like(a)] + [a ** n for n in range(1, 6)]); f = np.linalg.lstsq(C, B, rcond=None)[0]; to = np.column_stack([np.ones_like(t)] + [t ** n for n in range(1, 6)]) @ f
        s_ = np.sign(P[:, 0].mean()); mine = np.nonzero((V[:, 0] * s_ > 0) & (np.abs(V[:, 1] - top) < 30))[0]; cen = (V[mine][:, [0, 2]].min(0) + V[mine][:, [0, 2]].max(0)) / 2; d = to - cen; front = np.maximum(d[:, 1] / np.maximum(np.hypot(*d.T), 1e-6), 0) ** 2
        n_ = np.minimum((t * 24).astype(int), 23); edge = np.array([h[low & (n_ == v)].min() if (low & (n_ == v)).any() else np.nan for v in range(24)]); z = (np.arange(24) + 0.5) / 24; ok = np.isfinite(edge); least = np.interp(t, z[ok], edge[ok])      # wherever the hem was cut, it ends level
        down = np.clip((top - h) / (top - least), 0, 1); y = top - down * (top - hem - 24 * front); fold = 2.6 * np.sin((y - 60) / 17 + 1.3 * d[:, 0] / 40) * np.exp(-((y - 125) / 38) ** 2) * (0.35 + front)
        at = cen + d * (1 + 0.05 * down + (fold - 2.4 * lining[q]) / np.maximum(np.hypot(*d.T), 1))[:, None]; w = (1 - smooth(h, top - 40, top + 40))[:, None] * low[:, None]; out[q] = P * (1 - w) + np.column_stack([at[:, 0], y, at[:, 1]]) * w
    for side in (~lining, lining):                                                               # the panels meet again at their seams, and the cloth beside a seam follows it
        q = np.nonzero(side & (V[:, 1] < top + 60))[0]; d, i = cKDTree(V[q]).query(V[q], k=4); pair = (d < 0.6) & (lab[q][i] != lab[q][:, None]); m = pair.any(1); a = q[m]
        if not len(a): print("no seam found in the trouser legs"); continue
        w = pair[m] / pair[m].sum(1, keepdims=True); to = 0.5 * out[a] + 0.5 * (out[q[i[m]]] * w[..., None]).sum(1); step = to - out[a]
        for g in np.unique(lab[q]):
            mine, rim = q[lab[q] == g], lab[a] == g
            if not rim.any(): continue
            d, i = cKDTree(out[a[rim]]).query(out[mine], k=min(6, rim.sum())); w = np.exp(-(d / 6.0) ** 2) + 1e-12; w /= w.sum(1, keepdims=True); out[mine] += (step[rim][i] * w[..., None]).sum(1) * (1 - smooth(d[:, 0], 0, 30))[:, None]
        out[a] = to
    return out


def over_hips(parts, vs):
    """An open jacket lies over what hangs on the belt: pushed out round the holster and the belt, and let down again over a few centimetres."""
    from scipy.ndimage import gaussian_filter, map_coordinates, maximum_filter
    names = [p[0] for p in parts]; pol = lambda P: (np.arctan2(P[:, 0], P[:, 2] + 8), P[:, 1], np.hypot(P[:, 0], P[:, 2] + 8))       # noqa: E731
    on = np.vstack([v["p"] for n, v in zip(names, vs) if "/xholster" in n or "/xbelt" in n or "/xbadge" in n]).astype(float); a, y, r = pol(on); y0 = y.min() - 120; A, Y = 240, int((y.max() + 220 - y0) / 5) + 1
    high = np.zeros((A, Y)); np.maximum.at(high, (((a + np.pi) / (2 * np.pi) * A).astype(int) % A, ((y - y0) / 5).astype(int)), r); high = maximum_filter(high, (7, 7), mode=("wrap", "nearest")); main = next(v for n, v in zip(names, vs) if n.endswith("/blazer.blazer")); P = main["p"].astype(float); a, y, r = pol(P)
    cell = lambda a, y: (((a + np.pi) / (2 * np.pi) * A).astype(int) % A, np.clip(((y - y0) / 5).astype(int), 0, Y - 1)); i, j = cell(a, y); inside = (y > y0) & (y < y0 + 5 * Y) & (np.abs(P[:, 0]) < 300); low = np.full((A, Y), 1e9); np.minimum.at(low, (i[inside], j[inside]), r[inside]); up = np.where((low < 1e8) & (high > 0), np.maximum(high + 7.0 - low, 0), 0)
    up = maximum_filter(up, (15, 29) if WOMAN else (11, 13), mode=("wrap", "nearest")); up = gaussian_filter(up, (6.0, 9.0) if WOMAN else (4.0, 6.0), mode=("wrap", "nearest")); print("jacket let out over the belt: %.0f mm at most" % up.max())
    for n, v in zip(names, vs):
        if n.startswith("cloth:blazer/") or "/xbutton" in n:
            P = v["p"].astype(float); a, y, r = pol(P); k = map_coordinates(np.vstack([up[-1:], up, up[:1]]), [(a + np.pi) / (2 * np.pi) * A + 0.5, np.clip((y - y0) / 5 - 0.5, 0, Y - 1)], order=1, mode="nearest") * ((y > y0) & (y < y0 + 5 * Y) & (np.abs(P[:, 0]) < 300)); q = P[:, [0, 2]] + [0, 8]; P[:, [0, 2]] += q / np.maximum(r, 1e-6)[:, None] * k[:, None]; v["p"] = P


def eased(V, T, turns=14):
    """Where the drape folded over on itself tighter than cloth can, the crease let out: points whose triangles disagree about which way is out go halfway to their neighbours."""
    from scipy.sparse import coo_matrix, diags
    _, i, inv = np.unique(np.round(V, 3), axis=0, return_index=True, return_inverse=True); inv = inv.reshape(-1); P = V[i].astype(float); F = inv[T]; F = F[(F[:, 0] != F[:, 1]) & (F[:, 1] != F[:, 2]) & (F[:, 0] != F[:, 2])]
    e = np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]); e = np.vstack([e, e[:, ::-1]]); A = coo_matrix((np.ones(len(e)), e.T), (len(P), len(P))).tocsr(); A.data[:] = 1; A = diags(1 / np.maximum(np.asarray(A.sum(1)).ravel(), 1)) @ A
    at = np.r_[F[:, 0], F[:, 1], F[:, 2]]
    for _ in range(turns):
        fn = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]); fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-9); vn = np.zeros_like(P); np.add.at(vn, at, np.tile(fn, (3, 1)))
        flat = np.linalg.norm(vn, axis=1) / np.maximum(np.bincount(at, minlength=len(P)), 1); bad = np.clip((0.93 - flat) / 0.12, 0, 1)[:, None]; bad = np.maximum(bad, 0.7 * (A @ bad)); P += 0.5 * bad * (A @ P - P)
    # then the last small ripples pressed out, edges left alone, without shrinking (Taubin): thinned, each would become a flat facet that shadows itself
    es = np.sort(np.vstack([F[:, [0, 1]], F[:, [1, 2]], F[:, [2, 0]]]), 1); u, n = np.unique(es, axis=0, return_counts=True); free = np.ones(len(P)); free[np.unique(u[n == 1])] = 0
    for _ in range(12):
        for k in (0.55, -0.57): P += k * free[:, None] * (A @ P - P)
    return P[inv]


SHARED = "kit-women" if WOMAN else "kit-men"                         # one set of body and cloth textures for everybody of the same base


def dressed(cl, V, T, folder):
    """The outfit one of the street's people wears: trousers and trainers from the base's own wardrobe, the rest from kit.py, each piece dyed."""
    wear = WHO["wear"]; calm = lambda c: (np.mean(c) + 0.78 * (np.array(c) - np.mean(c))) * 0.70; dye = lambda c, pale: (calm(c) / pale) ** (1 / 2.2); out = dict(names=[], textures=[]); c = V[T].mean(1)             # noqa: E731
    hid = cl["hidden"] & (c[:, 1] < 960) & (np.abs(c[:, 0]) < 260); legs, tone = wear["legs"]; J = dict(cl["jeans"].item()); up = np.zeros(len(J["v"]), bool)
    if legs in ("skirt", "shorts"):                                                             # bare below the hem, down to the shoes
        k = np.load(os.path.join(folder, legs + ".npz"), allow_pickle=True); J = dict(k[legs].item())
        J["loose"] = np.asarray(J["loose"]) * 0.0; up = np.zeros(len(J["v"]), bool); hid = (hid & (c[:, 1] < 92)) | k["hidden_v"][T].all(1)
    if legs == "bunker": k = np.load(os.path.join(folder, legs + ".npz"), allow_pickle=True); J = dict(k[legs].item()); J["loose"] = np.asarray(J["loose"]) * 0.0; up = np.zeros(len(J["v"]), bool); hid |= k["hidden_v"][T].all(1)
    over = [np.load(os.path.join(folder, g + ".npz"), allow_pickle=True) for g, _ in wear["top"] if g in ("cardigan", "blazer")]; over = (over[0]["shell_v"], over[0]["shell_f"]) if over else None
    if over is not None: J["t"] = J["t"][~covered(J["v"], *over)[J["t"]].all(1)]
    for g, col in wear["top"]:
        g, short = (g[:-2], True) if g[-2:] == "_s" else (g, False)
        k = np.load(os.path.join(folder, ("shirt" if g in ("flannel", "plaidb", "plaidg") else g) + ".npz"), allow_pickle=True); hid |= k["hidden_v"][T].all(1); y = k["shell_v"][:, 1]; up |= (J["v"][:, 1] > np.percentile(y[y < y.min() + 60], 5) + (80 if g == "coat" else 58)) & (g not in ("cardigan", "blazer"))
        if g == "coat": hid |= (c[:, 1] > 110) & (c[:, 1] < 1080) & (np.abs(c[:, 0]) < 240)          # nobody sees skin between a long coat and trousers
        if g == "coat":                                                                          # what is left of the trousers under a long coat moves as the coat does there, so a knee coming forward can't pass through it
            low = np.percentile(y[y < y.min() + 60], 5); d, i = cKDTree(k["shell_v"]).query(J["v"], k=6); w = 1 / (d + 8.0); w /= w.sum(1, keepdims=True); t = np.clip((J["v"][:, 1] - low + 75) / 90, 0, 1); t = (t * t * (3 - 2 * t))[:, None]; J["w"] = J["w"] * (1 - t) + (k["shell_w"][i] * w[..., None]).sum(1) * t; leg = np.abs(J["v"][:, 1] - low) < 40; up |= (J["v"][:, 1] > low + 12) & (np.abs(J["v"][:, 0]) < 66) & (J["v"][:, 2] < np.median(J["v"][leg, 2]))      # the back of the inner thighs stops at the hem: the legs cross there and it came out through the front; the front stays, so there is no gap to see through
        if legs in ("skirt", "shorts") and g not in ("coat", "cardigan"):                         # and under the hem of a top they are held a few millimetres inside it
            sv = k["shell_v"]; sn = normals(sv, k["shell_f"]); d, i = cKDTree(sv).query(J["v"]); low = np.percentile(y[y < y.min() + 60], 5); s_ = ((sv[i] - J["v"]) * sn[i]).sum(1); t = np.clip((J["v"][:, 1] - low + 12) / 14, 0, 1); J["v"] = J["v"] - sn[i] * (np.clip(7 - s_, 0, 16) * t * (d < 30))[:, None]
            d, i = cKDTree(sv).query(J["v"], k=6); w = 1 / (d + 8.0); w /= w.sum(1, keepdims=True); t = smooth(J["v"][:, 1], low - 45, low + 5)[:, None]; J["w"] = J["w"] * (1 - t) + (k["shell_w"][i] * w[..., None]).sum(1) * t      # and move with it
        for n in k["names"]:
            q = dict(k[str(n)].item()); q["layer"] = g if q["layer"] else ""
            if n[:6] == "button": q["col"] = q["col"] * np.array((0.05, 0.04, 0.035) if g == "coat" else wear.get("buttons", (0.80, 0.78, 0.74)))
            elif n[:6] == "string": q["col"] = q["col"] * dye(wear.get("strings", (0.55, 0.54, 0.51)), 1.0)
            elif g not in ("flannel", "plaidb", "plaidg"): q["col"] = q["col"] * dye(col, 0.56)
            v0 = q["v"]; q["v"] = eased(q["v"], q["t"]) if q["layer"] and g != "blazer" and not (str(n) == "collar" and g in ("jacket", "turnout")) else q["v"]      # easing would draw a standing collar up off its seam
            if str(n) == g and g in ("jacket", "turnout"): near = (smooth(v0[:, 1], 1465, 1490) * (1 - smooth(np.abs(v0[:, 0]), 95, 135)))[:, None]; q["v"] = q["v"] * (1 - near) + v0 * near      # the neck edge stays where its collar was sewn on
            q["loose"] = np.asarray(q["loose"]) * 0.0      # close-fitting: the hem goes with the hips
            if g in ("crew", "dress") and str(n) != "collar" and over is not None: q["t"] = q["t"][~covered(q["v"], *over, 48 if g == "crew" else 95)[q["t"]].all(1)]          # under a cardigan only what shows is kept, so nothing can come through it
            if g == "dress" and str(n) == g: mid_ = 1030 if WOMAN else 986; P_ = np.array(q["v"], float); k_ = (1 - smooth(P_[:, 1], mid_ + 14, mid_ + 46)) * (np.abs(P_[:, 0]) < 240); P_[:, [0, 2]] -= (P_[:, [0, 2]] + [0, 8]) * (0.045 * k_)[:, None]; q["v"] = P_; q["t"] = q["t"][P_[q["t"]][..., 1].max(1) > mid_]
            if short and str(n) == g: import gear; q = gear.shortened(q, k)
            out[g + "." + str(n)] = q; out["names"].append(g + "." + str(n))
        if g in ("uniform", "dress", "jacket", "turnout"):                                       # closed to the neck: no skin is left under it that a bent arm could push through
            import gear; hid |= (c[:, 1] > 150) & (c[:, 1] < (1420 if g in ("jacket", "turnout") else 1370)) & (np.abs(c[:, 0]) < 205); hid |= (np.abs(c[:, 0]) >= 175) & (gear.arm(c)[0] > 20) & (gear.arm(c)[0] < 478)
        if short: hid &= ~gear.bare_arm(c)
        out["textures"].append(g)
    J["t"] = J["t"][~up[J["t"]].any(1)]; J["layer"] = legs; J["col"] = J["col"] * dye(tone, 0.56 if legs != "jeans" else 1.0) * ([9, 0, 0] if os.environ.get("REDTEST") else 1); out["jeans"] = J
    kind, tint = wear.get("shoes", ("trainers", (1, 1, 1))); black = kind == "duty"; kind = "work" if black else kind; bare = legs in ("skirt", "shorts"); boot = kind in SHOES[4:]
    if boot and bare: hid |= (c[:, 1] < 132) & (np.abs(c[:, 0]) < 200)
    if kind == "loafer" and bare: hid &= ~((c[:, 1] > 78) & (c[:, 1] < 92) & (np.abs(c[:, 0]) < 200))      # cut lower than the others
    feet = cl if kind == "trainers" else np.load(os.path.join(folder, kind + ".npz"), allow_pickle=True); out["names"].append("jeans")
    if black or kind in ("derby", "loafer") and "gear" in wear:                                 # the trouser legs hang clear of the boots
        S = [feet[p].item() for p in ("shoes.L", "laces.L", "shoes.R", "laces.R") if p + ".npy" in feet.files or p in feet.files]; sv = np.vstack([q["v"] for q in S]).astype(float); sn = np.vstack([q["n"] for q in S]).astype(float); V0 = np.asarray(J["v"], float); V_ = hung(J); low = V_[:, 1] < 230; move = np.zeros((low.sum(), 3)); at = V_[low]; tr = cKDTree(sv)
        for _ in range(6):
            P = at + move; d, i = tr.query(P, k=8); flat = np.column_stack([P[:, 0] - np.sign(P[:, 0]) * 105, 0 * P[:, 0], P[:, 2] + 30]); flat /= np.maximum(np.linalg.norm(flat, axis=1, keepdims=True), 1e-6); need = (((sv[i] - P[:, None]) * flat[:, None]).sum(-1) + 4.0).max(1); move = move + flat * (np.clip(need, 0, 12) * (d[:, 0] < 26))[:, None]
            d, i = cKDTree(at).query(at, k=24); w = np.exp(-(d / 9.0) ** 2); move = 0.25 * move + 0.75 * (move[i] * w[..., None]).sum(1) / w.sum(1)[:, None]
        V_[low] = at + move; J["v"] = V_; _, one, inv = np.unique(np.round(V0, 2), axis=0, return_index=True, return_inverse=True); inv = inv.reshape(-1); F_ = inv[J["t"]]; n_ = normals(V_[one], F_)[inv]; t_ = (1 - smooth(V_[:, 1], 360, 420))[:, None]; J["n"] = J["n"] * (1 - t_) + n_ * t_
        J["w"] = np.array(J["w"], float)
        for s in "LR":                                                                           # the hem hangs from the leg: a pointed foot hardly takes it along
            for f_ in ("Foot" + s, "Toe" + s): m = 0.75 * J["w"][:, BONES.index(f_)]; J["w"][:, BONES.index(f_)] -= m; J["w"][:, BONES.index("Shin" + s)] += m
    if "gear" in wear and not bare: hid |= (c[:, 1] < 190) & (np.abs(c[:, 0]) < 205)                # no bare foot inside a boot
    for part in ("shoes.L", "laces.L", "shoes.R", "laces.R"):
        if part not in (k.split(".npy")[0] for k in feet.files): continue
        q = dict(feet[part].item()); q["col"] = q["col"] * (0.2 if black and part[0] == "l" else 1.0); out["names"].append(part); out[part] = q
        if part[0] == "l" and "gear" in wear and not bare: q["t"] = q["t"][(q["v"][q["t"]][..., 1] < 84).all(1)]
        if black and part[0] == "l": q["t"] = q["t"][~covered(q["v"], J["v"], J["t"], 14)[q["t"]].any(1) | (q["v"][q["t"]][..., 1] < 70).any(1)]      # no lace comes through a trouser leg
        if part[:5] == "shoes" and kind == "trainers": q["col"] = q["col"] * dye(tint, 1.0)
        elif part[:5] == "shoes":                                                               # one of footwear.py's: only its upper is dyed, and trousers cover a boot's shaft
            q["layer"] = kind; d = np.maximum(q["dyed"][:, None], 0.9 * black); q["col"] = q["col"] * (1 - d) + dye(tint, 0.56) * d
            if boot and not bare: q["t"] = q["t"][(q["v"][q["t"]][..., 1] < (190 if "gear" in wear else 103)).all(1)]
        if "gear" in wear and not bare:                                                         # what the trouser leg hides is whole, a little slimmer, so a turned foot shows boot and not a hole
            v = np.array(q["v"], float); d = v[:, [0, 2]] - [np.sign(v[:, 0].mean()) * 105, -25]; l = np.hypot(*d.T); v[:, [0, 2]] -= d / np.maximum(l, 1e-6)[:, None] * (np.minimum(7.0, 0.2 * l) * smooth(v[:, 1], 88, 125))[:, None]; q["v"] = v
    out["textures"] += [legs, "shoes" if kind == "trainers" else kind]; out["hidden"] = hid
    return {k: (type("part", (), dict(item=lambda self, v=v: v))() if isinstance(v, dict) else v) for k, v in out.items()}


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    G = np.load(a[2]); V, T, UV, C = G["v"], G["t"], G["uv"], G["chart"]; H = np.load(a[0]); D = np.load(a[1])
    J = joints(); J = {n: SHAPE.move(q[None])[0] for n, q in J.items()} if SHAPE else J; M = bind(J); N = normals(V, T); wfile = a[2].replace(".npz", "-weights.npy")
    if WHO: W = np.load(wfile).astype(float)                                                                    # the base sculpt's, vertex for vertex (derive.py)
    else: W = weigh(V, T, J, D); np.save(wfile, W.astype(np.float32))
    if WOMAN: own = sewn(V, N, (H["head_v"], H["head_f"]), (D["body_v"], D["body_f"]), EYES, EYES - 149); np.save(a[2].replace(".npz", "-normals.npy"), own.astype(np.float32))      # her collar is laid on these
    if os.environ.get("WEIGHTS_ONLY"): return
    V = neck(V); N = own if WOMAN else normals(V, T)
    parts, vs, ts, worn_now = [], [], [], []; nv = 0
    if WHO:
        h = WHO["hair"]["colour"]; b = {**WHO["hair"], **WHO.get("beard", {})}["colour"]; bw = np.array(h) * (0.55 if sum(h) < 0.15 else 0.95 if sum(h) < 0.4 else 0.45) + [0.006, 0.004, 0.003]
        WHO_HAIR = (("scalp", h, 0.16), ("brow", tuple(bw), 0.15), ("lash", (0.012, 0.009, 0.008) if sum(h) < 0.35 else (0.05, 0.03, 0.022), 0.05)) + (() if WOMAN or WHO.get("beard", {}).get("kind") == "none" else (("stubble", b, 0.2),))
    head = np.zeros(len(BONES)); head[BONES.index("Head")] = 1

    def add(name, V, N, uv, W, T, col=(1, 1, 1), loose=0.0):
        nonlocal nv
        if WHO:
            key = name.split("/")[-1].split(".")[1 if "." in name and name.split("/")[-1].split(".")[0] in GARMENTS else 0] if "/" in name else name
            was = (np.asarray(uv), np.asarray(col)) if key == "shoes" else None
            V, N, uv, W, T, col, loose = (V, N, uv, W, T, np.broadcast_to(np.asarray(col, float), (len(V), 3)), loose) if "/x" in name and sewn_on(name) >= 1 else thinner(V, N, uv, W, T, np.broadcast_to(np.asarray(col, float), (len(V), 3)).copy(), loose, sewn_on(name) if "/x" in name else 0.80 if name[:11] == "cloth:skirt" else THIN.get(key.rstrip("0123456789LR") if key[:6] in ("button", "string") else key, 0.70 if "/" in name else 1), name[:6] == "cloth:")
            if was is not None and was[1].ndim > 1: col = was[1][cKDTree(was[0]).query(uv)[1]]      # by its place in the texture: upper and sole meet in space but not there, and their colours must not mix
            if name[:6] in ("cloth:", "plain/"): worn_now.append((name, V, N, np.asarray(uv), W, T, col))
        bi, bw = four(W); n = len(V)
        if FACE_E: V, N = shoulders(V, N, W)
        if SHAPE: V, N = SHAPE.carry(V, N, name[:11] == "cloth:skirt" or name[:10] == "cloth:coat")
        if WHO and (name[:11] == "cloth:skirt" or name.split(".")[-1] == "coat" and name[:10] == "cloth:coat"):        # its inside, seen when it swings: the same cloth turned round, a little way in and in its own shade
            low = V[:, 1] < 900; t2 = T[low[T].all(1)]; T = np.vstack([T, t2[:, ::-1] + n]); col = np.vstack([col, np.asarray(col) * 0.72]); V, N = np.vstack([V, V - N * 2.6]), np.vstack([N, -N]); uv, loose, bi, bw = np.vstack([uv, uv]), np.tile(np.broadcast_to(loose, n), 2), np.vstack([bi, bi]), np.vstack([bw, bw]); n *= 2
        rec = np.zeros(n, np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("c", "<f4", 3), ("loose", "<f4"), ("b", "u1", 4), ("w", "<f4", 4)]))
        rec["p"], rec["n"], rec["uv"], rec["c"], rec["loose"], rec["b"], rec["w"] = V, N, uv, col, loose, bi, bw
        parts.append((name, nv, n, sum(len(t) for t in ts), len(T))); vs.append(rec); ts.append((T + nv).astype("<u4")); nv += n
        print("%-14s %6d vertices %6d triangles" % (name, n, len(T)))
    cl = np.load(a[5], allow_pickle=True) if len(a) > 5 else None
    if WHO and "wear" in WHO: cl = dressed(cl, V, T, os.path.join(os.path.dirname(a[5]), SHARED))
    keep = np.ones(len(T), bool) if cl is None else ~cl["hidden"]
    duties = (WHO or {}).get("extras", {}).get("gear")
    if duties: import gear; keep &= ~gear.covers(duties, V, T, C)
    even = matched(V, T, UV, C, a[3], os.path.join(os.path.dirname(os.path.normpath(a[4])), SHARED), os.path.dirname(os.path.normpath(a[4]))) if duties else {}
    for k, nm in enumerate(["face", "scalp", "body", "limbs", "hands"]):
        m = (C == k) & keep
        if not m.any(): continue
        v, n, uv, w, t, src = corners(V, N, W, T[m], UV[m]); add("skin:" + nm, v, n, uv * [1, -1] + [0, 1], w, t, (toned(v, n) if k > 1 else 1.0) * even[k][src] if k in even else toned(v, n) if WHO and k > 1 else tuple((people.tint(WHO) / people.tint(people.PEOPLE[WHO["scalp"]])) ** (1 / 2.2)) if WHO and k == 1 and WHO.get("scalp") else (1, 1, 1))
    for s in (1, -1):
        v, t, spot = eyeball(s); add("eye", v, normals(v, t), spot, np.tile(head, (len(v), 1)), t, (0.30, 0.27, 0.13) if WOMAN else (0.33, 0.20, 0.11))
    tv, tn, tt, tc, tj = face.teeth(); deep = np.clip((tv[:, 2] - 56) / 36, 0, 1); shade = (0.08 + 0.62 * deep * deep * (3 - 2 * deep)) * np.where(tc[:, 1] < 0.6 * tc[:, 0], 0.6 if WOMAN else 0.4, 1.0) + (0.10 if WOMAN else 0)      # how much of the street reaches in: the shader knows it by u = -9
    add("mouth", warp(tv) + [0, EYES, 0], tn, np.column_stack([np.full(len(tv), -9.0), shade]), np.tile(head, (len(tv), 1)), tt, tc)
    if cl is not None:
        for g in cl["names"]:
            c = cl[g].item(); add(("cloth:" + str(c["layer"]) if c["layer"] not in ("", "metal") else "metal" if c["layer"] else "plain") + "/" + str(g), neck(c["v"].astype(float)), c["n"], c["uv"] * [1, -1] + [0, 1], c["w"], c["t"], c["col"], c["loose"])
    press = None
    if WHO and WHO.get("extras"):                                                              # hat, glasses, bag: extras.py makes them on this person
        import extras
        st, ln = WHO["hair"]["style"], WHO["hair"].get("length", 0); room = dict(crop=min(1.5 + 0.12 * ln, 3), coils=min(1.5 + 0.35 * ln, 6), sweep=4, long=4, locs=7, curls=8).get(st, 3.5)
        got, press = extras.dressed_up(WHO["extras"], V, [(neck(cl[g].item()["v"].astype(float)), cl[g].item()["t"], cl[g].item()["w"]) for g in cl["names"] if str(g)[:5] not in ("shoes", "laces")], room, BONES); dye = lambda c: np.asarray(c, float) ** (1 / 2.2)      # noqa: E731
        for n_, mat, v, n, uv, w, t, col in got: add("lens/x" + n_[4:] if n_[:4] == "LENS" else "cloth:x%s/x%s" % (mat, n_), v, n, uv, w, t, dye(col))
    if duties:                                                                                 # belt, badge, patches, vest, helmet: gear.py lays them on what was just put on
        on = gear.Kit(WHO["extras"]["who"], duties, worn_now, (V, N, W, T, C), BONES, os.path.join(os.path.dirname(a[5]), SHARED)); press = on.fit() or press
        for n_, v, n, uv, w, t, col in on.out: add(n_, v, n, uv, w, t, col)
    # ---- hair: every strand rides on the skin under its root
    hairs, _g = groom.grow(H["rest"], H["head_v"], H["head_f"]); sets = []
    tree = cKDTree(V); rng = np.random.default_rng(4)
    for nm, tone, vary in WHO_HAIR if WHO else (("scalp", (0.122, 0.086, 0.064), 0.16), ("brow", (0.130, 0.091, 0.068), 0.15), ("lash", (0.007, 0.006, 0.006) if FACE_E else (0.030, 0.024, 0.022), 0.05)) if WOMAN else (("scalp", (0.095, 0.064, 0.046), 0.22), ("brow", (0.050, 0.033, 0.024), 0.15), ("lash", (0.030, 0.024, 0.022), 0.05), ("stubble", (0.120, 0.082, 0.062), 0.3)):
        P, rad = hairs[nm]; P = P + [0, EYES, 0]; k = len(P)
        shade = np.array(tone) * (1 + vary * rng.normal(size=(k, 1)).clip(-2, 2)) * (1 + 0.05 * rng.normal(size=(k, 3))) * (groom.scalp_hair.tone if nm == "scalp" else 1)
        if WHO: q = dict(scalp=WHO["hair"], brow=dict(WHO["hair"], grey=max(0.0, WHO["hair"]["grey"] - 0.35))).get(nm, dict(grey=0) if nm == "lash" else {**WHO["hair"], **WHO.get("beard", {})}); shade = styles.colours(rng, k, tone, q["grey"], vary) * (groom.scalp_hair.tone if nm == "scalp" else 1)
        short = WHO and (nm != "scalp" or WHO["hair"]["style"] in ("coils", "crop")); most = dict(scalp=26000 if short or WHO["hair"]["style"] in ("bun", "pony") else 16000, stubble=24000, brow=1800).get(nm, k) if WHO else k
        if k > most:                                                                          # enough of them for someone met on the street, each a little wider, so the head stays as full
            i = np.sort(rng.choice(k, most, replace=False)); P, shade, rad = P[i], shade[i], rad * (k / most) ** 0.5; at = np.linspace(0, P.shape[1] - 1, min(P.shape[1], 24 if WHO["hair"]["style"] == "curls" and nm == "scalp" else 12 if WHO["hair"]["style"] in ("locs", "pony", "bun", "sweep", "coils", "long") and nm == "scalp" else 6)); j = np.minimum(at.astype(int), P.shape[1] - 2); P = P[:, j] * (1 - (at - j))[None, :, None] + P[:, j + 1] * (at - j)[None, :, None]; k = most
        if nm == "lash": rad = 0.052                                                          # as clear from a step away as Teo's
        elif short: rad = min(rad, 0.0379)                                                      # any wider and the shader lights them as long hair, each with its own glint
        P = neck(P)
        if press and nm == "scalp": P, seen = press(P); P, shade = P[seen], np.broadcast_to(shade, (k, 3))[seen]; k = len(P)
        bi, bw = four(W[tree.query(P[:, 0])[1]]); P = SHAPE.move(P) if SHAPE else P
        sets.append((nm, P, shade.clip(0.004 if FACE_E else 0.01, 1), bi, bw, rad)); print("%-8s %6d hairs, %d points each" % (nm, k, P.shape[1]))
    if duties and duties[:9] == "detective": over_hips(parts, vs)
    os.makedirs(a[4], exist_ok=True); vs = np.concatenate(vs); ts = np.concatenate(ts)
    with open(os.path.join(a[4], PACK + ".body"), "wb") as f:
        f.write(b"RLB2" + struct.pack("<5I", len(BONES), len(vs), len(ts), len(parts), len(sets)))
        for n in BONES: f.write(np.array(M[n], "<f4")[:3].tobytes())
        for n, v0, nn, t0, nt in parts: f.write(n.encode().ljust(32, b"\0") + struct.pack("<4I", v0, nn, t0, nt))
        f.write(vs.tobytes()); f.write(ts.tobytes())
        for nm, P, shade, bi, bw, rad in sets:
            lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
            f.write(nm.encode().ljust(32, b"\0") + struct.pack("<2If", len(P), P.shape[1], rad) + np.array([lo, hi], "<f4").tobytes())
            f.write(np.round((P - lo) / (hi - lo) * 65535).astype("<u2").tobytes()); f.write((shade * 255).astype(np.uint8).tobytes()); f.write(bi.tobytes()); f.write(bw.astype("<f4").tobytes())
        # ---- expressions: how far each unit moves each vertex and each hair point it moves at all
        near = cKDTree(H["head_v"]); loose = H["rest"] - H["head_v"]; flat = lambda P: P + loose[near.query(P)[1]]               # noqa: E731
        spots = [(n, v0, vs["p"][v0:v0 + nn].astype(float) - [0, EYES, 0]) for n, v0, nn, _, _ in parts if n in ("skin:face", "skin:scalp", "skin:body", "mouth")]
        spots = [(n, v0, P if n != "mouth" else tv, (P[:, 1] > -190) & (np.abs(P[:, 0]) < 110)) for n, v0, P in spots]; spots = [(n, v0, P if n == "mouth" else flat(P), k) for n, v0, P, k in spots]
        if WHO:                                                                               # their head was resized and their teeth thinned since: find where each point was on the base's own face, to a hundredth of a millimetre
            def bare(Q, k):
                Q = Q[k]; P = Q.copy()
                for _ in range(12): P -= 0.8 * (SHAPE.move(neck(warp(P) + [0, EYES, 0])) - [0, EYES, 0] - Q)
                return P
            spots = []
            for n, v0, nn, _, _ in parts:
                if n in ("skin:face", "skin:scalp", "skin:body", "mouth") or n.endswith("/xbalaclava"): Q = vs["p"][v0:v0 + nn].astype(float) - [0, EYES, 0]; k = (Q[:, 1] > -190) & (np.abs(Q[:, 0]) < 110); P = Q.copy(); P[k] = bare(Q, k); spots.append((n, v0, P, k))
            tj = np.concatenate([np.asarray(tj)[cKDTree(tv).query(P)[1]] for n, _, P, _ in spots if n == "mouth"]); rooted = {q: bare((s_[1] - [0, EYES, 0]).reshape(-1, 3), slice(None)) for q, s_ in enumerate(sets) if s_[0] != "scalp"}
        f.write(struct.pack("<I", len(face.NAMES))); moved = 0

        final = lambda P: SHAPE.move(neck(warp(P) + [0, EYES, 0])) - [0, EYES, 0]                                      # noqa: E731

        def worn(P, D):
            """An expression on somebody else's face: made on the base's, carried through what makes this face theirs, so their lips meet and their lids close over their own eyes."""
            i = np.where(np.abs(D).max(1) > 1e-4)[0]; out = np.zeros_like(D); out[i] = final(P[i] + D[i]) - final(P[i]); return out
        for u in face.NAMES:
            f.write(u.encode().ljust(32, b"\0")); rec = []
            for n, v0, P, k in spots:
                D_ = worn(P, face.inner(u, P, tj) if n == "mouth" else face.move(u, P) * k[:, None]) if WHO else face.inner(u, P, tj) if n == "mouth" else face.move(u, P) * k[:, None] * (1 + eye_room(P, 1) + eye_room(P, -1))[:, None]      # bigger lids travel further
                i = np.where(np.linalg.norm(D_, axis=1) > (0.12 if WHO else 0.03))[0]; rec.append((i + v0, D_[i]))
            i, d = np.concatenate([r[0] for r in rec]), np.concatenate([r[1] for r in rec]); moved += len(i)
            f.write(struct.pack("<I", len(i)) + i.astype("<u4").tobytes() + d.astype("<f4").tobytes())
            for q, (nm, P, *_r) in enumerate(sets):
                if nm == "scalp": continue
                h = rooted[q] if WHO else flat((P - [0, EYES, 0]).reshape(-1, 3)); D_ = face.move_hair(u, nm, h.reshape(P.shape)).reshape(-1, 3); D_ = worn(h, D_) if WHO else D_ * (1 + eye_room(h, 1) + eye_room(h, -1))[:, None]; i = np.where(np.linalg.norm(D_, axis=1) > (0.12 if WHO else 0.03))[0]
                f.write(struct.pack("<I", len(i)) + i.astype("<u4").tobytes() + D_[i].astype("<f4").tobytes())
        print("%d expression units, %d vertex offsets" % (len(face.NAMES), moved))
    HC = [round(float(q), 3) for q in (1.055 * np.array(WHO["hair"]["colour"]) ** (1 / 2.4) - 0.055)] if WHO else 0
    lines = ["# Redline character pack, made by tools/characters/sculpt/pack.py", "# Do not edit by hand: change the sculpt and rebuild.", "name " + PACK, "body %s.body" % PACK, "haircolour %.3f %.3f %.3f" % tuple(HC) if WHO else "haircolour 0.150 0.108 0.081" if WOMAN else "haircolour 0.150 0.104 0.076"]
    if WOMAN or WHO: lines.append("build %.2f %d %.3f" % (HEIGHT, WHO["kg"] if WHO else 59, abs(J["UpperArmL"][0]) * K / RIG["UpperArmL"][0]))
    if WHO and WHO["hair"]["style"] in ("bun", "coils", "crop"): lines.append("hair held")
    if WOMAN: lines.append("walk lady"); lines.append("skin_lines 0.0"); lines.append("contact_shadow off"); FACE_E and lines.append("lids 0.16"); FACE_F and lines.extend(["content %.2f" % (0.03 if WHO else 0.16), "loose_hands 0.30", "clear_hem on"])
    for nm in ("face", "scalp", "body", "limbs", "hands"):
        fs = ["%s_%s.jpg" % (nm, k) for k in ("albedo", "normal", "arm")]; lines.append("skin %s %s" % (nm, " ".join(fs)))
        if WHO and nm == "face" and WHO.get("face_of"): lines[-1] = "skin face " + " ".join("../%s/%s" % (WHO["face_of"], q) for q in fs); continue      # a second outfit: the same face
        if WHO and nm == "scalp" and WHO.get("scalp"): lines[-1] = "skin scalp " + " ".join("../%s/%s" % (WHO["scalp"], q) for q in fs); continue
        if WHO and nm not in ("face", "scalp"): lines[-1] = "skin %s %s" % (nm, " ".join("../%s/%s" % (SHARED, q) for q in fs)); continue      # everyone of the same base shares one body's textures
        for q in fs: shutil.copy(os.path.join(a[3], q), os.path.join(a[4], q))
    import look
    im = look.iris_image(1024); px = np.empty(1024 * 1024 * 4, np.float32); im.pixels.foreach_get(px); px = px.reshape(1024, 1024, 4)[::-1, :, :3]
    from PIL import Image
    g = np.abs(np.arange(1024) + 0.5 - 512) / 230; rim = np.clip((np.hypot(g[None], g[:, None]) - 0.94) / 0.12, 0, 1)[..., None]
    px = px * (np.array([0.42, 0.46, 0.55]) * (1 - rim) + np.array([0.53, 0.50, 0.48]) * rim)         # the game has no lid shadow or dish: the tones carry it
    far = np.hypot(g[None], g[:, None])[..., None]; px = px * (1 - np.clip((far - 1.05) / 0.85, 0, 1) * [0.38, 0.46, 0.48])     # the ball turns away into its corners
    if FACE_E: up = ((512 - np.arange(1024) - 0.5) / 230)[:, None, None]; px = px * (1 - rim * [0.14, 0.16, 0.20]) * (1 - np.array([0.42, 0.45, 0.45]) * groom.smooth(up, 0.15, 0.75))      # a softer white, and the upper lid's shade across the top
    srgb = np.where(px <= 0.0031308, px * 12.92, 1.055 * np.maximum(px, 1e-6) ** (1 / 2.4) - 0.055)
    for kind, arr in (("albedo", srgb), ("normal", np.full_like(px, 0.5) + [0, 0, 0.5]), ("arm", np.full_like(px, 0) + [1, 0.05, 0])):
        if not (WHO and WHO.get("eye")): Image.fromarray((arr.clip(0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(a[4], "eye_%s.jpg" % kind), quality=95, subsampling=0)
    lines.append("eye " + " ".join(("../%s/" % WHO["eye"] if WHO and WHO.get("eye") else "") + "eye_%s.jpg" % k for k in ("albedo", "normal", "arm")))
    if cl is not None:
        for t in list(cl["textures"]) + sorted({p[0].split("/")[0][6:] for p in parts if p[0][:7] == "cloth:x"}):
            fs = ["%s_%s.jpg" % (t, k) for k in ("albedo", "normal", "arm")]; lines.append("cloth %s %s" % (t, " ".join(fs)))
            if WHO: lines[-1] = "cloth %s %s" % (t, " ".join("../%s/%s" % ("kit-men" if t in SHOES or t[0] == "x" else SHARED if "wear" in WHO else WARD, q) for q in fs)); continue
            for q in fs: shutil.copy(os.path.join(os.path.dirname(a[5]), str(cl["folder"]), q), os.path.join(a[4], q))
    open(os.path.join(a[4], PACK + ".char"), "w", newline="\n").write("\n".join(lines) + "\n")
    print("written", os.path.getsize(os.path.join(a[4], PACK + ".body")) >> 10, "KB")


if __name__ == "__main__": main()
