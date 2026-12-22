"""Turns the time car's Blender file into the game's car pack (RLCARPK2), with the body
reworked into Redline's own design on the way (see rework()).

    pip install bpy numpy
    python tools/cars/timecar/import_time_car.py time-car.blend [--out assets/cars]

The .blend is vvslov's own build (every part drawn by script in Blender: no downloaded models,
textures or generated art). Scripts inside it are never run. Blender is Z up with the nose
toward -Y and the car's left at +X; the game has Y up, nose +Z, left +X:
game (x, y, z) = blender (x, z, -y).

Meshes written:
  body   the shell, cabin, doors, power-bay lid, plate, steering wheel, booster and trash
         reactor at rest (wheels, calipers and hover arms come from the game's own wheel builder)
  glass  the gullwing canopy halves and the inner screen
  mid    the middle-distance body, far: the far body

The wheels are the game's own, at the sizes and places in aeon-hourglass.json (next to this
file). The source is a show car: its tyres stood 41 mm proud of the fenders and its wheel tubs
cleared only ~20 mm of bump. Here the tyres sit tucked under the fenders (tracks 1,765 / 1,745 mm)
and the body rides RIDE_LIFT higher (ground clearance 66 -> 96 mm, a road supercar's), which
with the game's 35 mm of bump keeps every tyre pose clear of the body
(tools/cars/check_wheels.py: full lock, bump and droop).
"""
import json
import argparse
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import build_car  # noqa: E402  (write_pack, Part, the read-back check)

SLUG = "aeon-hourglass"
RIDE_LIFT = 0.03  # m the body sits higher than in the source (see above)
MATERIAL_IDS = {"Plain": 0, "Emissive": 6, "Paint": 11, "Metal": 12, "Glass": 13, "Lamp": 14}
BODY_PARTS = ["body", "door_left", "door_right", "fuel_hatch", "plate_panel", "steering", "booster", "reactor_trash"]
GLASS_PARTS = ["door_glass_left", "door_glass_right", "glass"]


def mesh_arrays(ob):
    """Per-corner positions (game frame), normals, colours, uv and material ids, triangulated."""
    me = ob.data
    me.calc_loop_triangles()
    mw = np.array(ob.matrix_world)
    nv = len(me.vertices)
    co = np.zeros(nv * 3, np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3]
    col = np.ones((nv, 4), np.float32)
    if "Col" in me.color_attributes:
        me.color_attributes["Col"].data.foreach_get("color", col.reshape(-1))
    prm = np.zeros((nv, 4), np.float32)
    if "Prm" in me.color_attributes:
        me.color_attributes["Prm"].data.foreach_get("color", prm.reshape(-1))
    nl = len(me.loops)
    lv = np.zeros(nl, np.int64)
    me.loops.foreach_get("vertex_index", lv)
    ln = np.zeros(nl * 3, np.float32)
    me.corner_normals.foreach_get("vector", ln)
    ln = ln.reshape(-1, 3) @ mw[:3, :3].T
    nt = len(me.loop_triangles)
    tl = np.zeros(nt * 3, np.int64)
    me.loop_triangles.foreach_get("loops", tl)
    tp = np.zeros(nt, np.int64)
    me.loop_triangles.foreach_get("polygon_index", tp)
    pm = np.zeros(len(me.polygons), np.int64)
    me.polygons.foreach_get("material_index", pm)
    names = [m.name if m else "Plain" for m in me.materials]
    mat_of_poly = np.array([MATERIAL_IDS.get(names[i] if i < len(names) else "Plain", 0) for i in pm], np.int64)
    # One game vertex per (point, normal, material) used by the triangles.
    corner_mat = np.repeat(mat_of_poly[tp], 3)
    key = np.concatenate([lv[tl][:, None].astype(np.float64), np.round(ln[tl] * 1000.0), corner_mat[:, None]], axis=1)
    uniq, inverse = np.unique(key, axis=0, return_inverse=True)
    first = np.zeros(len(uniq), np.int64)
    first[inverse[::-1]] = np.arange(len(inverse))[::-1]
    v = lv[tl][first]
    to_game = lambda a: np.stack([a[:, 0], a[:, 2], -a[:, 1]], axis=1)  # noqa: E731
    return dict(P=to_game(co[v]), N=to_game(ln[tl][first]), C=col[v, :3], M=corner_mat[first],
                UV=prm[v, :2], T=inverse.reshape(-1))


