"""Puts one of vvslov's "any kind" working machines (any-kind-models-*.zip: <key>.glb, <key>_lods.glb, <key>.json with
"pieces", "poses" and, on a crawler, its "track") into the game's packs, by way of heavy.py (the same three files the
heavy trucks have: <slug>.carpack, <slug>.near.carpack, <slug>.parts).

    python3 tools/cars/newset/machine.py SRC_DIR --out OUT_DIR --slug SLUG

What it adds to heavy.py:
  - A crawler's tracks: the files have no wheels (the tracks are part of the body). The physics still stands on four
    wheels, at the ends of the tracks' ground run, which the game doesn't draw (`tracked 1` in the .parts: the game
    steers it by its tracks, VehicleSettings::tracked). Their nodes are added to a copy of the files, on the sprockets'
    meshes, only so heavy.py finds wheels where it looks.
  - The working gear on four levers the player moves (`work:arm_lift`, `arm_swing`, `arm_reach`, `arm_tilt`, each
    -1..1 with 0 the file's rest): each lever's piece turns from the least to the most the file's poses give it, and
    every piece that follows it (a ram's barrel and rod, a bucket's rocker and link) by a table made from the same
    poses, so the rams stay on their pins through the whole move.
  - The sprockets turn with the drive, the fan with the engine; the cab door is door 0; hoods and side doors the hood
    switch.

The files stand nose +X, left +Y, up +Z in their json (glTF: nose +Z, left +X, up +Y), on the ground. Nothing in the
package is changed.
"""
import argparse
import json
import os
import struct
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb import Glb  # noqa: E402
from anykind import bounds  # noqa: E402
from heavy import convert_heavy, heavy_driver  # noqa: E402

LEVERS = ("arm_lift", "arm_swing", "arm_reach", "arm_tilt")

# Each machine: its game name, mass (kg), top speed (km/h), the driver's seat (the json's frame, when its points have
# none), and its levers: lever -> (the piece it turns, then the pieces that follow it, `-piece` = turned the other way
# by the same amount, as a parallelogram's beam). Pieces a lever doesn't list and the poses move are left still.
MACHINES = {
    # Research sheet: a 33 t class crawler excavator, 5.5 km/h high range, ~11 rpm swing.
    "digger": {
        "name": "Grizzard GX33", "mass": 33500, "top": 5.5, "seat": (0.15, 0.98, 1.62), "seat_on": "upper",
        "levers": {"arm_swing": ("upper", []),
                   "arm_lift": ("boom", ["boom_barrel", "boom_rod"]),
                   "arm_reach": ("stick", ["stick_barrel", "stick_rod"]),
                   "arm_tilt": ("bucket", ["rocker", "hlink", "bucket_barrel", "bucket_rod"])},
        "swing": 180.0,
        "followers": {"joystick_L": ("arm_swing", 20.0), "joystick_R": ("arm_lift", 20.0)},
        "labels": {"arm_lift": "boom", "arm_swing": "swing", "arm_reach": "stick", "arm_tilt": "bucket"},
        "tools": ["bucket", "stick"],
    },
    # A 20 t class crawler dozer: 10.5 km/h forward.
    "dozer": {
        "name": "Grizzard Ox", "mass": 20500, "top": 10.5,
        "levers": {"arm_lift": ("blade", ["lift_barrel", "lift_rod"]),
                   "arm_reach": ("ripper_arm", ["-ripper_beam", "ripper_lift_barrel", "ripper_lift_rod",
                                                "ripper_tilt_barrel", "ripper_tilt_rod"])},
        "followers": {"joystick_L": ("arm_lift", 20.0), "joystick_R": ("arm_reach", 20.0)},
        "labels": {"arm_lift": "blade", "arm_reach": "ripper"},
        "tools": ["blade", "ripper_beam"],
    },
}

DOORS = {"cab_door": "door0", "cab_door_L": "door0", "cab_door_R": "door1"}
HOODS = ("engine_hood", "engine_door_L", "engine_door_R", "cooler_door", "pump_door")


def game_point(p, mid):
    """The json's frame (nose +X, left +Y, up +Z) -> the game's (left +X, up +Y, nose +Z), origin at half the length."""
    return [round(float(p[1]), 4), round(float(p[2]), 4), round(float(p[0]) - mid, 4)]


def game_axis(a):
    return [round(float(a[1]), 4), round(float(a[2]), 4), round(float(a[0]), 4)]


