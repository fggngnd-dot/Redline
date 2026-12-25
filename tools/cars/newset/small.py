"""Turns one of vvslov's handed-over quads, trikes or side-by-sides (the Round 1 bikes set: <key>.glb,
<key>_game.glb, <key>_lods.glb, <key>.json) into the game's car packs: the same three files convert.py writes
(<slug>.carpack, <slug>.near.carpack, <slug>.parts), read by the same game code (NewSetCars.cpp, OneOffCars.cpp).

    python3 tools/cars/newset/small.py /path/to/models-7 bandit350 --slug tarrock-bandit-350 [--out DIR]

What is different from the cars (convert.py itself is left as it is):
  - The files give their wheels as a list (`wheels`: centre, radius, width, rim radius) and no track, tyre, lock or
    travel lines: those are worked out here from the wheels and the steering's and arms' limits.
  - A trike (the Triad) has one front wheel (`wheel_front`) and two at the back (`wheel_rear_L`, `wheel_rear_R`): its
    front pair stands at the middle (track 0); the game draws one wheel there (CarModelData::singleFront).
  - Handlebars (`steering`, turning about the head stock) turn with the road wheels one to one; the trike's fork
    slider slides along its stanchions with the front wheel (`wheel:arm` with a slide); wishbones, trailing arms and
    camber links swing with their own corner's wheel; a quad's solid swingarm follows the rear pair (`beam:2`).
  - A utility quad's rear uprights (`rear_carrier_L/R`) carry their wheels like a car's knuckles: drawn with them.
  - Brakes: only pieces the file has (`brakes F R` in the .parts: a quad's rear has no knuckle to draw).

The files stand nose +Z, up +Y, left +X, on the ground, origin at half the overall length: the game's car frame.
"""
import argparse
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert import collect, join, opaque, owner, write_pack, paint_colour, beacons_of  # noqa: E402
from glb import Glb  # noqa: E402

CORNERS = ("FL", "FR", "RL", "RR")
# Node names the game reads under another name: the trike's wheels, the utility quad's rear uprights.
ALIASES = {"wheel_front": "wheel_FL", "wheel_rear_L": "wheel_RL", "wheel_rear_R": "wheel_RR",
           "rear_carrier_L": "knuckle_RL", "rear_carrier_R": "knuckle_RR"}
FRONT_ARMS = ("lower_arm_", "upper_arm_", "front_arm_")
REAR_ARMS = ("rear_lower_arm_", "rear_upper_arm_", "trailing_arm_", "rear_link_")


def rename(g):
    for n in g.j["nodes"]:
        nm = n.get("name", "")
        base, lod = (nm.split("_LOD")[0], "_LOD" + nm.split("_LOD")[1]) if "_LOD" in nm else (nm, "")
        if base in ALIASES:
            n["name"] = ALIASES[base] + lod


def up_reach(pivot, axis, at):
    """How far the point `at` rises per radian the piece turns about its axis (signed): the arm's reach."""
    v = np.asarray(at, float) - np.asarray(pivot, float)
    up = float(np.cross(np.asarray(axis, float), v)[1])
    return up if abs(up) >= 0.05 else (0.05 if up >= 0 else -0.05)


def small_driver(name, m, r, kind):
    """(driver word, extra fields) for one moving piece. None = drawn as a wheel or brake, not a piece."""
    if name.startswith(("wheel_", "knuckle_", "rear_carrier_")):
        return None
    doors = {"door_front_L": "door0", "door_front_R": "door1"}
    if name in doors:
        return doors[name], {}
    if name == "steering_wheel":
        return "steer", {}
    if name == "steering":
        # Handlebars turn with the road wheels, one to one (OneOffCars.cpp: Steer turns -degrees x steer / lock).
        return "steer", {"degrees": -float(r["lock"])}
    if name == "fork_slider":
        return "wheel:arm_FL", {"corner": 0, "slide": float(m.get("slide", m.get("open", 0.09)))}
    side = name[-1]
    if name.startswith(REAR_ARMS):
        return "wheel:arm_R" + side, {"corner": CORNERS.index("R" + side)}
    if name.startswith(FRONT_ARMS) or (name.startswith("tie_rod_") and kind == "sxs"):
        # (The side-by-side's tie rods run out from the rack beside the lower arms and rise and fall with them.)
        return "wheel:arm_F" + side, {"corner": CORNERS.index("F" + side)}
    if name == "swingarm":
        return "beam:2", {}
    # Levers and pedals turn toward their `open` end as the bikes' do (BikePackView: amount x open).
    if name in ("throttle", "throttle_pedal"):
        return "pedal:throttle", {"degrees": -float(m.get("open", 0.0))}
    if name in ("brake_lever", "brake_pedal"):
        return "pedal:brake", {"degrees": -float(m.get("open", 0.0))}
    if name == "gear_selector" or (name == "gear_lever" and kind == "sxs"):
        return "gear", {}
    if name == "trunk_lid":
        return "trunk", {}
    if name == "cooling_fan":
        return "spin:engine", {"degrees": 1.0}
    if name == "sprocket_front":
        return "spin:drive", {"degrees": 1.0}
    return "fixed", {}


