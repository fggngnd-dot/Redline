"""Readies one of vvslov's semi tractors (the semis hand-over: semis-models-N/<key>.glb, _lods.glb, .json) for heavy.py.

The semis come straight from their Blender kit: the close-up model is about 2 million triangles (the game draws up to
~870k up close), the model stands with its front axle at the origin, its lamps are LEDs behind lenses, and the file has
no `redline` section. This writes a folder <out>/<key>/ the way the earlier heavy trucks came (the overland_590):

  <key>.glb        the close-up model thinned to fit (Blender's collapse decimation, pieces kept whole), centred on its
                   length, its pieces named the way heavy.py's drivers know them (door_front_L, knuckle_FL, wiper0...)
  <key>_lods.glb   the distance models, centred and renamed the same way
  <key>.json       the file's own notes with a `redline` section: axles, tyres, lock, seats, points, moving pieces

and the LEDs become the game's lamps by where they sit: white ones at the front low down headlamps, at the back reversing
lamps; amber ones at the front and back signals, the rest marker lamps; red ones tail lamps.

Run with Blender's Python (bpy 5.3: python3.13 -m venv v; v/bin/pip install bpy==5.3.1 numpy):
    v/bin/python semis_prep.py SRC_DIR KEY OUT_DIR [--budget 820000]
"""
import argparse
import json
import math
import os
import re
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

# Piece names the converter's drivers know.
RENAME = {"door_L": "door_front_L", "door_R": "door_front_R", "locker_L": "door_luggage_L", "locker_R": "door_luggage_R",
          "steer_FL": "knuckle_FL", "steer_FR": "knuckle_FR", "wiper_L": "wiper0", "wiper_R": "wiper1", "wiper": "wiper0"}


def b2r(v):
    """A Blender-frame direction (+X nose, +Y left, +Z up) in the game's (+X left, +Y up, +Z nose)."""
    return [float(v[1]), float(v[2]), float(v[0])]


def world_tris(objs):
    return sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in objs)


def mesh_objects():
    return [o for o in bpy.data.objects if o.type == "MESH"]


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    return [o for o in bpy.data.objects if o.parent is None]


def bounds():
    lo, hi = np.full(3, 1e9), np.full(3, -1e9)
    for o in mesh_objects():
        M = o.matrix_world
        P = np.array([tuple(M @ v.co) for v in o.data.vertices])
        if len(P):
            lo, hi = np.minimum(lo, P.min(0)), np.maximum(hi, P.max(0))
    return lo, hi


def centre(shift):
    """Moves the whole model `shift` along its length (Blender -Y is glTF +Z: the nose)."""
    for o in [o for o in bpy.data.objects if o.parent is None]:
        o.matrix_world = Matrix.Translation((0.0, -shift, 0.0)) @ o.matrix_world
    bpy.context.view_layer.update()  # (the pieces nested in others take their new places only now)


def rename():
    for o in list(bpy.data.objects):
        base = re.sub(r"_LOD\d+$", "", o.name)
        tail = o.name[len(base):]
        if base in RENAME:
            o.name = RENAME[base] + tail
    # Back wheels by axle: wheel_R1L -> wheel_RL, wheel_R2L -> wheel_R2L, wheel_R3L -> wheel_R3L (the 590's names).
    for o in list(bpy.data.objects):
        m = re.match(r"^wheel_R1([LR])(_LOD\d+)?$", o.name) or re.match(r"^wheel_([LR])(_LOD\d+)?$", o.name)
        if m:
            o.name = "wheel_R" + m.group(1) + (m.group(2) or "")


