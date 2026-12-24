"""Turns one of vvslov's city service vehicles (city-service-models-*.zip: <key>.glb, <key>_lods.glb, <key>.json;
guide in city-service-handoff.zip) into the game's packs: the same three files heavy.py writes for the heavy set
(<slug>.carpack, <slug>.near.carpack, <slug>.parts), read by the same game code.

    python3 tools/cars/newset/service.py /path/to/citybus [--out assets/cars] --slug prairie-coach-metroline-40

What is different from the heavy set, and handled here (heavy.py does the packs):
  - The files describe the axles the cars' way (front_axle_z, rear_axle_z, track_front, tyre with rear_twin):
    turned into heavy.py's axle list.
  - `track` tables (a roll-up door's slats, a cab's tilt rams, a liftgate's rams): rows in equal steps of the
    piece's control, each a move and a turn about +x through the pivot. Written as `path NAME ...` lines.
  - A sliding door's `path` (out from the body, then back along it): turned into a track the same way.
  - Each vehicle's equipment on job controls of its own (JOBS below): what the game's switches move.

No Blender needed. The files stand nose +Z, up +Y, left +X, on the ground: the game's frame.
"""
import argparse
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from heavy import convert_heavy, write_heavy_parts, table_share  # noqa: E402,F401

# Each vehicle's equipment: piece -> (driver word, table of control -> share of the piece's travel, or None).
# Anything a vehicle doesn't list: the cab's own pieces by name, lockers and back doors on the trunk switch.
JOBS = {
    # The liftgate (the file's notes): arms up about 12 degrees, the platform swung out until it's level, then the
    # flap unfolded; the rams follow the arms by their track.
    "mover": {
        "lift_arms": ("work:liftgate", None),
        "lift_platform": ("work:liftgate", None),
        "lift_flap": ("work:liftgate", None),
        "lift_ram_L_barrel": ("work:liftgate", None), "lift_ram_L_rod": ("work:liftgate", None),
        "lift_ram_R_barrel": ("work:liftgate", None), "lift_ram_R_rod": ("work:liftgate", None),
    },
    # A cab-over's cab tilts forward on its rams for the engine: the hood switch.
    "cabover": {"cab": ("hood", None), "cab_ram_L": ("hood", None), "cab_rod_L": ("hood", None),
                "cab_ram_R": ("hood", None), "cab_rod_R": ("hood", None)},
    # The plumber's roof ladder comes down off its rack on a switch of its own.
    "workvan": {"ladder_drop": ("work:ladder", None)},
}

def seq(*pts):
    """A table: (control, share of the piece's travel) pairs."""
    return [[float(a), float(b)] for a, b in pts]


