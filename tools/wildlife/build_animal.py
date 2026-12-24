"""Sculpt an animal's body in Blender (wildlife W2) and write its pack.

    python3 tools/wildlife/build_animal.py --guide-tool build/bin/RedlineAnimalGuide \
        --species whitetail_deer [--sex m|f|both] [--out assets/animals]

Runs headless with Blender as a Python module (pip install bpy). Steps:

1. RedlineAnimalGuide writes the game's code-built body for the species: its
   skeleton, its parts (body, neck, head, legs, ears...) and their triangles.
2. The soft parts (body, neck, head, muzzle, legs, mane) are smoothed
   (subdivision), capped and fused into ONE seamless skin with a voxel
   remesh: no more tubes pushed into each other at the shoulders and hips.
3. The skin is sculpted with anatomy brushes placed on the skeleton (per
   species, ANATOMY below): shoulder blades, brisket, ribs, flank hollow,
   haunches, stifles, gaskins, hocks and knees, tendons down the cannons,
   the throat, the brow, cheekbones, nostrils... then relaxed.
4. It is decimated to a game budget, cut back into the guide's parts (each
   triangle goes to the nearest part, cleaned with a majority filter) and
   written as assets/animals/<species>_<m|f>.apack (format in
   game/src/wildlife/AnimalPack.h). Copies of a vertex on a cut share a weld
   id, so the game spreads skin weights across the cut and nothing creases.

The game colours, rigs and grows fur on the pack itself, exactly as for its
own bodies, and still builds the eyes, nose, ears, tail, hooves and antlers.
Commit the .apack files: a fresh clone builds without Blender.
"""

import argparse
import math
import os
import struct
import subprocess
import sys
import tempfile

import bpy  # first: the other Blender modules come with it
import bmesh
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import anatomy  # noqa: E402
from mathutils import Vector
from mathutils.bvhtree import BVHTree

# Part ids (game/src/wildlife/AnimalBody.cpp, enum class Part).
BODY, NECK, HEAD, MUZZLE, EAR, EYE, NOSE, TAIL, LEG, HOOF, ANTLER, TUSK, TRUNK, MANE, SHELL, QUILL = range(16)
SOFT = {BODY, NECK, HEAD, MUZZLE, LEG, MANE}

# Bones (AnimalBone).
PELVIS, CHEST, NECKB, HEADB, TAILB = 0, 1, 2, 3, 4
FUL, FLL, FFL, FUR, FLR, FFR, HUL, HLL, HFL, HUR, HLR, HFR = range(5, 17)