def lever_tables(spec, levers):
    """{piece: (lever, [[control, degrees], ...])}: each lever's own piece from the least to the most its poses turn
    it (control -1..1, 0 its rest), each follower by the angles the same poses give it against the lever's."""
    poses = spec.get("poses", {})
    out = {}
    for lever, (lead, followers) in levers.items():
        if lever == "arm_swing":
            continue
        vals = sorted({0.0} | {float(p[lead]) for p in poses.values() if lead in p})
        lim = spec["pieces"][lead]["limits"]
        lo, hi = min(vals), max(vals)
        if lo >= 0.0:
            lo = float(lim[0])  # (no pose takes it below rest: as far as it goes)
        if hi <= 0.0:
            hi = float(lim[1])
        ctl = lambda a: a / hi if a >= 0.0 else -a / lo  # noqa: E731
        out[lead] = (lever, [[-1.0, lo], [0.0, 0.0], [1.0, hi]] if lo < 0.0 else [[0.0, 0.0], [1.0, hi]])
        for f in followers:
            sign = -1.0 if f.startswith("-") else 1.0
            f = f.lstrip("-")
            if sign < 0:
                out[f] = (lever, [[-1.0, -lo], [0.0, 0.0], [1.0, -hi]])
                continue
            rows = {0.0: 0.0}
            for p in poses.values():
                if lead in p and f in p:
                    rows[round(ctl(float(p[lead])), 5)] = float(p[f])
            out[f] = (lever, [[c, rows[c]] for c in sorted(rows)])
    return out


def with_wheels(src, key, r, mid, spec):
    """A copy of the files with four wheel nodes at the physics wheels' places (on a sprocket's mesh: never drawn)."""
    out = os.path.join(tempfile.mkdtemp(prefix=key + "-machine-"), key)
    os.makedirs(out)
    corners = {"FL": (r["track"] / 2, r["front_z"]), "FR": (-r["track"] / 2, r["front_z"]),
               "RL": (r["track"] / 2, r["rear_z"]), "RR": (-r["track"] / 2, r["rear_z"])}
    for name, suffixes in ((key + ".glb", [""]), (key + "_lods.glb", ["_LOD1", "_LOD2", "_LOD3"])):
        raw = open(os.path.join(src, name), "rb").read()
        n = struct.unpack_from("<I", raw, 12)[0]
        j = json.loads(raw[20:20 + n])
        rest = raw[20 + n:]
        roots = j["scenes"][j.get("scene", 0)]["nodes"]
        for root in roots:
            j["nodes"][root].setdefault("translation", [0.0, 0.0, 0.0])[2] -= mid
        mesh_of = {nd.get("name"): nd.get("mesh") for nd in j["nodes"]}
        for sfx in suffixes:
            m = mesh_of.get("sprocket_L" + sfx)
            if m is None:
                continue
            for c, (x, z) in corners.items():
                j["nodes"].append({"name": "wheel_" + c + sfx, "mesh": m, "translation": [x, r["radius"], z]})
                roots.append(len(j["nodes"]) - 1)
        js = json.dumps(j, separators=(",", ":")).encode()
        js += b" " * (-len(js) % 4)
        with open(os.path.join(out, name), "wb") as f:
            f.write(raw[:8] + struct.pack("<I", 20 + len(js) + len(rest)) + struct.pack("<I", len(js)) + b"JSON" + js + rest)
    json.dump(spec, open(os.path.join(out, key + ".json"), "w"), indent=1)
    return out


def tool_tips(g, piece):
    """A tool's corners that meet the world first (game frame, at rest): on each side of its middle, the point
    farthest out from where it's carried, the lowest and the foremost."""
    i = [k for k, nd in enumerate(g.j["nodes"]) if nd.get("name") == piece]
    if not i or "mesh" not in g.j["nodes"][i[0]]:
        return []
    W = g.world[i[0]]
    P = np.vstack([g._acc(pr["attributes"]["POSITION"]) for pr in g.j["meshes"][g.j["nodes"][i[0]]["mesh"]]["primitives"]])
    P = P @ W[:3, :3].T + W[:3, 3]
    mid = P.mean(0)
    out = []
    for side in (P[P[:, 0] >= mid[0]], P[P[:, 0] < mid[0]]):
        if len(side) == 0:
            continue
        for q in (side[np.argmax(np.linalg.norm(side - mid, axis=1))], side[np.argmin(side[:, 1])], side[np.argmax(side[:, 2])]):
            if not any(np.linalg.norm(q - o) < 0.05 for o in out):
                out.append(q)
    return [[round(float(v), 4) for v in q] for q in out]


