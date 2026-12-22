"""Brings a finished vehicle (a .glb, its distance versions and its .json) into the game.

    python tools/cars/reworked/import_vehicle.py MODELS_DIR KEY --slug toyoyo-calmly [--samples 32]

MODELS_DIR holds <KEY>.glb, <KEY>_lods.glb (nodes ending _LOD1, _LOD2, _LOD3) and <KEY>.json. Writes
  assets/cars/<slug>/<slug>.carpack        light: LOD1 body and glass, LOD2 "mid", LOD3 "far", wheels
  assets/cars/<slug>/<slug>.near.carpack   LOD0, piece by piece (streamed in near the camera, OneOffCars.h)
  tools/cars/reworked/fits/<slug>.json     sizes, seats and hinges, measured on the model
then rewrites game/src/ReworkedCars.inc from every fit. --slug is the model's id in the game's catalogue.

Shadows are baked into the vertex colours with Cycles, so this needs Blender's Python (pip install bpy scipy pillow).
Pictures on materials are not carried over: the game draws vehicles from colours and material types.
"""
import argparse
import glob
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "../../.."))
sys.path[:0] = [HERE, os.path.join(REPO, "tools/cars/oneoffs")]
from glb import Glb  # noqa: E402

PLAIN, EMIT, PAINT, METAL, GLASS, LAMP = 0, 6, 11, 12, 13, 14
HEAD, TAIL, REVERSE, SIGNAL, DISPLAY, MARKER = 0, 1, 2, 3, 4, 5  # Lamp kinds (redline/Mesh.h)
LAMPS = {"lamp_head": HEAD, "led_white": HEAD, "lamp_tail": TAIL, "lamp_brake": TAIL, "lens_red": TAIL, "led_red": TAIL,
         "lamp_reverse": REVERSE, "lamp_signal": SIGNAL, "led_amber": SIGNAL}
# The builders' piece names -> the game's (OneOffDetail::upload). What's on a door rides with it; the rest is fixed.
MOVING = {"door_front_L": "door_front_left", "door_front_R": "door_front_right", "door_rear_L": "door_rear_left", "door_rear_R": "door_rear_right",
          "door_L": "door_front_left", "door_R": "door_front_right", "hood": "hood", "trunk": "trunk", "engine_lid": "trunk", "steering_wheel": "steering",
          "window_L": "door_front_left", "window_R": "door_front_right", "window_FL": "door_front_left", "window_FR": "door_front_right",
          "window_front_L": "door_front_left", "window_front_R": "door_front_right", "window_RL": "door_rear_left", "window_RR": "door_rear_right",
          "window_rear_L": "door_rear_left", "window_rear_R": "door_rear_right"}