def lamp_materials(lo, hi):
    """Gives the LED faces the game's lamp materials by where they sit (glTF frame from Blender's: z = -y_blender)."""
    made = {}

    def mat(name, like):
        if name not in made:
            m = bpy.data.materials.get(name) or like.copy()
            m.name = name
            made[name] = m
        return made[name]

    front, back = -lo[1], -hi[1]  # the nose's and tail's glTF z
    for o in mesh_objects():
        me = o.data
        names = [s.material.name if s.material else "" for s in o.material_slots]
        if not any(n in ("led_white", "led_amber", "led_red") for n in names):
            continue
        M = o.matrix_world
        slot_of = {}
        for p in me.polygons:
            n = names[p.material_index] if p.material_index < len(names) else ""
            if n not in ("led_white", "led_amber"):
                continue
            c = M @ p.center
            z, y = -c[1], c[2]
            at_front, at_back = z > front - 0.9, z < back + 0.6
            if n == "led_white":
                want = "lamp_head" if at_front and y < 1.9 else "lamp_reverse" if at_back else None
            else:
                want = "lamp_signal" if (at_front and y < 1.9) or (at_back and y < 1.5) else "lamp_marker"
            if want is None:
                continue
            if want not in slot_of:
                like = o.material_slots[p.material_index].material
                o.data.materials.append(mat(want, like))
                slot_of[want] = len(o.data.materials) - 1
            p.material_index = slot_of[want]


def decimate(budget):
    objs = mesh_objects()
    wheels = [o for o in objs if o.name.startswith("wheel_")]
    others = [o for o in objs if o not in wheels]
    # The near pack holds the body's pieces and one front and one back wheel.
    per_wheel = max((world_tris([w]) for w in wheels), default=0)
    have = world_tris(others) + 2 * per_wheel
    if have <= budget:
        return have, have
    big = [o for o in others if world_tris([o]) > 4000]
    small = world_tris(others) - world_tris(big)
    ratio = max(0.05, (budget - small - 2 * per_wheel) / max(world_tris(big), 1))
    for o in big:
        mod = o.modifiers.new("thin", "DECIMATE")
        mod.decimate_type = "COLLAPSE"
        mod.ratio = ratio
        mod.use_collapse_triangulate = True
        bpy.context.view_layer.objects.active = o
        o.select_set(True)
        with bpy.context.temp_override(object=o, active_object=o):
            bpy.ops.object.modifier_apply(modifier=mod.name)
    return have, world_tris(others) + 2 * per_wheel


def export(path):
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_apply=True,
                              export_animations=False, export_cameras=False, export_lights=False,
                              export_extras=False)


def gltf(o):
    """An object's world position in the glTF frame (+Y up, +Z nose: from Blender's Z up, nose -Y)."""
    p = o.matrix_world.translation
    return np.array([p[0], p[2], -p[1]])


# The trailers' weights (kg): empty, and the load the game carries them with (a van's pallets, the tipper's ore; the
# lowboy and the car hauler run empty: what they carry is another vehicle).
TRAILER_MASS = {"streamt": (3600, 5000), "fridge": (7300, 19000), "lowboy": (21000, 0), "curtain": (6800, 22000),
                "boxframe": (7400, 20000), "sidetip": (7800, 30000), "carhaul": (15500, 0)}


