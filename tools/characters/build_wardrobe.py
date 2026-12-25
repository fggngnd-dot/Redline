"""Builds a character's wardrobe (real garment meshes) in headless Blender.

    python3 tools/characters/build_wardrobe.py --spec tools/characters/teo.json \
        --mpfb /tmp/mpfb2/src/mpfb/data --textures out/build/unix-release/bin/assets/textures \
        --out assets/characters/teo

Run build_character.py first: this reads the pack's <name>.target for the
body shape. For each garment in the spec's "wardrobe" list it:
  1. Cuts the garment's panel out of the shaped body (a tee, an open bomber
     jacket, jeans, trainers), subdivides it and lifts it off the skin by the
     garment's ease (tight at the waistband, looser down a straight leg...).
  2. Drapes it with Blender's cloth simulation over the body (and over the
     garments already draped), pinned where it hangs from (waistband,
     shoulders and collar), so the folds come from gravity and the body.
  3. Gives it thickness (Solidify, with real hems), and builds the extra
     pieces: rib-knit collar/cuffs/hem and a zip for the bomber, a waistband
     for the jeans, a sole and midsole for the trainers.
  4. Paints it with a procedural fabric material over the CC0 Poly Haven
     fabric photos (cotton jersey, denim, leather): topstitching, pockets,
     rib knit, zip teeth, sole tread, wear on the jeans.
  5. Packs every garment into one UV atlas and bakes albedo, normal,
     roughness and AO (with the body in the scene for contact shadows).
  6. Writes <garment>.garment files: vertices (bind pose, base-mesh units),
     the body triangle each vertex rides on (the game takes its bone
     weights), triangles with the garments that cover them, and the body
     faces each garment hides.

Licence: MakeHuman / MPFB assets and Poly Haven textures are CC0; the rest is ours.
"""

import argparse
import json
import math
import os
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_character import load_obj, read_target, log  # noqa: E402

PHYS = ["pelvis", "spine", "chest", "head", "upperarm_l", "forearm_l", "upperarm_r", "forearm_r",
        "thigh_l", "shin_l", "thigh_r", "shin_r", "foot_l", "foot_r"]