def srgb(c):
    c = np.clip(np.asarray(c, float), 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def look_of(m, cabin):
    """(engine material, sRGB colour, uv.x) for one of the builders' materials. cabin: on something inside."""
    n = m["name"]
    if n == "paint":
        return PAINT, (1, 1, 1), 0.0  # the game multiplies in the car's own colour
    if n in ("glass", "lens"):
        return GLASS, (0.02, 0.02, 0.022), 0.0
    if n in LAMPS and not cabin:
        return LAMP, (1, 1, 1), float(LAMPS[n])
    if n.startswith(("lamp_beacon", "lens_beacon")) or n == "lamp_work":  # dark until something lights it (beacons(), below)
        return METAL, tuple(srgb(m["colour"] * (0.12 if n != "lamp_work" else 0.6))), 0.15
    if n in ("lamp_marker", "lamp_plate") or n.startswith("badge_glow"):
        return LAMP, tuple(srgb(m["colour"])), float(MARKER)
    if m["emissive"].max() > 0.01:
        return LAMP, tuple(srgb(m["emissive"])), float(DISPLAY)
    if m["metal"] >= 0.5:
        return METAL, tuple(srgb(m["colour"])), float(np.clip(m["rough"], 0.04, 1))
    if m["rough"] < 0.2:  # gloss plastic: a dielectric's 4% mirror, plus its colour
        return METAL, tuple(srgb(np.maximum(m["colour"], 0.04))), float(np.clip(m["rough"], 0.04, 1))
    return PLAIN, tuple(srgb(m["colour"])), 0.0


# Working parts of a trailer -> the game's (OneOffCars.h WorkPart).
WORK = {"landing_leg_L": "part_landing_legs", "landing_leg_R": "part_landing_legs", "landing_crank": "part_landing_crank",
        "suspension_1": "part_axle_front", "suspension_2": "part_axle_rear"}
BOOM = {"turret": "boom_turret", "boom_1": "boom_lower", "boom_2": "boom_upper", "bucket": "boom_bucket", "ram_lower_barrel": "boom_barrel",
        "ram_lower_rod": "boom_rod", "ram_upper_A": "boom_ram_out", "ram_upper_B": "boom_ram_in", "outrigger_FL": "boom_legs_left",
        "outrigger_RL": "boom_legs_left", "outrigger_FR": "boom_legs_right", "outrigger_RR": "boom_legs_right"}  # a line truck's (CarModels.h BoomPiece)
WORK_CAR = {"axle_rear": "part_axle_solid", "axle_front": "part_axle_solid_front",
            "bed_tilt": "part_bed_tilt", "bed_slide": "part_bed_slide", "ram_tilt_L_barrel": "part_bed_ram", "ram_tilt_R_barrel": "part_bed_ram",
            "ram_tilt_L_rod": "part_bed_rod", "ram_tilt_R_rod": "part_bed_rod"}  # (a live axle goes up and down with both its wheels and tilts between them; a rollback's bed carries its winch)


def pick(g, suffix):
    return {k[: len(k) - len(suffix)]: v for k, v in g.nodes.items() if k.endswith(suffix) and v[1]}


def beacon_lenses(pieces):
    """Sets the tinted lenses over beacon lamps apart from the tail lamps and markers made of the same plastic."""
    from scipy.spatial import cKDTree
    lamps = [p[0] for _, (_, pr) in pieces.items() for p in pr if p[3]["name"].startswith("lamp_beacon")]
    if not lamps:
        return
    near = cKDTree(np.concatenate(lamps))
    for _, (_, prims) in pieces.items():
        for i, (P, N, T, m) in enumerate(list(prims)):
            if m["name"] in ("lens_red", "lens_blue", "lens_amber"):
                over = near.query(P[T].mean(1))[0] < 0.12
                prims[i] = (P, N, T[~over], m)
                prims.append((P, N, T[over], dict(m, name="lens_beacon")))
        prims[:] = [p for p in prims if len(p[2])]


def beacons(pieces, shift):
    """What flashes on an emergency or city vehicle, as {"beacon_left", "beacon_right"}: its beacon lamps and the lenses
    over them, a hair proud of the unlit ones that stay on the car."""
    from kit import Part
    out = {}
    for _, (_, prims) in pieces.items():
        for P, N, T, m in prims:
            if m["name"].startswith(("lamp_beacon", "lens_beacon")):
                x = P[T].mean(1)[:, 0]
                for side, on in (("beacon_left", x >= 0), ("beacon_right", x < 0)):
                    if on.any():
                        out.setdefault(side, Part(side)).raw(P + 0.002 * N + shift, N, T[on], (EMIT, tuple(srgb(m["colour"])), 0.0, 0.0))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder"); ap.add_argument("key"); ap.add_argument("--slug", required=True)
    ap.add_argument("--samples", type=int, default=32)
    a = ap.parse_args()
    import pack
    from kit import Part
    from render import fresh
    base = os.path.join(a.folder, a.key)
    info = json.load(open(base + ".json"))
    full, lods = Glb(base + ".glb"), Glb(base + "_lods.glb")
    import facing
    import plates
    levels = [pick(full, "")] + [pick(lods, "_LOD%d" % k) for k in (1, 2, 3)]
    for k, lv in enumerate(levels):
        if not lv:
            sys.exit("%s has no LOD%d pieces" % (a.key, k))

    def rides_on(n, on):
        """The piece n is part of: itself, or the nearest one above it that on() knows (a badge on a door, a cap on a wheel)."""
        while n is not None and not on(n):
            n = full.parent.get(n)
        return n

    towed = bool(info.get("redline", {}).get("towed"))  # a trailer: every wheel is the left rear one

    def hub(n): return rides_on(n, lambda k: k.startswith(("wheel_F", "wheel_R", "knuckle_")))  # what it turns or steers with

    def is_wheel(n): return hub(n) is not None

    seats = list(info.get("redline", {}).get("seats", {}).values())
    for k, lv in enumerate(levels):  # the game draws fronts only: nothing may be inside out
        did = facing.face_out({n: v for n, v in lv.items() if not is_wheel(n)}, seats=seats, double=k < 3)  # (nobody sees the inside of the far model)
        for w in sorted({hub(n) for n in lv if is_wheel(n)}):  # (each wheel is looked at by itself, all round)
            for what, c in facing.face_out({n: v for n, v in lv.items() if hub(n) == w}, 6000, double=k < 3).items():
                did[what] = did.get(what, 0) + c
        for n, (o, prims) in lv.items():
            if n.startswith(("wheel_F", "wheel_R")) and facing.tyre_faces_out(prims, o) < 0.5:  # (the hidden undersides of separate tread blocks face in)
                sys.exit("%s: the tyre of %s is inside out in LOD%d and could not be turned" % (a.key, n, k))
        if did:
            print("LOD%d:" % k, ", ".join("%s %d" % q for q in sorted(did.items(), key=lambda q: -q[1])), flush=True)

    for lv in levels[:2]:  # the plates, numbered
        for n, (_, prims) in lv.items():
            prims += plates.lettering(prims, a.slug)

    for lv in levels:
        beacon_lenses(lv)
    moves = dict(MOVING, **(WORK if towed else dict(WORK_CAR, **BOOM) if "boom_1" in levels[0] else WORK_CAR))
    # Centred front to back on the overall length, wheels on the ground.
    pts = np.concatenate([p[0] for n, (_, pr) in levels[0].items() if not is_wheel(n) for p in pr])
    shift = np.array([0.0, 0.0, -(pts[:, 2].min() + pts[:, 2].max()) / 2])
    wheel_lo = min(p[0][:, 1].min() for n, (_, pr) in levels[0].items() if n.startswith(("wheel_F", "wheel_R")) for p in pr)
    shift[1] = -wheel_lo
    pts = pts + shift

    def part(name, prims, move, inside=False):
        solid, glass = Part(name), Part("glass")
        for P, N, T, m in prims:
            mat, col, u = look_of(m, inside)
            (glass if mat == GLASS else solid).raw(P + move, N, T, (mat, col, u, 0.0))
        return solid, glass

    built = []  # per level: {piece: solid or "glass..." part}
    for k, lv in enumerate(levels):
        out = {}
        for n, (_, prims) in lv.items():
            if is_wheel(n):
                continue
            to = moves.get(rides_on(n, lambda k: k in moves), "body")
            s, g = part(to, prims, shift, n in ("steering_wheel", "gear_lever", "glovebox"))
            for name, p in ((to, s), ("glass" if to == "body" else "glass_" + to, g)):
                if p.tris():
                    out.setdefault(name, Part(name)).ext(p)
        built.append(out)
    wheels = []
    for lv in levels:
        out = {}
        for n, to in ((("wheel_RL", "wheel_front"),) if towed else
                      (("wheel_FL", "wheel_front"), ("wheel_RL", "wheel_rear"), ("knuckle_FL", "brake_front"), ("knuckle_RL", "brake_rear"))):
            prims = [p for k, (_, pr) in lv.items() if hub(k) == n for p in pr]
            if prims:
                centre = levels[0]["wheel_" + n[-2:]][0]
                s, g = part(to, prims, -centre)
                out[to] = s.ext(g)
        wheels.append(out)

    # Contact shadows, baked per level with everything shut.
    def shaded(parts, dist):
        fresh()
        solid = {k: v for k, v in parts.items() if not k.startswith("glass")}
        ao = pack.bake(solid, a.samples, dist)
        return {k: pack.clean(pack.shade(v, ao[k]) if k in ao else v) for k, v in parts.items()}

    print("baking", flush=True)
    near = shaded(built[0], 0.30)
    near.update({k: next(iter(shaded({k: v}, 0.10).values())) for k, v in wheels[0].items()})
    light = shaded(built[1], 0.30)
    legs = [light.pop("part_landing_legs")] if towed else []  # they wind down, so the light model has them apart
    if legs:
        for k in (2, 3):
            built[k].pop("part_landing_legs", None)
    lamps = beacons(levels[1], shift) or beacons(levels[0], shift)
    booms = {k: light.pop(k) for k in list(light) if k.startswith("boom_")}  # the light model has the boom apart, too
    for k in (2, 3):
        for n in [n for n in built[k] if n.startswith("boom_")]:
            built[k].pop(n)
    lod = {"body": pack.merge("body", [v for k, v in light.items() if not k.startswith("glass")]),
           "glass": pack.merge("glass", [v for k, v in light.items() if k.startswith("glass")]),
           "mid": next(iter(shaded({"mid": pack.merge("mid", list(built[2].values()))}, 0.30).values())),
           "far": next(iter(shaded({"far": pack.merge("far", list(built[3].values()))}, 0.30).values()))}
    for suffix, k in (("", 1), ("_mid", 2), ("_far", 3)):
        for n in (n for n in ("wheel_front", "wheel_rear") if n in wheels[k]):
            lod[n + suffix] = next(iter(shaded({n: wheels[k][n]}, 0.10).values()))
    if legs:
        lod["legs"] = pack.clean(legs[0])
    lod.update({k: pack.clean(v) for k, v in {**booms, **lamps}.items()})
    for n in (n for n in ("brake_front", "brake_rear") if n in wheels[1]):
        lod[n] = pack.clean(wheels[1][n])
    folder = os.path.join(REPO, "assets/cars", a.slug)
    os.makedirs(folder, exist_ok=True)
    pack.write(os.path.join(folder, a.slug + ".carpack"), {k: v for k, v in lod.items() if v.tris()})  # (a flatbed has no glass)
    pack.write(os.path.join(folder, a.slug + ".near.carpack"), near)

    import fit
    f = (fit.measure_trailer if towed else fit.measure)(a.key, info, levels[0], near, shift)
    f["triangles"] = {"LOD0": sum(p.tris() for k, p in near.items()) + (3 if towed else 1) * sum(near[k].tris() for k in wheels[0]),
                      **{"LOD%d" % k: sum(p.tris() for p in built[k].values()) + (4 if towed else 2) * sum(p.tris() for p in wheels[k].values()) for k in (1, 2, 3)}}
    os.makedirs(os.path.join(HERE, "fits"), exist_ok=True)
    json.dump(f, open(os.path.join(HERE, "fits", a.slug + ".json"), "w"), indent=1)
    fit.write_catalogue()
    print(a.slug, f["triangles"], "packs %.1f + %.1f MB" % tuple(os.path.getsize(os.path.join(folder, a.slug + e)) / 1e6 for e in (".near.carpack", ".carpack")))


if __name__ == "__main__":
    main()
