"""Puts one of vvslov's "any kind" vehicles (any-kind-models-*.zip: <key>.glb, <key>_lods.glb and a <key>.json with
"points" and "pieces", the root object's frame: nose +X, left +Y, up +Z, ground at 0) into the hand-over form that
convert.py (cars) and service.py (buses, through heavy.py) read: the same files moved so the origin sits at half the
overall length (the game's car frame), the wheels and knuckles renamed the game's way (wheel_FL ...), and a "redline"
block worked out from the model itself: wheel places from the wheel nodes, tyre sizes measured on their meshes,
steering lock from the knuckles' limits, seats from the points.

    python3 tools/cars/newset/anykind.py SRC_DIR OUT_DIR [AS_KEY]

What the package's json doesn't give (drive, engine place, mass, top speed) comes from SHEET below, taken from each
vehicle's research sheet (any-kind/research/<n>-<key>.md). Nothing in the package is changed.

The RVs and campers (rvs-models-*.zip) come the same way, with three differences it handles: a game copy
<key>_game.glb (at most 850k triangles) beside the close-up <key>.glb, which is the one converted; seats and the engine
in the json's own "redline" block (glTF frame) instead of "points"; slides given as their whole move, and a van's
sliding door riding on a sliding carriage (made one track, out then back, for both).
"""
import json
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb import Glb  # noqa: E402
from handover import exhaust_tips  # noqa: E402

RENAME = {"wheel_front_L": "wheel_FL", "wheel_front_R": "wheel_FR", "wheel_rear_L": "wheel_RL", "wheel_rear_R": "wheel_RR",
          "knuckle_L": "knuckle_FL", "knuckle_R": "knuckle_FR"}

# The game's names for the package's pieces where they differ (convert.py driver_of, service.py CAB).
PIECE_NAMES = {
    "bubble": {"front_door": "door_front_L", "wiper": "wiper1"},
    "doubledeck": {"cab_door": "door_front_R", "bonnet": "hood", "wiper": "wiper1"},
    "decocoach": {},
    "cigar67": {},
    "volante26": {},
    "saltspear": {},
}

# vvslov's RVs and campers (rvs-models-*.zip, 12-26): the same hand-over with the RV files' own names. Every cab has
# its doors, wipers, gauge and pedals; a van's sliding door runs on its carriage (both open with the back right door),
# the back doors and tailgates open with the boot. The rest (lockers, fridge, table, beds, hatches) stays shut for now.
_CAB = {"door_L": "door_front_L", "door_R": "door_front_R", "wiper_L": "wiper1", "wiper_R": "wiper2",
        "speedo_needle": "needle_speed", "brake_pedal": "pedal_brake", "gas_pedal": "pedal_throttle"}
_VAN = dict(_CAB, side_door="door_rear_R", side_door_carriage="door_rear_R_carriage", rear_door_L="trunk",
            rear_door_R="trunk_2", tailgate="trunk")
PIECE_NAMES.update({
    "nomad": _VAN, "fern": _VAN, "hako": _VAN, "wandere": _VAN,
    "wander": dict(_VAN, side_door_A="door_rear_R", side_door_B="door_rear_R_2"),
    "band": dict(_CAB, entry_door="trunk"),             # (the camper's door is at its back)
    "bw74": dict(_CAB, entry_door="door_front_R"),      # (a coach: no cab doors, the entry door is the right one)
    "house": dict(_CAB, entry_door="door_front_R", trunk_door="trunk"),
    "cre31": dict(_CAB, entry_door="door_rear_R"),
    # The big ones (through service.py): a coach's only door is its entry door; a third axle's wheels are the game's
    # second back axle (R2): the Pathway's back pair of its tandem, the 6x6's last axle, the diesel coaches' tag axle.
    "path26": dict(_CAB, entry_door="door_front_R", wheel_rearB_L="wheel_RL", wheel_rearB_R="wheel_RR",
                   wheel_rearA_L="wheel_R2L", wheel_rearA_R="wheel_R2R"),
    "bw34": dict(_CAB, entry_door="door_front_R"),
    "mer": dict(_CAB, entry_door="door_front_R", wheel_tag_L="wheel_R2L", wheel_tag_R="wheel_R2R"),
    "noct": dict(_CAB, entry_door="door_front_R", wheel_tag_L="wheel_R2L", wheel_tag_R="wheel_R2R"),
    "bell": dict(_CAB, entry_door_F="door_front_R", entry_door_R="door_front_R_2", rear_door="door_back"),
    "fjell": dict(_CAB, entry_door="door_rear_L", wheel_rear2_L="wheel_R2L", wheel_rear2_R="wheel_R2R"),
    # The towed ones: a tandem's front pair is the game's front axle, its back pair the back one; a single axle's
    # wheels are the back pair (and a copy of them the front: SINGLE_AXLE below).
    "sky26": {"entry_door": "door_front_R"},
    "ridge": {"entry_door": "door_front_R"},
    "pay": {"entry_door": "door_front_R"},
    "dew": {"door_L": "door_front_L", "door_R": "door_front_R", "wheel_L": "wheel_RL", "wheel_R": "wheel_RR"},
    "pop": {"door_lower": "door_front_R"},
})