# The Redline service trucks (redline-service-models-*.zip, the old catalogue's own trucks redrawn).
JOBS.update({
    # Rear packer: the cart tippers on the tailgate; the packing cycle (the file's notes: the sweep panel swings back,
    # the slide panel comes down, the sweep pulls the hopper's load forward, the slide goes up, the sweep home);
    # dumping at the transfer station: latches aside, tailgate up, the ejector pushes the load out.
    "packer": {
        "tipper_L": ("work:tipper", None), "tipper_R": ("work:tipper", None),
        "blade_2": ("work:pack", seq((0, 0), (0.2, 1), (0.4, 1), (0.6, -46 / 95), (0.8, -46 / 95), (1, 0))),
        "blade_1": ("work:pack", seq((0, 0), (0.2, 0), (0.4, 1), (0.6, 1), (0.8, 0), (1, 0))),
        "latch_L": ("work:tailgate", seq((0, 0), (0.15, 1), (1, 1))),
        "latch_R": ("work:tailgate", seq((0, 0), (0.15, 1), (1, 1))),
        "tailgate": ("work:tailgate", seq((0, 0), (0.15, 0), (1, 1))),
        "eject_stage_1": ("work:eject", seq((0, 0), (0.34, 1), (1, 1))),
        "eject_stage_2": ("work:eject", seq((0, 0), (0.34, 0), (0.67, 1), (1, 1))),
        "ejector": ("work:eject", seq((0, 0), (0.67, 0), (1, 1))),
    },
    # Sweeper: the brooms down and spinning while it works; the hopper up on its mast and tipped to empty.
    "sweeper": {
        "broom_main_arm": ("work:brooms", None), "arm_side_L": ("work:brooms", None), "arm_side_R": ("work:brooms", None),
        "broom_main": ("work:spin_broom", {"degrees": 360.0}), "broom_side_L": ("work:spin_broom", {"degrees": 360.0}),
        "broom_side_R": ("work:spin_broom", {"degrees": -360.0}),
        "mast_1": ("work:hopper", seq((0, 0), (0.6, 1), (1, 1))), "mast_2": ("work:hopper", seq((0, 0), (0.6, 1), (1, 1))),
        "hopper_lift": ("work:hopper", seq((0, 0), (0.6, 1), (1, 1))),
        "hopper": ("work:hopper", seq((0, 0), (0.7, 0), (1, 1))), "hopper_lid": ("work:hopper", seq((0, 0), (0.62, 0), (0.75, 1), (1, 1))),
        "joystick_hopper": ("work:hopper", seq((0, 0), (0.1, 1), (0.9, 1), (1, 0))),
        "steer_rear": ("steer", {}),
        "conveyor_belt": ("fixed", {}),
    },
    # Rollback: the bed slides back first (clear of the cab guard), then tilts, then runs the rest of the way down.
    "rollback": {
        "bed_slide": ("work:deck", seq((0, 0), (0.15, 0.2), (0.45, 0.2), (1, 1))),
        "bed_tilt": ("work:deck", seq((0, 0), (0.15, 0), (0.45, 1), (1, 1))),
        "winch_drum": ("work:spin_winch", {"degrees": 360.0}), "winch_cable": ("fixed", {}), "hook": ("fixed", {}),
    },
    # Patcher: the arrow board up first, the lids open, the augers turning and the gate open to the chute.
    "patcher": {
        "arrow_board": ("work:arrow", None),
        "box_lid": ("work:lids", None), "box_lid_R": ("work:lids", None),
        "gate": ("work:lids", seq((0, 0), (0.6, 0), (1, 1))),
        "auger_L": ("work:spin_auger", {"degrees": 360.0}), "auger_R": ("work:spin_auger", {"degrees": -360.0}),
        "chute": ("work:chute", None),
    },
    # Bucket truck: the crane controls the boom trucks use (Cars.cpp keeps the safe order): outriggers, the lower
    # boom ("boom"), the turret ("slew"), the upper boom ("reach"); the bucket hangs level.
    "buckettruck": {
        "outrigger_FL": ("work:outriggers", None), "outrigger_RL": ("work:outriggers", None),
        "outrigger_FR": ("work:outriggers", None), "outrigger_RR": ("work:outriggers", None),
        "turret": ("work:slew", None), "boom_1": ("work:boom", None), "boom_2": ("work:reach", None),
        "ram_upper_A": ("work:reach", None), "ram_upper_B": ("work:reach", None),
        "bucket": ("level", {}),
    },
    # Plow: the blade down onto the road, angled either way; the wing out; the spreader's chain, gate and spinner.
    "plow": {
        "plow_lift": ("work:plow", None), "plow_blade": ("work:angle", None), "trip_edge": ("fixed", {}),
        "wing_post": ("work:wing", seq((0, 0), (0.5, 1), (1, 1))), "wing_plow": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))),
        "wing_arm_1": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))), "wing_arm_2": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))),
        "wing_arm_3": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))),
        "spinner": ("work:spin_spread", {"degrees": 360.0}), "conveyor_chain": ("fixed", {}),
        "feed_gate": ("work:spread", None), "spreader_chute": ("fixed", {}),
    },
    # School bus: the entry doors (door1, the kerb side), the stop arm and crossing arm (CityServices' stop arm).
    "schoolbus": {
        "door_entry_F": ("work:entry", None), "door_entry_R": ("work:entry", None),
        "stop_arm": ("work:stoparm", None), "crossing_arm": ("work:stoparm", None),
        "door_emergency": ("trunk", {}),
    },
    # Live trucks: the mast up (its sections in turn), the head and dish aimed; the satellite truck's dish.
    "livetruck": dict(
        {"mast_%d" % k: ("work:mast", seq((0, 0), ((k - 1) / 7.0, 0), (k / 7.0, 1), (1, 1))) for k in range(1, 8)},
        mast_head=("work:aim", None), mast_dish=("work:tilt", None),
        dish_turn=("work:aim", None), dish=("work:mast", None), dish_feed=("work:mast", None),
        generator=("work:generator", None)),
    # Ice cream van: the awning out, the counter folded down, the serving window open; the cone on the roof turns.
    "melty": {
        "awning": ("work:serve", None), "counter_outside": ("work:serve", None),
        "counter_bracket_R": ("work:serve", None), "counter_bracket_F": ("work:serve", None),
        "window_serving": ("work:serve", None), "cone": ("work:spin_cone", {"degrees": 360.0}),
        "door_front_L": ("door0", {}),
    },
    # Mail truck: the driver's sliding door, the cargo door, the roll-up back door.
    "mailtruck": {"door_front_L": ("door0", {}), "door_cargo": ("door2", {})},
    # Ambulance and the medical examiner's van: the cot rolls out of the back once the back doors are open.
    "ambulance": {"cot": ("work:cot", None), "cot_legs_front": ("work:cot", seq((0, 0), (0.8, 0), (1, 1))),
                  "cot_legs_rear": ("work:cot", seq((0, 0), (0.8, 0), (1, 1))), "door_side": ("door3", {})},
    "removal": {"cot": ("work:cot", None), "cot_legs_front": ("work:cot", seq((0, 0), (0.8, 0), (1, 1))),
                "cot_legs_rear": ("work:cot", seq((0, 0), (0.8, 0), (1, 1)))},
    # Pumper: the pump panel, the deck gun turned and raised, the hoses off the bed, the ladder off its rack,
    # the siren's rotor; the cab tilts on the hood switch.
    "vanguard": {
        "pump_door": ("work:pump", None), "monitor": ("work:monitor", None), "monitor_tip": ("work:monitor_tip", None),
        "hose_supply": ("work:hoses", None), "hose_attack_L": ("work:hoses", None), "hose_attack_R": ("work:hoses", None),
        "hose_crosslay_1": ("fixed", {}), "hose_crosslay_2": ("fixed", {}),
        "ladder": ("work:ladder", None), "ladder_fly": ("fixed", {}), "siren_rotor": ("work:spin_siren", {"degrees": 360.0}),
        "cab": ("hood", None), "cab_ram_L": ("hood", None), "cab_rod_L": ("hood", None),
        "cab_ram_R": ("hood", None), "cab_rod_R": ("hood", None), "bumper_lid": ("trunk", {}), "bell": ("fixed", {}),
    },
})