def convert_small(src, key, out_root, slug=None):
    spec = json.load(open(os.path.join(src, key + ".json")))
    r = spec["redline"]
    slug = slug or key
    out = os.path.join(out_root, slug)
    os.makedirs(out, exist_ok=True)
    W = r["wheels"]
    trike = "wheel_front" in W
    kind = "trike" if trike else ("sxs" if "steering_wheel" in r["moving"] else "quad")

    near_path = os.path.join(src, key + "_game.glb")
    full = Glb(near_path if os.path.exists(near_path) else os.path.join(src, key + ".glb"))
    lods = Glb(os.path.join(src, key + "_lods.glb"))
    lods.bake = False
    rename(full)
    rename(lods)
    index = {n.get("name", ""): k for k, n in enumerate(full.j["nodes"])}
    groups = {n for n in r["moving"] if n not in ALIASES} | {"wheel_" + c for c in CORNERS} | {"knuckle_" + c for c in CORNERS}

    # The four physics corners (a trike's front pair both at its one wheel).
    wf = W["wheel_front"] if trike else W["wheel_FL"]
    wr = W["wheel_rear_L"] if trike else W["wheel_RL"]
    centre = {"FL": np.array(wf["centre"], float), "RL": np.array(wr["centre"], float)}
    centre["FR"] = centre["FL"] * np.array([-1.0, 1.0, 1.0])
    centre["RR"] = centre["RL"] * np.array([-1.0, 1.0, 1.0])
    steer = r["moving"].get("steering") or r["moving"].get("knuckle_FL")
    if kind == "sxs":
        steer = r["moving"]["knuckle_FL"]
    r["lock"] = 0.5 * (abs(steer.get("open", 30.0)) + abs(steer.get("back", 30.0)))

    pieces = []
    for name, m in r["moving"].items():
        d = small_driver(name, m, r, kind)
        if d is None:
            continue
        word, extra = d
        k = index.get(name)
        parent = m.get("parent") or (owner(full, full.parents.get(k), groups) if k is not None else "")
        if parent in ALIASES:
            parent = ALIASES[parent]
        p = {"name": name, "parent": "" if parent.startswith(("wheel_", "knuckle_")) else parent,
             "pivot": list(m["pivot"]), "axis": list(m["axis"]), "driver": word, "degrees": float(m.get("open", 0.0) or 0.0)}
        p.update(extra)
        if word.startswith("wheel:arm"):
            c = CORNERS[p["corner"]]
            if "slide" in p:
                ax = np.asarray(p["axis"], float)
                if ax[1] < 0:  # (the slide runs up the stanchions as the wheel rises)
                    p["axis"] = list(-ax)
            else:
                p["reach"] = up_reach(p["pivot"], p["axis"], centre[c])
        elif word == "beam:2":
            p["corner"] = 2
            p["reach"] = up_reach(p["pivot"], p["axis"], centre["RL"] * np.array([0.0, 1.0, 1.0]))
        pieces.append(p)

    # The full model, piece by piece.
    near = collect(full, groups)
    meshes = []
    for piece, (solid, glass) in sorted(near.items()):
        if piece.startswith(("wheel_", "knuckle_")):
            continue
        nm = piece or "body"
        if solid.P:
            meshes.append((nm, solid.arrays()))
        if glass.P:
            meshes.append(("glass_" + nm, glass.arrays()))
    meshes.append(("wheel_front", near["wheel_FL"][0].shifted(centre["FL"]).arrays()))
    meshes.append(("wheel_rear", near["wheel_RL"][0].shifted(centre["RL"]).arrays()))
    brakes = [False, False]
    for i, (name, c) in enumerate((("brake_front", "FL"), ("brake_rear", "RL"))):
        if "knuckle_" + c in near and near["knuckle_" + c][0].P:
            meshes.append((name, near["knuckle_" + c][0].shifted(centre[c]).arrays()))
            brakes[i] = True
    write_pack(os.path.join(out, slug + ".near.carpack"), meshes)
    near_tris = sum(a[5].shape[0] for _, a in meshes)

    # The light pack: LOD1 body and glass, LOD2 mid, LOD3 far, light wheels.
    lod = {level: collect(lods, groups, strip="_LOD%d" % level, only="_LOD%d" % level) for level in (1, 2, 3)}
    still = lambda p: not p.startswith(("wheel_", "knuckle_"))  # noqa: E731
    body1 = join(*[s for p, (s, gl) in lod[1].items() if still(p)])
    glass1 = join(*[gl for p, (s, gl) in lod[1].items() if still(p)])
    mid = opaque(join(*[m for p, (s, gl) in lod[2].items() if still(p) for m in (s, gl)]))
    far = opaque(join(*[m for p, (s, gl) in lod[3].items() if still(p) for m in (s, gl)]))
    light = [("body", body1.arrays())]
    if glass1.P:
        light.append(("glass", glass1.arrays()))
    light += [("mid", mid.arrays()), ("far", far.arrays())]

    def wheel(level, c):
        n = "wheel_" + c
        return lod[level][n][0].shifted(centre[c]) if n in lod[level] else None

    light.append(("wheel_front", wheel(1, "FL").arrays()))
    light.append(("wheel_rear", wheel(1, "RL").arrays()))
    light.append(("wheel_front_far", (wheel(2, "FL") or wheel(1, "FL")).arrays()))
    light.append(("wheel_rear_far", (wheel(2, "RL") or wheel(1, "RL")).arrays()))
    for i, (name, c) in enumerate((("brake_front", "FL"), ("brake_rear", "RL"))):
        k = lod[1].get("knuckle_" + c)
        if brakes[i] and k and k[0].P:
            light.append((name, k[0].shifted(centre[c]).arrays()))
    write_pack(os.path.join(out, slug + ".carpack"), light)

    # The bump: how far the front arms swing up (their `back` limit, at their reach), else the fork's slide.
    bump = []
    for p in pieces:
        if p["driver"].startswith("wheel:arm") and "reach" in p:
            m = r["moving"][p["name"]]
            bump.append(abs(p["reach"]) * np.tan(np.radians(max(abs(m.get("open", 0)), abs(m.get("back", 0))))))
        elif "slide" in p:
            bump.append(p["slide"] * abs(p["axis"][1]))
    travel = float(np.clip(min(bump) if bump else 0.1, 0.05, 0.25))
    f = lambda v: " ".join("%.5g" % float(x) for x in v)  # noqa: E731
    L = ["# %s %s (%s), from tools/cars/newset/small.py: how its pieces move" % (spec.get("make", ""), spec.get("name"), key),
         "size " + f(r["size"]), "wheelbase %.5g" % r["wheelbase"], "axles " + f([r["front_axle_z"], r["rear_axle_z"]]),
         "track " + f([2 * abs(centre["FL"][0]), 2 * abs(centre["RL"][0])]),
         "tyre " + f([wf["radius"], wf["width"], wf["rim_radius"]]), "tyre_rear " + f([wr["radius"], wr["width"], wr["rim_radius"]]),
         "lock %.5g" % r["lock"], "travel %.5g" % travel, "mass 0",
         "drive " + ("rear" if kind != "sxs" and key != "packhorse570" else "all"), "brakes %d %d" % tuple(brakes)]
    for red, lo, hi in beacons_of(full):
        L.append("beacon %s %s %s" % ("red" if red else "blue", f(lo), f(hi)))
    paint = paint_colour(full)
    if paint is not None:
        L.append("paint " + f(paint))
    for c in CORNERS:
        L.append("wheel %s %s" % (c, f(centre[c])))
    for k2, v in r["seats"].items():
        L.append("seat %s %s" % (k2, f(v)))
    for k2, v in r["points"].items():
        L.append("point %s %s" % (k2, f(v)))
    for p in pieces:
        L.append("piece %s %s %s %s %s %.5g %.5g %d %.5g" % (p["name"], p["parent"] or "-", p["driver"], f(p["pivot"]), f(p["axis"]),
                 p.get("degrees", 0.0), p.get("slide", 0.0), p.get("corner", -1), p.get("reach", 0.0)))
    open(os.path.join(out, slug + ".parts"), "w").write("\n".join(L) + "\n")
    return {"name": spec.get("name"), "kind": kind, "near": int(near_tris), "light": int(body1.triangles() + glass1.triangles()),
            "mid": int(mid.triangles()), "far": int(far.triangles()), "pieces": len(pieces), "travel": travel, "lock": r["lock"]}


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("key")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--slug")
    a = ap.parse_args()
    print(convert_small(a.src, a.key, a.out, a.slug))