def bone_of(name):
    left = name.endswith(".L")
    s = (lambda l, r: l if left else r)
    for p, b in (("root", "pelvis"), ("spine05", "pelvis"), ("pelvis", "pelvis"), ("spine04", "spine"), ("spine03", "spine"),
                 ("spine02", "spine"), ("spine01", "chest"), ("breast", "chest"), ("clavicle", "chest"), ("shoulder", "chest")):
        if name.startswith(p):
            return b
    if name.startswith("upperarm"): return s("upperarm_l", "upperarm_r")
    if name.startswith(("lowerarm", "wrist", "metacarpal", "finger")): return s("forearm_l", "forearm_r")
    if name.startswith("upperleg"): return s("thigh_l", "thigh_r")
    if name.startswith("lowerleg"): return s("shin_l", "shin_r")
    if name.startswith(("foot", "toe")): return s("foot_l", "foot_r")
    return "head"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", required=True)
    ap.add_argument("--mpfb", required=True)
    ap.add_argument("--textures", help="folder with the Poly Haven fabric textures (cotton_jersey, denim_fabric, brown_leather, bi_stretch)")
    ap.add_argument("--source", help="garments of kind \"import\": the meshes (an .npz from tools/characters/import_fbx.py)")
    ap.add_argument("--source-textures", help="garments of kind \"import\": the folder with their textures")
    ap.add_argument("--weights", required=True, help="MakeHuman default_weights.mhw")
    ap.add_argument("--out", required=True)
    ap.add_argument("--size", type=int, default=2048)
    ap.add_argument("--ao-samples", type=int, default=16)
    ap.add_argument("--frames", type=int, default=36)
    ap.add_argument("--no-sim", action="store_true")
    ap.add_argument("--no-bake", action="store_true")
    ap.add_argument("--only", help="comma list of garments to build (debugging)")
    ap.add_argument("--preview", help="render the dressed character to this PNG")
    ap.add_argument("--render", help="after baking, render the textured outfit from these views (';'-separated preview views)")
    ap.add_argument("--render-out", default="/tmp/wardrobe.png")
    ap.add_argument("--preview-view", default="1.4,1.3,3.0,0,1.0,0,50", help="eye x,y,z, target x,y,z, lens")
    args = ap.parse_args()

    spec = json.load(open(args.spec))
    name = spec["name"]
    ward = spec["wardrobe"]
    if args.only:
        ward = [g for g in ward if g["name"] in args.only.split(",")]
    t0 = time.time()

    V, VT, faces = load_obj(os.path.join(args.mpfb, "3dobjs", "base.obj"))
    delta = np.zeros_like(V)
    for i, dx, dy, dz in read_target(os.path.join(args.out, name + ".target")):
        delta[i] = (dx, dy, dz)
    P = (V + delta) * 0.1  # metres, Y up, +Z forward
    body = [f for f in faces if f[0] == "body"]
    minY = P[[v for f in body for v, _t in f[1]], 1].min()

    # Main physics bone per vertex.
    wj = json.load(open(args.weights))["weights"]
    W = np.zeros((len(P), len(PHYS)))
    for bname, lst in wj.items():
        b = PHYS.index(bone_of(bname))
        for vi, w in lst:
            W[vi, b] += w
    groups = json.load(open(os.path.join(args.mpfb, "mesh_metadata", "basemesh_vertex_groups.json")))

    def joint(g):
        lo, hi = groups[g][0]
        return P[lo:hi + 1].mean(axis=0) - np.array([0, minY, 0])

    J = {k: joint("joint-" + k) for k in ("neck", "pelvis", "l-shoulder", "r-shoulder", "l-elbow", "r-elbow", "l-hand", "r-hand",
                                          "l-upper-leg", "r-upper-leg", "l-knee", "r-knee", "l-ankle", "r-ankle", "spine-1", "spine-3")}
    # Which side +x is: the left joints' sign.
    lsign = 1.0 if J["l-shoulder"][0] > 0 else -1.0
    waist = J["l-upper-leg"][1] + 0.115
    neck = J["neck"][1]
    log("height %.3f m, waist %.3f, neck %.3f, ankle %.3f" % (P[:, 1].max() - minY, waist, neck, J["l-ankle"][1]))

    # --- 1. Panels: which body faces each garment starts from ---
    # Each garment's edges are fields over the body (>= 0 inside): a face
    # belongs to the garment by its centre, then the vertices on the panel's
    # edge slide along the body's edges onto the field's zero line, so hems
    # and openings are clean curves instead of the mesh's staircase.
    Pm = P - np.array([0, minY, 0])
    y = Pm[:, 1]
    vbone = np.argmax(W, axis=1)
    isarm = np.isin(vbone, [PHYS.index(b) for b in ("upperarm_l", "forearm_l", "upperarm_r", "forearm_r")])
    vleft = Pm[:, 0] * lsign > 0

    def along_v(a, b):
        out = np.zeros(len(Pm))
        for sd, mask in (("l", vleft), ("r", ~vleft)):
            d = J[sd + "-" + b] - J[sd + "-" + a]
            out[mask] = (Pm[mask] - J[sd + "-" + a]) @ d / (d @ d)
        return out

    def jeans_hem(g):
        """Where trousers end: at the ankle, or (shorts, "hem_at": "knee") a few cm above the knee."""
        if g.get("hem_at") == "knee":
            return J["l-knee"][1] + g.get("hem_up", 0.06)
        return J["l-ankle"][1] + g.get("hem_up", 0.025)

    def fields_of(g):
        k = g["kind"]
        if k == "import":
            return {}
        ankle = J["l-ankle"][1]
        if k == "jeans":
            return {"top": waist - y, "hem": y - jeans_hem(g)}
        if k == "tee":
            front = np.clip((Pm[:, 2] - J["neck"][2]) / 0.08, 0, 1)
            f = {"hem": y - (waist - g.get("drop", 0.07)), "neck": (neck - 0.025 - 0.035 * front) - y}
            f["sleeve"] = np.where(isarm, g.get("sleeve", 0.45) - along_v("shoulder", "elbow"), 1.0)
            return f
        if k == "bomber":
            fr = Pm[:, 2] > J["spine-3"][2]
            return {"hem": y - (waist - 0.045), "neck": (neck - 0.01) - y,
                    "opening": np.where(fr & ~isarm, np.abs(Pm[:, 0]) - g.get("opening", 0.07), 1.0),
                    "cuff": np.where(isarm, 0.93 - along_v("elbow", "hand"), 1.0)}
        if k == "trainers":
            return {"top": ankle + 0.045 - y}
        raise ValueError(k)

    regions = {g["name"]: [] for g in ward}
    gfields = {g["name"]: fields_of(g) for g in ward}
    for fi, f in enumerate(body):
        vs = [v for v, _t in f[1]]
        m = Pm[vs].mean(axis=0)
        b = PHYS[int(np.argmax(W[vs].sum(axis=0)))]
        arm = b.startswith(("upperarm", "forearm"))
        for g in ward:
            k = g["kind"]
            if k == "import":
                continue
            inside = min(float(fv[vs].mean()) for fv in gfields[g["name"]].values()) >= 0
            if k == "trainers":
                ok = inside and not arm
            elif k == "jeans":
                ok = inside and not arm and b != "head" and not b.startswith("foot")
            elif k == "tee":
                ok = inside and (b in ("pelvis", "spine", "chest", "head") or b.startswith("upperarm")) and \
                    not (b == "head" and m[1] > neck - 0.06)
            elif k == "bomber":
                ok = inside and (b in ("pelvis", "spine", "chest", "head") or arm) and not (b == "head" and m[1] > neck - 0.04)
            if ok:
                regions[g["name"]].append(fi)

    # Body edges, for sliding panel edges onto their lines.
    nbrs = [set() for _ in range(len(P))]
    for f in body:
        vs = [v for v, _t in f[1]]
        for k in range(len(vs)):
            a, b = vs[k], vs[(k + 1) % len(vs)]
            nbrs[a].add(b)
            nbrs[b].add(a)

    def snapped_positions(gname, fis):
        """Panel vertex positions (metres, feet at 0) with edge vertices on their field's zero line."""
        fields = gfields[gname]
        edge_count = {}
        for fi in fis:
            vs = [v for v, _t in body[fi][1]]
            for k in range(len(vs)):
                key = tuple(sorted((vs[k], vs[(k + 1) % len(vs)])))
                edge_count[key] = edge_count.get(key, 0) + 1
        boundary = {v for e, c in edge_count.items() if c == 1 for v in e}
        pos = {}
        for v in boundary:
            best = None
            for fname, fv in fields.items():
                if abs(fv[v]) < 0.035 and (best is None or abs(fv[v]) < abs(fields[best][v])):
                    best = fname
            if best is None:
                continue
            fv = fields[best]
            cands = [u for u in nbrs[v] if (fv[u] >= 0) != (fv[v] >= 0)]
            if not cands:
                continue
            u = min(cands, key=lambda u: abs(fv[u]))
            t = fv[v] / (fv[v] - fv[u])
            if 0 <= t <= 1:
                pos[v] = Pm[v] + t * (Pm[u] - Pm[v])
        return pos

    for g in ward:
        log("panel", g["name"], len(regions[g["name"]]), "faces")

    import bpy
    import bmesh
    import mathutils
    from mathutils.bvhtree import BVHTree

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 1
    scene.gravity = (0.0, -9.81, 0.0)

    # The body: collision for the cloth, and the surface garments ride on.
    shift = np.array([0, minY, 0])
    bverts = [tuple(p - shift) for p in P]
    bme = bpy.data.meshes.new("body")
    bme.from_pydata(bverts, [], [[v for v, _t in f[1]] for f in body])
    bme.update()
    bob = bpy.data.objects.new("body", bme)
    scene.collection.objects.link(bob)
    col = bob.modifiers.new("col", "COLLISION")
    bob.collision.thickness_outer = 0.004
    bob.collision.cloth_friction = 8.0
    btris = []  # body triangles: (global face index, v0, v1, v2)
    for f in body:
        vs = [v for v, _t in f[1]]
        for k in range(1, len(vs) - 1):
            btris.append((f[2], vs[0], vs[k], vs[k + 1]))
    btris = np.array(btris)
    bvh_body = BVHTree.FromPolygons([tuple(p - shift) for p in P], [tuple(t[1:]) for t in btris])

    def select_only(ob):
        for o in scene.objects:
            o.select_set(o == ob)
        bpy.context.view_layer.objects.active = ob

    def apply_mod(ob, mname):
        select_only(ob)
        bpy.ops.object.modifier_apply(modifier=mname)

    def body_normal_offset(co, ease):
        """Moves each point to the body surface plus `ease` (per point) along the surface normal."""
        out = co.copy()
        for i, p in enumerate(co):
            loc, nor, _idx, _d = bvh_body.find_nearest(mathutils.Vector(p))
            if loc is not None:
                out[i] = np.array(loc) + np.array(nor) * ease[i]
        return out

    def get_co(me):
        a = np.zeros(len(me.vertices) * 3)
        me.vertices.foreach_get("co", a)
        return a.reshape(-1, 3)

    def set_co(me, co):
        me.vertices.foreach_set("co", co.reshape(-1))
        me.update()

    # Body triangles by part: 0 torso, 1/2 left/right arm, 3/4 legs, 5/6 feet.
    part_of_bone = {"pelvis": 0, "spine": 0, "chest": 0, "head": 0}
    for sd, k in (("l", 0), ("r", 1)):
        part_of_bone.update({"upperarm_" + sd: 1 + k, "forearm_" + sd: 1 + k, "thigh_" + sd: 3 + k, "shin_" + sd: 3 + k,
                             "foot_" + sd: 5 + k})
    tri_part = np.array([part_of_bone[PHYS[int(np.argmax(W[list(t[1:])].sum(axis=0)))]] for t in btris])

    def body_parts(co):
        """Per point: the body part under it, its distance along the limb
        (metres from the shoulder or hip) and its angle around the limb (0 = front)."""
        part = np.zeros(len(co), np.int32)
        la = np.zeros(len(co))
        ang = np.zeros(len(co))
        for i, p in enumerate(co):
            _loc, _nor, idx, _d = bvh_body.find_nearest(mathutils.Vector(p))
            part[i] = tri_part[idx] if idx is not None else 0
        for pt, a, b in ((1, "l-shoulder", "l-hand"), (2, "r-shoulder", "r-hand"), (3, "l-upper-leg", "l-ankle"),
                         (4, "r-upper-leg", "r-ankle")):
            m = part == pt
            d = J[b] - J[a]
            L = np.linalg.norm(d)
            ax = d / L
            rel = co[m] - J[a]
            la[m] = rel @ ax
            fwd = np.array([0, 0, 1.0]) - ax * ax[2]
            fwd /= np.linalg.norm(fwd)
            side = np.cross(ax, fwd)
            perp = rel - np.outer(rel @ ax, ax)
            ang[m] = np.arctan2(perp @ side, perp @ fwd)
        m = (part == 0) | (part >= 5)
        ang[m] = np.arctan2(co[m, 0], co[m, 2])
        la[m] = co[m, 1]
        return part, la, ang

    def cuff_along(co, part):
        """For arm points: 0 at the elbow .. 1 at the wrist (elsewhere 0)."""
        out = np.zeros(len(co))
        for pt, sd in ((1, "l"), (2, "r")):
            m = part == pt
            d = J[sd + "-hand"] - J[sd + "-elbow"]
            out[m] = (co[m] - J[sd + "-elbow"]) @ d / (d @ d)
        return out

    def coarse_folds(kind, co, part, la, ang, cuff_a, g):
        """Extra ease (metres) for the big folds: compression rings at the
        elbows and above the cuffs, a blouson's gathers above its hem band,
        jeans stacking at the ankle and creasing behind the knee."""
        rs = np.random.default_rng(abs(hash(g["name"])) % 2**31)
        ph = rs.uniform(0, 6.28, 4)
        y = co[:, 1]
        d = np.zeros(len(co))
        arm = (part == 1) | (part == 2)
        leg = (part == 3) | (part == 4)
        if kind in ("bomber", "tee"):
            elbow_a = np.where(part == 1, np.linalg.norm(J["l-elbow"] - J["l-shoulder"]), np.linalg.norm(J["r-elbow"] - J["r-shoulder"]))
            wob = 0.012 * np.sin(3 * ang + ph[0]) + 0.006 * np.sin(7 * ang + ph[1])
            env = np.exp(-((la - elbow_a) / 0.07) ** 2) * (0.6 + 0.4 * np.cos(ang))  # strongest inside the elbow
            if kind == "bomber":
                env = env + np.clip((cuff_a - 0.55) / 0.15, 0, 1) * np.clip((0.86 - cuff_a) / 0.04, 0, 1) * 1.2
                env = env + 0.35 * np.clip((elbow_a - la) / 0.2, 0, 1)
            amp = 0.006 if kind == "bomber" else 0.0025
            d += np.where(arm, amp * env * np.sin(2 * np.pi * (la + wob) / 0.045 + ph[2]), 0)
        if kind == "bomber":
            hem = waist - 0.045
            env = np.clip((y - hem - 0.045) / 0.02, 0, 1) * np.clip((hem + 0.2 - y) / 0.1, 0, 1)
            gathers = np.sin(ang * 23 + 1.5 * np.sin(ang * 5 + ph[3])) * 0.006
            d += np.where(~arm, env * gathers, 0)
            # Soft drag folds from under the arms across the back.
            d += np.where(~arm & (co[:, 2] < 0), 0.003 * np.sin(2 * np.pi * (y + 0.6 * np.abs(co[:, 0])) / 0.09 + ph[0]) *
                          np.clip((y - hem - 0.1) / 0.1, 0, 1), 0)
        if kind == "tee":
            hem = waist - g.get("drop", 0.07)
            d += np.where(~arm, 0.003 * np.clip((hem + 0.08 - y) / 0.08, 0, 1) * np.sin(ang * 9 + ph[1]), 0)
        if kind == "jeans":
            ankle = J["l-ankle"][1]
            knee = J["l-knee"][1]
            wob = 0.01 * np.sin(2 * ang + ph[0]) + 0.005 * np.sin(5 * ang + ph[1])
            stack = np.clip((ankle + 0.16 - y) / 0.12, 0, 1)
            d += np.where(leg, 0.005 * stack * np.sin(2 * np.pi * (y + wob) / 0.04 + ph[2]), 0)
            back = np.clip(-np.cos(ang), 0, 1)
            d += np.where(leg, 0.003 * back * np.exp(-((y - knee) / 0.05) ** 2) * np.sin(2 * np.pi * (y + wob) / 0.025), 0)
            # Whiskers: the creases fanning from the crotch across the front of the hips.
            front = np.clip(np.cos(ang), 0, 1) ** 2
            top = np.exp(-((y - (waist - 0.16)) / 0.06) ** 2)
            d += np.where(leg, 0.0018 * front * top * np.sin(2 * np.pi * (y * 1.0 + np.abs(co[:, 0]) * 0.8) / 0.03), 0)
        return d

    def build_trainers(g):
        """Low-top trainers, modelled around each foot (not cut from it):
        the upper is lofted along the foot from heel to toe, each ring a
        rounded section as wide and tall as the foot there plus the upper's
        ease, with a toe box bridging the toes, the collar opening cut out
        and a cupsole (midsole wall, outsole) under it. Clean quads, so the
        texture's stitching and panels lie straight."""
        ease = g.get("ease", 0.008)
        N, M = 44, 36           # rings heel -> toe, points around each ring
        verts, polys, vattr, fattr = [], [], [], []
        collar_all = []
        for sgn in (1.0, -1.0):
            fv = Pm[(Pm[:, 1] < J["l-ankle"][1] + 0.03) & (Pm[:, 0] * sgn > 0.02)]
            # Foot axis in the ground plane: heel -> toe.
            c = fv[:, [0, 2]].mean(axis=0)
            u, sv, vt = np.linalg.svd(fv[:, [0, 2]] - c)
            ax = vt[0] if vt[0][1] > 0 else -vt[0]
            lat = np.array([ax[1], -ax[0]])          # sideways (to the foot's outside or inside)
            along = (fv[:, [0, 2]] - c) @ ax
            side = (fv[:, [0, 2]] - c) @ lat
            a0, a1 = along.min() - ease * 1.5, along.max() + ease * 2.5
            L = a1 - a0
            ts = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, N))  # rings bunched at the rounded ends
            wl = np.zeros(N); wr = np.zeros(N); hh = np.zeros(N)
            for k, t in enumerate(ts):
                m = np.abs(along - (a0 + t * L)) < 0.012
                if m.sum() < 3:
                    m = np.argsort(np.abs(along - (a0 + t * L)))[:6]
                wl[k], wr[k], hh[k] = side[m].min(), side[m].max(), fv[m, 1].max()
            # Smooth the profiles, then round the toe and heel ends.
            for _ in range(6):
                for arr in (wl, wr, hh):
                    arr[1:-1] = (arr[:-2] + 2 * arr[1:-1] + arr[2:]) / 4
            hh = np.maximum(hh, 0.045)
            toe_box = np.clip((ts - 0.72) / 0.28, 0, 1)
            hh = hh * (1 - toe_box) + toe_box * (0.055 - 0.022 * toe_box ** 2)  # a toe box: no toes
            cap = np.sqrt(np.clip(1 - np.clip((ts - 0.82) / 0.18, 0, 1) ** 2, 0.0, 1)) ** 0.6   # rounded toe
            heel = np.sqrt(np.clip(1 - np.clip((0.16 - ts) / 0.16, 0, 1) ** 2, 0.0, 1))   # rounded heel
            mid = (wl + wr) / 2
            half = (wr - wl) / 2 + ease
            half = half * np.minimum(cap, heel) ** 0.8 * 1.0 + 0.004
            half = np.maximum(half, 0.006)
            hh = hh + ease
            # The collar: a low-top's opening, dipping at the ankle bones.
            collar = 0.078 + 0.012 * np.clip((0.15 - ts) / 0.15, 0, 1) - 0.01 * np.exp(-((ts - 0.3) / 0.07) ** 2)
            collar = np.where(ts < 0.36, collar, collar + (hh + ease + 0.02 - collar) * np.clip((ts - 0.36) / 0.1, 0, 1))
            collar_all.append(collar)
            base = len(verts)
            sole_top = 0.004
            for k, t in enumerate(ts):
                p0 = c + ax * (a0 + t * L) + lat * mid[k]
                for j in range(M):
                    th = 2 * np.pi * j / M          # 0 = top, pi = bottom
                    sx, sy = np.sin(th), np.cos(th)
                    se = 2.6                         # superellipse: flat sides, rounded top
                    x = np.sign(sx) * abs(sx) ** (2 / se) * half[k]
                    yy = sole_top + (hh[k] - sole_top) * (0.5 + 0.5 * np.sign(sy) * abs(sy) ** (2 / se))
                    if sy < 0:
                        yy = sole_top  # flat bottom on the sole
                    q = p0 + lat * x
                    verts.append((q[0], yy, q[1]))
                    vattr.append((t, j / M, 0.0))
            ring = lambda k, j: base + k * M + (j % M)
            for k in range(N - 1):
                for j in range(M):
                    a, b2, cc, d = ring(k, j), ring(k, j + 1), ring(k + 1, j + 1), ring(k + 1, j)
                    ys = [verts[i][1] for i in (a, b2, cc, d)]
                    tmid = (ts[k] + ts[k + 1]) / 2
                    if min(ys) > (collar[k] + collar[k + 1]) / 2 - 0.004:
                        continue  # the opening
                    polys.append((a, d, cc, b2) if sgn > 0 else (a, b2, cc, d))
                    fattr.append(0)
            # Close the toe and heel ends with fans to a centre point.
            for k, flip in ((0, True), (N - 1, False)):
                cidx = len(verts)
                cen = np.mean([verts[ring(k, j)] for j in range(M)], axis=0)
                verts.append(tuple(cen)); vattr.append((ts[k], 0.0, 0.0))
                for j in range(M):
                    if k == 0 and max(verts[ring(k, j)][1], verts[ring(k, j + 1)][1]) > collar[0]:
                        continue
                    tri = (ring(k, j), ring(k, j + 1), cidx)
                    polys.append(tri if (flip ^ (sgn < 0)) else tri[::-1]); fattr.append(0)
            # The sole: a cupsole wall 2.6 cm tall, 4 mm proud of the upper, toe spring at the front.
            base2 = len(verts)
            K = 28
            out_ring = []
            for k in range(N):
                spring = 0.012 * np.clip((ts[k] - 0.8) / 0.2, 0, 1) ** 2 + 0.004 * np.clip((0.06 - ts[k]) / 0.06, 0, 1)
                p0 = c + ax * (a0 + ts[k] * L) + lat * mid[k]
                for lvl, (dy, grow) in enumerate(((0.008, 0.0), (0.0, 0.004), (-0.018 + spring, 0.004), (-0.022 + spring, 0.002))):
                    for side_s in (-1, 1):
                        q = p0 + lat * side_s * (half[k] + grow)
                        verts.append((q[0], dy, q[1])); vattr.append((ts[k], 0.25 if side_s > 0 else 0.75, 1.0))
            def sv(k, lvl, side_s):
                return base2 + (k * 4 + lvl) * 2 + (0 if side_s < 0 else 1)
            for k in range(N - 1):
                for lvl in range(3):
                    for side_s in (-1, 1):
                        a, b2, cc, d = sv(k, lvl, side_s), sv(k + 1, lvl, side_s), sv(k + 1, lvl + 1, side_s), sv(k, lvl + 1, side_s)
                        quad = (a, b2, cc, d) if (side_s * sgn) > 0 else (a, d, cc, b2)
                        polys.append(quad); fattr.append(1)
                # the bottom (outsole)
                a, b2, cc, d = sv(k, 3, -1), sv(k + 1, 3, -1), sv(k + 1, 3, 1), sv(k, 3, 1)
                polys.append((a, d, cc, b2) if sgn > 0 else (a, b2, cc, d)); fattr.append(2)
            for k in (0, N - 1):  # toe and heel walls of the sole
                for lvl in range(3):
                    a, b2, cc, d = sv(k, lvl, -1), sv(k, lvl, 1), sv(k, lvl + 1, 1), sv(k, lvl + 1, -1)
                    polys.append((a, b2, cc, d) if (k == 0) ^ (sgn < 0) else (a, d, cc, b2)); fattr.append(1)
                a, b2, cc, d = sv(k, 3, -1), sv(k, 3, 1), sv(k, 0, 1), sv(k, 0, -1)
        me = bpy.data.meshes.new(g["name"])
        me.from_pydata(verts, [], polys)
        me.update()
        me.validate()
        # The opening's edge: pull the cut's staircase down onto the collar line.
        bm = bmesh.new()
        bm.from_mesh(me)
        bm.verts.ensure_lookup_table()
        for v in bm.verts:
            if v.is_boundary and v.index < len(vattr) and vattr[v.index][2] == 0.0:
                t = vattr[v.index][0]
                v.co.y = min(v.co.y, float(np.interp(t, ts, collar_all[0 if v.co.x * 1.0 > 0 else 1])))
        bm.to_mesh(me)
        bm.free()
        fa = me.attributes.new("sole", "FLOAT", "FACE")
        fa.data.foreach_set("value", [float(v) for v in fattr[:len(me.polygons)]])
        for k, nm in enumerate(("shoe_t", "shoe_a")):
            va = me.attributes.new(nm, "FLOAT", "POINT")
            va.data.foreach_set("value", [v[k] for v in vattr[:len(me.vertices)]])
        me.uv_layers.new(name="UVMap")
        ob = bpy.data.objects.new(g["name"], me)
        scene.collection.objects.link(ob)
        # Make the normals point out.
        select_only(ob)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.normals_make_consistent(inside=False)
        bpy.ops.object.mode_set(mode="OBJECT")
        return ob

    def boundary_info(me):
        """Per vertex: geodesic distance to the nearest open edge, the arc
        coordinate along that edge, and which boundary vertex it was."""
        import heapq
        n = len(me.vertices)
        co = get_co(me)
        nb = [[] for _ in range(n)]
        for e in me.edges:
            a, b = e.vertices
            d = float(np.linalg.norm(co[a] - co[b]))
            nb[a].append((b, d))
            nb[b].append((a, d))
        ecount = {}
        for poly in me.polygons:
            vs = list(poly.vertices)
            for k in range(len(vs)):
                key = (min(vs[k], vs[(k + 1) % len(vs)]), max(vs[k], vs[(k + 1) % len(vs)]))
                ecount[key] = ecount.get(key, 0) + 1
        bnb = {}
        for (a, b), c in ecount.items():
            if c == 1:
                bnb.setdefault(a, []).append(b)
                bnb.setdefault(b, []).append(a)
        # Arc coordinate along each boundary chain.
        arc = {}
        for start in bnb:
            if start in arc:
                continue
            arc[start] = 0.0
            prev, cur, acc = None, start, 0.0
            while True:
                nxt = [w for w in bnb[cur] if w != prev and w not in arc]
                if not nxt:
                    break
                w = nxt[0]
                acc += float(np.linalg.norm(co[w] - co[cur]))
                arc[w] = acc
                prev, cur = cur, w
        dist = np.full(n, 1e9)
        src = np.full(n, -1)
        heap = []
        for b in bnb:
            dist[b] = 0.0
            src[b] = b
            heap.append((0.0, b))
        heapq.heapify(heap)
        while heap:
            d, v = heapq.heappop(heap)
            if d > dist[v]:
                continue
            for w, l in nb[v]:
                if d + l < dist[w]:
                    dist[w] = d + l
                    src[w] = src[v]
                    heapq.heappush(heap, (d + l, w))
        s = np.array([arc.get(int(sv), 0.0) if sv >= 0 else 0.0 for sv in src])
        dist[dist > 1e8] = 1.0
        return dist, s, src

    BT = {"collar": 1, "cuff": 2, "hem": 3, "opening": 4, "waist": 5}

    def add_details(g, ob):
        """Collars, rib bands, waistband flags, edge fields, then thickness."""
        kind = g["kind"]
        me = ob.data
        bm = bmesh.new()
        bm.from_mesh(me)
        rib = bm.faces.layers.float.get("rib") or bm.faces.layers.float.new("rib")
        uvfix = bm.faces.layers.float.get("uvfix") or bm.faces.layers.float.new("uvfix")
        rib = bm.faces.layers.float.get("rib")
        hem = waist - (g.get("drop", 0.07) if kind == "tee" else 0.045)
        if kind in ("tee", "bomber"):
            cut = neck - (0.11 if kind == "tee" else 0.12)
            sel = [e for e in bm.edges if e.is_boundary and all(v.co.y > cut for v in e.verts) and
                   abs(e.verts[0].co.y - e.verts[1].co.y) < 0.9 * e.calc_length() and
                   all(abs(v.co.x) > 0.0 or True for v in e.verts)]
            if kind == "bomber":
                sel = [e for e in sel if not any(v.co.z > J["neck"][2] + 0.02 and abs(v.co.x) < g.get("opening", 0.07) + 0.012
                                                 and v.co.y < neck - 0.05 for v in e.verts)]
            h = 0.009 if kind == "tee" else g.get("collar", 0.04)
            nb_all = sum(1 for e in bm.edges if e.is_boundary)
            log("  %s collar: %d of %d open edges, x %s" % (g["name"], len(sel), nb_all,
                np.histogram([v.co.x for e in sel for v in e.verts], bins=8, range=(-0.12, 0.12))[0]))
            if os.environ.get("CHAR_DEBUG"):
                hi = [e for e in bm.edges if e.is_boundary and all(v.co.y > cut for v in e.verts)]
                log("   high open edges", len(hi), np.histogram([v.co.x for e in hi for v in e.verts], bins=8, range=(-0.12, 0.12))[0],
                    "dy/len", np.round([abs(e.verts[0].co.y - e.verts[1].co.y) / max(e.calc_length(), 1e-9) for e in hi][:40], 2))
            ret = bmesh.ops.extrude_edge_only(bm, edges=sel)
            newv = [x for x in ret["geom"] if isinstance(x, bmesh.types.BMVert)]
            for v in newv:
                c = mathutils.Vector((0.0, v.co.y, J["neck"][2]))
                inward = (c - v.co)
                inward.y = 0
                if inward.length > 1e-6:
                    inward.normalize()
                v.co.y += h
                v.co += inward * (0.002 if kind == "tee" else 0.006)
            for f in [x for x in ret["geom"] if isinstance(x, bmesh.types.BMFace)]:
                f[rib] = 1.0
                f[uvfix] = 1.0
        bm.normal_update()
        bm.to_mesh(me)
        bm.free()
        me.update()
        co = get_co(me)
        if kind == "trainers":
            part = np.where(co[:, 0] * lsign > 0, 5, 6)
            la = np.zeros(len(co)); ang = np.zeros(len(co))
        else:
            part, la, ang = body_parts(co)
        arm = (part == 1) | (part == 2)
        cuff_a = cuff_along(co, part)
        ribv = me.attributes["rib"]
        fr = np.zeros(len(me.polygons), np.float32)
        ribv.data.foreach_get("value", fr)
        for pi, poly in enumerate(me.polygons):
            vs = list(poly.vertices)
            yc = co[vs, 1].mean()
            if kind == "bomber" and ((not arm[vs].any() and yc < hem + 0.05) or (arm[vs].all() and cuff_a[vs].mean() > 0.85)):
                fr[pi] = 1.0
            if kind == "jeans" and yc > waist - 0.038:
                fr[pi] = 1.0
        ribv.data.foreach_set("value", fr)
        dist, arc, src = boundary_info(me)
        bt = np.zeros(len(co))
        for v in set(int(x) for x in src if x >= 0):
            p = co[v]
            if kind == "jeans":
                t = "waist" if p[1] > waist - 0.08 else "hem"
            elif kind == "trainers":
                t = "collar"
            elif arm[v]:
                t = "cuff"
            elif p[1] > neck - 0.12:
                t = "collar"
            elif kind == "bomber" and p[2] > J["spine-3"][2] and abs(p[0]) < g.get("opening", 0.07) + 0.02 and p[1] > hem + 0.03:
                t = "opening"
            else:
                t = "hem"
            bt[src == v] = BT[t]
        for nm, arr in (("edge", dist), ("bs", arc), ("btype", bt), ("part", part.astype(float)), ("la", la), ("ang", ang)):
            a = me.attributes.get(nm) or me.attributes.new(nm, "FLOAT", "POINT")
            a.data.foreach_set("value", np.asarray(arr, np.float32))
        # Thickness: the cloth's own, with its inside (lining) on the second material.
        me.materials.clear()
        for nm in ("outer_" + g["name"], "inner_" + g["name"], "rim_" + g["name"]):
            me.materials.append(bpy.data.materials.get(nm) or bpy.data.materials.new(nm))
        me.polygons.foreach_set("material_index", [0] * len(me.polygons))
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        sol = ob.modifiers.new("solid", "SOLIDIFY")
        sol.thickness = g.get("thick", 0.002)
        sol.offset = -1.0
        sol.use_rim = True
        sol.use_even_offset = False
        sol.use_quality_normals = True
        sol.material_offset = 1
        sol.material_offset_rim = 2
        apply_mod(ob, "solid")
        log("  %s: %d faces" % (g["name"], len(ob.data.polygons)))

    from PIL import Image

    def load_photo(folder):
        im = Image.open(os.path.join(args.textures, folder, folder + "_diff.jpg")).convert("RGB")
        a = np.asarray(im, np.float32) / 255.0
        return a ** 2.2  # linear

    def triplanar(img, pos, nrm, tile):
        """Samples a tiling photo at world positions (metres), blended by the normal."""
        h, w = img.shape[:2]
        wts = np.abs(nrm) ** 4
        wts /= np.maximum(wts.sum(axis=-1, keepdims=True), 1e-6)
        out = np.zeros(pos.shape[:-1] + (3,), np.float32)
        for k, (a, b) in enumerate(((1, 2), (0, 2), (0, 1))):
            u = (pos[..., a] / tile) % 1.0
            v = (pos[..., b] / tile) % 1.0
            x = u * (w - 1)
            y = v * (h - 1)
            x0 = x.astype(int); y0 = y.astype(int)
            x1 = np.minimum(x0 + 1, w - 1); y1 = np.minimum(y0 + 1, h - 1)
            fx = (x - x0)[..., None]; fy = (y - y0)[..., None]
            s = (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x1] * fx * (1 - fy) + img[y1, x0] * (1 - fx) * fy + img[y1, x1] * fx * fy)
            out += s * wts[..., k:k + 1]
        return out

    def smoothstep(a, b, x):
        t = np.clip((x - a) / (b - a), 0, 1)
        return t * t * (3 - 2 * t)

    def line(d, width):
        """1 on a line (distance d from it), soft over `width` metres."""
        return 1.0 - smoothstep(width * 0.5, width, np.abs(d))

    def stitches(d, along, width=0.0009, pitch=0.0035):
        """A row of stitches: a line of thread broken into dashes."""
        dash = smoothstep(-0.2, 0.2, np.sin(2 * np.pi * along / pitch))
        return line(d, width) * dash

    def paint(kind, g, m, T):
        """Albedo (linear), roughness, height (metres) and metalness for one
        garment's texels. m: mask; T: the baked attribute maps."""
        pos, nrm = T["pos"][m], T["nrm"][m]
        edge, bs, bt = T["edge"][m], T["bs"][m], np.round(T["btype"][m])
        la, ang = T["la"][m], T["ang"][m]
        rib, inner, sole = T["rib"][m], T["inner"][m] > 0.5, T["sole"][m]
        colour = np.array(g["colour"], np.float32) ** 2.2
        n = m.sum()
        rough = np.full(n, 0.8, np.float32)
        height = np.zeros(n, np.float32)
        metal = np.zeros(n, np.float32)
        x, y, z = pos[:, 0], pos[:, 1], pos[:, 2]
        if kind == "tee":
            poplin = g.get("fabric") == "poplin"  # a woven shirt, not a knit tee
            ph = triplanar(photos["stretch_poplin" if poplin else "cotton_jersey"], pos, nrm, 0.1 if poplin else 0.12)
            lum = ph.mean(axis=-1, keepdims=True)
            alb = colour * (0.82 + 0.35 * lum / max(float(lum.mean()), 1e-3))
            height += (lum[:, 0] - lum.mean()) * 0.0004
            ribs = rib > 0.5
            height += np.where(ribs, 0.00025 * np.sin(2 * np.pi * bs / 0.0028), 0)
            alb *= np.where(ribs, 0.93, 1.0)[:, None]
            # Twin-needle hems on the sleeves and the hem; a stitch line under the neckband.
            hemline = (bt == BT["hem"]) | (bt == BT["cuff"])
            st = np.maximum(stitches(edge - 0.014, bs), stitches(edge - 0.0205, bs))
            st = np.where(hemline, st, 0) + np.where(bt == BT["collar"], stitches(edge - 0.0115, bs), 0)
            height += -0.00025 * np.where(hemline, line(edge - 0.017, 0.012), 0) + 0.00012 * st
            alb *= (1 - 0.08 * st)[:, None]
            rough[:] = 0.88
            if poplin:
                # The button placket down the front: two stitch lines, buttons every 9 cm.
                front = (z > 0) & ~inner
                st2 = front * np.maximum(stitches(np.abs(x) - 0.016, y), stitches(np.abs(x) - 0.002, y)) * (y < neck - 0.02)
                btn = front & (np.hypot(x, ((y - (neck - 0.06)) % 0.09) - 0.045) < 0.0055) & (y < neck - 0.03)
                alb = np.where(btn[:, None], np.array([0.75, 0.73, 0.68]) ** 2.2, alb * (1 - 0.12 * st2)[:, None])
                height += np.where(btn, 0.0012, 0.0) + 0.00015 * st2
                rough = np.where(btn, 0.35, 0.82).astype(np.float32)
        elif kind == "bomber":
            # A matte nylon-twill flight jacket (MA-1 cut), not shiny leather:
            # the weave of a real polyester photo (Poly Haven bi_stretch, CC0),
            # faded on the ridges and at the seams from wear.
            fleece = g.get("fabric") == "fleece"  # a sweatshirt: cotton loopback, no zip, no pockets
            ph = triplanar(photos["cotton_jersey" if fleece else "bi_stretch"], pos, nrm, 0.14 if fleece else 0.09)
            lum = ph.mean(axis=-1, keepdims=True)
            rel = lum / max(float(lum.mean()), 1e-3)
            fade = np.clip(0.5 + 0.5 * np.sin(x * 37.0 + y * 23.0) * np.sin(z * 31.0 - y * 17.0), 0, 1)[:, None]
            alb = colour * (0.82 + 0.22 * rel) * (1.0 + 0.1 * fade)
            height += (lum[:, 0] - lum.mean()) * 0.0005
            rough = (0.74 + 0.1 * np.clip(rel[:, 0] - 0.8, 0, 1)).astype(np.float32)
            # Creased wear: lighter, rougher on the ridges of the folds (from the curvature-ish height of the photo).
            ribs = rib > 0.5
            knit = 0.0004 * np.sin(2 * np.pi * bs / 0.004)
            height = np.where(ribs, knit, height)
            alb = np.where(ribs[:, None], colour * 1.15 * (0.85 + 0.15 * (np.sin(2 * np.pi * bs / 0.004) * 0.5 + 0.5))[:, None], alb)
            rough = np.where(ribs, 0.92, rough)
            # Rib bands meet the leather at a seam with a stitch line.
            band_edge = np.where(ribs, 0, 1)
            st = stitches(edge - 0.057, bs) * ((bt == BT["hem"]) | (bt == BT["cuff"]))
            # The zip: teeth and tape down each front edge.
            zip_m = (bt == BT["opening"]) & ~inner
            teeth = zip_m & (edge < 0.0045)
            tape = zip_m & (edge >= 0.0045) & (edge < 0.011)
            tooth = (np.sin(2 * np.pi * bs / 0.0032) > 0).astype(np.float32)
            alb = np.where(teeth[:, None], np.array([0.42, 0.41, 0.38]) * (0.6 + 0.4 * tooth[:, None]), alb)
            metal = np.where(teeth, 1.0, metal)
            rough = np.where(teeth, 0.3, rough)
            height = np.where(teeth, 0.0006 * tooth, height)
            alb = np.where(tape[:, None], np.array([0.02, 0.02, 0.022]), alb)
            rough = np.where(tape, 0.85, rough)
            st = np.maximum(st, stitches(edge - 0.013, bs) * zip_m)
            # Slash pockets: a welt on each front panel above the hem band.
            hem = waist - 0.045
            for sx in ((1, -1) if not fleece else ()):
                p0 = np.array([0.105 * sx, hem + 0.07]); p1 = np.array([0.075 * sx, hem + 0.2])
                d = p1 - p0
                L = np.linalg.norm(d)
                dd = d / L
                rel2 = np.stack([x, y], -1) - p0
                t = rel2 @ dd
                perp = rel2 @ np.array([-dd[1], dd[0]])
                on = (z > 0.02) & (t > 0) & (t < L) & ~inner
                welt = on & (np.abs(perp) < 0.008)
                height += np.where(welt, 0.0009, 0) - np.where(on & (np.abs(perp - 0.009 * sx) < 0.0012), 0.0008, 0)
                st = np.maximum(st, np.where(on, stitches(np.abs(perp) - 0.0075, t), 0))
            height += 0.0002 * st
            alb *= (1 - 0.25 * st)[:, None]
            # The lining: a dark charcoal quilted lining (matte, like the shell).
            quilt = 0.0006 * (np.abs(np.sin(2 * np.pi * (x + y) / 0.07)) + np.abs(np.sin(2 * np.pi * (x - y) / 0.07)))
            if fleece:  # the brushed loopback inside, the outside matte
                quilt = 0.0 * quilt
                rough = np.where(inner, 0.95, np.maximum(rough, 0.86))
                alb = np.where(inner[:, None], np.array([0.6, 0.6, 0.58]) ** 2.2 * (0.9 + 0.2 * rel), alb)
            else:
                alb = np.where(inner[:, None], np.array([0.055, 0.055, 0.06]) * (1 + 3 * quilt)[:, None], alb)
                rough = np.where(inner, 0.72, rough)
            height = np.where(inner, -quilt, height)
            metal = np.where(inner, 0, metal)
        elif kind == "jeans":
            twill = g.get("fabric") == "twill"  # chinos and shorts: cotton twill, no indigo fades
            ph = triplanar(photos["stretch_poplin" if twill else "denim_fabric"], pos, nrm, 0.14 if twill else 0.18)
            lum = ph.mean(axis=-1, keepdims=True)
            rel = lum / max(float(lum.mean()), 1e-3)
            # Fades: lighter on the thigh fronts, the knees, the seat; whiskers from the crotch.
            front = np.clip(np.cos(ang), 0, 1)
            back = np.clip(-np.cos(ang), 0, 1)
            knee = J["l-knee"][1]
            fade = 0.35 * front * np.exp(-((y - (waist - 0.3)) / 0.16) ** 2) + 0.3 * front * np.exp(-((y - knee) / 0.07) ** 2)
            fade += 0.25 * (z < 0) * np.exp(-((y - (waist - 0.15)) / 0.08) ** 2) * (np.abs(x) > 0.03)
            whisk = front * np.exp(-((y - (waist - 0.16)) / 0.05) ** 2) * np.clip(np.sin(2 * np.pi * (y + np.abs(x) * 0.8) / 0.03), 0, 1) ** 3
            honey = back * np.exp(-((y - knee) / 0.045) ** 2) * np.clip(np.sin(2 * np.pi * y / 0.022), 0, 1) ** 3
            fade += 0.3 * whisk + 0.3 * honey
            fade *= 0.75 + 0.5 * (rel[:, 0] - 0.5)
            if twill:
                fade *= 0.0
                whisk *= 0.0
                honey *= 0.0
            faded = np.array([0.55, 0.62, 0.74], np.float32) ** 2.2
            base = colour * (0.7 + 0.55 * rel)
            alb = base * (1 - fade[:, None]) + faded * (0.7 + 0.5 * rel) * fade[:, None]
            height += (lum[:, 0] - lum.mean()) * 0.0008 + 0.0004 * (whisk + honey)
            thread = np.array([0.78, 0.5, 0.18], np.float32) ** 2.2 if not twill else colour * 0.8
            st = np.zeros(n, np.float32)
            band = rib > 0.5
            st = np.maximum(st, (bt == BT["waist"]) * np.maximum(stitches(edge - 0.003, bs), stitches(edge - 0.036, bs)))
            height += np.where((bt == BT["waist"]) & (np.abs(edge - 0.038) < 0.0012), -0.0006, 0)
            st = np.maximum(st, (bt == BT["hem"]) * np.maximum(stitches(edge - 0.012, bs), stitches(edge - 0.018, bs)))
            # Side and inside seams: double stitch lines.
            leg = T["part"][m] > 2.5
            for a0 in (np.pi / 2, -np.pi / 2):
                da = np.angle(np.exp(1j * (ang - a0)))
                r = 0.055
                st = np.maximum(st, leg * np.maximum(stitches(da * r - 0.002, la), stitches(da * r + 0.002, la)))
                height += np.where(leg & (np.abs(da * r) < 0.0025), 0.0004, 0)
            # Back pockets (pentagons) and the yoke.
            for sx in (1, -1):
                cx = 0.085 * sx
                top, bot = waist - 0.085, waist - 0.235
                rx = np.abs(x - cx)
                inside = (z < 0) & (y < top) & (y > bot) & (rx < 0.07 - 0.25 * np.clip((top - 0.12 - y), 0, 1))
                edge_p = (z < 0) & (y < top + 0.003) & (y > bot - 0.03)
                halfw = 0.07 - np.clip((top - 0.11 - y) / 0.04, 0, 1) * 0.07
                dpk = np.minimum(np.abs(rx - halfw), np.abs(y - top))
                st = np.maximum(st, edge_p * (rx < 0.072) * np.maximum(stitches(dpk - 0.002, y + x), stitches(dpk - 0.0055, y + x)))
                height += np.where(inside, 0.0007, 0)
                alb = np.where(inside[:, None], alb * 0.93, alb)
                # Front pocket openings: a curve from the waistband down to the side seam.
                cxp = 0.12 * sx
                yp = waist - 0.04 - 0.09 * np.clip((np.abs(x) - 0.07) / 0.06, 0, 1) ** 0.5 * 0
                dcurve = np.hypot(np.abs(x) - 0.15, y - (waist - 0.04)) - 0.085
                fr = (z > 0) & (np.abs(x) > 0.06) & (y > waist - 0.13) & (y < waist - 0.036)
                st = np.maximum(st, fr * np.maximum(stitches(dcurve, y), stitches(dcurve - 0.004, y)))
                height += np.where(fr & (np.abs(dcurve + 0.002) < 0.0015), -0.0008, 0)
            # The fly: a J of stitching left of centre.
            fly = (z > 0) & (y > waist - 0.2) & (y < waist - 0.036)
            dj = np.where(y > waist - 0.17, np.abs(x * lsign + 0.032), np.hypot(x * lsign, y - (waist - 0.17)) - 0.032)
            st = np.maximum(st, fly * (x * lsign < 0.005) * stitches(dj, y))
            height += np.where(fly & (np.abs(x) < 0.0015), -0.0007, 0)
            # Belt loops.
            for a0 in (0.55, -0.55, 1.6, -1.6, 3.14):
                da = np.angle(np.exp(1j * (ang - a0))) * 0.17
                loop = band & (np.abs(da) < 0.006) & (np.abs(y - (waist - 0.019)) < 0.02)
                height += np.where(loop, 0.0012, 0)
                alb = np.where(loop[:, None], alb * 1.08, alb)
            alb = alb * (1 - st[:, None]) + thread * st[:, None]
            height += 0.00025 * st
            rough = np.full(n, 0.86, np.float32)
            alb = np.where(inner[:, None], np.array([0.5, 0.55, 0.62]) ** 2.2 * (0.8 + 0.4 * rel), alb)
        elif kind == "trainers":
            ph = triplanar(photos["brown_leather"], pos, nrm, 0.25)
            lum = ph.mean(axis=-1, keepdims=True)
            rel = lum / max(float(lum.mean()), 1e-3)
            t, a = T["shoe_t"][m], T["shoe_a"][m]
            # Off-white grained leather, worn: grain from the photo, a little
            # street grime toward the sole, creases across the toe where it flexes.
            grime = np.clip(1.0 - (y - 0.01) / 0.05, 0, 1)
            crease = (t > 0.68) & (t < 0.82) & (np.sin(2 * np.pi * t / 0.025 + a * 3.0) > 0.7)
            alb = colour * (0.8 + 0.2 * rel) * (1.0 - 0.12 * grime)[:, None] * np.where(crease, 0.9, 1.0)[:, None]
            height += (lum[:, 0] - lum.mean()) * 0.0007 - np.where(crease, 0.0004, 0)
            rough = np.full(n, 0.62, np.float32)
            upper = sole < 0.5
            topc = np.minimum(a, 1 - a)        # 0 on top .. 0.5 underneath
            # Toe cap seam and perforations.
            st = upper * stitches(t - 0.8, a, width=0.0012, pitch=0.004) * 0.0 + upper * stitches((t - 0.8) * 0.28, a * 0.3)
            perf = upper & (t > 0.83) & (topc < 0.22)
            dots = ((np.sin(2 * np.pi * t * 0.28 / 0.006) > 0.6) & (np.sin(2 * np.pi * a * 0.3 / 0.006) > 0.6))
            height += np.where(perf & dots, -0.0007, 0)
            alb = np.where((perf & dots)[:, None], alb * 0.6, alb)
            # A side stripe of grey suede, from the heel to the laces (an original design).
            stripe_c = 0.62 - 0.35 * t
            side = upper & (topc > 0.12) & (topc < 0.35) & (t > 0.18) & (t < 0.7)
            sd = np.abs(topc - (0.22 + 0.06 * np.sin(t * 6)))
            stripe = side & (sd < 0.045 * (1 - np.clip((t - 0.55) / 0.15, 0, 1)) + 0.005)
            alb = np.where(stripe[:, None], np.array([0.12, 0.12, 0.13]), alb)
            rough = np.where(stripe, 0.9, rough)
            # Laces across the throat, eyelets either side.
            lacing = upper & (t > 0.4) & (t < 0.68) & (topc < 0.06)
            bars = np.abs(np.sin(2 * np.pi * t * 0.28 / 0.011)) > 0.55
            height += np.where(lacing & bars, 0.0018, 0)
            alb = np.where((lacing & bars)[:, None], np.array([0.95, 0.95, 0.93]), np.where(lacing[:, None], alb * 0.8, alb))
            # Sole: an off-white cupsole with a stitched-look groove; the outsole a grey rubber tread.
            mid = sole > 0.5
            out = sole > 1.5
            alb = np.where(mid[:, None], np.array([0.9, 0.88, 0.82]), alb)
            rough = np.where(mid, 0.7, rough)
            height += np.where(mid & ~out & (np.abs(y - 0.0) < 0.0008), -0.0006, 0)
            tread = 0.0015 * (np.sin(2 * np.pi * (x + z) / 0.008) > 0)
            alb = np.where(out[:, None], np.array([0.18, 0.18, 0.18]), alb)
            height = np.where(out, tread, height)
            rough = np.where(out, 0.95, rough)
            height += 0.0002 * st
            alb = np.where(inner[:, None], np.array([0.3, 0.3, 0.32]), alb)
        else:
            alb = np.tile(colour, (n, 1))
        return np.clip(alb, 0, 1), np.clip(rough, 0.05, 1), height, metal

    painted = any(g["kind"] != "import" for g in ward)
    if painted and not args.textures:
        raise SystemExit("--textures is needed for the painted garments")
    photos = {k: load_photo(k) for k in ("cotton_jersey", "denim_fabric", "brown_leather", "bi_stretch")} if painted else {}
    for k in ("stretch_poplin", "poly_wool_herringbone"):  # the cotton twill/poplin and wool of the street wardrobe
        if painted and any(g.get("fabric") in ("twill", "poplin", "wool") for g in ward):
            photos[k] = load_photo(k)

    def bake_atlas(aname, members):
        size = args.size
        copies = []
        for gi, (g, ob) in enumerate(members):
            c = ob.copy()
            c.data = ob.data.copy()
            scene.collection.objects.link(c)
            me = c.data
            mi = np.zeros(len(me.polygons), np.int32)
            me.polygons.foreach_get("material_index", mi)
            for nm, vals in (("inner", (mi == 1).astype(np.float32)), ("rim", (mi == 2).astype(np.float32)),
                             ("gid", np.full(len(mi), ward.index(g), np.float32))):
                a = me.attributes.get(nm) or me.attributes.new(nm, "FLOAT", "FACE")
                a.data.foreach_set("value", vals)
            for nm in ("sole", "shoe_t", "shoe_a"):
                if nm not in me.attributes:
                    me.attributes.new(nm, "FLOAT", "FACE" if nm == "sole" else "POINT")
            copies.append(c)
        for o in scene.objects:
            o.select_set(o in copies)
        bpy.context.view_layer.objects.active = copies[0]
        bpy.ops.object.join()
        A = copies[0]
        A.name = "atlas_" + aname
        me = A.data
        me.materials.clear()
        # UVs: the cut garments keep the body's layout; collars, rims and the
        # trainers get their own unwrap; linings half the texel density.
        inner = np.zeros(len(me.polygons), np.float32)
        me.attributes["inner"].data.foreach_get("value", inner)
        fix = np.zeros(len(me.polygons), np.float32)
        if "uvfix" in me.attributes:
            me.attributes["uvfix"].data.foreach_get("value", fix)
        rim = np.zeros(len(me.polygons), np.float32)
        me.attributes["rim"].data.foreach_get("value", rim)
        shoe = np.zeros(len(me.polygons), np.float32)
        me.attributes["gid"].data.foreach_get("value", shoe)
        shoe = np.isin(np.round(shoe), [ward.index(g) for g, _o in members if g["kind"] == "trainers"])
        sel = (fix > 0.5) | (rim > 0.5) | shoe
        me.polygons.foreach_set("select", sel)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.object.mode_set(mode="OBJECT")
        me.polygons.foreach_set("select", sel)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.002, scale_to_bounds=False)
        bpy.ops.object.mode_set(mode="OBJECT")
        uv = np.zeros(len(me.loops) * 2)
        me.uv_layers.active.data.foreach_get("uv", uv)
        uv = uv.reshape(-1, 2)
        ls = np.zeros(len(me.polygons), np.int32); lt = np.zeros(len(me.polygons), np.int32)
        me.polygons.foreach_get("loop_start", ls); me.polygons.foreach_get("loop_total", lt)
        loop_inner = np.repeat(inner, lt) > 0.5
        uv[loop_inner] *= 0.5
        me.uv_layers.active.data.foreach_set("uv", uv.reshape(-1))
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.select_all(action="SELECT")
        bpy.ops.uv.pack_islands(rotate=True, margin=0.003)
        bpy.ops.object.mode_set(mode="OBJECT")
        log("atlas", aname, len(me.polygons), "faces")

        mat = bpy.data.materials.new("bake_" + aname)
        mat.use_nodes = True
        nt = mat.node_tree
        for nd in list(nt.nodes):
            nt.nodes.remove(nd)
        outn = nt.nodes.new("ShaderNodeOutputMaterial")
        emit = nt.nodes.new("ShaderNodeEmission")
        nt.links.new(emit.outputs[0], outn.inputs["Surface"])
        imgn = nt.nodes.new("ShaderNodeTexImage")
        nt.nodes.active = imgn
        me.materials.append(mat)
        select_only(A)
        bk = scene.render.bake
        bk.use_selected_to_active = False
        bk.margin = 6
        bk.margin_type = "EXTEND"
        scene.cycles.samples = 1

        def emit_bake(key, sources):
            comb = nt.nodes.new("ShaderNodeCombineXYZ")
            if all(x is None for x in sources):
                for k in range(3):
                    comb.inputs[k].default_value = 1.0
            for k, src in enumerate(sources):
                if src is None:
                    continue
                if src in ("Position", "Normal"):
                    geo = nt.nodes.new("ShaderNodeNewGeometry")
                    nt.links.new(geo.outputs[src], emit.inputs["Color"])
                    break
                at = nt.nodes.new("ShaderNodeAttribute")
                at.attribute_type = "GEOMETRY"
                at.attribute_name = src
                nt.links.new(at.outputs["Fac"], comb.inputs[k])
            else:
                nt.links.new(comb.outputs[0], emit.inputs["Color"])
            img = bpy.data.images.new("%s_%s" % (aname, key), size, size, alpha=False, float_buffer=True)
            img.colorspace_settings.name = "Non-Color"
            imgn.image = img
            bpy.ops.object.bake(type="EMIT")
            a = np.empty(size * size * 4, np.float32)
            img.pixels.foreach_get(a)
            return a.reshape(size, size, 4)[..., :3]

        ts = time.time()
        T = {}
        T["pos"] = emit_bake("pos", ["Position"])
        T["nrm"] = emit_bake("nrm", ["Normal"])
        a1 = emit_bake("a1", ["edge", "bs", "btype"])
        a2 = emit_bake("a2", ["part", "la", "ang"])
        a3 = emit_bake("a3", ["rib", "inner", "sole"])
        a4 = emit_bake("a4", ["gid", "shoe_t", "shoe_a"])
        valid = emit_bake("valid", [None, None, None])
        T.update(edge=a1[..., 0], bs=a1[..., 1], btype=a1[..., 2], part=a2[..., 0], la=a2[..., 1], ang=a2[..., 2],
                 rib=a3[..., 0], inner=a3[..., 1], sole=a3[..., 2], gid=a4[..., 0], shoe_t=a4[..., 1], shoe_a=a4[..., 2])
        log("attribute maps %.0f s" % (time.time() - ts))
        alb = np.zeros((size, size, 3), np.float32)
        rough = np.full((size, size), 0.8, np.float32)
        height = np.zeros((size, size), np.float32)
        metal = np.zeros((size, size), np.float32)
        gid = np.round(T["gid"]).astype(int)
        for g, _ob in members:
            msk = gid == ward.index(g)
            a, r, h, mt = paint(g["kind"], g, msk, T)
            alb[msk], rough[msk], height[msk], metal[msk] = a, r, h, mt

        # The final material: the painted maps, heights as bump; bake its normals and AO.
        for nd in list(nt.nodes):
            nt.nodes.remove(nd)
        outn = nt.nodes.new("ShaderNodeOutputMaterial")
        bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
        nt.links.new(bsdf.outputs[0], outn.inputs["Surface"])

        def float_image(nm, arr):
            img = bpy.data.images.new(nm, size, size, alpha=False, float_buffer=True)
            img.colorspace_settings.name = "Non-Color"
            rgba = np.ones((size, size, 4), np.float32)
            if arr.ndim == 2:
                rgba[..., 0] = rgba[..., 1] = rgba[..., 2] = arr
            else:
                rgba[..., :3] = arr
            img.pixels.foreach_set(rgba.reshape(-1))
            node = nt.nodes.new("ShaderNodeTexImage")
            node.image = img
            node.interpolation = "Linear"
            return node

        hmin = float(height.min())
        hn = float_image("h_" + aname, (height - hmin) * 1000.0)  # millimetres
        bump = nt.nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 1.0
        bump.inputs["Distance"].default_value = 0.001
        nt.links.new(hn.outputs["Color"], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        target = nt.nodes.new("ShaderNodeTexImage")
        nt.nodes.active = target
        # AO sees the body and every other garment, not this atlas's originals (they sit in the same place).
        for g, ob in members:
            ob.hide_render = True
        out_maps = {}
        for kind, kw, samples in (("normal", dict(type="NORMAL", normal_space="TANGENT"), 1), ("ao", dict(type="AO"), args.ao_samples)):
            img = bpy.data.images.new("%s_%s_out" % (aname, kind), size, size, alpha=False, float_buffer=True)
            img.colorspace_settings.name = "Non-Color"
            target.image = img
            scene.cycles.samples = samples
            ts = time.time()
            bpy.ops.object.bake(**kw)
            log("baked", aname, kind, "%.0f s" % (time.time() - ts))
            a = np.empty(size * size * 4, np.float32)
            img.pixels.foreach_get(a)
            out_maps[kind] = a.reshape(size, size, 4)[..., :3]
        for g, ob in members:
            ob.hide_render = False
        A.hide_render = True
        # For the preview: the atlas object shows its own finished maps.
        an = float_image("alb_" + aname, alb)
        nt.links.new(an.outputs["Color"], bsdf.inputs["Base Color"])
        rn = float_image("rough_" + aname, rough)
        nt.links.new(rn.outputs["Color"], bsdf.inputs["Roughness"])
        mn = float_image("metal_" + aname, metal)
        nt.links.new(mn.outputs["Color"], bsdf.inputs["Metallic"])

        def save(arr, fn):
            a = np.clip(arr[::-1], 0, 1)
            Image.fromarray((a * 255 + 0.5).astype(np.uint8)).save(os.path.join(args.out, fn), quality=92, subsampling=0)

        srgb = np.where(alb <= 0.0031308, alb * 12.92, 1.055 * np.power(np.maximum(alb, 0), 1 / 2.4) - 0.055)
        ao = out_maps["ao"][..., 0]
        arm = np.stack([0.3 + 0.7 * ao, rough, metal], -1)
        files = ("wardrobe_%s_albedo.jpg" % aname, "wardrobe_%s_normal.jpg" % aname, "wardrobe_%s_arm.jpg" % aname)
        save(srgb, files[0])
        save(out_maps["normal"], files[1])
        save(arm, files[2])
        if os.environ.get("CHAR_DEBUG"):
            save(T["valid"] if "valid" in T else valid, "debug_%s_valid.jpg" % aname)
        return A, files

    # --- Garments made elsewhere (kind "import") ---
    # A finished garment from another tool (e.g. a MakeHuman/MPFB clothes
    # proxy on a character built there): its mesh as it sits on this body,
    # its UVs and its own maps. It is already fitted, so it isn't cut, draped
    # or detailed here; it is anchored to the body and written like the rest.
    src = np.load(args.source) if args.source else None

    def import_garment(g):
        if src is None:
            raise SystemExit("garment %s: kind import needs --source" % g["name"])
        k = g["mesh"]
        co, tris, tl, uv = src[k + "_co"], src[k + "_tris"], src[k + "_tl"], src[k + "_uv"]
        me = bpy.data.meshes.new(g["name"])
        me.from_pydata([tuple(p) for p in co.astype(float)], [], [tuple(int(i) for i in t) for t in tris])
        me.update()
        uvl = me.uv_layers.new(name="UVMap")
        uvl.data.foreach_set("uv", uv[tl].reshape(-1).astype(np.float32))
        for poly in me.polygons:
            poly.use_smooth = True
        me.update()
        ob = bpy.data.objects.new(g["name"], me)
        scene.collection.objects.link(ob)
        log("imported", g["name"], len(co), "vertices", len(tris), "triangles")
        return ob

    def import_atlas(aname, members):
        """The garment's own maps (resized to the atlas size) and an AO bake on its own UVs."""
        if len(members) != 1:
            raise SystemExit("atlas %s: an imported garment gets an atlas of its own" % aname)
        g, ob = members[0]
        size = args.size
        A = ob.copy()
        A.data = ob.data.copy()
        A.name = "atlas_" + aname
        scene.collection.objects.link(A)
        me = A.data
        gid = me.attributes.new("gid", "FLOAT", "FACE")
        gid.data.foreach_set("value", np.full(len(me.polygons), ward.index(g), np.float32))
        part, _la, _ang = body_parts(get_co(me))
        if g.get("like") == "trainers":
            part = np.where(get_co(me)[:, 0] * lsign > 0, 5, 6)
        pa = me.attributes.new("part", "FLOAT", "POINT")
        pa.data.foreach_set("value", part.astype(np.float32))
        folder = args.source_textures or "."

        def load(fn, srgb):
            im = Image.open(os.path.join(folder, fn)).convert("RGB")
            if im.size != (size, size):
                im = im.resize((size, size), Image.LANCZOS)
            return im

        alb = load(g["albedo"], True)
        nrm = load(g["normal"], False) if g.get("normal") else Image.new("RGB", (size, size), (128, 128, 255))
        # AO from the body and the other garments, on the garment's own UVs.
        mat = bpy.data.materials.new("bake_" + aname)
        mat.use_nodes = True
        nt = mat.node_tree
        target = nt.nodes.new("ShaderNodeTexImage")
        nt.nodes.active = target
        me.materials.clear()
        me.materials.append(mat)
        img = bpy.data.images.new("%s_ao" % aname, size, size, alpha=False, float_buffer=True)
        img.colorspace_settings.name = "Non-Color"
        target.image = img
        select_only(A)
        bk = scene.render.bake
        bk.use_selected_to_active = False
        bk.margin = 6
        bk.margin_type = "EXTEND"
        ob.hide_render = True
        scene.cycles.samples = args.ao_samples
        ts = time.time()
        bpy.ops.object.bake(type="AO")
        ob.hide_render = False
        A.hide_render = True
        log("baked", aname, "ao", "%.0f s" % (time.time() - ts))
        a = np.empty(size * size * 4, np.float32)
        img.pixels.foreach_get(a)
        ao = a.reshape(size, size, 4)[::-1, :, 0]  # image rows top down
        # Roughness: the garment's, a little rougher in the darker weave.
        lum = np.asarray(alb, np.float32).mean(axis=2) / 255.0
        rough = np.clip(g.get("roughness", 0.8) + (0.35 - lum) * 0.08, 0.3, 1.0)
        arm = np.stack([0.3 + 0.7 * np.clip(ao, 0, 1), rough, np.zeros_like(rough)], -1)
        files = ("wardrobe_%s_albedo.jpg" % aname, "wardrobe_%s_normal.jpg" % aname, "wardrobe_%s_arm.jpg" % aname)
        alb.save(os.path.join(args.out, files[0]), quality=92, subsampling=0)
        nrm.save(os.path.join(args.out, files[1]), quality=92, subsampling=0)
        Image.fromarray((np.clip(arm, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(args.out, files[2]), quality=92, subsampling=0)
        return A, files

    def write_garments(garments, atlas_files):
        """One .garment file per garment, plus the pack's wardrobe lines."""
        # Per garment: a BVH of its final surface, for covering tests.
        bvhs = {}
        for g, ob in garments:
            me = ob.data
            co = get_co(me)
            bvhs[g["name"]] = BVHTree.FromPolygons([tuple(p) for p in co], [tuple(p.vertices) for p in me.polygons])
        part_bvh = {}
        part_rows = {}
        for pt in range(7):
            rows = np.nonzero(tri_part == pt)[0]
            part_rows[pt] = rows
            part_bvh[pt] = BVHTree.FromPolygons([tuple(p - shift) for p in P], [tuple(btris[r, 1:]) for r in rows])

        def covered_by(points, dirs, skip):
            """Bitmask of garments that every one of these rays hits within 8 cm."""
            mask = 0
            for gi, g in enumerate(ward):
                if g["name"] == skip or g["name"] not in bvhs:
                    continue
                ok = True
                for p, d in zip(points, dirs):
                    hit = bvhs[g["name"]].ray_cast(mathutils.Vector(p + d * 0.0005), mathutils.Vector(d), 0.08)
                    if hit[0] is None:
                        ok = False
                        break
                if ok:
                    mask |= 1 << gi
            return mask

        def looseness(g, p):
            """How free this bit of cloth is to swing in the game (0 held by the body .. 1 free)."""
            loc, _n, _i, d = bvh_body.find_nearest(mathutils.Vector(p))
            d = d if d is not None else 0.0
            k, y = g.get("like", g["kind"]), p[1]
            sm = lambda a, b, x: float(np.clip((x - a) / (b - a), 0, 1))
            if k == "bomber":
                return sm(0.012, 0.04, d) * sm(neck - 0.12, neck - 0.35, y)
            if k == "hoodie":  # the hood and the open front hang free; the rest is held a little
                return max(sm(0.015, 0.05, d) * sm(neck - 0.1, neck - 0.3, y), 0.8 * sm(0.02, 0.06, d) * sm(neck - 0.04, neck + 0.04, y))
            if k == "tee":
                return 0.5 * sm(0.006, 0.025, d) * sm(neck - 0.2, waist, y)
            if k == "jeans":
                return sm(0.008, 0.03, d) * sm(J["l-knee"][1], J["l-ankle"][1], y)
            return 0.0

        def outward(p):
            loc, nor, _i, _d = bvh_body.find_nearest(mathutils.Vector(p))
            return np.array(nor) if nor is not None else np.array([0, 1.0, 0])

        # Body faces each garment hides.
        hides = {g["name"]: [] for g, _ob in garments}
        for f in body:
            vs = [v for v, _t in f[1]]
            pts = Pm[vs]
            c = pts.mean(axis=0)
            pts = np.vstack([c, c + (pts - c) * 0.8])
            nrm = np.cross(pts[2] - pts[1], pts[3] - pts[1])
            nl = np.linalg.norm(nrm)
            d = nrm / nl if nl > 0 else np.array([0, 1.0, 0])
            mask = covered_by(pts, [d] * len(pts), None)
            for gi, g in enumerate(ward):
                if mask & (1 << gi):
                    hides[g["name"]].append(f[2])
        for g, ob in garments:
            if g.get("like", g["kind"]) == "trainers":  # everything of the foot under the shoe
                feet = regions[g["name"]] if regions[g["name"]] else range(len(body))
                hides[g["name"]] = sorted(set(hides[g["name"]]) | {body[fi][2] for fi in feet
                                                                     if Pm[[v for v, _t in body[fi][1]], 1].max() < 0.07})
        lines_out = []
        for aname, (A, files) in atlas_files.items():
            me = A.data
            co = get_co(me)
            gid = np.zeros(len(me.polygons), np.float32)
            me.attributes["gid"].data.foreach_get("value", gid)
            partv = np.zeros(len(me.vertices), np.float32)
            me.attributes["part"].data.foreach_get("value", partv)
            me.calc_loop_triangles()
            cn = np.zeros(len(me.loops) * 3, np.float32)
            me.corner_normals.foreach_get("vector", cn) if hasattr(me, "corner_normals") else None
            cn = cn.reshape(-1, 3)
            uv = np.zeros(len(me.loops) * 2)
            me.uv_layers.active.data.foreach_get("uv", uv)
            uv = uv.reshape(-1, 2)
            lv = np.zeros(len(me.loops), np.int32)
            me.loops.foreach_get("vertex_index", lv)
            for g, ob in garments:
                if g.get("atlas", "top") != aname:
                    continue
                gi = ward.index(g)
                vid = {}
                vlines, tlines = [], []
                ts = time.time()
                for lt in me.loop_triangles:
                    if int(round(gid[lt.polygon_index])) != gi:
                        continue
                    ids = []
                    for l in lt.loops:
                        v = lv[l]
                        key = (v, round(uv[l, 0], 5), round(uv[l, 1], 5), tuple(np.round(cn[l], 3)))
                        if key not in vid:
                            p = co[v]
                            pt = int(round(partv[v]))
                            if g.get("like", g["kind"]) == "trainers":
                                pt = 5 if p[0] * lsign > 0 else 6
                            loc, _n, idx, _d = part_bvh[pt].find_nearest(mathutils.Vector(p))
                            row = part_rows[pt][idx]
                            a, b, c = (np.array(bverts[i]) for i in btris[row, 1:])
                            w = barycentric(np.array(loc), a, b, c)
                            vid[key] = len(vlines)
                            vlines.append("v %.5f %.5f %.5f %.4f %.4f %.4f %.5f %.5f %d %d %d %.4f %.4f %.4f %.3f" % (
                                p[0] * 10, (p[1] + minY) * 10, p[2] * 10, cn[l, 0], cn[l, 1], cn[l, 2], uv[l, 0], uv[l, 1],
                                btris[row, 1], btris[row, 2], btris[row, 3], w[0], w[1], w[2], looseness(g, p)))
                        ids.append(vid[key])
                    pts = co[[lv[l] for l in lt.loops]]
                    c = pts.mean(axis=0)
                    pts = np.vstack([c, c + (pts - c) * 0.75])
                    d = outward(c)
                    mask = covered_by(pts, [d] * len(pts), g["name"])
                    tlines.append("t %d %d %d %d" % (ids[0], ids[1], ids[2], mask))
                fn = "%s.garment" % g["name"]
                with open(os.path.join(args.out, fn), "w") as f:
                    f.write("# Redline garment, made by tools/characters/build_wardrobe.py from %s.json. Do not edit by hand.\n" % name)
                    if g.get("credit"):
                        f.write("# %s\n" % g["credit"])
                    f.write("# v: position (base-mesh units), normal, uv, the body triangle it rides on (3 vertices) and where on it\n")
                    f.write("# t: three vertices, then a bitmask of the wardrobe's garments (spec order) that cover it\n")
                    f.write("garment %s %s %s %d\n" % (g["name"], g.get("like", g["kind"]), aname, gi))
                    f.write("\n".join(vlines) + "\n")
                    f.write("\n".join(tlines) + "\n")
                    hs = hides[g["name"]]
                    for k in range(0, len(hs), 24):
                        f.write("hide %s\n" % " ".join(str(x) for x in hs[k:k + 24]))
                log("  %s: %d vertices, %d triangles, hides %d body faces (%.0f s)" % (g["name"], len(vlines), len(tlines),
                                                                                       len(hides[g["name"]]), time.time() - ts))
                lines_out.append("garment %s %s\n" % (g["name"], fn))
            lines_out.append("wardrobe %s %s %s %s\n" % (aname, *files))
        # Into the pack file (replacing any earlier wardrobe lines).
        cpath = os.path.join(args.out, name + ".char")
        keep = [l for l in open(cpath) if not l.startswith(("garment ", "wardrobe "))]
        with open(cpath, "w") as f:
            f.writelines(keep + lines_out)

    garments = []
    colliders = [bob]
    for g in ward:
        gname, kind = g["name"], g["kind"]
        if kind == "trainers":
            garments.append((g, build_trainers(g)))
            colliders.append(garments[-1][1])
            continue
        if kind == "import":
            garments.append((g, import_garment(g)))
            continue
        fis = regions[gname]
        used = sorted({v for fi in fis for v, _t in body[fi][1]})
        remap = {v: i for i, v in enumerate(used)}
        me = bpy.data.meshes.new(gname)
        snap = snapped_positions(gname, fis)
        me.from_pydata([tuple(snap[v]) if v in snap else bverts[v] for v in used], [], [[remap[v] for v, _t in body[fi][1]] for fi in fis])
        me.update()
        # The body's own UV layout (MakeHuman's islands: torso, arms, legs) carries over.
        uvl = me.uv_layers.new(name="UVMap")
        flat = [VT[t] for fi in fis for _v, t in body[fi][1]]
        uvl.data.foreach_set("uv", np.array(flat, np.float32).reshape(-1))
        bm = bmesh.new()
        bm.from_mesh(me)
        # Drop slivers: faces hanging on by one edge make the cloth flap.
        for _ in range(2):
            loose = [f for f in bm.faces if sum(1 for e in f.edges if len(e.link_faces) > 1) <= 1]
            bmesh.ops.delete(bm, geom=loose, context="FACES")
        if g.get("subdivide", 1):
            bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=g.get("subdivide", 1), use_grid_fill=True, smooth=0.0)
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
        bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=0.0005)
        bm.to_mesh(me)
        bm.free()
        ob = bpy.data.objects.new(gname, me)
        scene.collection.objects.link(ob)
        co = get_co(me)
        part, limb_a, limb_ang = body_parts(co)
        y = co[:, 1]
        arm = (part == 1) | (part == 2)
        cuff_a = cuff_along(co, part)
        # Ease: how far the cloth stands off the skin.
        e0 = g.get("ease", 0.006)
        hem = waist - 0.045
        if kind == "jeans":
            knee = J["l-knee"][1]
            t = np.clip((knee + 0.05 - y) / (knee + 0.05 - J["l-ankle"][1]), 0, 1)  # straight leg: looser toward the hem
            ease = e0 + g.get("leg_ease", 0.02) * t ** 1.3 + np.clip((waist - 0.12 - y) / 0.25, 0, 1) * 0.004 * (1 - t)
            if g.get("hem_at") == "knee":  # shorts: a loose leg opening, not a tight cut-off
                ease = ease + g.get("leg_ease", 0.016) * np.clip((waist - 0.18 - y) / 0.12, 0, 1)
            ease = np.where(y > waist - 0.05, 0.003, ease)
        elif kind == "bomber":
            # A blouson: roomy above a rib hem band that grips the waist; full
            # sleeves gathered into rib cuffs.
            band = np.clip((y - hem) / 0.05, 0, 1)
            ease = 0.008 + (e0 - 0.008) * band + 0.010 * np.clip((y - hem - 0.05) / 0.08, 0, 1) * np.clip((neck - 0.12 - y) / 0.1, 0, 1)
            ease = np.where(arm, 0.006 + (e0 + 0.004 - 0.006) * np.clip((0.83 - cuff_a) / 0.08, 0, 1), ease)
        elif kind == "trainers":
            ease = np.full(len(co), 0.0)
        else:
            ease = np.full(len(co), e0)
        ease = ease + coarse_folds(kind, co, part, limb_a, limb_ang, cuff_a, g)
        co = body_normal_offset(co, np.maximum(ease, 0.002 if kind != "trainers" else 0.0))
        set_co(me, co)
        # Pin group: where the garment hangs from.
        vg = ob.vertex_groups.new(name="pin")
        if kind == "jeans":
            pin = y > waist - 0.06
        elif kind == "tee":
            pin = (y > neck - 0.16)
        elif kind == "bomber":
            pin = (y > neck - 0.13)
        else:
            pin = np.ones(len(co), bool)
        for i in np.nonzero(pin)[0]:
            vg.add([int(i)], 1.0, "REPLACE")
        garments.append((g, ob))

        if kind != "trainers" and not args.no_sim:
            cl = ob.modifiers.new("cloth", "CLOTH")
            s = cl.settings
            s.quality = 8
            s.mass = g.get("mass", 0.3)
            s.tension_stiffness = s.compression_stiffness = g.get("stiff", 15)
            s.shear_stiffness = g.get("stiff", 15) * 0.5
            s.bending_stiffness = g.get("bend", 0.5)
            s.air_damping = 2.0
            s.vertex_group_mass = "pin"
            s.pin_stiffness = 1.0
            s.shrink_min = g.get("shrink", 0.0)
            cs = cl.collision_settings
            cs.distance_min = 0.003
            cs.use_self_collision = False
            cs.collision_quality = 3
            cl.point_cache.frame_start = 1
            cl.point_cache.frame_end = args.frames
            scene.frame_start, scene.frame_end = 1, args.frames
            # Collide only with the body and the garments draped before (under) this one,
            # or, with "over" (a wardrobe of alternatives), only those it's worn over.
            under = colliders if "over" not in g else [bob] + [o for o in colliders if o.name in g["over"]]
            for o in scene.objects:
                if o.type == "MESH" and o != ob:
                    o.hide_viewport = o not in under
            ts = time.time()
            before = get_co(me)
            for fr in range(1, args.frames + 1):
                scene.frame_set(fr)
                if os.environ.get("CHAR_DEBUG"):
                    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
                    d = np.linalg.norm(get_co(ev) - before, axis=1)
                    log("    frame", fr, "median %.4f max %.4f argmax %d" % (np.median(d), d.max(), d.argmax()), "y", before[d.argmax()])
            apply_mod(ob, "cloth")
            moved = np.linalg.norm(get_co(ob.data) - before, axis=1)
            log("  %s moved: median %.4f m, max %.4f m" % (gname, np.median(moved), moved.max()))
            for o in scene.objects:
                o.hide_viewport = False
            log("draped", gname, "%.0f s" % (time.time() - ts))
        # The draped garment is a collider for the next ones.
        c2 = ob.modifiers.new("col", "COLLISION")
        ob.collision.thickness_outer = 0.003
        colliders.append(ob)
    log("panels draped %.0f s" % (time.time() - t0))
    for o in scene.objects:
        if o.modifiers.get("col") and o != bob:
            o.modifiers.remove(o.modifiers["col"])

    # --- 3. Thickness and the extra pieces ---
    for g, ob in garments:
        if g["kind"] != "import":
            add_details(g, ob)
    log("details done %.0f s" % (time.time() - t0))

    if args.preview:
        render_preview(args.preview, scene, [bob] + [o for _g, o in garments], J,
                       {g["name"]: tuple(g["colour"]) for g in ward}, *preview_view(args.preview_view))
        if args.no_bake:
            return
    if args.no_bake:
        return

    # --- 4/5. Atlases, materials, bakes ---
    atlases = {}
    for g, ob in garments:
        atlases.setdefault(g.get("atlas", "top"), []).append((g, ob))
    atlas_files = {}
    for aname, members in atlases.items():
        if all(g["kind"] == "import" for g, _ob in members):
            atlas_files[aname] = import_atlas(aname, members)
        else:
            atlas_files[aname] = bake_atlas(aname, members)
    log("baked %.0f s" % (time.time() - t0))

    # --- 6. Export ---
    write_garments(garments, atlas_files)
    log("done in %.0f s" % (time.time() - t0))
    if args.render:
        for g, ob in garments:
            ob.hide_render = True
        for aname, (A, _f) in atlas_files.items():
            A.hide_render = False
        for i, view in enumerate(args.render.split(";")):
            render_preview(args.render_out.replace(".png", "_%d.png" % i), scene, [bob], J, {}, *preview_view(view), keep_materials=True,
                           extra=[A for A, _f in atlas_files.values()])


def barycentric(p, a, b, c):
    v0, v1, v2 = b - a, c - a, p - a
    d00, d01, d11 = v0 @ v0, v0 @ v1, v1 @ v1
    d20, d21 = v2 @ v0, v2 @ v1
    den = d00 * d11 - d01 * d01
    if abs(den) < 1e-18:
        return np.array([1.0, 0.0, 0.0])
    v = (d11 * d20 - d01 * d21) / den
    w = (d00 * d21 - d01 * d20) / den
    return np.array([1 - v - w, v, w])


def convex_hull(pts):
    """2-D convex hull (monotone chain), counter-clockwise."""
    p = sorted(map(tuple, pts))
    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lower, upper = [], []
    for q in p:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], q) <= 0:
            lower.pop()
        lower.append(q)
    for q in reversed(p):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], q) <= 0:
            upper.pop()
        upper.append(q)
    return np.array(lower[:-1] + upper[:-1])


