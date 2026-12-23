"""Brings the rebuilt time car (the Aeon Hourglass) into the game, over the one tools/cars/aeon draws.

    python tools/cars/reworked/import_hourglass.py MODELS_DIR [--samples 32]

MODELS_DIR holds hourglass.glb and hourglass_lods.glb. It was rebuilt on the first car's own measurements, so every hinge,
key and display stays where assets/cars/aeon/aeon.json has it (checked here); the hood, which the first one couldn't open,
is added. The model sits as low as the show car: its body goes up by RIDE_LIFT (tools/cars/aeon/lower.py) and its wheels in
under the fenders to the game's tracks, and the hover arms are drawn out between the two. Writes assets/cars/aeon/aeon.carpack with the parts the game moves (game/src/timetravel/TimeCarParts.cpp).
"""
import argparse
import json
import os
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "../../.."))
sys.path[:0] = [HERE, os.path.join(REPO, "tools/cars/oneoffs")]
from glb import Glb  # noqa: E402
from import_vehicle import EMIT, GLASS, LAMPS, look_of, pick, srgb  # noqa: E402

# The model's pieces -> the game's. What isn't named rides on what it is fixed to, or is body.
PARTS = {"door_front_L": "door_left", "door_front_R": "door_right", "engine_lid": "fuel_hatch", "steering_wheel": "steering", "hood": "hood",
         "reactor_core": "reactor_core", "reactor_trash": "reactor_trash", "plate_panel": "plate_panel", "booster": "booster", "lever_jump": "lever_jump",
         "hover_arm_FL": "hover_arm_front", "hover_arm_RL": "hover_arm_rear", "hover_slide_FL": "hover_slide_front", "hover_slide_RL": "hover_slide_rear"}
RIDE_LIFT = 0.030  # as tools/cars/aeon/lower.py
HUBS = {"wheel_FL": "wheel_front", "wheel_RL": "wheel_rear", "knuckle_FL": "caliper", "knuckle_RL": "caliper_rear"}  # drawn about the wheel's middle
RIGHT = ("hover_arm_FR", "hover_arm_RR", "hover_slide_FR", "hover_slide_RR", "wheel_FR", "wheel_RR", "knuckle_FR", "knuckle_RR")  # (the left ones, mirrored)
APART = ("reactor_core", "plate_panel", "booster") + RIGHT + tuple(HUBS) + tuple(k for k in PARTS if k.startswith("hover"))  # not on the light bodies