# The trailers (towed: no engine, no driver, no steering). Their coupler, from the model (glTF frame, +Z nose): a ball
# coupler's socket over the ball's middle (the dark cup under the latch: its top less the ball's 30 mm), a fifth
# wheel's kingpin at the foot of its pin box (where the hitch's plate meets it, under the pin lock). `hitch`: 1 a ball
# at the tow vehicle's back, 2 a fifth wheel in a pickup's bed (CarDesign::hitch).
TRAILER = {
    "sky26": dict(kingpin=(0.0, 0.50, 4.44), hitch=1),
    "dew": dict(kingpin=(0.0, 0.47, 2.07), hitch=1),
    "ridge": dict(kingpin=(0.0, 1.16, 5.04), hitch=2),
    "pay": dict(kingpin=(0.0, 0.60, 5.74), hitch=1),
    "pop": dict(kingpin=(0.0, 0.43, 3.04), hitch=1),
}
# A trailer on one axle: the game's physics stands on two pairs, so the one axle is copied as the front pair and the
# two pairs set this far either side of it (m); the game draws the one (CarDesign::singleAxle).
SINGLE_AXLE = 0.15

# The game's names (make and model; the handling file and the .parts header go by these).
NAME = {"bubble": "Pip 200", "cigar67": "Scuderia Volante 67", "volante26": "Volante Corse Volante 26",
        "saltspear": "Volante Corse Salt Spear", "doubledeck": "Alder Road Duchess", "decocoach": "Grassland Silverliner",
        "nomad": "Harlan Nomad Hightop", "fern": "Hollweg Fernweh 4x4", "wander": "Lindau Wander", "wandere": "Lindau Wander E",
        "hako": "Minato Hako Camper", "band": "Harlan Bandera Camper", "bw74": "Halloran Brightwater 74",
        "cre31": "Halloran Cresthaven 31", "house": "Redfield House Car", "path26": "Redfield Pathway 26",
        "bw34": "Halloran Brightwater 34", "mer": "Ostrander Meridienne 45", "noct": "Ostrander Nocturne",
        "bell": "Halloran Second Bell", "fjell": "Nordlund Fjell Polar 6x6", "sky26": "Larkmoor Skylight 26",
        "dew": "Larkmoor Dewdrop", "ridge": "Halloran Summit Ridge 40", "pay": "Halloran Payload 28", "pop": "Halloran Pop-Top 10"}

# From the research sheets: drive, engine (x across, height, z from the nose end in the package frame: metres along +X),
# mass (kg), top speed (km/h), what's twin at the back.
# A vehicle whose package gives no seat point: the driver's hip from the driver's seat piece's pivot (package frame:
# +X nose, +Y left, +Z up). The Silverliner's seat slides on rails at floor height (1.2 m, the pedals' 1.17): the hip
# 0.32 above them (0.42 with the 0.10 every seat point gets) and 8 cm forward, 28 cm under the wheel's centre as in the
# Duchess's cab.
SEAT_FROM_PIECE = {"decocoach": ("driver_seat", (0.08, 0.0, 0.32))}
# The Bandera's file has no seats: its pickup cab's bench (the pivot at its middle, 0.98 up), the driver 40 cm to the
# left of it, the passenger as far right.
SEATS_FROM_PIECE = {"band": ("bench_seat", {"seat_driver": (0.0, 0.40, 0.12), "seat_front": (0.0, -0.40, 0.12)})}

