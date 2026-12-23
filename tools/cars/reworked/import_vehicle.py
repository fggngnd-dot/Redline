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
MOVING = {"brush_guard": "hood",  # (it drops forward ahead of the hood, on nearly the same hinge)
          "door_front_L": "door_front_left", "door_front_R": "door_front_right", "door_rear_L": "door_rear_left", "door_rear_R": "door_rear_right",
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
    if n.startswith(("lamp_beacon", "lens_beacon", "lamp_bus")) or n == "lamp_work":  # dark until something lights it (beacons(), below)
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


def placed(full, level):
    """The move that centres a vehicle front to back on its overall length and puts its wheels on the ground."""
    def wheel(n):
        while n is not None and not n.startswith(("wheel_F", "wheel_R", "knuckle_")):
            n = full.parent.get(n)
        return n is not None
    z = np.concatenate([p[0][:, 2] for n, (_, pr) in level.items() if not wheel(n) for p in pr])
    return np.array([0.0, -min(p[0][:, 1].min() for n, (_, pr) in level.items() if n.startswith(("wheel_F", "wheel_R")) for p in pr), -(z.min() + z.max()) / 2])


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


def signs(pieces, rides, shift):
    """Lamps a crew switches: {"lit_<kind>_<left|right>": part}. A school bus's eight-way lights and the two on its stop
    arm (left: the upper one), a road crew's arrow board. The arm's and the board's ride on them."""
    from kit import Part
    out = {}
    for n, (_, prims) in pieces.items():
        on = rides(n)
        for P, N, T, m in prims:
            kind, c, axis = m["name"], P[T].mean(1), 0
            if on == "stop_arm" and kind == "lens_red":
                kind, axis = "arm", 1
            elif on == "arrow_board" and kind.startswith(("lamp_beacon", "lamp_signal")):
                kind = "arrow"
            elif kind in ("lamp_bus_red", "lamp_bus_amber"):
                kind = kind[5:]
            else:
                continue
            for side, lit in (("left", c[:, axis] >= (np.median(c[:, 1]) if axis else 0)), ("right", c[:, axis] < (np.median(c[:, 1]) if axis else 0))):
                if lit.any():
                    name = "lit_%s_%s" % (kind, side)
                    out.setdefault(name, Part(name)).raw(P + 0.002 * N + shift, N, T[lit], (EMIT, tuple(srgb(m["colour"])), 0.0, 0.0))
    return out


def lift_axle(level, r):
    """Raises a truck's lift axle: the game has no third axle to roll its wheels on the road with."""
    rule = r.get("lift_axle")
    if not rule:
        return
    import gear
    turn = gear.turn(r["moving"][rule["part"]]["axis"], np.radians(abs(rule["deg"])))
    at = np.asarray(r["moving"][rule["part"]]["pivot"], float)
    if (turn @ (np.array([0.0, at[1], level[rule["wheels"][0]][0][2]]) - at) + at)[1] < at[1]:
        turn = turn.T
    for n, (o, prims) in level.items():
        if n == rule["part"]:
            level[n] = (o, [((P - at) @ turn.T + at, N @ turn.T, T, m) for P, N, T, m in prims])
        elif n in rule["wheels"]:
            level[n] = (o, [(P + (0, rule["wheels_rise_m"], 0), N, T, m) for P, N, T, m in prims])
        elif n == "axle_bags":
            level[n] = (o, [((P - o) * (1, .6, 1) + o, N, T, m) for P, N, T, m in prims])


def ropes(level, r):
    """A crane's rope is one length, winch to head. The boom's end takes a second one out with it, so there is rope all the way."""
    if "crane" in r and "boom_cable" in level:
        o, prims = level["boom_cable"]
        level["boom_cable_out"] = (o, list(prims))


def notch(level, wheels):
    """Cuts away trim that was bent round under a tyre: some splitters and skirts were pushed clear of the wheels straight down
    to the road. What is left has a notch there, as a real one has. Returns {material: triangles cut}."""
    fixed = [(n, prims) for n, (_, prims) in level.items() if not n.startswith(("wheel_F", "wheel_R", "knuckle_"))]
    P = np.concatenate([p[0] for _, prims in fixed for p in prims])
    beside = lambda Q: np.any([np.abs(Q[:, 2] - z) < r + .05 for z, r in wheels], 0)
    floor, cut = P[~beside(P)][:, 1].min() - .01, {}
    for n, prims in fixed:
        for k, (Q, N, T, m) in enumerate(prims):
            low = (Q[:, 1] < floor) & beside(Q)
            if m["name"] == "paint" or not (Q[low, 1] < floor - .03).any():  # (bodywork, or a lip that only hangs a little lower there: meant)
                continue
            gone = low[T].any(1)
            if gone.any():
                prims[k] = (Q, N, T[~gone], m)
                cut[m["name"]] = cut.get(m["name"], 0) + int(gone.sum())
    return cut


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder"); ap.add_argument("key"); ap.add_argument("--slug", required=True)
    ap.add_argument("--variant", help="one of the json's variants (a news station's own van)")
    ap.add_argument("--measure", action="store_true", help="only its measurements again (fit.py, gear.py); the packs stay")
    ap.add_argument("--samples", type=int, default=32)
    a = ap.parse_args()
    import pack
    from kit import Part
    from render import fresh
    base = os.path.join(a.folder, a.key)
    info = json.load(open(base + ".json"))
    full, lods = Glb(base + ".glb"), Glb(base + "_lods.glb")
    import facing
    import gear
    import plates
    import wipers
    levels = [pick(full, "")] + [pick(lods, "_LOD%d" % k) for k in (1, 2, 3)]
    for k, lv in enumerate(levels):
        if not lv:
            sys.exit("%s has no LOD%d pieces" % (a.key, k))

    def rides_on(n, on):
        """The piece n is part of: itself, or the nearest one above it that on() knows (a badge on a door, a cap on a wheel)."""
        while n is not None and not on(n):
            n = full.parent.get(n)
        return n

    hidden = set()
    if a.variant:  # its own lettering and equipment, not the others'
        all_of = info["redline"]["variants"]
        others = tuple(v["livery"] for k, v in all_of.items() if k != a.variant)
        hidden = {n for n in full.nodes if n.startswith(others) or rides_on(n, lambda q: q in all_of[a.variant]["hide"])}
        for lv in levels:
            for n in hidden & set(lv):
                lv.pop(n)
    towed = bool(info.get("redline", {}).get("towed"))  # a trailer: every wheel is the left rear one

    def hub(n): return rides_on(n, lambda k: k.startswith(("wheel_F", "wheel_R", "knuckle_")))  # what it turns or steers with

    def is_wheel(n): return hub(n) is not None

    seats = list(info.get("redline", {}).get("seats", {}).values())
    for k, lv in enumerate(levels):  # the game draws fronts only: nothing may be inside out
        did = facing.face_out({n: v for n, v in lv.items() if not is_wheel(n)}, seats=seats, double=k < 3)  # (nobody sees the inside of the far model)
        c = facing.panes_out({n: v for n, v in lv.items() if not is_wheel(n)}, seats)
        if c:
            did["turned panes"] = c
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
        lift_axle(lv, info.get("redline", {}))
        ropes(lv, info.get("redline", {}))
    moves = dict(MOVING, **(WORK if towed else dict(WORK_CAR, **BOOM) if "boom_1" in levels[0] else WORK_CAR))
    moving = gear.with_tables(info.get("redline", {}))
    stands = {n: o for n, (o, _) in full.nodes.items() if n not in hidden}
    stands.update({n: levels[0][n][0] for n in ("boom_cable_out",) if n in levels[0]})
    works = gear.pieces(a.key, moving, stands)  # a service vehicle's back doors and equipment
    moves.update({n: "gear_" + n for n in works})
    seen_far = {"gear_" + n for n, control in works.items() if (a.key, control) in gear.FAR}
    if "size_mm" in info:  # (the custom cars)
        for k in (0, 1, 2):
            at = [(float(levels[0]["wheel_" + w][0][2]), info["redline"][t]["radius"]) for w, t in (("FL", "tyre_front"), ("RL", "tyre_rear"))]
            cut = notch(levels[k], at)
            if cut:
                print("LOD%d: cut from under the tyres" % k, cut, flush=True)
    # A light copy reaches no further than the full one: a vertex thrown off by the thinning is a spike down the street.
    # A few such triangles are dropped; more than that and it goes back. (Not downward: a far model's skin can go round the tyres too.)
    fixed_points = lambda lv: np.concatenate([p[0] for n, (_, pr) in lv.items() if not is_wheel(n) for p in pr])
    lo, hi = fixed_points(levels[0]).min(0) - 0.08, fixed_points(levels[0]).max(0) + 0.08
    lo[1] = -np.inf
    for k in (1, 2, 3):
        spikes = 0
        for n, (_, prims) in levels[k].items():
            for i, (P, N, T, m) in enumerate(prims):
                out = ((P < lo) | (P > hi)).any(1)[T].any(1)
                if out.any() and not is_wheel(n):
                    prims[i] = (P, N, T[~out], m)
                    spikes += int(out.sum())
        if spikes > 40:
            sys.exit("%s: LOD%d has %d triangles sticking out past the full model" % (a.key, k, spikes))
        if spikes:
            print("LOD%d: dropped %d stray triangles" % (k, spikes), flush=True)
    shift = placed(full, levels[0])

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
        if not a.measure:
            fresh()
            parts = {k: pack.single(v) for k, v in parts.items()}
        solid = {k: v for k, v in parts.items() if not k.startswith("glass")}
        if a.measure:
            return parts
        ao = pack.even(solid, pack.bake(solid, a.samples, dist))
        return {k: pack.clean(pack.shade(v, ao[k]) if k in ao else v) for k, v in parts.items()}

    print("baking", flush=True)
    near = shaded(built[0], 0.30)
    near.update({k: next(iter(shaded({k: v}, 0.10).values())) for k, v in wheels[0].items()})
    light = shaded(built[1], 0.30)
    legs = [light.pop("part_landing_legs")] if towed else []  # they wind down, so the light model has them apart
    if legs:
        for k in (2, 3):
            built[k].pop("part_landing_legs", None)
    ride = lambda n: rides_on(n, lambda k: k in works)
    fixed = lambda lv: {n: v for n, v in lv.items() if ride(n) is None}
    lamps = beacons(fixed(levels[1]), shift) or beacons(fixed(levels[0]), shift)
    lamps.update(next((s for s in (signs(levels[k], ride, shift) for k in (1, 2, 0)) if s), {}))
    # The light model has the boom apart, too, and what else is seen working from down the street.
    booms = {k: light.pop(k) for k in list(light) if k.startswith("boom_") or k in seen_far or k[6:] in seen_far}
    for k in (2, 3):
        for n in [n for n in built[k] if n.startswith("boom_") or n in seen_far or n[6:] in seen_far]:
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
    apart = {"body": near["body"].arrays()}
    sweeps = wipers.take_out(apart, full, info, shift)
    for name, m in apart.items():
        near[name] = Part(name)
        near[name].ch = [m]
    if not a.measure:
        pack.write(os.path.join(folder, a.slug + ".carpack"), {k: v for k, v in lod.items() if v.tris()})  # (a flatbed has no glass)
        pack.write(os.path.join(folder, a.slug + ".near.carpack"), near)
    if works:
        gear.write(os.path.join(folder, a.slug + ".gear"), gear.poses(a.key, moving, {n: o + shift for n, o in stands.items()}))
    if sweeps:
        wipers.with_wipers(os.path.join(folder, a.slug + ".gear"), sweeps)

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