def convert_machine(src, out_root, slug):
    key = os.path.basename(os.path.normpath(src))
    m = MACHINES[key]
    spec = json.load(open(os.path.join(src, key + ".json")))
    lo, hi = bounds(Glb(os.path.join(src, key + ".glb")))
    mid = float(lo[2] + hi[2]) / 2
    pieces = spec["pieces"]
    # The tracks: their ground run (the path's bottom), the sprockets' spread for the gauge.
    path = np.asarray(spec["track"]["path_xz"], float)
    ground = path[path[:, 1] < path[:, 1].min() + 0.06]
    radius = 0.30
    gauge = 2.0 * abs(float(pieces["sprocket_L"]["pivot"][1]))
    front_z = float(ground[:, 0].max()) - mid - 0.5 * radius
    rear_z = float(ground[:, 0].min()) - mid + 0.5 * radius
    tables = lever_tables(spec, m["levers"])
    swing = m["levers"].get("arm_swing", (None,))[0]

    moving = {}
    for n, q in pieces.items():
        if n.startswith(("wheel_", "knuckle_")):
            continue
        d = {"pivot": game_point(q["pivot"], mid), "axis": game_axis(q["axis"])}
        lim = q["limits"]
        if isinstance(lim, list):
            far = lim[1] if abs(lim[1]) >= abs(lim[0]) else lim[0]
            d["open"] = round(abs(float(far)), 1)
            if far < 0 and n not in tables:  # (doors, hoods: opened the way their far limit says)
                d["axis"] = [-a for a in d["axis"]]
        else:
            d["open"] = 1.0
        parent = q.get("parent", "body")
        if parent != "body":
            d["parent"] = parent
        moving[n] = d

    def driver(name, mv, r, poses):
        for end, other in (("_barrel", "_rod"), ("_rod", "_barrel")):
            if name.endswith(end) and name[: -len(end)] + other in pieces:
                # A ram's barrel and rod: each aims at the other's pin (the game's Aim), so they stay on their pins.
                return "aim:" + name[: -len(end)] + other, {}
        if name in tables:
            lever, rows = tables[name]
            return "work:" + lever, {"table": rows, "degrees": 1.0}
        if name == swing:
            s = m.get("swing", 180.0)
            return "work:arm_swing", {"table": [[-1.0, -s], [0.0, 0.0], [1.0, s]], "degrees": 1.0}
        if name in m.get("followers", {}):
            lever, deg = m["followers"][name]
            return "work:" + lever, {"table": [[-1.0, -deg], [0.0, 0.0], [1.0, deg]], "degrees": 1.0}
        if name.startswith("sprocket_"):
            return "spin:drive", {"degrees": 1.0}
        if name in DOORS:
            return DOORS[name], {}
        if name in HOODS:
            return "hood", {}
        if name == "wiper":
            return "wiper", {}
        if name == "fan":
            return "spin:engine", {"degrees": 1.0}
        return heavy_driver(name, mv, r, {})

    seat = (m.get("seat") or spec.get("points", {}).get("seat_driver"))
    seats = {"seat_driver": [round(float(seat[1]), 4), round(float(seat[2]) + 0.10, 4), round(float(seat[0]) - mid, 4)]} if seat else {}
    size = [round(float(hi[2] - lo[2]), 3), round(float(hi[0] - lo[0]), 3), round(float(hi[1] - lo[1]), 3)]
    axle = {"tyre_radius": radius, "tyre_width": 0.6, "rim_radius": 0.2, "bump": 0.05, "droop": 0.05, "liftable": False,
            "wheel_centre_height": radius, "track": round(gauge, 4), "twin": False, "twin_spacing": 0.0, "driven": True}
    r = {"size": size, "steer_lock": 0.0, "suspension_travel": 0.06, "mass_kg": m["mass"], "seats": seats,
         "points": {"engine": game_point(pieces["fan"]["pivot"], mid) if "fan" in pieces else [0.0, 1.2, 0.0],
                    "tow_front": [0.0, 0.5, round(float(hi[2]) - mid - 0.1, 4)], "tow_rear": [0.0, 0.5, round(float(lo[2]) - mid + 0.1, 4)]},
         "moving": moving,
         # (heavy.py wants a steering front axle: a crawler's front pair has a lock of a degree it never uses)
         "axles": [dict(axle, name="F", z=round(front_z, 4), steering_lock_deg=1.0),
                   dict(axle, name="R", z=round(rear_z, 4), steering_lock_deg=0.0)]}
    spec["redline"] = r
    spec["name"] = m["name"]
    wsrc = with_wheels(src, key, {"track": gauge, "front_z": front_z, "rear_z": rear_z, "radius": radius}, mid, spec)
    info = convert_heavy(wsrc, out_root, slug, driver=driver)
    with open(os.path.join(out_root, slug, slug + ".parts"), "a") as f:
        f.write("tracked 1\n")
        f.write("top_speed %.4g\n" % m["top"])
        moved = Glb(os.path.join(wsrc, key + ".glb"))
        for piece in m.get("tools", []):
            for q in tool_tips(moved, piece):
                f.write("tip %s %.4f %.4f %.4f\n" % (piece, q[0], q[1], q[2]))
        if m.get("seat_on"):
            f.write("seat_on %s\n" % m["seat_on"])
        for n, lever in enumerate(LEVERS):
            if lever in m["levers"]:
                f.write("work %s\n" % lever)
                f.write("lever %d %s\n" % (n, m["labels"][lever]))
                lead = m["levers"][lever][0]
                if lead in tables and tables[lead][1][0][0] >= 0.0:
                    f.write("lever_low %d 0\n" % n)  # (its rest is as far down as it goes)
    return info


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", required=True)
    ap.add_argument("--slug", required=True)
    a = ap.parse_args()
    i = convert_machine(a.src, a.out, a.slug)
    print(i["name"], "->", a.slug, i["triangles"], "pieces", len(i["pieces"]))