def hull_push(hull, q):
    """(is q inside the convex polygon, nearest point on its outline)."""
    best, bd = None, 1e9
    inside = True
    for k in range(len(hull)):
        a, b = hull[k], hull[(k + 1) % len(hull)]
        ab = b - a
        if ab[0] * (q[1] - a[1]) - ab[1] * (q[0] - a[0]) < 0:
            inside = False
        t = np.clip((q - a) @ ab / max(ab @ ab, 1e-12), 0, 1)
        c = a + t * ab
        d = np.linalg.norm(q - c)
        if d < bd:
            best, bd = c, d
    return inside, best


def preview_view(text):
    v = [float(x) for x in text.split(",")]
    return tuple(v[0:3]), tuple(v[3:6]), v[6]


def render_preview(path, scene, obs, J, colours={}, eye=(1.4, 1.3, 3.0), target=(0, 1.0, 0), lens=50, keep_materials=False, extra=()):
    import bpy
    import mathutils
    mats = {}
    for o in extra:
        o.hide_render = False
        for p in o.data.polygons:
            p.use_smooth = True
    for o in obs:
        if o.modifiers.get("col"):
            o.modifiers.remove(o.modifiers["col"])
        m = bpy.data.materials.new("pv_" + o.name)
        m.use_nodes = True
        bsdf = m.node_tree.nodes["Principled BSDF"]
        c = colours.get(o.name, (0.6, 0.4, 0.3))
        bsdf.inputs["Base Color"].default_value = (*c, 1)
        o.data.materials.clear()
        o.data.materials.append(m)
        for p in o.data.polygons:
            p.use_smooth = True
    for o in list(scene.objects):
        if o.type in ("CAMERA", "LIGHT"):
            bpy.data.objects.remove(o)
    cam = bpy.data.cameras.new("cam")
    cam.lens = lens
    co = bpy.data.objects.new("cam", cam)
    scene.collection.objects.link(co)
    # Y is up here: build the camera's frame by hand (Blender's track helpers assume Z up).
    eye_v, tgt = mathutils.Vector(eye), mathutils.Vector(target)
    back = (eye_v - tgt).normalized()
    right = mathutils.Vector((0, 1, 0)).cross(back).normalized()
    up = back.cross(right)
    m = mathutils.Matrix((right, up, back)).transposed()
    co.matrix_world = mathutils.Matrix.Translation(eye_v) @ m.to_4x4()
    scene.camera = co
    for loc, e in (((2, 3, 3), 400), ((-3, 2, -1), 150)):
        light = bpy.data.lights.new("l", "POINT")
        light.energy = e
        lo = bpy.data.objects.new("l", light)
        lo.location = loc
        scene.collection.objects.link(lo)
    world = bpy.data.worlds.new("w")
    world.color = (0.3, 0.3, 0.32)
    scene.world = world
    scene.render.resolution_x, scene.render.resolution_y = 600, 900
    scene.cycles.samples = 24
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
