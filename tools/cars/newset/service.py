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

# The lock the tyres clear (check_heavy.py: at rest and 5 cm up, lock to lock), where the file's is more: the
# vans' tyres meet their strut towers past 29 degrees, the cab-over's its cab step past 32.
LOCK = {"parcelvan": 29.0, "workvan": 29.0, "paxvan": 29.0, "prisonvan": 29.0, "cabover": 32.0}

# The bump the tyres clear where the file's (half its travel) is more: the prisoner van's cell floor sits lower over
# its back wheels.
BUMP = {"prisonvan": 0.07}

CAB = {"door_front_L": "door0", "door_front_R": "door1", "door_rear_L": "door2", "door_rear_R": "door3",
       "window_L": "window0", "window_R": "window1", "hood": "hood", "steering_wheel": "steer", "gear_lever": "gear",
       "pedal_brake": "pedal:brake", "pedal_throttle": "pedal:throttle", "needle_speed": "needle:speed",
       "needle_tach": "needle:tach", "fuel_flap": "flap"}


def prepare(spec, key=""):
    """The cars' way of giving axles -> heavy.py's list (a front steer axle, a back axle: twin tyres or not)."""
    r = spec["redline"]
    if key in LOCK:
        r["steer_lock"] = min(float(r["steer_lock"]), LOCK[key])
    if "axles" in r:
        return
    t = r["tyre"]
    drive = r.get("drive", "rear")
    bump = BUMP.get(key, 0.5 * float(r.get("suspension_travel", 0.16)))
    base = {"tyre_radius": t["radius"], "tyre_width": t["width"], "rim_radius": t["rim_radius"], "bump": bump,
            "droop": bump, "liftable": False, "wheel_centre_height": t["radius"]}
    twin = bool(t.get("rear_twin"))
    r["axles"] = [
        dict(base, name="F", z=r["front_axle_z"], track=r["track_front"], twin=False, twin_spacing=0.0,
             steering_lock_deg=r["steer_lock"], driven=drive in ("front", "all", "awd", "4wd")),
        dict(base, name="R", z=r["rear_axle_z"], track=r["track_rear"], twin=twin, twin_spacing=0.32 if twin else 0.0,
             steering_lock_deg=0, driven=drive != "front"),
    ]


def driver_for(key):
    jobs = JOBS.get(key, {})

    def driver(name, m, r, poses):
        if name.startswith(("knuckle_", "wheel_")):
            return None
        if name in jobs:
            word, tab = jobs[name]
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
        if name.startswith(("badge", "lettering", "livery", "load_")) or motion.startswith(("fixed", "loose")):
            return "fixed", {}
        # Whatever opens from the outside to load or work it (back doors, roll-up doors, lockers, drawers, steps,
        # cell doors): the trunk switch.
        return "trunk", {}

    return driver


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
    return convert_heavy(src, out_root, slug, prepare=lambda spec: prepare(spec, key), driver=driver_for(key), finish=finish)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--slug")
    a = ap.parse_args()
    i = convert_service(a.src, a.out, a.slug)
    print(i["name"], "->", a.slug or i["source"], i["triangles"], "pieces", len(i["pieces"]))