SHEET = {
    "bubble": dict(drive="rear", engine=(0.0, 0.40, -0.70), mass=350, top=85),
    "cigar67": dict(drive="rear", engine=(0.0, 0.35, -0.55), mass=510, top=290),
    "volante26": dict(drive="rear", engine=(0.0, 0.40, -0.70), mass=768, top=340),
    "saltspear": dict(drive="rear", engine=(0.0, 0.45, -0.80), mass=2300, top=750),
    "doubledeck": dict(drive="rear", engine=(0.0, 0.95, 3.45), mass=7620, top=50, twin=True),
    "decocoach": dict(drive="rear", engine=(0.0, 0.85, -4.55), mass=9500, top=95, twin=True),
    # The RVs: the engine from their own files; mass laden for a trip (water, gas, gear) from the real ones studied.
    "nomad": dict(drive="rear", mass=2950, top=140),
    "fern": dict(drive="all", mass=3500, top=150),
    "wander": dict(drive="rear", engine=(0.0, 0.50, -1.75), mass=1350, top=105),  # (flat four behind the back axle)
    "wandere": dict(drive="rear", engine=(0.0, 0.40, -1.50), mass=2650, top=145),  # (the motor on the back axle)
    "hako": dict(drive="rear", mass=1250, top=125),
    "band": dict(drive="rear", mass=3900, top=140),
    "bw74": dict(drive="rear", mass=4800, top=120, twin=True),
    "cre31": dict(drive="rear", mass=6500, top=125, twin=True),
    "house": dict(drive="rear", mass=2300, top=105),
    "path26": dict(drive="front", mass=5400, top=140),                  # (front drive; the back tandem rolls free)
    "bw34": dict(drive="rear", mass=10500, top=120, twin=True),
    "mer": dict(drive="rear", mass=22000, top=120, twin=True),          # (diesel at the back; the tag axle single)
    "noct": dict(drive="rear", mass=23000, top=120, twin=True),
    "bell": dict(drive="rear", mass=11000, top=100, twin=True),
    "fjell": dict(drive="all", mass=18000, top=100),                     # (single tyres all round, all six driven)
    # The trailers, ready for a trip (dry weight from the sheets plus water, gas and gear; the toy hauler with a quad).
    "sky26": dict(drive="none", mass=1900, top=120),    # (3,450 lb dry)
    "dew": dict(drive="none", mass=520, top=120),
    "ridge": dict(drive="none", mass=5900, top=120),
    "pay": dict(drive="none", mass=4300, top=120),      # (12,500 lb rated)
    "pop": dict(drive="none", mass=780, top=120),       # (1,350 lb dry)
}


def with_front_pair(path):
    """A single-axle trailer's .glb: its back wheels' nodes copied as wheel_FL/FR (the same meshes, the same place)."""
    raw = open(path, "rb").read()
    n = struct.unpack_from("<I", raw, 12)[0]
    j = json.loads(raw[20:20 + n])
    rest = raw[20 + n:]
    if any(nd.get("name", "").startswith("wheel_FL") for nd in j["nodes"]):
        return
    parents = {c: k for k, nd in enumerate(j["nodes"]) for c in nd.get("children", [])}
    roots = j["scenes"][j.get("scene", 0)]["nodes"]
    for k, nd in list(enumerate(j["nodes"])):
        name = nd.get("name", "")
        if name.startswith(("wheel_RL", "wheel_RR")):
            copy = json.loads(json.dumps(nd))
            copy["name"] = "wheel_F" + name[len("wheel_R"):]
            copy.pop("children", None)
            j["nodes"].append(copy)
            (j["nodes"][parents[k]].setdefault("children", []) if k in parents else roots).append(len(j["nodes"]) - 1)
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(raw[:8] + struct.pack("<I", 20 + len(js) + len(rest)) + struct.pack("<I", len(js)) + b"JSON" + js + rest)