def rework(a, name):
    """Redline's own lines over the source shape (the source followed a real concept car):
    - the nose drawn 70 mm longer and dropped into a sharper blade between the intakes,
    - the cabin's crest raised 30 mm and pulled 60 mm forward (a cab-forward canopy),
    - the tail's full-width light bar cut back to two hourglass lamps, one each side, the
      rest of the bar smoked over (the lit upright edges go dark too).
    Applied the same to every LOD so they keep matching."""
    P = a["P"]
    z, y, x = P[:, 2], P[:, 1], np.abs(P[:, 0])
    # Nose: points ahead of the front axle slide forward, more the further ahead and lower.
    ahead = np.clip((z - 1.6) / 0.72, 0.0, 1.0)
    P[:, 2] += 0.07 * ahead ** 1.5
    blade = ahead ** 2 * np.clip(1.0 - x / 0.55, 0.0, 1.0) * np.clip((0.55 - y) / 0.35, 0.0, 1.0)
    P[:, 2] += 0.03 * blade
    # Canopy: the upper body between the axles, raised at its crest and shifted forward.
    cab = np.exp(-0.5 * ((z - 0.05) / 0.75) ** 2) * np.clip((y - 0.72) / 0.3, 0.0, 1.0)
    P[:, 1] += 0.03 * cab
    P[:, 2] += 0.06 * cab
    # Tail lamps: keep two hourglass shapes (narrow waist, wide top and bottom) each side.
    M, C, UV = a["M"], a["C"], a["UV"]
    tail = (M == 14) & (z < -2.0)
    edge = (M == 6) & (z < -1.9) & (x > 0.85)
    cx, hw = 0.68, 0.16  # lamp centre (from the middle) and half width
    rel = (x - cx) / hw
    ymid = np.median(y[tail]) if np.any(tail) else 0.6
    t = np.clip(np.abs(y - ymid) / 0.05, 0.0, 1.0)
    waist = 0.25 + 0.75 * t  # half width allowed at this height, as a share of hw
    keep = tail & (np.abs(rel) < waist)
    smoke = (tail & ~keep) | edge
    M[smoke] = 0
    C[smoke] = (0.035, 0.03, 0.032)
    UV[smoke] = 0.0
    a["N"] = a["N"] / np.maximum(np.linalg.norm(a["N"], axis=1, keepdims=True), 1e-9)
    return a


with open(os.path.join(HERE, SLUG + ".json")) as _f:
    WHEELS = json.load(_f)


def merge(objs, name):
    part = build_car.Part(name)
    P, N, C, M, UV, T = [], [], [], [], [], []
    base = 0
    for ob in objs:
        a = rework(mesh_arrays(ob), name)
        a["P"][:, 1] += RIDE_LIFT
        P.append(a["P"]); N.append(a["N"]); C.append(a["C"]); M.append(a["M"]); UV.append(a["UV"])
        T.append(a["T"] + base)
        base += len(a["P"])
    part.p = [tuple(p) for p in np.concatenate(P)]
    part.n = [tuple(n) for n in np.concatenate(N)]
    part.c = [tuple(c) for c in np.concatenate(C)]
    part.m = list(np.concatenate(M).astype(int))
    part.uv = [tuple(u) for u in np.concatenate(UV)]
    t = np.concatenate(T).reshape(-1, 3)
    part.tris = [tuple(int(i) for i in tri) for tri in t]
    return part


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("blend")
    ap.add_argument("--out", default=os.path.join(build_car.REPO, "assets", "cars"))
    args = ap.parse_args()
    bpy.context.preferences.filepaths.use_scripts_auto_execute = False
    bpy.ops.wm.open_mainfile(filepath=os.path.abspath(args.blend), load_ui=False)
    ob = bpy.data.objects
    meshes = [("body", merge([ob[n] for n in BODY_PARTS], "body")),
              ("glass", merge([ob[n] for n in GLASS_PARTS], "glass")),
              ("mid", merge([ob["mid"]], "mid")),
              ("far", merge([ob["far"]], "far"))]
    out = os.path.join(args.out, SLUG, SLUG + ".carpack")
    build_car.write_pack(out, meshes)
    for name, p in meshes:
        print("  %-5s %7d triangles" % (name, len(p.tris)))
    print("  wrote", out)


if __name__ == "__main__":
    main()
