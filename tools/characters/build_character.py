"""Builds a Redline character pack in headless Blender (bpy as a Python module).

    pip install bpy                     # Blender 5.x as a module (Python 3.13)
    git clone --depth 1 https://github.com/makehumancommunity/mpfb2 /tmp/mpfb2
    python3 tools/characters/build_character.py --spec tools/characters/teo.json \
        --mpfb /tmp/mpfb2/src/mpfb/data --out assets/characters/teo

What it does (the high-to-low pipeline from the character research doc):
  1. Shapes the CC0 MakeHuman base mesh with the spec's targets (body, face,
     ears...) and writes them as one target file the game applies at load.
  2. Builds a high-resolution copy: the head subdivided 4 times (about 0.8 M
     faces, ~1.5 mm edges), the rest of the body twice, and sculpts it in
     numpy: forehead lines, crow's feet, smile folds, under-eye creases,
     glabella lines, neck rings, knuckle creases, scars.
  3. Gives it a procedural skin material: tone with blotchy variation,
     redness (nose, cheeks, ears, knuckles), lips, eyebrows (hair streaks),
     stubble (hair dots and shadow), moles, under-eye darkening, nails;
     pores and micro-grain as bump; roughness (oily T-zone, lips).
  4. Bakes it with Cycles onto the game mesh's UVs ("selected to active"):
     albedo, tangent-space normal (OpenGL), ambient occlusion, roughness.
     The face (forehead to under the chin, ear to ear) gets a 2048 layer of
     its own in MakeHuman's unwrapped-face UV layout (about 4x the texel
     density of the whole-body layout), the rest of the head (scalp, ears,
     back of the neck) another, and the body keeps the base mesh's UVs.
  5. Writes <name>.char, <name>.target and JPEG maps for the game.

Licence: MakeHuman / MPFB assets are CC0; everything else here is ours.
"""

import argparse
import gzip
import json
import math
import os
import sys
import time

import numpy as np

HEAD_ISLAND_MIN_Y = 5.0  # base-mesh units (decimetres): islands above this are the head
TILES = 1                # the rest of the head island is split into this many layers along v
MARGIN = 0.0             # minimum overlap of neighbouring tiles (tile units); grown to fit every face


def log(*a):
    print("[character]", *a, flush=True)


# ---------------------------------------------------------------------------
# Base mesh and targets (pure Python, the same rules as game/src/HumanBody.cpp)

def load_obj(path):
    V, VT, faces = [], [], []  # faces: (group, [(v, vt)...], global index)
    group = None
    gi = 0
    with open(path) as f:
        for line in f:
            if line.startswith("v "):
                V.append([float(x) for x in line.split()[1:4]])
            elif line.startswith("vt "):
                VT.append([float(x) for x in line.split()[1:3]])
            elif line.startswith("g "):
                group = line.split()[1]
            elif line.startswith("f "):
                corners = [tuple(int(a) - 1 for a in t.split("/")[:2]) for t in line.split()[1:]]
                faces.append((group, corners, gi))
                gi += 1
    return np.array(V, np.float64), np.array(VT, np.float64), faces


def read_target(path):
    out = []
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt") as f:
        for line in f:
            if not line.strip() or line.startswith("#"):
                continue
            p = line.split()
            out.append((int(p[0]), float(p[1]), float(p[2]), float(p[3])))
    return out


_TARGETS = {}


def find_target(data, name):
    """A target by name: its file name without .target(.gz), optionally with
    its folder under targets/ (e.g. "nose/nose-hump-incr")."""
    if not _TARGETS:
        for root, _dirs, files in os.walk(os.path.join(data, "targets")):
            for fn in files:
                for ext in (".target.gz", ".target"):
                    if fn.endswith(ext):
                        _TARGETS.setdefault(fn[: -len(ext)], []).append(os.path.join(root, fn))
    hits = [p for p in _TARGETS.get(name.split("/")[-1], []) if "/" not in name or os.path.dirname(p).endswith(os.path.dirname(name))]
    if len(hits) != 1:
        raise FileNotFoundError("target %s: %d matches" % (name, len(hits)))
    return hits[0]


def head_islands(V, VT, body_faces):
    """Union-find over texture coordinates: UV islands of the body. Returns
    (island id per body face, set of head island ids)."""
    parent = list(range(len(VT)))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for _g, c, _i in body_faces:
        for _v, t in c[1:]:
            a, b = find(c[0][1]), find(t)
            if a != b:
                parent[a] = b
    isl = [find(c[0][1]) for _g, c, _i in body_faces]
    members = {}
    for fi, k in enumerate(isl):
        members.setdefault(k, []).append(fi)
    best, best_n = None, 0
    for k, fis in members.items():
        vs = [v for fi in fis for v, _t in body_faces[fi][1]]
        cy = V[vs, 1].mean()
        if cy > HEAD_ISLAND_MIN_Y and len(fis) > best_n:
            best, best_n = k, len(fis)
    return isl, best