# City buses: both pairs of doors open at a stop (front and back on the kerb side), the front kneels (CONTROLS:
# no piece of its own, the game lowers the corner), the wheelchair ramp flips out of the front door and the flip seats
# fold up for the chair, the bike rack folds down; the driver's cab door.
BUS = {
    "door_front_F": ("work:doors", None), "door_front_R": ("work:doors", None),
    "door_rear_F": ("work:doors_rear", None), "door_rear_R": ("work:doors_rear", None),
    "door_middle_F": ("work:doors_rear", None), "door_middle_R": ("work:doors_rear", None),
    "ramp": ("work:ramp", None), "flip_seat_L": ("work:ramp", None), "flip_seat_R": ("work:ramp", None),
    "bike_rack": ("work:bikes", None), "bike_arm_1": ("work:bikes", seq((0, 0), (0.6, 0), (1, 1))),
    "bike_arm_2": ("work:bikes", seq((0, 0), (0.6, 0), (1, 1))),
    "driver_door": ("door0", {}), "window_driver": ("fixed", {}), "sun_blind": ("fixed", {}),
    "hatch_1": ("fixed", {}), "hatch_2": ("fixed", {}), "hatch_3": ("fixed", {}), "hatch_4": ("fixed", {}),
    "arm_tie": ("steerslide", {}), "driveshaft": ("spin:drive", {"degrees": 1.0}),
    "turntable_floor": ("fixed", {}),
}
JOBS.update({"citybus": dict(BUS), "articbus": dict(BUS)})