def renamed_glb(src, dst, dz, names=None):
    """A copy of a .glb with every root node moved dz along +Z and the wheels' nodes (and any piece in `names`) given
    the game's names."""
    rename = dict(RENAME, **(names or {}))
    raw = open(src, "rb").read()
    n = struct.unpack_from("<I", raw, 12)[0]
    j = json.loads(raw[20:20 + n])
    rest = raw[20 + n:]
    for r in j["scenes"][j.get("scene", 0)]["nodes"]:
        node = j["nodes"][r]
        assert "matrix" not in node, src
        t = node.setdefault("translation", [0.0, 0.0, 0.0])
        t[2] += dz
    for node in j["nodes"]:
        name = node.get("name", "")
        for old, new in rename.items():
            if name == old or name.startswith(old + "_LOD"):
                node["name"] = new + name[len(old):]
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    with open(dst, "wb") as f:
        f.write(raw[:8] + struct.pack("<I", 20 + len(js) + len(rest)) + struct.pack("<I", len(js)) + b"JSON" + js + rest)


def bounds(g):
    lo, hi = np.full(3, 1e9), np.full(3, -1e9)
    for i, node in enumerate(g.j["nodes"]):
        if "mesh" in node and i in g.world:
            for pr in g.j["meshes"][node["mesh"]]["primitives"]:
                P = g._acc(pr["attributes"]["POSITION"]) @ g.world[i][:3, :3].T + g.world[i][:3, 3]
                lo, hi = np.minimum(lo, P.min(0)), np.maximum(hi, P.max(0))
    return lo, hi


def tyre_of(g, name):
    """(centre, tyre radius, width, rim radius, outer x span) of a wheel node, measured on its mesh (game frame)."""
    i = [k for k, nd in enumerate(g.j["nodes"]) if nd.get("name") == name][0]
    W = g.world[i]
    c = W[:3, 3]
    tyre, other = [], []
    for pr in g.j["meshes"][g.j["nodes"][i]["mesh"]]["primitives"]:
        P = g._acc(pr["attributes"]["POSITION"]) @ W[:3, :3].T + W[:3, 3]
        mat = g.material(pr["material"])["name"]
        (tyre if mat in ("tire", "tyre") else other if not mat.startswith(("tire_", "badge", "whitewall", "yellow_t")) else []).append(P)
    T, O = np.vstack(tyre), np.vstack(other)
    r = lambda P: np.hypot(P[:, 1] - c[1], P[:, 2] - c[2])  # noqa: E731
    return c, float(r(T).max()), float(T[:, 0].max() - T[:, 0].min()), float(r(O).max()), (float(T[:, 0].min()), float(T[:, 0].max()))


def moving_of(pieces, names, mid):
    g = lambda p: [round(float(p[1]), 4), round(float(p[2]), 4), round(float(p[0]) - mid, 4)]  # noqa: E731
    a_ = lambda a: [round(float(a[1]), 4), round(float(a[2]), 4), round(float(a[0]), 4)]  # noqa: E731

    def travel(q):
        """A sliding piece's move in the game frame (metres), or None for a turning one. The any-kind files give a unit
        vector and a range, the RV files the whole move as the vector."""
        lim = q["limits"]
        if not isinstance(lim, dict):
            return None
        v = np.asarray(a_(lim["vector"]), float)
        if "range" in lim:
            lo, hi = lim["range"]
            v = v * (hi if abs(hi) >= abs(lo) else lo)
        return v

    mv = {}
    for n, q in pieces.items():
        if n.startswith(("wheel_", "knuckle_")) or q["limits"] == "spin":
            continue  # (the wheels are the game's own; spinning fans and shafts stay with what they're on)
        lim = q["limits"]
        d = {"pivot": g(q["pivot"])}
        parent = q.get("parent", "body")
        v = travel(q)
        if v is not None:
            up = travel(pieces[parent]) if parent in pieces else None
            if up is not None:
                # A slide riding on a slide (a van's sliding door on its carriage: out, then back): one track for the
                # pair from the body, which both follow, so the door clears the side before it runs back.
                path = [[0.0, 0.0, 0.0], [round(float(x), 4) for x in up], [round(float(x), 4) for x in up + v]]
                d["axis"] = [round(float(x), 4) for x in (up + v) / max(np.linalg.norm(up + v), 1e-6)]
                d["slide"] = round(float(np.linalg.norm(up + v)), 4)
                d["path"] = path
                assert names.get(parent, parent) in mv, (n, parent)  # (the files list a carriage before its door)
                mv[names.get(parent, parent)].update(axis=d["axis"], slide=d["slide"], path=path)
                parent = pieces[parent].get("parent", "body")
                d["parent"] = ""  # (off the carriage: on the body, which the converter writes as "")
            else:
                d["axis"] = [round(float(x), 4) for x in v / max(np.linalg.norm(v), 1e-6)]
                d["slide"] = round(float(np.linalg.norm(v)), 4)
        else:
            lo, hi = lim
            far = hi if abs(hi) >= abs(lo) else lo
            d["axis"] = [round(float(x) * (1 if far >= 0 else -1), 4) for x in a_(q["axis"])]
            d["open"] = round(abs(float(far)), 1)
        if parent != "body" and "parent" not in d:
            d["parent"] = names.get(parent, parent)
        mv[names.get(n, n)] = d
    return mv