# Anatomy brushes. Each: (bone, t along it 0..1, side, up, forward, radius, amount, mirror)
#   side/up/forward: offsets from that point on the bone, in metres at size 1, in the
#   model's frame (+x left, +y up, +z forward); side is mirrored for paired brushes.
#   radius: falloff in metres; amount: push along the surface normal (+ out, - in).
# Numbers from deer anatomy plates and field photos (see the W2 section of the plan doc):
# whitetail neck depth at the base is ~40% of chest depth, the brisket juts in front of
# the forelegs, the scapula ridge shows above the elbow, the flank tucks in ahead of the
# stifle, the haunch (biceps femoris + semitendinosus) bulges behind the hip.
ANATOMY = {
    "whitetail_deer": [
        # Neck: thicker where it meets the shoulders, a throat line underneath, the
        # crest along the top (bucks swell in the rut: male-only line below).
        (NECKB, 0.05, 0.0, -0.06, -0.02, 0.13, 0.030, False),
        (NECKB, 0.25, 0.0, -0.05, 0.00, 0.10, 0.018, False),
        (NECKB, 0.15, 0.05, 0.00, 0.00, 0.10, 0.012, True),
        (NECKB, 0.50, 0.0, 0.03, -0.01, 0.09, 0.008, False),
        (NECKB, 0.80, 0.0, -0.035, 0.01, 0.05, 0.010, False),     # larynx under the jaw
        # Brisket and chest.
        (CHEST, 0.92, 0.0, -0.13, 0.05, 0.10, 0.020, False),
        (CHEST, 0.70, 0.0, -0.17, 0.00, 0.12, 0.010, False),
        # Shoulder blade ridge and the triceps behind it.
        (FUL, 0.10, 0.03, 0.10, 0.03, 0.08, 0.010, True),
        (FUL, 0.55, 0.02, -0.02, -0.06, 0.07, 0.012, True),
        (CHEST, 0.85, 0.09, 0.05, -0.05, 0.06, -0.006, True),    # dip behind the shoulder
        # Withers and spine.
        (CHEST, 0.80, 0.0, 0.17, 0.0, 0.07, 0.008, False),
        (CHEST, 0.30, 0.0, 0.15, 0.0, 0.12, -0.004, False),
        # Ribs, belly and the flank hollow ahead of the hind leg.
        (CHEST, 0.45, 0.14, -0.04, 0.0, 0.14, 0.006, True),
        (PELVIS, 0.20, 0.13, -0.05, 0.10, 0.08, -0.016, True),
        (PELVIS, 0.45, 0.0, -0.20, 0.25, 0.10, -0.012, False),
        # Haunch: hip point, rump, the big thigh muscles behind, the stifle.
        (PELVIS, 0.20, 0.10, 0.12, 0.0, 0.06, 0.008, True),
        (HUL, 0.25, 0.03, 0.02, -0.07, 0.10, 0.016, True),
        (HUL, 0.60, 0.02, 0.00, 0.06, 0.05, 0.010, True),
        (HLL, 0.30, 0.0, 0.0, -0.03, 0.05, 0.006, True),          # gaskin
        # Knees, hocks and the tendons down the cannons (lean, bony lower legs).
        (FLL, 0.96, 0.0, 0.0, 0.0, 0.03, 0.004, True),
        (HLL, 0.97, 0.0, 0.01, -0.02, 0.03, 0.006, True),
        (FFL, 0.40, 0.0, 0.0, -0.012, 0.025, 0.003, True),
        (HFL, 0.40, 0.0, 0.0, -0.012, 0.025, 0.003, True),
        (FFL, 0.45, 0.012, 0.0, 0.0, 0.02, -0.002, True),
        (HFL, 0.45, 0.012, 0.0, 0.0, 0.02, -0.002, True),
        # Head: brow ridge, cheekbones, a narrower muzzle, nostril flare, the jaw line.
        (HEADB, 0.30, 0.035, 0.03, 0.0, 0.03, 0.005, True),
        (HEADB, 0.45, 0.04, -0.01, 0.0, 0.03, 0.004, True),
        (HEADB, 0.75, 0.03, 0.0, 0.0, 0.035, -0.005, True),
        (HEADB, 0.95, 0.017, 0.0, 0.0, 0.015, 0.003, True),
        (HEADB, 0.35, 0.0, -0.04, -0.02, 0.04, 0.006, False),
    ],
}
# Extra brushes for one sex.
ANATOMY_MALE = {
    "whitetail_deer": [
        (NECKB, 0.20, 0.0, 0.02, 0.0, 0.14, 0.014, False),        # rut-swollen neck
        (NECKB, 0.35, 0.05, 0.0, 0.0, 0.10, 0.008, True),
    ],
}

# Mirror a brush's side for the paired copy. Bones on the left (+x) mirror to the right.
MIRROR_BONE = {FUL: FUR, FLL: FLR, FFL: FFR, HUL: HUR, HLL: HLR, HFL: HFR}


