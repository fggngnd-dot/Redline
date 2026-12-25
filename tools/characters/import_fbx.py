"""Reads a character made in MakeHuman / MPFB (exported as FBX) for the pack tools.

    python3 tools/characters/import_fbx.py --fbx Heroine.fbx --mpfb /tmp/mpfb2/src/mpfb/data \
        --out /tmp/heroine.npz [--fit-spec /tmp/heroine_targets.json]

Writes an .npz with every mesh of the FBX in rest pose (metres, Y up, +Z
forward, feet on the ground, the frame the pack tools use): for each mesh
<name>_co (vertices), _tris (triangles), _tl (their loops), _uv (per loop)
and _lv (loop -> vertex). build_wardrobe.py takes its clothes from it
(garments of kind "import") and build_groom.py its hair ("groom": {"import": ...}).

--fit-spec: the body, too. MPFB builds a body from the MakeHuman base mesh
with its sliders (macro targets), deleting the skin under the clothes. The
body's vertices are matched to base.obj by UV (exact: the same UV layout),
then the macro targets (gender/age/muscle/weight/height/proportions/breast
for the body's sex and age) are fitted to it by non-negative least squares
with a free offset. For a body made with sliders alone the fit is exact (the
Heroine: under 0.01 mm), so the spec's "targets" rebuild her in
build_character.py. The fitted weights go to this JSON file.

Needs bpy (Blender as a Python module) and numpy/scipy. vvslov's own
characters only (or ones whose every asset is CC0/CC-BY and credited):
check each clothes/hair asset's licence before a pack ships it.
"""

import argparse
import glob
import gzip
import json
import os
import sys

import numpy as np


def export_meshes(fbx):
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=fbx)
    for arm in [o for o in bpy.data.objects if o.type == "ARMATURE"]:
        arm.data.pose_position = "REST"
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    out = {}
    for o in bpy.data.objects:
        if o.type != "MESH":
            continue
        oe = o.evaluated_get(dg)
        me = oe.to_mesh()
        me.calc_loop_triangles()
        mw = o.matrix_world
        co = np.array([tuple(mw @ v.co) for v in me.vertices], np.float32)
        co = co[:, [0, 2, 1]] * np.array([1, 1, -1], np.float32)  # Blender Z up -> Y up, +Z forward
        tris = np.array([tuple(t.vertices) for t in me.loop_triangles], np.int32)
        tl = np.array([tuple(t.loops) for t in me.loop_triangles], np.int32)
        uvl = me.uv_layers.active
        uv = np.zeros(len(me.loops) * 2, np.float32)
        if uvl:
            uvl.data.foreach_get("uv", uv)
        lv = np.zeros(len(me.loops), np.int32)
        me.loops.foreach_get("vertex_index", lv)
        key = o.name.split(".", 1)[1] if "." in o.name else o.name
        out[key + "_co"], out[key + "_tris"], out[key + "_tl"] = co, tris, tl
        out[key + "_uv"], out[key + "_lv"] = uv.reshape(-1, 2), lv
        print("[import]", key, len(co), "vertices", len(tris), "triangles", flush=True)
        oe.to_mesh_clear()
    return out


def read_target(path, n):
    D = np.zeros((n, 3))
    with gzip.open(path, "rt") as f:
        for line in f:
            if line.strip() and not line.startswith("#"):
                a = line.split()
                D[int(a[0])] = [float(a[1]), float(a[2]), float(a[3])]
    return D


def fit_body(meshes, mpfb, body_key, sex_age):
    from scipy.optimize import nnls
    from scipy.spatial import cKDTree
    V, VT, fv, g = [], [], [], None
    for line in open(os.path.join(mpfb, "3dobjs", "base.obj")):
        if line.startswith("v "):
            V.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("vt "):
            VT.append([float(x) for x in line.split()[1:3]])
        elif line.startswith("g "):
            g = line.split()[1]
        elif line.startswith("f ") and g == "body":
            for t in line.split()[1:]:
                a = t.split("/")
                fv.append((int(a[0]) - 1, int(a[1]) - 1))
    V, VT = np.array(V), np.array(VT)
    fv = np.array(sorted(set(fv)))
    co, uv, lv = meshes[body_key + "_co"], meshes[body_key + "_uv"], meshes[body_key + "_lv"]
    dist, idx = cKDTree(VT[fv[:, 1]]).query(uv)
    print("[import] body UV match: worst %.2e" % dist.max(), flush=True)
    base_of_loop = fv[idx, 0]
    acc = np.zeros((len(V), 3))
    cnt = np.zeros(len(V))
    np.add.at(acc, base_of_loop, co[lv] * 10.0)  # decimetres, like base.obj
    np.add.at(cnt, base_of_loop, 1)
    K = np.nonzero(cnt)[0]
    H = acc[K] / cnt[K][:, None]
    T = os.path.join(mpfb, "targets")
    files = sorted(glob.glob(T + "/macrodetails/**/*%s*.target.gz" % sex_age, recursive=True) +
                   glob.glob(T + "/breast/*%s*.target.gz" % sex_age))
    B = [read_target(p, len(V)) for p in files]
    cols = [b[K].ravel() for b in B]
    for ax in range(3):
        e = np.zeros((len(K), 3))
        e[:, ax] = 1
        cols += [e.ravel(), -e.ravel()]
    w, res = nnls(np.stack(cols, 1), (H - V[K]).ravel(), maxiter=5000)
    print("[import] %d of %d base vertices seen, %d targets, rms error %.4f mm" %
          (len(K), len(V), len(B), np.sqrt(res ** 2 / len(K)) * 100), flush=True)
    return {os.path.relpath(p, T)[:-len(".target.gz")]: round(float(x), 4) for p, x in zip(files, w[:len(B)]) if x > 1e-4}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fbx", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--mpfb", help="MPFB2 src/mpfb/data folder (for --fit-spec)")
    ap.add_argument("--fit-spec", help="write the fitted body targets to this JSON file")
    ap.add_argument("--body", default="body", help="the body mesh's name")
    ap.add_argument("--sex-age", default="female-young", help="which macro targets to fit, e.g. male-young")
    args = ap.parse_args()
    meshes = export_meshes(args.fbx)
    np.savez_compressed(args.out, **meshes)
    if args.fit_spec:
        if not args.mpfb:
            sys.exit("--fit-spec needs --mpfb")
        json.dump(fit_body(meshes, args.mpfb, args.body, args.sex_age), open(args.fit_spec, "w"), indent=2)


if __name__ == "__main__":
    main()