# ---------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", required=True)
    ap.add_argument("--mpfb", required=True, help="MPFB2 src/mpfb/data folder")
    ap.add_argument("--out", required=True)
    ap.add_argument("--size", type=int, default=2048)
    ap.add_argument("--head-levels", type=int, default=4)
    ap.add_argument("--body-levels", type=int, default=2)
    ap.add_argument("--ao-samples", type=int, default=16)
    ap.add_argument("--preview", help="also render a close-up of the high mesh to this PNG")
    ap.add_argument("--shape-only", action="store_true",
                    help="write only the shape (<name>.target) and a bare .char: a wardrobe-only pack (e.g. street) that dresses other bodies")
    args = ap.parse_args()

    spec = json.load(open(args.spec))
    name = spec["name"]
    os.makedirs(args.out, exist_ok=True)
    t0 = time.time()

    V, VT, faces = load_obj(os.path.join(args.mpfb, "3dobjs", "base.obj"))
    log("base mesh", len(V), "vertices", len(faces), "faces")

    # --- 1. Shape ---
    delta = np.zeros_like(V)
    for tname, w in spec["targets"].items():
        for i, dx, dy, dz in read_target(find_target(args.mpfb, tname)):
            delta[i] += (dx * w, dy * w, dz * w)
    with open(os.path.join(args.out, name + ".target"), "w") as f:
        f.write("# %s: every shape target of tools/characters/%s.json combined (MakeHuman CC0 targets)\n" % (name, name))
        for i in np.nonzero(np.abs(delta).max(axis=1) > 5e-6)[0]:
            f.write("%d %.5f %.5f %.5f\n" % (i, delta[i, 0], delta[i, 1], delta[i, 2]))
    P = V + delta
    if args.shape_only:
        with open(os.path.join(args.out, name + ".char"), "w") as f:
            f.write("# Redline wardrobe pack (no skin of its own), made by tools/characters/build_character.py --shape-only from %s.json\n" % name)
            f.write("name %s\n" % name)
            f.write("target %s.target\n" % name)
        log("shape only: wrote %s.target and a bare %s.char" % (name, name))
        return

    groups = json.load(open(os.path.join(args.mpfb, "mesh_metadata", "basemesh_vertex_groups.json")))

    def joint(gname):
        lo, hi = groups[gname][0]
        return P[lo:hi + 1].mean(axis=0) * 0.1  # metres

    body = [f for f in faces if f[0] == "body"]
    isl, head_isl = head_islands(V, VT, body)
    head_vts = sorted({t for fi, f in enumerate(body) if isl[fi] == head_isl for _v, t in f[1]})
    hu = VT[head_vts]
    u0, v0 = hu.min(axis=0)
    u1, v1 = hu.max(axis=0)
    log("head island", sum(1 for k in isl if k == head_isl), "faces, uv", (u0, v0), (u1, v1))

    def region_faces(layer):
        d = json.load(gzip.open(os.path.join(args.mpfb, "uv_layers", layer + ".json.gz"), "rt"))
        return {int(k) for k in d}

    # The face's own UV layout (MPFB "face_solid", CC0): per face, per corner.
    face_uv = {int(k): [tuple(c) for c in v.values()]
               for k, v in json.load(gzip.open(os.path.join(args.mpfb, "uv_layers", "face_solid.json.gz"), "rt")).items()}
    lips = region_faces("lips_solid")
    lids = region_faces("eyelids_solid")
    face_region = region_faces("face_solid")

    # Each head face goes to the tile under its centre; the tiles overlap by
    # enough that every corner of every face still lands inside its tile.
    global MARGIN
    for fi, f in enumerate(body):
        if isl[fi] != head_isl or f[2] in face_uv:
            continue
        ts = [(VT[t][1] - v0) / (v1 - v0) * TILES for _v, t in f[1]]
        tile = min(TILES - 1, int(math.floor(sum(ts) / len(ts))))
        MARGIN = max(MARGIN, max(ts) - (tile + 1) + 0.004, tile - min(ts) + 0.004)
    log("tile overlap %.4f" % MARGIN)

    import bpy
    import bmesh

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 1

    # --- The game mesh (low): body faces, metres, Y up as in the game ---
    verts = [tuple(p * 0.1) for p in P]
    polys = [[v for v, _t in f[1]] for f in body]
    me = bpy.data.meshes.new(name + "_low")
    me.from_pydata(verts, [], polys)
    me.update()
    uvl = me.uv_layers.new(name="bake")
    mat_index = []
    loop = 0
    face_faces = []
    for fi, f in enumerate(body):
        tile = -1
        if f[2] in face_uv and len(face_uv[f[2]]) == len(f[1]):
            for c in face_uv[f[2]]:
                uvl.data[loop].uv = c
                loop += 1
            mat_index.append(TILES + 1)
            face_faces.append(f[2])
            continue
        if isl[fi] == head_isl:
            ts = [(VT[t][1] - v0) / (v1 - v0) for _v, t in f[1]]
            tile = min(TILES - 1, int(math.floor(sum(ts) / len(ts) * TILES)))
        for _v, t in f[1]:
            u, v = VT[t]
            if tile >= 0:
                s = (u - u0) / (u1 - u0)
                tt = (v - v0) / (v1 - v0)
                u, v = s, (tt * TILES - tile + MARGIN) / (1.0 + 2.0 * MARGIN)
            uvl.data[loop].uv = (u, v)
            loop += 1
        mat_index.append(tile + 1)
    me.polygons.foreach_set("material_index", mat_index)
    me.polygons.foreach_set("use_smooth", [True] * len(body))
    # Region flags carried to the high mesh as face attributes.
    for aname, fset in (("lips", lips), ("lids", lids), ("facereg", face_region)):
        a = me.attributes.new(aname, "FLOAT", "FACE")
        a.data.foreach_set("value", [1.0 if f[2] in fset else 0.0 for f in body])
    a = me.attributes.new("headisl", "FLOAT", "FACE")
    a.data.foreach_set("value", [1.0 if isl[fi] == head_isl else 0.0 for fi in range(len(body))])
    low = bpy.data.objects.new(name + "_low", me)
    scene.collection.objects.link(low)

    # --- 2. High: head and body subdivided separately ---
    def high_part(part_name, keep_head, levels):
        m2 = me.copy()
        m2.name = part_name
        bm = bmesh.new()
        bm.from_mesh(m2)
        lay = bm.faces.layers.float.get("headisl")
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if (f[lay] > 0.5) != keep_head], context="FACES")
        bm.to_mesh(m2)
        bm.free()
        ob = bpy.data.objects.new(part_name, m2)
        scene.collection.objects.link(ob)
        mod = ob.modifiers.new("sub", "SUBSURF")
        mod.levels = mod.render_levels = levels
        mod.quality = 3
        bpy.context.view_layer.objects.active = ob
        for o in scene.objects:
            o.select_set(o == ob)
        bpy.ops.object.modifier_apply(modifier="sub")
        return ob

    hi_head = high_part(name + "_head_hi", True, args.head_levels)
    hi_body = high_part(name + "_body_hi", False, args.body_levels)
    log("high meshes", len(hi_head.data.polygons), "+", len(hi_body.data.polygons), "faces")

    # Head frame: centred between the eyes, x to the character's left, y up, z forward.
    eyeL, eyeR = joint("joint-l-eye"), joint("joint-r-eye")
    centre = (eyeL + eyeR) * 0.5
    E = float(np.linalg.norm(eyeL - eyeR))  # eye-to-eye distance, ~6.3 cm
    xax = (eyeL - eyeR) / E
    yax = np.array([0.0, 1.0, 0.0])
    zax = np.cross(xax, yax)
    zax /= np.linalg.norm(zax)
    if zax[2] < 0:
        zax = -zax
    # The mouth: the middle of the lips (MakeHuman's mouth joint sits back at nose height).
    lip_faces = [f for f in faces if f[2] in lips]
    mouth = np.mean([P[v] for f in lip_faces for v, _t in f[1]], axis=0) * 0.1
    log("eye distance %.4f m" % E)

    rng = np.random.default_rng(spec["skin"].get("seed", 1))

    def point_attr_from_faces(ob, fname):
        m = ob.data
        nf = len(m.polygons)
        fv = np.zeros(nf, np.float32)
        m.attributes[fname].data.foreach_get("value", fv)
        ls = np.zeros(nf, np.int32)
        lt = np.zeros(nf, np.int32)
        m.polygons.foreach_get("loop_start", ls)
        m.polygons.foreach_get("loop_total", lt)
        lv = np.zeros(len(m.loops), np.int32)
        m.loops.foreach_get("vertex_index", lv)
        face_of_loop = np.repeat(np.arange(nf), lt)
        acc = np.zeros(len(m.vertices))
        cnt = np.zeros(len(m.vertices))
        np.add.at(acc, lv, fv[face_of_loop])
        np.add.at(cnt, lv, 1)
        return acc / np.maximum(cnt, 1)

    def gauss(d, w):
        return np.exp(-(d / w) ** 2)

    def seg_dist(p, a, b):
        ab = b - a
        t = np.clip(((p - a) @ ab) / max(ab @ ab, 1e-12), 0, 1)
        return np.linalg.norm(p - (a + t[:, None] * ab), axis=1), t

    def sculpt_and_paint(ob, is_head):
        m = ob.data
        n = len(m.vertices)
        co = np.zeros(n * 3)
        m.vertices.foreach_get("co", co)
        co = co.reshape(n, 3)
        nor = np.zeros(n * 3)
        m.vertices.foreach_get("normal", nor)
        nor = nor.reshape(n, 3)
        rel = co - centre
        hx, hy, hz = rel @ xax / E, rel @ yax / E, rel @ zax / E  # head frame, in eye distances
        ax = np.abs(hx)
        front = np.clip((hz + 0.2) * 3.0, 0, 1)
        facem = point_attr_from_faces(ob, "facereg")
        lipm = point_attr_from_faces(ob, "lips")
        lidm = point_attr_from_faces(ob, "lids")
        age = spec["skin"].get("age", 0.3)
        disp = np.zeros(n)
        attrs = {}
        if is_head:
            # The red of the lips only (the lips faces reach a little onto the skin around them).
            my0 = float((mouth - centre) @ yax / E)
            # MakeHuman's lip faces run past the vermilion onto the skin, which made the red read as a
            # big blob (vvslov 12-21: "so big"). Keep only their middle, and let the red thin to the
            # corners like real lips: about 7 mm of upper lip and 10 mm of lower at the middle.
            lipm = np.clip((lipm - 0.5) / 0.45, 0, 1)
            lipm = lipm * lipm * (3 - 2 * lipm)
            taper = np.sqrt(np.clip(1 - (ax / 0.39) ** 2, 0, 1))
            dy = hy - my0
            lipm = lipm * np.clip((0.105 * taper - dy) * 45, 0, 1) * np.clip((dy + 0.16 * taper) * 45, 0, 1)
            _on = lipm > 0.5
            if _on.any():
                log("lip red %.1f x %.1f mm (y %.1f..%.1f mm about the mouth)" % (2 * ax[_on].max() * E * 1000, (hy[_on].max() - hy[_on].min()) * E * 1000,
                    (hy[_on].min() - my0) * E * 1000, (hy[_on].max() - my0) * E * 1000))
            # Forehead lines: three soft grooves across the forehead.
            fh = (hy > 0.55) * (hy < 1.9) * (ax < 1.05) * front
            for i, yl in enumerate((0.95, 1.2, 1.45)):
                wob = 0.025 * np.sin(hx * 7.0 + i * 1.7) + 0.02 * np.sin(hx * 13.0 + i)
                disp -= fh * (0.00008 + 0.00025 * age) * gauss(hy - yl - wob, 0.035) * gauss(hx, 0.75 - 0.08 * i)
            # Glabella: two short vertical lines between the brows.
            for s in (-1, 1):
                disp -= 0.00012 * front * gauss(hx - s * 0.09, 0.03) * gauss(hy - 0.42, 0.13)
            # Crow's feet: short rays from the outer eye corners.
            for s in (-1, 1):
                cx, cy = s * 0.82, -0.02
                ang = np.arctan2(hy - cy, (hx - cx) * s)
                r = np.hypot(hx - cx, hy - cy)
                rays = sum(gauss(ang - a, 0.07) for a in (-0.45, -0.1, 0.3))
                disp -= (0.00004 + 0.00025 * age) * rays * gauss(r - 0.28, 0.14) * (r > 0.12)
            # Under-eye crease (a soft arc under each eye).
            for s in (-1, 1):
                ex = hx - s * 0.5
                arc = hy - (-0.3 + 0.25 * ex * ex)
                disp -= 0.00022 * gauss(arc, 0.05) * gauss(ex, 0.3) * front
            # Smile folds: groove from the nose wing to past the mouth corner, cheek bulge above.
            mrel = mouth - centre
            my = float(mrel @ yax / E)
            for s in (-1, 1):
                a2 = np.array([s * 0.36, -0.78])
                b2 = np.array([s * 0.62, my - 0.22])
                p2 = np.stack([hx, hy], axis=1)
                d, t = seg_dist(p2, a2, b2)
                side = np.sign((p2 - a2) @ np.array([b2[1] - a2[1], -(b2[0] - a2[0])]) * s)
                disp -= 0.0007 * gauss(d, 0.05) * front * (1 - 0.5 * t)
                disp += 0.00035 * gauss(d - 0.09, 0.08) * (side > 0) * front * (1 - t)
            # Neck rings.
            neck = (hy < -2.1) * (hy > -3.4) * front
            for yl in (-2.5, -2.85):
                disp -= 0.00012 * neck * gauss(hy - yl - 0.03 * np.sin(hx * 5), 0.04)
            # Scars: a ridge through the left brow, a nick on the chin.
            scar = np.zeros(n)
            for sc in spec.get("scars", []):
                if sc["where"] == "left_brow":
                    a2, b2 = np.array([0.62, 0.75]), np.array([0.52, 0.48])
                else:
                    a2, b2 = np.array([-0.32, my - 0.85]), np.array([-0.2, my - 0.98])
                d, _t = seg_dist(np.stack([hx, hy], axis=1), a2, b2)
                scar = np.maximum(scar, gauss(d, 0.022) * front)
            disp += 0.00012 * scar
            attrs["scar"] = scar
            # Paint masks.
            brow = np.zeros(n)
            for s in (-1, 1):
                # Two brows, never one band: each starts over the inner corner of
                # its eye (a clear gap over the nose, ~1.5 cm), is fullest at the
                # head, arches a little past the pupil and thins to a fine tail
                # just past the outer corner (real brows, about 1 cm tall). "height": the
                # brow's middle above the eye centres, in eye distances (0.35 ~ 2.2 cm: close
                # over the eye, as real brows sit).
                bx = hx * s
                curve = spec["brows"].get("height", 0.35) + 0.08 * np.exp(-((bx - 0.68) / 0.3) ** 2) - 0.14 * np.clip(bx - 0.88, 0, 1)
                thick = 0.075 - 0.04 * np.clip((bx - 0.25) / 0.75, 0, 1)
                head_in = np.clip((bx - 0.12) / 0.1, 0, 1) ** 1.5
                tail = np.clip((1.04 - bx) / 0.16, 0, 1)
                brow += head_in * tail * gauss(hy - curve, thick) * front
            # The scar cuts the brow.
            attrs["brow"] = np.clip(brow, 0, 1) * (1 - np.clip(scar * 3, 0, 1)) * spec["brows"]["density"]
            # Beard area: jaw, chin, upper lip, cheeks below the cheekbones, upper neck.
            beard = np.clip((-hy - 1.0) * 2.2, 0, 1) * np.clip((hy + 3.1) * 2.5, 0, 1)
            beard *= np.clip((1.38 - ax) * 3.0, 0, 1)
            cheek_line = -0.95 - 0.35 * np.clip(ax - 0.45, 0, 1)
            beard *= np.clip((cheek_line - hy) * 4 + 1, 0, 1)
            upperlip = gauss(hy - (my + 0.22), 0.09) * np.clip((0.5 - ax) * 4, 0, 1)
            beard = np.maximum(beard, upperlip)
            beard *= (1 - lipm) * np.clip((hz + 0.6) * 2, 0, 1)
            beard *= 1 - 0.6 * gauss(hy - my, 0.1) * gauss(hx, 0.4)  # thin right under the lip corners
            attrs["beard"] = np.clip(beard, 0, 1)
            red = 0.6 * gauss(np.hypot(hx, hy + 0.55), 0.35) * front   # nose
            for s in (-1, 1):
                red += 0.45 * gauss(np.hypot(hx - s * 0.75, hy + 0.55), 0.35) * front  # cheeks
            red += 0.7 * np.clip((ax - 1.55) * 3, 0, 1) * (hy > -1.3) * (hy < 0.6)  # ears
            attrs["red"] = np.clip(red, 0, 1)
            under = np.zeros(n)
            for s in (-1, 1):
                ex = hx - s * 0.5
                under += gauss(hy + 0.22 - 0.2 * ex * ex, 0.09) * gauss(ex, 0.3) * front
            # Fine lines that are always there and deepen with age (expression wrinkles are
            # separate, in the game's wrinkle maps): the nasolabial line from the nose wing to
            # past the mouth corner, a second faint line under each eye, and small lines at the
            # outer mouth corners.
            p2 = np.stack([hx, hy], 1)
            for s in (-1, 1):
                dnl, tnl = seg_dist(p2, np.array([s * 0.27, my0 + 0.34]), np.array([s * 0.47, my0 - 0.06]))
                disp -= (0.00014 + 0.0003 * age) * gauss(dnl, 0.026) * np.sin(np.pi * np.clip(tnl, 0, 1)) ** 0.5 * front
                ex = hx - s * 0.5
                disp -= (0.00008 + 0.0002 * age) * gauss(hy - (-0.4 + 0.22 * ex * ex), 0.025) * gauss(ex, 0.25) * front
                dmc, tmc = seg_dist(p2, np.array([s * 0.4, my0 - 0.02]), np.array([s * 0.47, my0 - 0.16]))
                disp -= (0.00002 + 0.00012 * age) * gauss(dmc, 0.015) * front
            attrs["under"] = np.clip(under, 0, 1)
            attrs["lips"] = lipm
            # The vermilion border: the thin pale ridge ("white roll") where the lip meets the skin,
            # clearest along the upper lip and the cupid's bow.
            attrs["lipedge"] = np.clip(4.0 * lipm * (1 - lipm), 0, 1) * np.where(hy > my0, 1.0, 0.45)
            # Thin skin where veins show faintly blue: under the eyes, the temples, the lids.
            thin = np.zeros(n)
            for s in (-1, 1):
                thin += 0.8 * gauss(np.hypot(hx - s * 1.15, hy - 0.55), 0.22) * front
                thin += 0.6 * gauss(np.hypot(hx - s * 0.52, hy + 0.2), 0.16) * front
            attrs["thin"] = np.clip(thin + 0.5 * lidm, 0, 1)
            # Lip lines: fine vertical creases across both lips (about 1.5 mm apart,
            # fanning a little toward the corners), as on real lips up close.
            fan = hx * (1.0 + 0.6 * np.abs(hy - my0 + 0.03) / 0.1)
            crease = np.clip(np.sin(2 * np.pi * fan / 0.024 + 0.8 * np.sin(hx * 41.0)), 0, 1) ** 6
            disp -= 0.00014 * lipm * crease * np.clip((0.33 - ax) * 8, 0, 1)
            tz = gauss(hx, 0.3) * np.clip((hy + 0.9) * 1.5, 0, 1) * np.clip((1.8 - hy), 0, 1) + gauss(np.hypot(hx, hy + 0.55), 0.25)
            attrs["tzone"] = np.clip(tz * front, 0, 1)
            mole = np.zeros(n)
            for mx, myy in spec.get("moles", []):
                mole = np.maximum(mole, gauss(np.hypot(hx - mx, hy - myy), 0.022) * front)
            attrs["mole"] = mole
            attrs["pore"] = np.clip(0.45 + 0.55 * facem + 0.6 * gauss(np.hypot(hx, hy + 0.5), 0.35) * front, 0, 1.3) * (1 - lipm)
            # The lids' faint warmth, as a soft band over each upper lid (MakeHuman's lid faces as
            # a mask gave it the mesh's polygon edges).
            lid = np.zeros(n)
            for s in (-1, 1):
                ex = hx - s * 0.5
                lid += gauss(hy - 0.1 - 0.25 * ex * ex, 0.07) * gauss(ex, 0.28) * front
            attrs["lid"] = np.clip(lid, 0, 1)
            # Which kind of skin surface the game's tiling micro-detail uses here
            # (tools/characters/build_skin_micro.py): 1 = "pore" skin (open pores, coarser
            # furrows: nose, cheeks, chin, forehead), 0 = "fine" skin (fine crosshatch, tiny
            # pores: the lids, around the eyes, the lips).
            nose = gauss(np.hypot(hx, hy + 0.45), 0.28) * front
            cheek = sum(gauss(np.hypot(hx - s * 0.45, hy + 0.55), 0.3) for s in (-1, 1)) * front
            eyes = sum(gauss(np.hypot(hx - s * 0.55, (hy + 0.05) * 1.4), 0.38) for s in (-1, 1)) * front
            micro = 0.7 + 0.3 * nose + 0.15 * cheek
            micro = micro * (1 - 0.85 * lipm) * (1 - 0.9 * np.clip(eyes + lid + 0.6 * thin, 0, 1))
            attrs["micro"] = np.clip(micro, 0, 1)
        else:
            # Knuckle creases: rings around the fingers at their joints.
            kn = np.zeros(n)
            for side in ("l", "r"):
                for fi in range(1, 6):
                    for j in (2, 3):
                        try:
                            a = joint("joint-%s-finger-%d-%d" % (side, fi, j))
                            b = joint("joint-%s-finger-%d-%d" % (side, fi, j + 1))
                        except KeyError:
                            continue
                        ab = b - a
                        along = (co - a) @ ab / max(ab @ ab, 1e-12)
                        dist = np.linalg.norm(co - (a + np.clip(along, 0, 1)[:, None] * ab), axis=1)
                        near = dist < 0.014
                        for off in (-0.08, 0.0, 0.08):
                            kn += near * gauss(along - off, 0.03)
                        attrs.setdefault("red", np.zeros(n))
                        attrs["red"] += 0.35 * near * gauss(along, 0.12)
            disp -= 0.00012 * np.clip(kn, 0, 1.5)
            attrs.setdefault("red", np.zeros(n))
            attrs["red"] = np.clip(attrs["red"], 0, 1)
            for k in ("brow", "beard", "under", "lips", "tzone", "mole", "scar", "lid", "lipedge", "thin"):
                attrs[k] = np.zeros(n)
            attrs["pore"] = np.full(n, 0.35)
            attrs["micro"] = np.full(n, 0.6)
        co += nor * disp[:, None]
        m.vertices.foreach_set("co", co.ravel())
        m.update()
        for k, v in attrs.items():
            # The region flags ("lips"...) came over from the low mesh as FACE attributes: drop
            # them, or the bake's attribute node reads the hard-edged face flag, not the painted
            # mask (that made the lips a flat blob reaching well onto the skin).
            if k in m.attributes:
                m.attributes.remove(m.attributes[k])
            a = m.attributes.new(k, "FLOAT", "POINT")
            if a.name != k:
                raise RuntimeError("attribute %s came out as %s" % (k, a.name))
            a.data.foreach_set("value", np.asarray(v, np.float32))

    sculpt_and_paint(hi_head, True)
    sculpt_and_paint(hi_body, False)
    log("sculpted", "%.0f s" % (time.time() - t0))

    # --- 3. The skin material (procedural, on the high meshes) ---
    brow_knobs = []  # (math node, amount per unit of "baked"), for the soft-brow second bake

    def skin_material():
        mat = bpy.data.materials.new("skin_hi")
        mat.use_nodes = True
        nt = mat.node_tree
        N, L = nt.nodes, nt.links
        N.clear()
        out = N.new("ShaderNodeOutputMaterial")
        bsdf = N.new("ShaderNodeBsdfPrincipled")
        L.new(bsdf.outputs[0], out.inputs[0])
        coord = N.new("ShaderNodeTexCoord")
        # The micro-detail strength rides on emission, baked on its own pass into the ARM map's
        # blue channel (skin has no metal). The diffuse colour bake ignores emission.
        _ma = N.new("ShaderNodeAttribute"); _ma.attribute_name = "micro"
        L.new(_ma.outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = 1.0

        def attr(nm):
            a = N.new("ShaderNodeAttribute")
            a.attribute_name = nm
            return a.outputs["Fac"]

        def math(op, a, b=None, val=None):
            m = N.new("ShaderNodeMath")
            m.operation = op
            for i, x in enumerate((a, b)):
                if x is None:
                    continue
                if isinstance(x, (int, float)):
                    m.inputs[i].default_value = x
                else:
                    L.new(x, m.inputs[i])
            if val is not None:
                m.inputs[1].default_value = val
            return m.outputs[0]

        def mix(fac, a, b):
            m = N.new("ShaderNodeMix")
            m.data_type = "RGBA"
            m.blend_type = "MIX"
            for sock, x in ((m.inputs[0], fac), (m.inputs[6], a), (m.inputs[7], b)):
                if isinstance(x, (tuple, list)):
                    sock.default_value = tuple(x) + ((1.0,) if len(x) == 3 else ())
                elif isinstance(x, (int, float)):
                    sock.default_value = x
                else:
                    L.new(x, sock)
            return m.outputs[2]

        def noise(scale, detail=3.0, rough=0.5, w=None):
            t = N.new("ShaderNodeTexNoise")
            t.inputs["Scale"].default_value = scale
            t.inputs["Detail"].default_value = detail
            t.inputs["Roughness"].default_value = rough
            L.new(coord.outputs["Object"], t.inputs["Vector"])
            return t.outputs["Fac"]

        def voronoi(scale, feature="F1", stretch=None):
            t = N.new("ShaderNodeTexVoronoi")
            t.feature = feature
            t.inputs["Scale"].default_value = scale
            if stretch:
                mp = N.new("ShaderNodeMapping")
                mp.inputs["Scale"].default_value = stretch
                L.new(coord.outputs["Object"], mp.inputs["Vector"])
                L.new(mp.outputs[0], t.inputs["Vector"])
            else:
                L.new(coord.outputs["Object"], t.inputs["Vector"])
            return t.outputs["Distance"]

        def streaks(scale, stretch):
            t = N.new("ShaderNodeTexNoise")
            t.inputs["Scale"].default_value = scale
            t.inputs["Detail"].default_value = 2.0
            mp = N.new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = stretch
            L.new(coord.outputs["Object"], mp.inputs["Vector"])
            L.new(mp.outputs[0], t.inputs["Vector"])
            return t.outputs["Fac"]

        sk = spec["skin"]
        tone = tuple(sk["tone"])
        # Blotchy variation (large and small), freckles.
        blotch = math("MULTIPLY", math("SUBTRACT", noise(18, 4, 0.6), 0.5), 0.5)
        col = mix(math("ADD", math("MULTIPLY", blotch, 1.0), 0.5), [c * 0.86 for c in tone], [min(1, c * 1.12) for c in tone])
        fine = math("SUBTRACT", noise(220, 2, 0.5), 0.5)
        col = mix(math("ADD", math("MULTIPLY", fine, 0.35), 0.5), mix(0.5, col, [c * 0.9 for c in tone]), col)
        # Real skin isn't one colour: melanin mottling (brownish, a few mm) and blood under the
        # skin (rosy patches, about a centimetre), each a few percent either way.
        mel = math("SUBTRACT", noise(140, 3, 0.55), 0.5)
        col = mix(math("MINIMUM", math("MAXIMUM", math("ADD", math("MULTIPLY", mel, 0.9), 0.5), 0.0), 1.0),
                  mix(0.5, col, (tone[0] * 0.9, tone[1] * 0.85, tone[2] * 0.82)), mix(0.5, col, (tone[0] * 1.05, tone[1] * 1.05, tone[2] * 1.04)))
        hb = math("MAXIMUM", math("SUBTRACT", noise(45, 3, 0.6), 0.52), 0.0)
        col = mix(math("MULTIPLY", hb, 1.6 * sk.get("redness", 0.5)), col, (tone[0] * 1.08, tone[1] * 0.78, tone[2] * 0.76))
        # Faint blue of veins under thin skin (temples, under the eyes, the lids).
        col = mix(math("MULTIPLY", attr("thin"), math("ADD", 0.1, math("MULTIPLY", streaks(160, (1.0, 0.35, 1.0)), 0.12))), col,
                  (tone[0] * 0.78, tone[1] * 0.8, tone[2] * 0.95))
        red = attr("red")
        redn = math("MULTIPLY", red, sk.get("redness", 0.5) * 0.55)
        col = mix(redn, col, (tone[0] * 1.15, tone[1] * 0.62, tone[2] * 0.6))
        frk = math("MULTIPLY", math("GREATER_THAN", noise(380, 1.0), 0.66), sk.get("freckles", 0.1))
        col = mix(frk, col, [c * 0.7 for c in tone])
        col = mix(math("MULTIPLY", attr("under"), 0.35), col, (tone[0] * 0.62, tone[1] * 0.5, tone[2] * 0.55))
        # Lips: muted rose-brown, darker at the line.
        # (A man's lips are barely redder than his skin: a little rosier and darker.)
        # (The spec's "lips" can set another tint: [r, g, b] times the skin tone.)
        lt = sk.get("lips", (0.86, 0.62, 0.6))
        # Soft at the edge (the vermilion border fades into the skin over a millimetre or two).
        col = mix(math("MULTIPLY", math("POWER", attr("lips"), 1.3), 0.68), col, (tone[0] * lt[0], tone[1] * lt[1], tone[2] * lt[2]))
        col = mix(math("MULTIPLY", attr("lid"), 0.1), col, (tone[0] * 0.8, tone[1] * 0.62, tone[2] * 0.66))
        # Lip lines: fine vertical creases (a millimetre or so apart), a touch darker; the
        # vermilion border a touch paler than the skin beside it.
        lipcrease = math("MINIMUM", math("MULTIPLY", math("MAXIMUM", math("SUBTRACT", streaks(900, (1.0, 0.09, 1.0)), 0.56), 0.0), 6.0), 1.0)
        lipcrease = math("MULTIPLY", lipcrease, attr("lips"))
        col = mix(math("MULTIPLY", lipcrease, 0.35), col, (tone[0] * lt[0] * 0.72, tone[1] * lt[1] * 0.66, tone[2] * lt[2] * 0.66))
        col = mix(math("MULTIPLY", attr("lipedge"), 0.3), col, [min(1, c * 1.1) for c in tone])
        # Beard shadow and stubble dots.
        bd = spec["beard"]
        beard = attr("beard")
        col = mix(math("MULTIPLY", beard, bd["shadow"] * 0.5), col, (tone[0] * 0.55, tone[1] * 0.55, tone[2] * 0.62))
        dots = math("MAXIMUM", math("LESS_THAN", voronoi(4200), 0.3), math("LESS_THAN", voronoi(3100, stretch=(1.0, 2.2, 1.0)), 0.22))
        col = mix(math("MULTIPLY", math("MULTIPLY", dots, beard), bd["stubble"]), col, tuple(bd["colour"]))
        # Eyebrows: hair streaks running along the brow.
        brow = attr("brow")
        # Fine hairs (about a millimetre of texture each), sparser toward the brow's edges so it
        # feathers out; coarse streaks thresholded at a fixed level made a solid band with
        # skin-coloured holes punched in it.
        def hair_cover(scale, stretch, gain):
            return math("GREATER_THAN", math("ADD", streaks(scale, stretch), math("MULTIPLY", brow_in, gain)), 0.8)
        brow_in = math("MINIMUM", brow, 1.0)
        bh = math("MAXIMUM", hair_cover(1100, (0.14, 1.0, 1.0), 0.48), hair_cover(1500, (0.2, 1.0, 1.3), 0.42))
        # "baked" (0..1): how much of the brow the skin carries. The game grows brow strands
        # over it (hair/skin thread), so the bake can be just a faint shadow under them.
        bk = spec["brows"].get("baked", 1.0)
        _b1 = math("MULTIPLY", brow_in, 0.5 * (0.35 + 0.65 * bk))
        col = mix(_b1, col, [c * 0.5 for c in tone])
        _b2 = math("MULTIPLY", bh, 0.95 * bk)
        col = mix(_b2, col, tuple(spec["brows"]["colour"]))
        brow_knobs.append((_b1.node, lambda k: 0.5 * (0.35 + 0.65 * k)))
        brow_knobs.append((_b2.node, lambda k: 0.95 * k))
        # Scars lighter and pinker; moles dark.
        col = mix(math("MULTIPLY", attr("scar"), 0.7), col, (tone[0] * 1.15, tone[1] * 0.85, tone[2] * 0.85))
        col = mix(math("MINIMUM", math("MULTIPLY", attr("mole"), 2.5), 1.0), col, (0.06, 0.035, 0.025))
        # Pores read as tiny darker dots, more on the nose and cheeks.
        pore_d = math("MULTIPLY", math("LESS_THAN", voronoi(1300), 0.16), attr("pore"))
        col = mix(math("MULTIPLY", pore_d, 0.22), col, [c * 0.8 for c in tone])
        L.new(col, bsdf.inputs["Base Color"])

        # Roughness: skin .52, oily T-zone .38, lips .33, stubble .6.
        rough = math("ADD", 0.52, math("MULTIPLY", noise(60, 2), 0.08))
        # (Only a little glossier down the T-zone: a sharp highlight there showed the low mesh's
        # facets on the bridge of the nose.)
        rough = math("SUBTRACT", rough, math("MULTIPLY", attr("tzone"), 0.06))
        rough = math("SUBTRACT", rough, math("MULTIPLY", attr("lips"), 0.18))
        rough = math("ADD", rough, math("MULTIPLY", beard, 0.08))
        L.new(rough, bsdf.inputs["Roughness"])

        # Height: pores (cells), micro grain, stubble bumps, brow hairs.
        # Pores at two sizes (about 0.8 and 0.5 mm apart), so they don't read as one even grid.
        pores = math("POWER", math("MINIMUM", math("MULTIPLY", voronoi(1300), 2.2), 1.0), 0.5)
        pores = math("MINIMUM", pores, math("ADD", math("POWER", math("MINIMUM", math("MULTIPLY", voronoi(1900), 2.4), 1.0), 0.5), 0.25))
        pores = math("MULTIPLY", pores, attr("pore"))
        grain = math("MULTIPLY", noise(2600, 1.0), 0.35)
        crisscross = math("MULTIPLY", math("ADD", streaks(700, (1.0, 0.2, 1.0)), streaks(700, (0.2, 1.0, 1.0))), 0.12)
        h = math("ADD", math("ADD", pores, grain), crisscross)
        h = math("SUBTRACT", h, math("MULTIPLY", lipcrease, 0.9))
        h = math("ADD", h, math("MULTIPLY", attr("lipedge"), 0.25))
        h = math("ADD", h, math("MULTIPLY", math("MULTIPLY", dots, beard), 0.6))
        h = math("ADD", h, math("MULTIPLY", math("MULTIPLY", brow, bh), 0.15))
        bump = N.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 0.45
        bump.inputs["Distance"].default_value = 0.0002
        L.new(h, bump.inputs["Height"])
        L.new(bump.outputs[0], bsdf.inputs["Normal"])
        return mat

    skin = skin_material()
    for ob in (hi_head, hi_body):
        ob.data.materials.clear()
        ob.data.materials.append(skin)
        ob.data.polygons.foreach_set("material_index", [0] * len(ob.data.polygons))

    # --- 4. Bake onto the game mesh ---
    size = args.size
    tiles = ["body"] + ["head%d" % i for i in range(TILES)] + ["face"]
    low.data.materials.clear()
    images = {}

    def bake_material(tile):
        mat = bpy.data.materials.new("bake_" + tile)
        mat.use_nodes = True
        node = mat.node_tree.nodes.new("ShaderNodeTexImage")
        mat.node_tree.nodes.active = node
        return mat, node

    nodes = {}
    for t in tiles:
        mat, node = bake_material(t)
        low.data.materials.append(mat)
        nodes[t] = node
    low.data.polygons.foreach_set("material_index", mat_index)
    low.data.update()

    bpy.context.view_layer.objects.active = low
    for o in scene.objects:
        o.select_set(o in (low, hi_head, hi_body))
    bk = scene.render.bake
    bk.use_selected_to_active = True
    bk.cage_extrusion = 0.006
    bk.max_ray_distance = 0.014
    bk.margin = 12
    bk.margin_type = "EXTEND"

    def bake(kind, colorspace, samples=1, **kw):
        for t in tiles:
            img = bpy.data.images.new("%s_%s" % (t, kind), size, size, alpha=False, float_buffer=True)
            img.colorspace_settings.name = "Linear Rec.709" if colorspace == "sRGB" else "Non-Color"
            nodes[t].image = img
            images[(t, kind)] = img
        scene.cycles.samples = samples
        if os.environ.get("CHAR_DEBUG"):
            mi = np.zeros(len(low.data.polygons), np.int32)
            low.data.polygons.foreach_get("material_index", mi)
            uv = np.zeros(len(low.data.loops) * 2)
            low.data.uv_layers["bake"].data.foreach_get("uv", uv)
            log("materials", np.bincount(mi), [m.name for m in low.data.materials], "uv", uv.reshape(-1, 2).min(0), uv.reshape(-1, 2).max(0),
                "uv layers", [u.name for u in low.data.uv_layers], "selected", [o.name for o in bpy.context.selected_objects])
        t1 = time.time()
        bpy.ops.object.bake(**kw)
        log("baked", kind, "%.0f s" % (time.time() - t1))

    bake("albedo", "sRGB", 1, type="DIFFUSE", pass_filter={"COLOR"})
    bake("rough", "Non-Color", 1, type="ROUGHNESS")
    bake("normal", "Non-Color", 1, type="NORMAL", normal_space="TANGENT")
    bake("ao", "Non-Color", args.ao_samples, type="AO")
    bake("micro", "Non-Color", 1, type="EMIT")
    # A second colour bake with only a soft shadow of the brows, for when the game grows strand
    # brows over them (the full painted brow would hide the hairs). Face tile only.
    soft_bk = spec["brows"].get("soft", 0.3)
    for node, amount in brow_knobs:
        node.inputs[1].default_value = amount(soft_bk)
    bake("albedosoft", "sRGB", 1, type="DIFFUSE", pass_filter={"COLOR"})

    # How many times the 2.5 cm micro-detail tile repeats across each layer's UV square.
    uvl = low.data.uv_layers["bake"].data
    uvs = np.zeros(len(uvl) * 2); uvl.foreach_get("uv", uvs); uvs = uvs.reshape(-1, 2)
    wco = np.array([low.matrix_world @ v.co for v in low.data.vertices])
    uv_area = np.zeros(len(tiles)); w_area = np.zeros(len(tiles))
    for poly in low.data.polygons:
        li = list(poly.loop_indices); vi = list(poly.vertices)
        for k in range(1, len(li) - 1):
            a, b, c = uvs[li[0]], uvs[li[k]], uvs[li[k + 1]]
            uv_area[poly.material_index] += abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2
            pa, pb, pc = wco[vi[0]], wco[vi[k]], wco[vi[k + 1]]
            w_area[poly.material_index] += np.linalg.norm(np.cross(pb - pa, pc - pa)) / 2
    micro_rep = {t: float(np.sqrt(w_area[i] / max(uv_area[i], 1e-12)) / 0.025) for i, t in enumerate(tiles)}
    log("micro tile repeats per UV square:", ", ".join("%s %.0f" % kv for kv in micro_rep.items()))

    # --- 5. Write the maps and the pack file ---
    from PIL import Image

    def pixels(img):
        a = np.empty(size * size * 4, np.float32)
        img.pixels.foreach_get(a)
        return a.reshape(size, size, 4)[::-1]  # top row first

    def save(arr, path, srgb_encode=False):
        # Dithered to 8 bits (triangular noise of one step): a smooth normal or colour gradient
        # rounded straight to 8 bits shows as contour rings in close-ups (her forehead).
        a = np.clip(arr, 0, 1) * 255.0
        drng = np.random.default_rng(7)
        a = a + drng.random(a.shape, np.float32) + drng.random(a.shape, np.float32) - 0.5
        Image.fromarray(np.clip(np.floor(a), 0, 255).astype(np.uint8)).save(path, quality=95, subsampling=0)

    files = {}
    for t in tiles:
        alb = pixels(images[(t, "albedo")])[..., :3]
        # Float images hold linear values: encode the colour map as sRGB.
        alb = np.where(alb <= 0.0031308, alb * 12.92, 1.055 * np.power(np.maximum(alb, 0), 1 / 2.4) - 0.055)
        nrm = pixels(images[(t, "normal")])[..., :3]
        # Keep only the fine detail (pores, lines, creases): the broad part of a selected-to-
        # active bake mostly corrects the low mesh's facets against Blender's tangent frame, and
        # the game's per-triangle frame differs, so it drew the facets back (hard-edged highlight
        # on the bridge of the nose). The mesh's own smooth normals carry the broad shape.
        from scipy.ndimage import gaussian_filter
        sig = 24.0 * size / 2048 * (0.25 if t == "body" else 1.0)  # ~3 mm on the face
        v = nrm * 2.0 - 1.0
        # Average only over baked texels: the empty space around each UV island (normal 0,0,0)
        # would otherwise pull the low-pass down near the island's border and tilt the kept
        # detail there, a pale ridge along the jaw where the face tile ends.
        inside = (v[..., 2] > 0.05).astype(np.float32)
        wsum = gaussian_filter(inside, sig, mode="nearest")
        lowf = np.stack([gaussian_filter(v[..., i] * inside, sig, mode="nearest") for i in range(3)], -1)
        lowf = np.where(wsum[..., None] > 1e-3, lowf / np.maximum(wsum, 1e-3)[..., None], v)
        v = v - lowf
        v[..., 2] += 1.0
        v /= np.linalg.norm(v, axis=-1, keepdims=True)
        nrm = v * 0.5 + 0.5
        ao = pixels(images[(t, "ao")])[..., 0]
        rough = pixels(images[(t, "rough")])[..., 0]
        micro = pixels(images[(t, "micro")])[..., 0]
        # The face and head carry less baked occlusion: a deep socket shadow went warm-orange under
        # the skin's coloured AO and drew an edge along the lid fold.
        aok = 0.65 if t == "body" else 0.45
        arm = np.stack([1.0 - aok + aok * ao, rough, micro], axis=-1)
        f = {}
        for kind, arr in (("albedo", alb), ("normal", nrm), ("arm", arm)):
            fn = "%s_%s.jpg" % (t, kind)
            save(arr, os.path.join(args.out, fn))
            f[kind] = fn
        if t == "face":
            alb2 = pixels(images[(t, "albedosoft")])[..., :3]
            alb2 = np.where(alb2 <= 0.0031308, alb2 * 12.92, 1.055 * np.power(np.maximum(alb2, 0), 1 / 2.4) - 0.055)
            save(alb2, os.path.join(args.out, "face_albedo_browsoft.jpg"))
            f["browsoft"] = "face_albedo_browsoft.jpg"
        files[t] = f

    with open(os.path.join(args.out, name + ".char"), "w") as f:
        f.write("# Redline character pack, made by tools/characters/build_character.py from %s.json\n" % name)
        f.write("# Do not edit by hand: change the spec and rebuild.\n")
        f.write("name %s\n" % name)
        f.write("target %s.target\n" % name)
        f.write("headisland %.3f %.6f %.6f %.6f %.6f %d %.4f\n" % (HEAD_ISLAND_MIN_Y, u0, v0, u1, v1, TILES, MARGIN))
        f.write("faceuv %s.faceuv\n" % name)
        if "age" in spec:  # years, for the face's age-scaled expression folds (the game defaults to 25)
            f.write("age %d\n" % int(spec["age"]))
        for t in tiles:
            f.write("layer %s %s %s %s\n" % (t, files[t]["albedo"], files[t]["normal"], files[t]["arm"]))
        # The face's colour with only a soft brow shadow, for when strand brows are drawn over it.
        f.write("browsoft face %s\n" % files["face"]["browsoft"])
        # Skin micro-detail: arm.b = how much "pore" skin (1) vs "fine" skin (0); the tiles
        # repeat this many times per layer UV square (2.5 cm tile).
        f.write("micro ../skin/skin_micro_normal.png ../skin/skin_micro_cavity.png "
                "../skin/skin_micro_fine_normal.png ../skin/skin_micro_fine_cavity.png\n")
        for t in tiles:
            f.write("microrepeat %s %.1f\n" % (t, micro_rep[t]))
    with open(os.path.join(args.out, name + ".faceuv"), "w") as f:
        f.write("# The face layer's UVs (MakeHuman face_solid layout, CC0): base.obj face index (every group counted), then u v per corner\n")
        for gi in face_faces:
            f.write("%d %s\n" % (gi, " ".join("%.6f %.6f" % c for c in face_uv[gi])))
    log("done in %.0f s" % (time.time() - t0))

    if args.preview:
        render_preview(args.preview, hi_head, centre, E, zax)


def render_preview(path, ob, centre, E, zax):
    import bpy
    scene = bpy.context.scene
    cam = bpy.data.cameras.new("cam")
    cam.lens = 85
    co = bpy.data.objects.new("cam", cam)
    scene.collection.objects.link(co)
    pos = centre + zax * E * 9.0
    co.location = tuple(pos)
    direction = -zax
    import mathutils
    co.rotation_euler = mathutils.Vector(tuple(direction)).to_track_quat("-Z", "Y").to_euler()
    scene.camera = co
    light = bpy.data.lights.new("key", "AREA")
    light.energy = 60
    light.size = 0.5
    lo = bpy.data.objects.new("key", light)
    lo.location = tuple(centre + zax * 0.6 + np.array([0.4, 0.3, 0]))
    lo.rotation_euler = mathutils.Vector(tuple(-(zax * 0.6 + np.array([0.4, 0.3, 0])))).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(lo)
    scene.render.resolution_x = scene.render.resolution_y = 768
    scene.cycles.samples = 32
    for o in scene.objects:
        o.hide_render = o.type == "MESH" and o != ob
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