def write_pack(path, meshes):
    """RLCARPK2, which the time car's parts are read as (game/src/MeshPack.cpp)."""
    with open(path, "wb") as f:
        f.write(b"RLCARPK2" + struct.pack("<I", len(meshes)))
        for name, part in meshes.items():
            P, N, C, M, U, T = part.arrays()
            raw = b"".join([P.astype("<f4").tobytes(), np.round(np.clip(N, -1, 1) * 32767).astype("<i2").tobytes(), np.round(np.clip(C, 0, 1) * 65535).astype("<u2").tobytes(),
                            M.astype("<u2").tobytes(), U.astype("<f4").tobytes(), T.astype("<u4").tobytes()])
            z, b = zlib.compress(raw, 9), name.encode()
            f.write(struct.pack("<I", len(b)) + b + struct.pack("<III", len(P), T.size, len(z)) + z)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder"); ap.add_argument("--samples", type=int, default=32)
    a = ap.parse_args()
    import facing
    import pack
    from kit import Part
    from render import fresh
    full, lods = Glb(os.path.join(a.folder, "hourglass.glb")), Glb(os.path.join(a.folder, "hourglass_lods.glb"))
    levels = [pick(full, "")] + [pick(lods, "_LOD%d" % k) for k in (1, 3)]
    folder = os.path.join(REPO, "assets/cars/aeon")
    spec = json.load(open(os.path.join(folder, "aeon.json")))
    sheet = json.load(open(os.path.join(a.folder, "hourglass.json")))["redline"]

    # The game's car has its own middle, a couple of millimetres from this one's.
    shift = np.array([0.0, RIDE_LIFT, spec["frontAxleZ"] - full.nodes["wheel_FL"][0][2]])
    for n, h in (("door_front_L", "door_left"), ("engine_lid", "fuel_hatch"), ("steering_wheel", "steering"), ("lever_jump", "lever_jump")):
        off = np.abs(np.array(sheet["moving"][n]["pivot"]) + shift - spec["hinges"][h]["pivot"]).max()
        if off > 0.001:
            sys.exit("%s hinges %.1f mm from where the game has it" % (n, off * 1000))
    for k, w in (("frontTrack", "wheel_FL"), ("rearTrack", "wheel_RL")):
        if not -0.001 < full.nodes[w][0][0] - spec[k] / 2 < 0.045:
            sys.exit("the wheels are not where the game has them")

    def arm(P, end):
        """A hover arm's points: its hinge goes up with the body, its hub end in with the wheel."""
        front = end == "hover_arm_front"
        hinge, hub = spec["hover"]["front" if front else "rear"]["pivot"][0], full.nodes["wheel_FL" if front else "wheel_RL"][0][0]
        t = np.clip((P[:, 0] - hinge) / (hub - hinge), 0.0, None)
        tuck = hub - spec["frontTrack" if front else "rearTrack"] / 2
        return P + shift - np.c_[tuck * t, RIDE_LIFT * np.minimum(t, 1.0), 0.0 * t]

    def rides_on(n, on):
        while n is not None and n not in on:
            n = full.parent.get(n)
        return n

    for k, lv in enumerate(levels):  # the game draws fronts only
        wheels = {n for n in lv if n in HUBS or n in RIGHT}
        did = facing.face_out({n: v for n, v in lv.items() if n not in wheels}, seats=[spec["driverHips"], spec["passengerHips"]], double=k < 2)
        for w in sorted(wheels):
            facing.face_out({w: lv[w]}, 6000, double=k < 2)
            if w.startswith("wheel") and facing.tyre_faces_out(lv[w][1], lv[w][0]) < 0.5:
                sys.exit("the tyre of %s is inside out" % w)
        print("level %d:" % k, did, flush=True)

    def built(lv, whole):
        out = {}
        for n, (o, prims) in lv.items():
            if n in RIGHT or (whole and rides_on(n, APART)):
                continue
            if n in HUBS:
                to, move = HUBS[n], -full.nodes["wheel_" + n[-2:]][0]
            else:
                on = rides_on(n, PARTS)
                to, move = (n if n.startswith("key_") else PARTS[on] if on else "body"), shift
            for P, N, T, m in prims:
                mat, col, u = look_of(m, n in ("steering_wheel", "lever_jump"))
                if m["emissive"].max() > 0.01 and m["name"] not in LAMPS:  # its own light: always on, whatever the car's switches say
                    mat, col, u = EMIT, tuple(srgb(m["emissive"])), 0.0
                name = to
                if mat == GLASS and to not in HUBS.values():
                    name = "door_glass_" + to[5:] if to.startswith("door_") else "glass"
                if whole:
                    name = "body"
                out.setdefault(name, Part(name)).raw(arm(P, name) if name.startswith("hover_arm") else P + move, N, T, (mat, col, u, 0.0))
        return out

    def shaded(parts, dist, others=()):
        fresh()
        ao = pack.bake({k: v for k, v in parts.items() if "glass" not in k}, a.samples, dist, others)
        return {k: pack.clean(pack.shade(v, ao[k]) if k in ao else v) for k, v in parts.items()}

    print("baking", flush=True)
    near = built(levels[0], False)
    hubs = {k: near.pop(k) for k in list(HUBS.values())}
    core = near.pop("reactor_core")
    out = shaded(near, 0.30)
    out.update(shaded({"reactor_core": core}, 0.15))
    for k, v in hubs.items():
        out.update(shaded({k: v}, 0.10))
    out["mid"] = shaded(built(levels[1], True), 0.30)["body"]
    out["far"] = shaded(built(levels[2], True), 0.30)["body"]
    for k, v in out.items():
        v.name = k
    write_pack(os.path.join(folder, "aeon.carpack"), out)

    hood = sheet["moving"]["hood"]
    spec["hinges"]["hood"] = dict(pivot=[round(float(v), 4) for v in np.array(hood["pivot"]) + shift], axis=hood["axis"], openDegrees=hood["open"])
    with open(os.path.join(folder, "aeon.json"), "w") as f:
        json.dump(spec, f, indent=1)
    print({k: v.tris() for k, v in out.items()}, "%.1f MB" % (os.path.getsize(os.path.join(folder, "aeon.carpack")) / 1e6))


if __name__ == "__main__":
    main()