# Job controls a vehicle has with no piece of its own to move (the game acts on them: a bus's kneel).
CONTROLS = {"citybus": ["kneel"], "articbus": ["kneel"]}

# News trucks: one file, four stations (the game's four catalogue entries): each keeps its own livery and hides the
# others' (and the mast or the dish, as the file's variants say).
VARIANTS = {"livetruck": {"chevrolay-excess-3500-live-truck-wgn-ope-9": "channel9",
                          "chevrolay-excess-3500-live-truck-eyewitless-7": "action7",
                          "chevrolay-excess-3500-live-truck-nbsee-5": "news5",
                          "chevrolay-excess-3500-sng-truck-faux-32": "ktv32"}}

# The lock the tyres clear (check_heavy.py: at rest and 5 cm up, lock to lock), where the file's is more: the
# vans' tyres meet their strut towers past 29 degrees, the cab-over's its cab step past 32.
LOCK = {"parcelvan": 29.0, "workvan": 29.0, "paxvan": 29.0, "prisonvan": 29.0, "cabover": 32.0,
        "ambulance": 30.0, "kennel": 30.0, "removal": 29.0, "livetruck": 29.0, "schoolbus": 34.0, "melty": 40.0,
        "mailtruck": 39.0, "citybus": 27.0, "articbus": 27.0}

# A back wheel the file's one tyre size doesn't fit (the sweeper's small steered twin at the tail, measured).
REAR_TYRE = {"sweeper": {"radius": 0.383, "width": 0.25, "rim_radius": 0.2286}}

# The bump the tyres clear where the file's (half its travel) is more: the prisoner van's cell floor sits lower over
# its back wheels.
BUMP = {"prisonvan": 0.07, "schoolbus": 0.055, "melty": 0.055, "mailtruck": 0.065, "rollback": 0.075}

CAB = {"door_front_L": "door0", "door_front_R": "door1", "door_rear_L": "door2", "door_rear_R": "door3",
       "window_L": "window0", "window_R": "window1", "hood": "hood", "steering_wheel": "steer", "gear_lever": "gear",
       "pedal_brake": "pedal:brake", "pedal_throttle": "pedal:throttle", "pedal_drive": "pedal:throttle", "needle_speed": "needle:speed",
       "needle_tach": "needle:tach", "fuel_flap": "flap"}