def main(src, out_root, as_key=None):
    key = os.path.basename(os.path.normpath(src))
    name = as_key or key
    spec = json.load(open(os.path.join(src, key + ".json")))
    sheet = SHEET[key]
    names = PIECE_NAMES.get(key, {})
    # The RV files come with a game copy (at most 850k triangles) beside the close-up one: that's the one to convert.
    model = key + "_game.glb" if os.path.exists(os.path.join(src, key + "_game.glb")) else key + ".glb"
    full = Glb(os.path.join(src, model))
    lo, hi = bounds(full)
    mid = float(lo[2] + hi[2]) / 2
    out = os.path.join(out_root, name)
    os.makedirs(out, exist_ok=True)
    renamed_glb(os.path.join(src, model), os.path.join(out, name + ".glb"), -mid, names)
    renamed_glb(os.path.join(src, key + "_lods.glb"), os.path.join(out, name + "_lods.glb"), -mid, names)
    trailer = TRAILER.get(key)
    single = False
    if trailer and not any(nd.get("name") == "wheel_FL" for nd in Glb(os.path.join(out, name + ".glb")).j["nodes"]):
        single = True
        for f in (name + ".glb", name + "_lods.glb"):
            with_front_pair(os.path.join(out, f))
    moved = Glb(os.path.join(out, name + ".glb"))
    cf, rf, wf, rimf, _ = tyre_of(moved, "wheel_FL")
    cr, rr, wr, rimr, span = tyre_of(moved, "wheel_RL")
    twin = bool(sheet.get("twin"))
    # A twin pair is drawn as one wheel: its "width" in the file is one tyre's, the pair's centre the axle's track.
    tyre_w = wr
    if twin:
        tyre_w = wf
    knuckle = spec["pieces"].get("knuckle_L", {})
    lock = max(abs(v) for v in knuckle["limits"]) if isinstance(knuckle.get("limits"), list) else 34.0
    g = lambda p: [round(float(p[0]), 4), round(float(p[1]), 4), round(float(p[2]) - mid, 4)]  # noqa: E731
    # (the RV files give it, in the glTF frame; a trailer has none: its middle, for the game's sums)
    engine = sheet.get("engine") or spec["redline"]["points"].get("engine") or (0.0, 0.5, mid)
    pts = {"engine": [engine[0], engine[1], round(engine[2] - mid, 4)],
           "tow_front": [0.0, 0.30, round(float(hi[2]) - mid - 0.10, 4)], "tow_rear": [0.0, 0.30, round(float(lo[2]) - mid + 0.10, 4)]}
    rear2 = None
    if any(nd.get("name") == "wheel_R2L" for nd in moved.j["nodes"]):
        c2, r2, w2, rim2, _ = tyre_of(moved, "wheel_R2L")
        # (twin when its tyre span is well over a single front tyre's, as the dual back wheels' are)
        rear2 = {"z": round(float(c2[2]), 4), "track": round(2 * float(c2[0]), 3), "twin": bool(w2 > 1.6 * wf),
                 "radius": round(r2, 4), "width": round(wf if w2 > 1.6 * wf else w2, 4), "rim_radius": round(rim2, 4)}
    if key not in TRAILER:  # (a trailer has no exhaust: what looks like tips at its tail are lamps)
        pts.update(exhaust_tips(moved, float(cr[2])))
    seats = {}
    points = dict(spec.get("points", {}))
    if not points and "redline" in spec:
        # The RV files: seats in their own redline block, in the glTF frame (+X left, +Y up, +Z nose): back to the
        # package's frame (+X nose, +Y left, +Z up) like the any-kind points. Their lamps the converter finds itself.
        points = {n: [p[2], p[0], p[1] - 0.10] for n, p in spec["redline"]["seats"].items()}
    if key in SEATS_FROM_PIECE and not points:
        piece, offs = SEATS_FROM_PIECE[key]
        points = {n: [float(v) + o for v, o in zip(spec["pieces"][piece]["pivot"], off)] for n, off in offs.items()}
    if key in SEAT_FROM_PIECE and "seat_driver" not in points:
        piece, off = SEAT_FROM_PIECE[key]
        points["seat_driver"] = [float(v) + o for v, o in zip(spec["pieces"][piece]["pivot"], off)]
    for n, p in points.items():
        if n.startswith("seat"):
            seats["seat_driver" if n == "seat_driver" else "seat_front" if n in ("seat_passenger", "seat_front") else n] = \
                [round(float(p[1]), 4), round(float(p[2]) + 0.10, 4), round(float(p[0]) - mid, 4)]
    size = [round(float(hi[2] - lo[2]), 3), round(float(hi[0] - lo[0]), 3), round(float(hi[1] - lo[1]), 3)]
    r = {"size": size, "wheelbase": round(float(cf[2] - cr[2]), 4), "front_axle_z": round(float(cf[2]), 4),
         "rear_axle_z": round(float(cr[2]), 4), "track_front": round(2 * float(cf[0]), 3), "track_rear": round(2 * float(cr[0]), 3),
         "tyre_front": {"radius": round(rf, 4), "width": round(wf, 4), "rim_radius": round(rimf, 4)},
         "tyre_rear": {"radius": round(rr, 4), "width": round(tyre_w, 4), "rim_radius": round(rimr, 4)},
         # (service.py's way: one tyre size, the back pair twin or not)
         "tyre": {"radius": round(rf, 4), "width": round(wf, 4), "rim_radius": round(rimf, 4), "rear_twin": twin},
         "steer_lock": min(lock, 40.0), "suspension_bump": 0.05, "suspension_travel": 0.16, "drive": sheet["drive"],
         "mass_kg": sheet["mass"], "max_speed_kmh": sheet["top"], "driver_side": "right" if key == "doubledeck" else "left",
         "seats": seats, "moving": moving_of(spec["pieces"], names, mid), "points": pts, "badges": {}}
    if rear2:
        r["rear2"] = rear2  # (service.py: the third axle, heavy.py's R2)
    if trailer:
        kp = trailer["kingpin"]
        r["points"]["kingpin"] = [kp[0], kp[1], round(kp[2] - mid, 4)]
        r["towed"] = True
        r["hitch"] = trailer["hitch"]
        r["steer_lock"] = 0.0
        r["seats"] = {}
        if single:
            z = float(cr[2])
            r["front_axle_z"], r["rear_axle_z"] = round(z + SINGLE_AXLE, 4), round(z - SINGLE_AXLE, 4)
            r["wheelbase"] = round(2 * SINGLE_AXLE, 4)
            r["single_axle"] = True
    spec["frame"] = ("pieces: the package's frame, +X nose, +Y left, +Z up. redline: glTF metres, +Z nose, +X left, +Y up, "
                     "origin on the ground at half the overall length")
    spec["redline"] = r
    spec["name"] = NAME[key]
    json.dump(spec, open(os.path.join(out, name + ".json"), "w"), indent=1)
    print("%s: %.3f x %.3f x %.3f m, wheelbase %.3f, tyres %.3f/%.3f, lock %.0f, origin moved %.3f m"
          % (key, size[0], size[1], size[2], r["wheelbase"], rf, rr, lock, -mid))


if __name__ == "__main__":
    main(*sys.argv[1:4])