def parse_guide(path):
    with open(path) as f:
        lines = [l.split() for l in f.read().splitlines() if l.strip()]
    it = iter(lines)
    head = next(it)
    species, sex = head[1], head[2]
    assert next(it)[0] == "RLAG"
    size = float(next(it)[1])
    nb = int(next(it)[1])
    joints, ends, radii = [], [], []
    for _ in range(nb):
        r = next(it)
        joints.append(Vector(map(float, r[2:5])))
        ends.append(Vector(map(float, r[5:8])))
        radii.append(float(r[8]))
    parts = []
    for _ in range(int(next(it)[1])):
        r = list(map(int, next(it)))
        parts.append({"part": r[0], "first": r[1], "last": r[2], "bones": r[4:4 + r[3]]})
    verts = [tuple(map(float, next(it))) for _ in range(int(next(it)[1]))]
    tris = [tuple(map(int, next(it))) for _ in range(int(next(it)[1]))]
    return dict(species=species, sex=sex, size=size, joints=joints, ends=ends, radii=radii, parts=parts, verts=verts,
                tris=tris)


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def part_object(g, pi):
    """One guide part as its own object (only its triangles), caps on its open ends."""
    p = g["parts"][pi]
    first, last = p["first"], p["last"]
    tris = [t for t in g["tris"] if all(first <= i < last for i in t)]
    bm = bmesh.new()
    vs = [bm.verts.new(g["verts"][i]) for i in range(first, last)]
    for t in tris:
        try:
            bm.faces.new([vs[i - first] for i in t])
        except ValueError:
            pass
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    edges = [e for e in bm.edges if e.is_boundary]
    if edges:
        bmesh.ops.holes_fill(bm, edges=edges, sides=0)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(f"part{pi}")
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(f"part{pi}", me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def apply_modifiers(ob):
    bpy.context.view_layer.objects.active = ob
    for m in list(ob.modifiers):
        bpy.ops.object.modifier_apply(modifier=m.name)


def bone_point(g, bone, t):
    return g["joints"][bone].lerp(g["ends"][bone], t)


def sculpt(ob, g, brushes, scale):
    """Push the skin out (or in) round each anatomy brush, along its normals."""
    me = ob.data
    n = len(me.vertices)
    co = np.zeros(n * 3)
    me.vertices.foreach_get("co", co)
    co = co.reshape(n, 3)
    me.calc_normals() if hasattr(me, "calc_normals") else None
    nor = np.zeros(n * 3)
    me.vertices.foreach_get("normal", nor)
    nor = nor.reshape(n, 3)
    disp = np.zeros(n)
    for (bone, t, side, up, fwd, radius, amount, mirror) in brushes:
        copies = [(bone, side)]
        if mirror:
            copies.append((MIRROR_BONE.get(bone, bone), -side))
        for b, sd in copies:
            c = bone_point(g, b, t) + Vector((sd, up, fwd)) * scale
            d = np.linalg.norm(co - np.array(c), axis=1)
            r = radius * scale
            w = np.clip(1.0 - d / r, 0.0, 1.0)
            w = w * w * (3.0 - 2.0 * w)
            disp += w * amount * scale
    co += nor * disp[:, None]
    me.vertices.foreach_set("co", co.ravel())
    me.update()


# Cross-sections: (bone, part, [(t, half width, half height), ...]) at size 1 in metres, the
# slice round its own middle scaled to them (faded in and out at the ends of the range).
# Whitetail: head ~30 cm long, 13 cm across the eyes tapering to a 5 cm muzzle, 12 cm deep
# at the brow; neck an upright oval ~36 cm round at the throat latch, ~60 cm at the base
# (field-dressing and taxidermy form charts: McKenzie/Van Dyke whitetail forms).
PROFILES = {
    "whitetail_deer": [
        (HEADB, HEAD, [(0.08, 0.052, 0.060), (0.30, 0.063, 0.058), (0.55, 0.048, 0.046), (0.78, 0.034, 0.036),
                       (0.92, 0.028, 0.031)]),
        (NECKB, NECK, [(0.06, 0.085, 0.125), (0.35, 0.066, 0.095), (0.70, 0.054, 0.078), (0.94, 0.050, 0.070)]),
    ],
}
PROFILE_MALE_NECK = {"whitetail_deer": 1.18}


def mesh_arrays(ob):
    me = ob.data
    n = len(me.vertices)
    co = np.zeros(n * 3)
    me.vertices.foreach_get("co", co)
    nor = np.zeros(n * 3)
    me.vertices.foreach_get("normal", nor)
    ed = np.zeros(len(me.edges) * 2, dtype=np.int64)
    me.edges.foreach_get("vertices", ed)
    return co.reshape(n, 3), nor.reshape(n, 3), ed.reshape(-1, 2)


def set_coords(ob, co):
    ob.data.vertices.foreach_set("co", co.ravel())
    ob.data.update()


def neighbour_mean(co, ed):
    acc = np.zeros_like(co)
    cnt = np.zeros(len(co))
    np.add.at(acc, ed[:, 0], co[ed[:, 1]])
    np.add.at(acc, ed[:, 1], co[ed[:, 0]])
    np.add.at(cnt, ed[:, 0], 1.0)
    np.add.at(cnt, ed[:, 1], 1.0)
    return acc / np.maximum(cnt, 1.0)[:, None]


def fill_creases(ob, scale, iterations=60, width=0.004):
    """Fills the sharp valleys where parts meet (a sculptor's fillet): only vertices whose
    neighbours sit outward of them (concave) move, so the rest of the form stays put."""
    co, nor, ed = mesh_arrays(ob)
    for i in range(iterations):
        lap = neighbour_mean(co, ed) - co
        concave = np.einsum("ij,ij->i", lap, nor)
        w = np.clip(concave / (width * scale * 0.25), 0.0, 1.0)
        co += lap * w[:, None]
        if i % 10 == 9:
            set_coords(ob, co)
            co, nor, ed = mesh_arrays(ob)
    set_coords(ob, co)


def shape_profiles(ob, g, profiles, scale, owner_of):
    """Scale each cross-section of a bone's part to the profile's width and depth."""
    co, nor, ed = mesh_arrays(ob)
    for bone, part, table in profiles:
        a, b = np.array(g["joints"][bone]), np.array(g["ends"][bone])
        axis = b - a
        length = np.linalg.norm(axis)
        axis /= length
        side = np.array([1.0, 0.0, 0.0])
        up = np.cross(axis, side)
        up /= np.linalg.norm(up)
        if up[1] < 0:
            up = -up
        rel = co - a
        t = rel @ axis / length
        mine = owner_of(co, part)
        ts = np.array([r[0] for r in table])
        hw = np.interp(t, ts, [r[1] * scale for r in table])
        hh = np.interp(t, ts, [r[2] * scale for r in table])
        fade = np.clip(np.minimum(t - ts[0], ts[-1] - t) / 0.08 + 1.0, 0.0, 1.0)
        sel = mine & (t > ts[0] - 0.08) & (t < ts[-1] + 0.08)
        bins = np.floor(t * 40).astype(int)
        x, y = rel @ side, rel @ up
        newx, newy = x.copy(), y.copy()
        for k in np.unique(bins[sel]):
            m = sel & (bins == k)
            if m.sum() < 8:
                continue
            cx, cy = (x[m].max() + x[m].min()) / 2, (y[m].max() + y[m].min()) / 2
            ex, ey = max((x[m].max() - x[m].min()) / 2, 1e-4), max((y[m].max() - y[m].min()) / 2, 1e-4)
            sx, sy = hw[m] / ex, hh[m] / ey
            f = fade[m]
            newx[m] = cx + (x[m] - cx) * (1 + (sx - 1) * f)
            newy[m] = cy + (y[m] - cy) * (1 + (sy - 1) * f)
        co = co + np.outer(newx - x, side) + np.outer(newy - y, up)
    set_coords(ob, co)


def relax(ob, factor, repeat):
    m = ob.modifiers.new("relax", "CORRECTIVE_SMOOTH")
    m.factor = factor
    m.iterations = repeat
    m.smooth_type = "LENGTH_WEIGHTED"
    m.use_only_smooth = True
    apply_modifiers(ob)


def render_preview(skin, g, path):
    """Grey clay renders from the side, the front three-quarter and below the chin."""
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "SINGLE"
    scene.render.resolution_x, scene.render.resolution_y = 900, 700
    for o in list(scene.collection.objects):
        if o != skin:
            o.hide_render = True
    # Frame by the skin itself (an elk is half again a whitetail's size).
    ys = [v.co.y for v in skin.data.vertices]
    h = (max(ys) - min(ys)) / 1.25
    # The game is Y-up, Blender Z-up: turn the skin for the pictures only.
    skin.rotation_euler = (math.pi / 2, 0.0, 0.0)
    bpy.context.view_layer.update()
    xs = [v.co.x for v in skin.data.vertices]
    zs = [v.co.z for v in skin.data.vertices]
    # Turned into Blender's frame: game z (forward) -> -y, game y (up) -> z.
    centre = Vector(((max(xs) + min(xs)) / 2, -(max(zs) + min(zs)) / 2, (max(ys) + min(ys)) / 2))
    cam_data = bpy.data.cameras.new("cam")
    cam_data.lens = 40
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    views = {"side": Vector((2.4, 0.0, 0.1)), "front": Vector((1.3, -1.9, 0.25)), "throat": Vector((0.7, -1.2, -0.35)),
             "rear": Vector((-1.2, 1.8, 0.3))}
    for name, off in views.items():
        target = centre + (Vector((0.0, -0.45 * h, 0.25 * h)) if name == "throat" else Vector())
        cam.location = target + off * h
        d = (target - cam.location).normalized()
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = f"{path}_{name}.png"
        bpy.ops.render.render(write_still=True)
    skin.rotation_euler = (0.0, 0.0, 0.0)
    bpy.data.objects.remove(cam)


def build(g, out_dir, target_tris, voxel, preview=None):
    clear_scene()
    scale = g["size"]
    soft = [i for i, p in enumerate(g["parts"]) if p["part"] in SOFT]
    objs = []
    for pi in soft:
        ob = part_object(g, pi)
        sub = ob.modifiers.new("sub", "SUBSURF")
        sub.levels = 2
        apply_modifiers(ob)
        objs.append(ob)
    # Guide parts kept separately, to cut the skin back into parts afterwards.
    trees = []
    for pi in soft:
        p = g["parts"][pi]
        first, last = p["first"], p["last"]
        tris = [tuple(i - first for i in t) for t in g["tris"] if all(first <= i < last for i in t)]
        trees.append(BVHTree.FromPolygons([g["verts"][i] for i in range(first, last)], tris))

    bpy.ops.object.select_all(action="DESELECT")
    for ob in objs:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    skin = bpy.context.view_layer.objects.active
    skin.data.remesh_voxel_size = voxel * scale
    skin.data.use_remesh_fix_poles = True
    bpy.ops.object.voxel_remesh()
    print(f"  remeshed: {len(skin.data.vertices)} vertices", flush=True)
    relax(skin, 0.5, 6)

    def owner_of(co, part):
        """Which vertices lie nearest a guide part of this kind."""
        best = np.full(len(co), 1e9)
        who = np.full(len(co), -1)
        for k, tr in enumerate(trees):
            for i, c in enumerate(co):
                hit = tr.find_nearest(Vector(c))
                if hit[0] is not None and hit[3] < best[i]:
                    best[i], who[i] = hit[3], g["parts"][soft[k]]["part"]
        return who == part

    profiles = PROFILES.get(g["species"], [])
    if profiles:
        if g["sex"] == "m" and g["species"] in PROFILE_MALE_NECK:
            k = PROFILE_MALE_NECK[g["species"]]
            profiles = [(b, p, [(t, w * k if b == NECKB else w, h * k if b == NECKB else h) for t, w, h in tab])
                        for b, p, tab in profiles]
        cache = {}

        def owner_cached(co, part):
            if "who" not in cache:
                best = np.full(len(co), 1e9)
                who = np.full(len(co), -1)
                for k, tr in enumerate(trees):
                    for i in range(len(co)):
                        hit = tr.find_nearest(Vector(co[i]))
                        if hit[0] is not None and hit[3] < best[i]:
                            best[i], who[i] = hit[3], g["parts"][soft[k]]["part"]
                cache["who"] = who
            return cache["who"] == part

        shape_profiles(skin, g, profiles, scale, owner_cached)
    fill_creases(skin, scale)
    relax(skin, 0.5, 4)

    brushes = list(ANATOMY.get(g["species"], []))
    if g["sex"] == "m":
        brushes += ANATOMY_MALE.get(g["species"], [])
    sculpt(skin, g, brushes, scale)
    relax(skin, 0.5, 4)

    dec = skin.modifiers.new("dec", "DECIMATE")
    dec.ratio = min(1.0, target_tris / max(1, len(skin.data.polygons) * 2))
    dec.use_collapse_triangulate = True
    apply_modifiers(skin)
    tri = skin.modifiers.new("tri", "TRIANGULATE")
    apply_modifiers(skin)
    relax(skin, 0.3, 2)

    if preview:
        render_preview(skin, g, preview)
    me = skin.data
    nv, nf = len(me.vertices), len(me.polygons)
    print(f"  decimated: {nv} vertices, {nf} triangles", flush=True)
    co = [v.co.copy() for v in me.vertices]
    nor = [v.normal.copy() for v in me.vertices]
    faces = [tuple(p.vertices) for p in me.polygons]

    # Each triangle to the nearest guide part...
    owner = []
    for f in faces:
        c = (co[f[0]] + co[f[1]] + co[f[2]]) / 3.0
        best, bi = 1e9, 0
        for k, tr in enumerate(trees):
            hit = tr.find_nearest(c)
            if hit[0] is not None and hit[3] < best:
                best, bi = hit[3], k
        owner.append(bi)
    # ...cleaned with a majority filter over edge neighbours (no lone specks).
    edge_faces = {}
    for fi, f in enumerate(faces):
        for a, b in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])):
            edge_faces.setdefault((min(a, b), max(a, b)), []).append(fi)
    nbrs = [[] for _ in faces]
    for fl in edge_faces.values():
        for a in fl:
            for b in fl:
                if a != b:
                    nbrs[a].append(b)
    for _ in range(3):
        new = owner[:]
        for fi in range(len(faces)):
            counts = {}
            for o in nbrs[fi]:
                counts[owner[o]] = counts.get(owner[o], 0) + 1
            if counts:
                best = max(counts, key=counts.get)
                if counts[best] >= 2 and best != owner[fi]:
                    new[fi] = best
        owner = new

    write_pack(g, out_dir, soft, owner, co, nor, faces)