def prepare(spec, key="", slug=None):
    """The cars' way of giving axles -> heavy.py's list (a front steer axle, a back axle: twin tyres or not)."""
    r = spec["redline"]
    r["own_jobs"] = key in JOBS  # (heavy.py leaves its tailgate on its job control)
    import convert
    convert.DROP = set()
    variant = VARIANTS.get(key, {}).get(slug)
    if variant:
        vs = r["variants"]
        keep = vs[variant]["livery"]
        drop = set(vs[variant].get("hide", []))
        drop |= {n for n in r["moving"] if n.startswith("livery_") and not n.startswith(keep)}
        convert.DROP = drop
        for n in drop:
            r["moving"].pop(n, None)
    if key in LOCK:
        r["steer_lock"] = min(float(r["steer_lock"]), LOCK[key])
    if "axles" in r:
        return
    t = r["tyre"]
    rear_t = REAR_TYRE.get(key, t)
    rear_steer = r.get("steer_axle") == "rear"
    drive = r.get("drive", "rear")
    bump = BUMP.get(key, 0.5 * float(r.get("suspension_travel", 0.16)))
    base = {"tyre_radius": t["radius"], "tyre_width": t["width"], "rim_radius": t["rim_radius"], "bump": bump,
            "droop": bump, "liftable": False, "wheel_centre_height": t["radius"]}
    twin = bool(t.get("rear_twin"))
    rear = dict(base, tyre_radius=rear_t["radius"], tyre_width=rear_t["width"], rim_radius=rear_t["rim_radius"],
                wheel_centre_height=rear_t["radius"])
    r["axles"] = [
        dict(base, name="F", z=r["front_axle_z"], track=r["track_front"], twin=False, twin_spacing=0.0,
             steering_lock_deg=0 if rear_steer else r["steer_lock"], driven=drive in ("front", "all", "awd", "4wd")),
        dict(rear, name="R", z=r["rear_axle_z"], track=r["track_rear"], twin=twin, twin_spacing=0.32 if twin else 0.0,
             steering_lock_deg=r["steer_lock"] if rear_steer else 0, driven=drive != "front"),
    ]


def driver_for(key):
    jobs = JOBS.get(key, {})

    def driver(name, m, r, poses):
        if name.startswith(("knuckle_", "wheel_")):
            return None
        if name in jobs:
            word, tab = jobs[name]
            if isinstance(tab, dict):
                return word, dict(tab)
            return word, ({"table": tab} if tab else {})
        if name in CAB:
            return CAB[name], {}
        if name == "door_side":
            # The kerb side's sliding door: the back door on that side.
            return ("door3" if m["pivot"][0] < 0 else "door2"), {}
        if name.startswith("wiper") and name[5:].isdigit():
            return "wiper", {}
        if name.startswith("propshaft"):
            return "spin:drive", {"degrees": 1.0}
        if name in ("fan", "pump_fan"):
            return "spin:engine", {"degrees": 1.0}
        if name in ("axle_front", "axle_rear"):
            return "wheel:" + name, {}
        motion = str(m.get("motion", ""))
        if motion.startswith("aims at its "):
            # A ram: barrel and rod aim at each other's pins (the partner: the other half's name).
            other = motion[len("aims at its "):].split(",")[0].strip()
            for end in ("_barrel", "_rod", "_tube"):
                if name.endswith(end):
                    return "aim:" + name[: -len(end)] + "_" + other, {}
        if name.startswith(("badge", "lettering", "livery", "load_")) or motion.startswith(("fixed", "loose", "moves with", "drawn", "free")):
            return "fixed", {}
        if motion in ("spin", "turns without end") or motion.startswith("spin along"):
            return "work:spin_" + name, {"degrees": 360.0}
        # Whatever opens from the outside to load or work it (back doors, roll-up doors, lockers, drawers, steps,
        # cell doors): the trunk switch.
        return "trunk", {}

    return driver


# Rest places moved, before anything is read (piece -> degrees turned or metres slid out at rest; the piece's travel
# shrinks by as much): the plow's stowed wing lay 114 mm inside its right back tyre, so it rests 7 degrees out from
# the side (its bracing arms with it, by their share of the swing), clear of the tyres at full bump.
REST = {"plow": [("wing_plow", 7.0), ("wing_arm_1", 7.0 / 40.0 * 20.6), ("wing_arm_2", 7.0 / 40.0 * 0.428),
                 ("wing_arm_3", 7.0 / 40.0 * 0.428)]}