def redline_section(spec, lo, hi, key="", shift=0.0):
    """The `redline` section heavy.py reads, from the model (positions) and the file's pieces (axes and ranges)."""
    objs = {o.name: o for o in bpy.data.objects}
    wheels = {n: gltf(o) for n, o in objs.items() if n.startswith("wheel_") and not n.endswith(tuple("_LOD%d" % i for i in range(4)))}
    # Tyre sizes from each wheel's own mesh: its tyre's outer radius, the bead (rim), and the width across it.
    def tyre_of(name):
        o = objs[name]
        M = o.matrix_world
        c = gltf(o)
        names = [s.material.name if s.material else "" for s in o.material_slots]
        P, T = [], []
        for p in o.data.polygons:
            for vi in p.vertices:
                v = M @ o.data.vertices[vi].co
                P.append((v[0], v[2], -v[1]))
                T.append(names[p.material_index] if p.material_index < len(names) else "")
        P = np.array(P) - c
        T = np.array(T)
        rad = np.hypot(P[:, 1], P[:, 2])
        tyre = T == "tire"
        R = float(rad.max())
        rim = float(rad[tyre].min()) if tyre.any() else 0.55 * R
        width = float(np.ptp(P[tyre, 0])) if tyre.any() else 0.3
        return R, rim, width, P[tyre, 0] if tyre.any() else P[:, 0]

    axles = {}
    for n, c in wheels.items():
        m = re.match(r"^wheel_(F\d?|R\d?|P)([LR])$", n)
        if m:
            axles.setdefault(m.group(1), []).append((n, c))
    pieces = spec["pieces"]
    lock = 30.0
    if "steer_FL" in pieces and isinstance(pieces["steer_FL"]["limits"], list):
        lock = float(max(abs(x) for x in pieces["steer_FL"]["limits"]))
    out = []
    for name in sorted(axles, key=lambda a: -np.mean([c[2] for _, c in axles[a]])):
        ws = axles[name]
        z = float(np.mean([c[2] for _, c in ws]))
        left = [c for n, c in ws if n.endswith("L")]
        right = [c for n, c in ws if n.endswith("R")]
        R, rim, width, xs = tyre_of(next(n for n, _ in ws if n.endswith("L")))
        twin = name != "F" and width > 0.45
        single = width
        spacing = 0.0
        if twin:
            # Two tyres side by side: the gap between them from where the tyre's points bunch.
            xs = np.sort(xs)
            gaps = np.diff(xs)
            k = int(np.argmax(gaps))
            single = float(max(xs[k] - xs[0], xs[-1] - xs[k + 1]))
            spacing = float((xs[-1] + xs[k + 1]) * 0.5 - (xs[k] + xs[0]) * 0.5)
            if single > spacing:
                # Duals that touch (no gap between them to find): each as wide as the spacing of their middles.
                spacing = float(0.5 * (xs[-1] - xs[0]))
                single = spacing - 0.004
        track = float(left[0][0] - right[0][0]) if left and right else 2.0
        out.append({"z": z, "name": "F" if name == "F" else ("R" if name in ("R", "R1") else name), "track": track,
                    "wheel_centre_height": float(np.mean([c[1] for _, c in ws])), "tyre_radius": R, "tyre_width": single,
                    "rim_radius": rim, "twin": twin, "twin_spacing": spacing,
                    "steering_lock_deg": lock if name == "F" else 0, "driven": name != "F" and name != "P",
                    "bump": 0.08, "droop": 0.09, "liftable": name == "P"})
    drive = spec.get("drive", "")
    towed = drive.startswith("towed")
    if towed:
        for a in out:
            a.update(driven=False, steering_lock_deg=0, liftable=False)
        if len(out) == 1:
            # One axle: the game's trailer stands on two (its front and back pair), so two 2 cm apart.
            out = [dict(out[0], z=out[0]["z"] + 0.01), dict(out[0], z=out[0]["z"] - 0.01, name="R2")]
    if towed:
        pass
    elif "6x4" in drive or "three driven" in drive:
        pass
    elif ("4x2" in drive) and len(out) > 2:
        for a in out[2:]:
            a["driven"] = False
    if "roll free" in drive:
        for a in out:
            a["driven"] = a["name"] == "R"
    front = out[0]
    if towed:
        lock = 0.0
    # Moving pieces: pivots from the model, axes and ranges from the file.
    moving = {}
    for raw, m in pieces.items():
        if raw.startswith("wheel_"):
            continue
        name = RENAME.get(raw, raw)
        o = objs.get(name)
        if o is None:
            continue
        lim, ax = m["limits"], m["axis"]
        if isinstance(ax, str):
            ax = {"x": [1, 0, 0], "y": [0, 1, 0], "z": [0, 0, 1]}.get(ax.lower(), [0, 0, 1])
        entry = {"pivot": [round(float(v), 4) for v in gltf(o)]}
        if lim == "spin":
            entry.update(axis=b2r(ax), spin=True)
        elif isinstance(lim, dict):
            # (The file's vector is the move per unit of its range: the eyelid rams' 2.25 cm over 0-1.)
            v = b2r(lim["vector"])
            n = math.sqrt(sum(x * x for x in v)) or 1.0
            entry.update(axis=[x / n for x in v], slide=n * float(max(abs(x) for x in lim["range"])))
        elif isinstance(lim, list):
            a, b = float(lim[0]), float(lim[1])
            sign = -1.0 if abs(a) > abs(b) else 1.0
            entry.update(axis=[sign * v for v in b2r(ax)], open=max(abs(a), abs(b)))
        else:
            continue
        if name.startswith("knuckle_"):
            entry["open"] = lock
        moving[name] = entry
    # Seats from the steering wheel (the 590's driver sits 18 cm below and 36 cm behind its hub), points.
    seats, points = {}, {}
    if "steering_wheel" in objs:
        s = gltf(objs["steering_wheel"])
        seats["seat_driver"] = [round(float(s[0]), 4), round(float(s[1] - 0.18), 4), round(float(s[2] - 0.355), 4)]
        seats["seat_passenger"] = [-seats["seat_driver"][0]] + seats["seat_driver"][1:]
    points.update(seats)
    if "fifth_wheel" in objs:
        f = gltf(objs["fifth_wheel"])
        points["fifth_wheel_kingpin"] = [0.0, round(float(f[1] + 0.075), 4), round(float(f[2]), 4)]
    # Exhaust tips: the highest exhaust points on each side, when they stand above the cab's roof line (stacks).
    ex = []
    for o in mesh_objects():
        names = [s.material.name if s.material else "" for s in o.material_slots]
        if "exhaust" not in names:
            continue
        M = o.matrix_world
        k = names.index("exhaust")
        for p in o.data.polygons:
            if p.material_index == k:
                c = M @ p.center
                ex.append((c[0], c[2], -c[1]))
    if ex:
        ex = np.array(ex)
        for side, nm in ((1, "exhaust_tip_L"), (-1, "exhaust_tip_R")):
            e = ex[ex[:, 0] * side > 0.2]
            if len(e):
                top = e[np.argmax(e[:, 1])]
                points[nm] = [round(float(v), 4) for v in top]
    extra = {}
    if towed:
        # The file's own points (its frame: +X nose, +Y left, +Z up, the kingpin at the origin), moved as the model was.
        for nm, v in spec.get("points", {}).items():
            g = b2r(v)
            points[nm] = [round(g[0], 4), round(g[1], 4), round(g[2] + shift, 4)]
        if "kingpin" in objs:
            k = gltf(objs["kingpin"])
            assert abs(k[2] - points["kingpin"][2]) < 0.05, (k, points["kingpin"])
        zs = [a["z"] for a in out]
        floor = objs.get("load")
        y = float(gltf(floor)[1]) if floor is not None else 1.4
        points["load_floor"] = [0.0, round(y, 4), round(0.5 * (points["kingpin"][2] + float(np.mean(zs))), 4)]
        mass, load = TRAILER_MASS.get(key, (7000, 18000))
        extra = {"towed": True, "mass_kg": mass, "load_mass_kg": load}
    size = [round(float(v), 3) for v in (hi[1] - lo[1], hi[0] - lo[0], hi[2] - lo[2])]
    return {**extra, "size": size, "axles": out, "tyre": {"radius": front["tyre_radius"], "width": front["tyre_width"],
            "rim_radius": front["rim_radius"], "rear_twin": any(a["twin"] for a in out)}, "steer_lock": lock,
            "suspension_travel": 0.17, "seats": seats, "points": points, "moving": moving,
            "badges": {}, "game_id": spec.get("name", "")}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("key")
    ap.add_argument("out")
    ap.add_argument("--budget", type=int, default=820000)
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    spec = json.load(open(os.path.join(a.src, a.key + ".json")))
    dst = os.path.join(a.out, a.key)
    os.makedirs(dst, exist_ok=True)

    load(os.path.join(a.src, a.key + ".glb"))
    lo, hi = bounds()
    shift = 0.5 * (lo[1] + hi[1])  # Blender y of the middle of its length
    centre(shift)
    rename()
    lo, hi = bounds()
    lamp_materials(lo, hi)
    before, after = decimate(a.budget)
    section = redline_section(spec, lo, hi, a.key, shift)
    export(os.path.join(dst, a.key + ".glb"))

    load(os.path.join(a.src, a.key + "_lods.glb"))
    centre(shift)
    rename()
    l2, h2 = bounds()
    lamp_materials(l2, h2)
    export(os.path.join(dst, a.key + "_lods.glb"))

    spec["redline"] = section
    spec["frame"] = "glTF: metres, Y up, nose +Z, left (driver) +X. Centred on the overall length (semis_prep.py)."
    json.dump(spec, open(os.path.join(dst, a.key + ".json"), "w"), indent=1)
    print(a.key, "near triangles", before, "->", after, "axles", [(x["name"], round(x["z"], 2), x["twin"]) for x in section["axles"]])


if __name__ == "__main__":
    main()