def write_pack(g, out_dir, soft, owner, co, nor, faces):
    """Cut the skin into the guide's parts (owner: per face, an index into soft) and write it."""
    nf = len(faces)
    groups = []
    weld = []
    for k, pi in enumerate(soft):
        p = g["parts"][pi]
        remap = {}
        pos, nrm, idx = [], [], []
        for fi, f in enumerate(faces):
            if owner[fi] != k:
                continue
            for vi in f:
                if vi not in remap:
                    remap[vi] = len(pos)
                    pos.append(co[vi])
                    nrm.append(nor[vi])
                    weld.append(vi)
                idx.append(remap[vi])
        if idx:
            groups.append((p["part"], p["bones"], pos, nrm, idx))
    name = f"{g['species']}_{g['sex']}.apack"
    path = os.path.join(out_dir, name)
    with open(path, "wb") as f:
        f.write(b"RLA1")
        f.write(struct.pack("<fI", g["size"], len(groups)))
        for part, bones, pos, nrm, idx in groups:
            f.write(struct.pack("<iI", part, len(bones)))
            f.write(struct.pack(f"<{len(bones)}i", *bones))
            f.write(struct.pack("<I", len(pos)))
            f.write(np.array([c[:] for c in pos], dtype="<f4").tobytes())
            f.write(np.array([c[:] for c in nrm], dtype="<f4").tobytes())
            f.write(struct.pack("<I", len(idx)))
            f.write(np.array(idx, dtype="<u4").tobytes())
        f.write(struct.pack("<I", len(weld)))
        f.write(np.array(weld, dtype="<i4").tobytes())
    print(f"  wrote {path}: {len(groups)} parts, {len(weld)} vertices, {nf} triangles", flush=True)