def rest_for(key):
    moves = REST.get(key)
    if not moves:
        return None

    def rest(r, full, lods):
        import re
        moving = r["moving"]
        bare = lambda nm: re.sub(r"_LOD\d+$", "", nm)  # noqa: E731
        for piece, amount in moves:
            m = moving[piece]
            pivot, axis = np.asarray(m["pivot"], float), np.asarray(m.get("axis", [0, 1, 0]), float)
            axis = axis / max(np.linalg.norm(axis), 1e-9)
            T = np.eye(4)
            if "slide" in m:
                T[:3, 3] = axis * amount
                m["slide"] = float(m["slide"]) - amount
            else:
                a = np.radians(amount)
                K = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
                R = np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K
                T[:3, :3] = R
                T[:3, 3] = pivot - R @ pivot
                m["open"] = float(m["open"]) - amount
            # The piece and everything hung on it (by the file's parents), in both files.
            moved = {piece}
            grew = True
            while grew:
                grew = False
                for n, q in moving.items():
                    if q.get("parent") in moved and n not in moved:
                        moved.add(n)
                        grew = True
            for g in (full, lods):
                for i, node in enumerate(g.j["nodes"]):
                    k = i
                    while k is not None and bare(g.j["nodes"][k].get("name", "")) not in moved:
                        k = g.parents.get(k)
                    if k is not None:
                        g.world[i] = T @ g.world[i]
            for n in moved - {piece}:
                q = moving[n]
                q["pivot"] = [float(v) for v in (T[:3, :3] @ np.asarray(q["pivot"], float) + T[:3, 3])]
                if "axis" in q:
                    q["axis"] = [float(v) for v in T[:3, :3] @ np.asarray(q["axis"], float)]

    return rest


def path_track(path, steps=24):
    """A sliding door's way points (from shut) -> equal steps along the way, no turn."""
    pts = np.vstack([[0.0, 0.0, 0.0], np.asarray(path, float)])
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    run = np.concatenate([[0.0], np.cumsum(seg)])
    out = []
    for s in np.linspace(0.0, run[-1], steps + 1):
        k = min(int(np.searchsorted(run, s, side="right")) - 1, len(seg) - 1)
        f = (s - run[k]) / max(seg[k], 1e-9)
        p = pts[k] + (pts[k + 1] - pts[k]) * f
        out.append([float(p[0]), float(p[1]), float(p[2]), 0.0])
    return out


def finish(r, pieces, full, index):
    moving = r["moving"]
    for p in pieces:
        m = moving.get(p["name"], {})
        if "track" in m:
            p["track"] = [[float(v) for v in row[:4]] for row in m["track"]]
            p.pop("slide", None)
            p["degrees"] = 0.0
        elif "path" in m:
            p["track"] = path_track(m["path"])
            p.pop("slide", None)
        if p["driver"].startswith("wheel:axle"):
            p["corner"] = 0 if p["name"].endswith("front") else 2
        if p["driver"] == "hood":
            p["cut"] = True  # (a tilt cab or a hood that's opened at work: posed at any distance)
    return pieces


def convert_service(src, out_root, slug=None):
    key = os.path.basename(os.path.normpath(src))
    i = convert_heavy(src, out_root, slug, prepare=lambda spec: prepare(spec, key, slug), driver=driver_for(key), finish=finish,
                     rest=rest_for(key))
    spec = json.load(open(os.path.join(src, key + ".json")))
    with open(os.path.join(out_root, slug or key, (slug or key) + ".parts"), "a") as f:
        if spec["redline"].get("steer_axle") == "rear":
            f.write("rear_steer 1\n")
        for name in CONTROLS.get(key, []):
            f.write("work %s\n" % name)
        if "kneel" in spec["redline"]:
            f.write("kneel %.4g\n" % float(spec["redline"]["kneel"]))
    return i


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--slug")
    a = ap.parse_args()
    i = convert_service(a.src, a.out, a.slug)
    print(i["name"], "->", a.slug or i["source"], i["triangles"], "pieces", len(i["pieces"]))
