"""Readies one of vvslov's wheeled military vehicles (the military hand-over: military-01-models-N/<key>/<key>.glb,
_lods.glb, .json) for heavy.py, the way semis_prep.py readies the semis.

The military files differ from the semis' in three ways: their `.json` already has a `redline` section in the game's
frame (pivots, axes, ranges, seats and points), only it isn't centred on the length; the wheels are named by axle
(`wheel_F_L`, `wheel_F1_L`, `wheel_M_L`, `wheel_1_L`), with up to two steered axles; and their lamps are lenses
(`lens`, `lens_amber`, `lens_red`) over plain reflectors, with no LED faces. So this:

  - thins the close-up model to fit (as the semis), centres it, and renames the wheels, knuckles and doors to the
    names heavy.py knows: the first steered axle F, a second one F2 (drawn as wheels on their own steered knuckles),
    the back two R and R2 (the game's driven tandem), any axle between F and the tandem on its own;
  - turns each lens into the game's lamp material by colour and where it sits (white low at the front a headlamp, at
    the back a reversing lamp; amber a signal; red a tail lamp), so they light;
  - writes the `redline` section heavy.py reads: axles and tyres from the wheels' meshes, the file's own moving
    pieces, seats and points moved by the centring.

Run with Blender's Python (bpy 5.3: python3.13 -m venv v; v/bin/pip install bpy==5.3.1 numpy):
    v/bin/python military_prep.py SRC_DIR KEY OUT_DIR [--budget 820000]
"""
import argparse
import json
import os
import re
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import semis_prep as sp  # noqa: E402

# Each file's axle names, front to back, and what the game calls them.
AXLES = {
    "packrat89": {"F": "F", "R": "R"}, "packratgun": {"F": "F", "R": "R"}, "packratsky": {"F": "F", "R": "R"},
    "outrider18": {"F": "F", "R": "R"},
    "haymaker52": {"F": "F", "M": "R", "R": "R2"},
    "volley10": {"1": "F", "2": "R", "3": "R2"},
    "bobr86": {"F1": "F", "F2": "F2", "R1": "R", "R2": "R2"},
    "palisade05": {"F1": "F", "F2": "F2", "R1": "R", "R2": "R2"},
    "ironback85": {"1": "F", "2": "F2", "3": "R", "4": "R2"},
}
DOORS = {"door_FL": "door_front_L", "door_FR": "door_front_R", "door_RL": "door_rear_L", "door_RR": "door_rear_R",
         "door_L": "door_front_L", "door_R": "door_front_R", "wiper_L": "wiper0", "wiper_R": "wiper1"}


def piece_name(key, raw):
    """The game's name for one of the file's pieces (wheels, knuckles and axles by the set's axle names)."""
    base = re.sub(r"_LOD\d+$", "", raw)
    tail = raw[len(base):]
    m = re.match(r"^(wheel|knuckle|axle|hub)_([A-Z]?\d?)(?:_([LR]))?$", base)
    if m and m.group(2) in AXLES.get(key, {}):
        kind, ax, side = m.group(1), AXLES[key][m.group(2)], m.group(3) or ""
        if kind == "axle":
            return "axle_%s%s" % (ax, tail)
        if kind == "wheel" and ax == "F":
            return "wheel_F%s%s" % (side, tail)
        return "%s_%s%s%s" % (kind, ax, side, tail)
    return DOORS.get(base, base) + tail


def rename(key):
    # In two passes: a name another piece still has (the Haymaker's middle axle becomes R while its back one still
    # is) would get Blender's ".001".
    todo = []
    for o in list(bpy.data.objects):
        new = piece_name(key, o.name)
        if new != o.name:
            o.name = "__" + new
            todo.append((o, new))
    for o, new in todo:
        o.name = new
        assert o.name == new, (o.name, new)


def lens_lamps(lo, hi):
    """The lenses as the game's lamps, by colour and where they sit (glTF frame: z = -y_blender, y = z_blender)."""
    made = {}

    def mat(name, like):
        if name not in made:
            m = bpy.data.materials.get(name) or like.copy()
            m.name = name
            made[name] = m
        return made[name]

    front, back = -lo[1], -hi[1]
    count = {}
    for o in sp.mesh_objects():
        names = [s.material.name if s.material else "" for s in o.material_slots]
        if not any(n in ("lens", "lens_amber", "lens_red") for n in names):
            continue
        M = o.matrix_world
        slot_of = {}
        for p in o.data.polygons:
            n = names[p.material_index] if p.material_index < len(names) else ""
            if n not in ("lens", "lens_amber", "lens_red"):
                continue
            c = M @ p.center
            z, y = -c[1], c[2]
            at_front, at_back = z > front - 0.8, z < back + 0.5
            if n == "lens":
                # (An 8x8's headlamps stand up to 2 m, above its nose plate; roof lamps higher still stay plain lenses.)
                want = "lamp_head" if at_front and y < 2.05 else "lamp_reverse" if at_back and y < 2.05 else None
            elif n == "lens_amber":
                want = "lamp_signal" if (at_front or at_back) and y < 2.05 else "lamp_marker"
            else:
                want = "lamp_tail" if at_back else "lamp_marker"
            if want is None:
                continue
            if want not in slot_of:
                o.data.materials.append(mat(want, o.material_slots[p.material_index].material))
                slot_of[want] = len(o.data.materials) - 1
            p.material_index = slot_of[want]
            count[want] = count.get(want, 0) + 1
    return count