def majority(faces, owner, rounds=3):
    """Clean the part cut: a face mostly surrounded by another part joins it."""
    edge_faces = {}
    for fi, f in enumerate(faces):
        for a, b in ((f[0], f[1]), (f[1], f[2]), (f[2], f[0])):
            edge_faces.setdefault((min(a, b), max(a, b)), []).append(fi)
    nbrs = [[] for _ in faces]
    for fl in edge_faces.values():
        for a in fl:
            for b in fl:
                if a != b:
                    nbrs[a].append(b)
    for _ in range(rounds):
        new = owner[:]
        for fi in range(len(faces)):
            counts = {}
            for o in nbrs[fi]:
                counts[owner[o]] = counts.get(owner[o], 0) + 1
            if counts:
                best = max(counts, key=counts.get)
                if counts[best] >= 2 and best != owner[fi]:
                    new[fi] = best
        owner = new
    return owner


def build_sdf(g, out_dir, target_tris, voxel, preview=None):
    """The anatomy sculpt (tools/wildlife/anatomy.py): blended shapes on the skeleton,
    marching cubes, relaxed and decimated in Blender, cut into the guide's parts."""
    from skimage.measure import marching_cubes
    clear_scene()
    s = g["size"]
    sk = {"joints": [np.array(j) / s for j in g["joints"]], "ends": [np.array(e) / s for e in g["ends"]]}
    eyes = []
    for p in g["parts"]:
        if p["part"] == EYE:
            pts = np.array(g["verts"][p["first"]:p["last"]])
            c = pts.mean(axis=0)
            eyes.append((c / s, float(np.linalg.norm(pts - c, axis=1).max()) / s))
    prims = [pr.scaled(s) for pr in anatomy.SPECIES[g["species"]](sk, eyes, g["sex"] == "m")]
    lo = np.min([pr.bounds()[0] for pr in prims], axis=0)
    hi = np.max([pr.bounds()[1] for pr in prims], axis=0)
    v = voxel * s
    # Big animals: keep the grid to ~24M cells (memory), at most a few mm coarser.
    v = max(v, float(np.prod(hi - lo) / 24e6) ** (1.0 / 3.0))
    f, lab, labels = anatomy.field(prims, lo, hi, v)
    verts, faces, _, _ = marching_cubes(f, 0.0, spacing=(v, v, v))
    verts += lo
    print(f"  sculpted: {len(prims)} shapes, grid {f.shape}, {len(verts)} vertices", flush=True)
    me = bpy.data.meshes.new("skin")
    me.from_pydata([tuple(x) for x in verts], [], [tuple(int(i) for i in t) for t in faces])
    me.update()
    skin = bpy.data.objects.new("skin", me)
    bpy.context.scene.collection.objects.link(skin)
    bpy.context.view_layer.objects.active = skin
    relax(skin, 0.5, 8)
    dec = skin.modifiers.new("dec", "DECIMATE")
    dec.ratio = min(1.0, target_tris / max(1, len(skin.data.polygons)))
    dec.use_collapse_triangulate = True
    apply_modifiers(skin)
    skin.modifiers.new("tri", "TRIANGULATE")
    apply_modifiers(skin)
    relax(skin, 0.3, 2)
    if preview:
        render_preview(skin, g, preview)
    me = skin.data
    # Outward-facing check: the skin's signed volume must be positive (else it renders inside out).
    vol = sum(me.vertices[p.vertices[0]].co.dot(me.vertices[p.vertices[1]].co.cross(me.vertices[p.vertices[2]].co))
              for p in me.polygons) / 6.0
    if vol <= 0.0:
        raise RuntimeError(f"skin is inside out (volume {vol:.4f})")
    print(f"  volume {vol * 1000:.1f} litres", flush=True)
    co = [x.co.copy() for x in me.vertices]
    nor = [x.normal.copy() for x in me.vertices]
    faces = [tuple(p.vertices) for p in me.polygons]
    print(f"  decimated: {len(co)} vertices, {len(faces)} triangles", flush=True)
    # Labels -> guide parts.
    soft = [i for i, p in enumerate(g["parts"]) if p["part"] in SOFT]
    def guide_part(label):
        want = {"body": BODY, "neck": NECK, "head": HEAD}.get(label, LEG)
        leg_bone = {"leg_fl": FUL, "leg_fr": FUR, "leg_hl": HUL, "leg_hr": HUR}.get(label)
        for k, pi in enumerate(soft):
            p = g["parts"][pi]
            if p["part"] == want and (leg_bone is None or leg_bone in p["bones"]):
                return k
        raise RuntimeError(f"no guide part for {label}")
    part_of_label = [guide_part(l) for l in labels]
    shape = np.array(lab.shape)
    def label_at(x):
        i = np.clip(np.round((np.array(x) - lo) / v).astype(int), 0, shape - 1)
        for r in range(0, 4):  # nearest labelled voxel
            sl = tuple(slice(max(0, i[a] - r), min(shape[a], i[a] + r + 1)) for a in range(3))
            block = lab[sl]
            got = block[block >= 0]
            if got.size:
                return int(np.bincount(got).argmax())
        return 0
    vlab = [part_of_label[label_at(c)] for c in co]
    owner = []
    for t in faces:
        ls = [vlab[i] for i in t]
        owner.append(max(set(ls), key=ls.count))
    owner = majority(faces, owner)
    write_pack(g, out_dir, soft, owner, co, nor, faces)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--guide-tool", required=True)
    ap.add_argument("--species", required=True, nargs="+")
    ap.add_argument("--sex", default="both")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "assets", "animals"))
    ap.add_argument("--tris", type=int, default=24000)
    ap.add_argument("--preview", help="write clay renders to this path prefix")
    ap.add_argument("--voxel", type=float, default=0.0035, help="remesh voxel at size 1 (metres)")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    sexes = ["m", "f"] if a.sex == "both" else [a.sex]
    with tempfile.TemporaryDirectory() as tmp:
        for sp in a.species:
            for sex in sexes:
                guide = os.path.join(tmp, f"{sp}_{sex}.txt")
                subprocess.run([a.guide_tool, sp, sex, guide], check=True)
                print(f"{sp} {sex}:", flush=True)
                g = parse_guide(guide)
                how = build_sdf if g["species"] in anatomy.SPECIES else build
                how(g, a.out, a.tris, a.voxel, a.preview and f"{a.preview}_{sp}_{sex}")


if __name__ == "__main__":
    main()
