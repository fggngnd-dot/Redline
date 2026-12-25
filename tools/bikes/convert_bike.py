"""Turns one of vvslov's handed-over motorbikes (bikes-models-*.zip: <key>.glb or <key>_game.glb, <key>_lods.glb,
<key>.json) into the game's bike packs (RLCARPK3, the cars' layout: tools/cars/newset/convert.py writes it):

  <out>/<slug>/<slug>.bikepack       light: LOD1, LOD2 and LOD3, each split into the pieces the game moves
                                     (named "<group>@<lod>": body, steer, fork, wheel_front, wheel_rear, swingarm,
                                     stand, levers and pedals, and each group's glass as "<group>_glass@<lod>").
  <out>/<slug>/<slug>.near.bikepack  the game copy (up to 870,000 triangles), the same groups, "<group>@0".
  <out>/<slug>/<slug>.bike           how they move: wheels, pivots and axes, seat, lamps, tail pipes, sizes.

    python3 tools/bikes/convert_bike.py /tmp/bikes-src/m1 peregrine --slug montresca-peregrine-v4-r --out DIR

The files stand nose +Z, up +Y, the bike's left +X, origin on the ground at half the overall length. The game's
bike frame is the same but with the origin midway between the axles, so everything is moved along z by the
middle of the two axles. Wheels are stored centred on their own axle (the game turns them about it). No Blender
needed.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "cars", "newset"))
import convert as car  # noqa: E402
from glb import Glb  # noqa: E402

# The groups the game moves, each with the pieces (and everything hung on them) it takes. A node goes to the first
# of these met walking up from it to the root; whatever meets none is the body.
GROUPS = {
    "wheel_front": "wheel_front",
    "wheel_rear": "wheel_rear",
    "fork_slider": "fork",        # the fork's lower legs, axle and calipers: slide up the steering axis
    "brake_lever": "brake_lever",  # on the bars: turns with the steering, pulled with the front brake
    "clutch_lever": "clutch_lever",
    "throttle": "throttle",
    "steering": "steer",          # bars, clamps, upper fork, dash, headlamp on a naked bike
    "chain": "swingarm",          # (the chain's loop follows the swingarm closely: its pivot is beside the sprocket)
    "swingarm": "swingarm",
    "side_stand": "stand",
    "brake_pedal": "brake_pedal",
    "gear_lever": "gear_lever",
}
MOVES = ("steering", "fork_slider", "swingarm", "side_stand", "brake_lever", "clutch_lever", "throttle",
         "brake_pedal", "gear_lever", "sprocket_front")


def group_of(g, i, strip):
    names = [n.get("name", "") for n in g.j["nodes"]]
    k = i
    while k is not None:
        base = names[k]
        if strip and base.endswith(strip):
            base = base[: -len(strip)]
        if base in GROUPS:
            return GROUPS[base]
        k = g.parents.get(k)
    return "body"


def collect(g, strip, shift):
    """{group: (solid Mesh, glass Mesh)}, in the bike frame (z moved by `shift`)."""
    looks = [car.look(g.material(i)) for i in range(len(g.j["materials"]))]
    names = [g.material(i)["name"] for i in range(len(g.j["materials"]))]
    index = {n.get("name", ""): k for k, n in enumerate(g.j["nodes"])}
    out = {}
    for name, w, prims in g.nodes():
        if strip and not name.endswith(strip):
            continue
        grp = group_of(g, index[name], strip)
        solid, glass = out.setdefault(grp, (car.Mesh(), car.Mesh()))
        for P, N, T, m in prims:
            P = P + [0.0, 0.0, shift]
            mn = names[m] if m >= 0 else ""
            if mn in car.LENSES:
                if mn in car.LIT_LENSES:
                    solid.add(P, N, T, car.LAMP, (1.0, 1.0, 1.0), car.LIT_LENSES[mn])
                continue
            mat, col, u = looks[m] if m >= 0 else (car.PLAIN, (0.5, 0.5, 0.5), 0.0)
            (glass if mat == car.GLASS else solid).add(P, N, T, mat, col, u)
    return out


def centred(mesh, at):
    return mesh.shifted(np.asarray(at, float))


def pack_meshes(groups, lod, wheels):
    """[(name, arrays)] for one level, wheels moved to sit on their own axle."""
    out = []
    for grp, (solid, glass) in sorted(groups.items()):
        for mesh, tag in ((solid, ""), (glass, "_glass")):
            if grp in wheels:
                mesh = centred(mesh, wheels[grp])
            a = mesh.arrays()
            if a is not None and len(a[5]):
                out.append((f"{grp}{tag}@{lod}", a))
    return out


def v3(v):
    return " ".join(f"{float(x):.5f}" for x in v)


def convert(src, key, out_root, slug):
    spec = json.load(open(os.path.join(src, key + ".json")))
    r = spec["redline"]
    shift = -0.5 * (r["front_axle_z"] + r["rear_axle_z"])  # the middle of the axles to z = 0
    game = os.path.join(src, key + "_game.glb")
    near = Glb(game if os.path.exists(game) else os.path.join(src, key + ".glb"))
    lods = Glb(os.path.join(src, key + "_lods.glb"))
    lods.bake = False
    wheels = {}
    for wn, w in r["wheels"].items():
        grp = GROUPS.get(wn, wn)
        wheels[grp] = np.asarray(w["centre"], float) + [0, 0, shift]
    folder = os.path.join(out_root, slug)
    os.makedirs(folder, exist_ok=True)
    meshes = pack_meshes(collect(near, "", shift), 0, wheels)
    car.write_pack(os.path.join(folder, slug + ".near.bikepack"), meshes)
    tris = {0: sum(len(a[5]) for _, a in meshes)}
    light = []
    for lod in (1, 2, 3):
        # LOD3 is one closed skin and its two wheels: anything not a wheel is the body.
        m = pack_meshes(collect(lods, f"_LOD{lod}", shift), lod, wheels)
        names = {n.get("name", "") for n in lods.j["nodes"]}
        if f"{key}_LOD{lod}" not in names and not any(n.endswith(f"_LOD{lod}") for n in names):
            raise SystemExit(f"{key}: no LOD{lod} in the lods file")
        tris[lod] = sum(len(a[5]) for _, a in m)
        light += m
    car.write_pack(os.path.join(folder, slug + ".bikepack"), light)

    # How it moves (bike frame: the json's redline block, z moved).
    lines = [f"# {spec['make']} {spec['name']} ({spec['year']}), from vvslov's {key}.glb: tools/bikes/convert_bike.py",
             f"name {spec['make']} {spec['name']}", f"year {spec['year']}", f"key {key}",
             f"size {v3(r['size'])}", f"wheelbase {r['wheelbase']:.4f}"]
    for wn, w in r["wheels"].items():
        lines.append(f"wheel {GROUPS.get(wn, wn)} {v3(wheels[GROUPS.get(wn, wn)])} {w['radius']:.4f} {w['width']:.4f} {w['rim_radius']:.4f}")
    for sn, s in r.get("seats", {}).items():
        lines.append(f"seat {sn} {v3(np.asarray(s) + [0, 0, shift])}")
    for name, m in r["moving"].items():
        if name not in MOVES and not name.startswith("footpeg"):
            continue
        lo = -float(m.get("back", 0.0)) if "back" in m else 0.0
        hi = float(m.get("open", m.get("slide", 0.0)))
        if "slide" in m:
            lo, hi = 0.0, float(m["slide"])
        lines.append(f"piece {name} {v3(np.asarray(m['pivot']) + [0, 0, shift])} {v3(m['axis'])} {lo:.4f} {hi:.4f}")
    for name, p in r.get("points", {}).items():
        lines.append(f"point {name} {v3(np.asarray(p) + [0, 0, shift])}")
    for i in range(len(near.j["materials"])):
        mt = near.material(i)
        if mt["name"] == "paint":
            lines.append("paint " + v3(car.srgb(mt["color"][:3])))  # the colour it was handed over in (sRGB)
            break
    lines.append("triangles " + " ".join(str(tris[k]) for k in sorted(tris)))
    open(os.path.join(folder, slug + ".bike"), "w").write("\n".join(lines) + "\n")
    return tris


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("key")
    ap.add_argument("--slug", required=True)
    ap.add_argument("--out", default="/home/user/vehicle-packs")
    a = ap.parse_args()
    print(a.slug, convert(a.src, a.key, a.out, a.slug))


if __name__ == "__main__":
    main()