def redline_section(key, spec, lo, hi, shift):
    """The `redline` section heavy.py reads: the semis' axles and tyres from the wheels, the file's own pieces."""
    own = spec["redline"]
    moving_raw = own["moving"]
    # The semis' axle reader wants its `pieces` (Blender frame): only the knuckles' lock is read from it.
    lock = max((abs(float(v["limits"][0])) for n, v in moving_raw.items()
                if piece_name(key, n) == "knuckle_FL" and v.get("limits")), default=30.0)
    section = sp.redline_section({"pieces": {"steer_FL": {"limits": [-lock, lock], "axis": "z"}}, "drive": ""},
                                 lo, hi, key, shift)
    dz = shift  # the glTF z the model moved by (Blender y moved -shift; glTF z = -y)
    # The file's axles all drive (military trucks are all-wheel drive); a second steered axle turns less.
    locks = {}
    for n, v in moving_raw.items():
        g = piece_name(key, n)
        if g.startswith("knuckle_") and v.get("limits"):
            locks[g[8:-1]] = abs(float(v["limits"][0]))
    for a in section["axles"]:
        a["driven"] = True
        a["steering_lock_deg"] = locks.get(a["name"], 0.0) if a["name"] in ("F", "F2") else 0.0
    section["axles"] = [a for a in section["axles"] if a["name"] != "F2"] + [a for a in section["axles"] if a["name"] == "F2"]
    # Moving pieces: the file's own, moved as the model was and renamed.
    moving = {}
    for n, v in moving_raw.items():
        g = piece_name(key, n)
        if g.startswith("wheel_"):
            continue
        e = {k: v[k] for k in v if k not in ("pivot", "parent", "limits")}
        e["pivot"] = [round(v["pivot"][0], 4), round(v["pivot"][1], 4), round(v["pivot"][2] + dz, 4)]
        if v.get("parent"):
            e["parent"] = piece_name(key, v["parent"])
        if "open" in v:
            lim = v.get("limits") or [0, v["open"]]
            a, b = float(lim[0]), float(lim[1])
            if abs(a) > abs(b):
                e["axis"] = [-x for x in v["axis"]]
            e["open"] = max(abs(a), abs(b))
        if g.startswith("knuckle_") and g[8:-1] in locks:
            e["open"] = locks[g[8:-1]]
        moving[g] = e
    section["moving"] = moving
    shifted = lambda p: [round(p[0], 4), round(p[1], 4), round(p[2] + dz, 4)]  # noqa: E731
    seats = {n: shifted(p) for n, p in own.get("seats", {}).items()}
    if "seat_front_right" in seats and "seat_passenger" not in seats:
        seats["seat_passenger"] = seats["seat_front_right"]
    if "seat_commander" in seats and "seat_passenger" not in seats:
        seats["seat_passenger"] = seats["seat_commander"]
    section["seats"] = seats
    points = {n: shifted(p) for n, p in own.get("points", {}).items()}
    points.update(seats)
    for n in ("exhaust_tip_L", "exhaust_tip_R"):
        section["points"].pop(n, None)
    if "exhaust_tip" in points:
        points["exhaust_tip_L"] = points["exhaust_tip"]
    if "exhaust_tip_left" in points:
        points["exhaust_tip_L"], points["exhaust_tip_R"] = points["exhaust_tip_left"], points["exhaust_tip_right"]
    section["points"] = points
    section["mass_kg"] = own["mass_kg"]
    # Geared hubs: the front wheels sit well out from the pins they steer about.
    kn = moving.get("knuckle_FL")
    wl = next((a for a in section["axles"] if a["name"] == "F"), None)
    if kn and wl:
        inset = 0.5 * wl["track"] - abs(kn["pivot"][0])
        if inset > 0.02:
            section["kingpin_inset"] = round(inset, 4)
    return section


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

    sp.load(os.path.join(a.src, a.key + ".glb"))
    lo, hi = sp.bounds()
    shift = 0.5 * (lo[1] + hi[1])
    sp.centre(shift)
    rename(a.key)
    lo, hi = sp.bounds()
    lamps = lens_lamps(lo, hi)
    before, after = sp.decimate(a.budget)
    section = redline_section(a.key, spec, lo, hi, shift)
    sp.export(os.path.join(dst, a.key + ".glb"))

    sp.load(os.path.join(a.src, a.key + "_lods.glb"))
    sp.centre(shift)
    rename(a.key)
    l2, h2 = sp.bounds()
    lens_lamps(l2, h2)
    sp.export(os.path.join(dst, a.key + "_lods.glb"))

    spec["redline"] = section
    spec["frame"] = "glTF: metres, Y up, nose +Z, left (driver) +X. Centred on the overall length (military_prep.py)."
    json.dump(spec, open(os.path.join(dst, a.key + ".json"), "w"), indent=1)
    print(a.key, "near triangles", before, "->", after, "lamps", lamps,
          "axles", [(x["name"], round(x["z"], 2), x["twin"], x["steering_lock_deg"]) for x in section["axles"]])


if __name__ == "__main__":
    main()
