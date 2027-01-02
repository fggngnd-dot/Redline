"""Converts one of vvslov's wheeled military vehicles, readied by military_prep.py, into the game's packs (through
service.py's and heavy.py's converters, as the semis are):

    python3 military.py PREP --key packrat89 --slug harlan-packrat-cargo [--fit]

What each of the file's pieces answers to:
  - the cab's doors and the hood are the game's own doors and hood switch (an armoured carrier's engine covers and
    a tilt cab go with the hood);
  - what is opened from the back or the side to load or service it (tailgates, ramps, lockers, cage doors, the
    troops' roof hatches) is the trunk switch;
  - the crew's hatches are one job control (`hatches`), the weapon and its mount (turret, gun, launcher, crane) one
    per pose of the file's (`aim`, `firing`, `crane`...), at the share of their travel that pose gives;
  - fans and shafts spin, suspension arms swing with their wheels, beam axles roll with theirs;
  - levers, seats, benches, mirrors and the rest stay where the file puts them.
"""
import argparse
import json
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402

import convert  # noqa: E402
import service  # noqa: E402
import semis  # noqa: E402,F401  (its rest/stretch hooks on service)

NEED_BUMP = 0.08
# Fitted clearances (m) at full lock, and locks (degrees) the tyres clear: filled from `--fit`.
CLEAR = {"packrat89": 0.067, "packratgun": 0.071, "packratsky": 0.071, "ironback85": 0.06,
         "volley10": 0.098, "palisade05": 0.044}
LOCK = {"volley10": 22.0}
LOCK2 = {}  # (a second steered axle's)

CAB = {"door_front_L": "door0", "door_front_R": "door1", "door_rear_L": "door2", "door_rear_R": "door3",
       "door_upper_L": "door0", "door_lower_L": "door0", "door_upper_R": "door1", "door_lower_R": "door1"}
FAMILIES = [
    (r"^(hood|engine_cover_[LR]|engine_door|engine_lid|engine_panel|cab|cab_ram_[LR]|cab_ram_rod_[LR]|brush_guard)$", "hood"),
    (r"^(tailgate|ramp|ramp_door|bay_door_[LR]|locker.*|side_[LR]\d?|box_door_[LR]|cage_door_[LR]\d|tool_door|battery_door|"
     r"battery_lid|bin_lid_[LR]|winch_door|service_hatch|spare_carrier|jet_cover|hatch_troop_[LR]|roof_hatch|escape_hatch|"
     r"glacis_hatch|side_box|tail_box|locker_lid|pod_lid_[LR])$", "trunk"),
    (r"^(hatch|hatch_driver|hatch_commander|hatch_leader|hatch_guard_[LR]|sight_lid)$", "work:hatches"),
    # The tracked ones' (tracked_prep.py): engine decks and grilles open with the hood; ramps, doors, bins, lockers and
    # skirts with the trunk; the crew's hatches, ports, visors and sights are a crew's.
    (r"^(engine_hatch|engine_door_[LR]|engine_front_door|engine_panel_(upper|lower)|grille_.*|rear_grille_[LR]|fan_grille|"
     r"gearbox_hatch)$", "hood"),
    (r"^(ramp_door|rear_door_[LR]|hatch_cargo|stowage_door_[LR]|toolbox_[LR]|bin_[LR]\d|shell_bin_lid|ammo_door_[LR]|"
     r"skirt_\d_[LR]|guard_[LR])$", "trunk"),
    (r"^(hatch_loader|hatch_radio|hatch_bow_gunner|hatch_gunner|hatch_driver_lift|pistol_port|pistol_plug_[LR]|visor|"
     r"sight_door_[LR]|sight_commander|periscope_loader)$", "work:hatches"),
    (r"^(fan|fan_shaft|unit_fan)$", "spin:engine"),
    (r"^(shaft_.*|pto_shaft.*|jet_impeller)$", "spin:drive"),
    (r"^(steering_wheel)$", "steer"),
    (r"^(pedal_accelerator|pedal_throttle)$", "pedal:throttle"),
    (r"^(pedal_brake)$", "pedal:brake"),
    (r"^(wiper\d)$", "wiper"),
    (r"^(window_[LR])$", None),  # (CAB below: windows)
]
# The poses that move a weapon or a work rig: their pieces go on a job control of that name.
WORK_POSES = ("aim", "firing", "fire", "crane", "crane_up", "swimming", "up")
# What the hood and trunk families open to, from the file's own pose (a share of each piece's travel).
OPEN_POSES = ("open", "service", "doors", "cab_up", "door", "doors_open")


def share_in(m, v):
    full = abs(m.get("open", m.get("slide", 1.0)) or 1.0)
    return (max(min(float(v) / full, 1.0), -1.0)) if "slide" not in m else min(abs(float(v)), 1.0)


def jobs_of(moving, poses):
    out = {}
    for name, m in moving.items():
        if name.startswith(("wheel_", "knuckle_")):
            continue
        if "track_side" in m:
            # A tracked vehicle's running gear turns with its side's track (a shoe runs round its loop instead).
            out[name] = ("spin:track_" + m["track_side"], None if "track" in m else {"degrees": m["ratio"]})
            continue
        if name in CAB:
            out[name] = (CAB[name], None)
            continue
        if name in ("window_L", "window_R"):
            out[name] = ("window" + ("0" if name.endswith("L") else "1"), None)
            continue
        word = None
        for pat, w in FAMILIES:
            if re.match(pat, name):
                word = w
                break
        if word in ("hood", "trunk", "work:hatches"):
            share = 1.0
            for pose in OPEN_POSES + ("closed_up",):
                if name in poses.get(pose, {}):
                    share = share_in(m, poses[pose][name]) or 1.0
                    break
            out[name] = (word, [[0, 0], [1, share]])
            continue
        if word:
            out[name] = (word, {"degrees": 1.0} if word.startswith("spin:") else None)
            continue
        if name.startswith("axle_"):
            out[name] = ("wheel:axle_" + ("front" if name[5:].startswith("F") else "rear"), None)
            continue
        if re.match(r"^arm_(tie_rod|drag_link|relay_rod)(_\d)?$", name):
            # The steering's linkage: slides across with the steering, along the line the file gives it (riding on
            # its beam axle where it's hung from one).
            out[name] = ("steerslide", None)
            continue
        if re.match(r"^arm_(drop|relay)$", name):
            # The drop arm (and a second axle's relay lever): swings with the steering, as far as the file turns it.
            out[name] = ("steer", None)
            continue
        if name.startswith("arm_"):
            out[name] = ("wheel:arm_" + name[4:], None)
            continue
        for pose in WORK_POSES:
            if name in poses.get(pose, {}):
                out[name] = ("work:" + pose, [[0, 0], [1, share_in(m, poses[pose][name])]])
                break
        else:
            # (A door the file opens in its doors pose, and no family names it: the Bastille's outside doors.)
            opened = [pose for pose in OPEN_POSES if name in poses.get(pose, {})]
            out[name] = ("trunk", [[0, 0], [1, share_in(m, poses[opened[0]][name]) or 1.0]]) if opened else ("fixed", None)
    return out


_service_finish = service.finish


def finish(r, pieces, full, index):
    pieces = _service_finish(r, pieces, full, index)
    for p in pieces:
        d = p["driver"]
        if d.startswith("wheel:axle"):
            # A beam axle rides up with its wheels and rolls about its length (the file gives its travel up and down).
            p["corner"] = 0 if "front" in d else 2
            p["axis"] = [0.0, 0.0, 1.0]
            p.pop("slide", None)
        if d.startswith("wheel:arm"):
            # (An 8x8's: its first and last axles' arms swing with the physics wheels; the middle two axles' wheels
            # ride fixed, and so do their arms.)
            m = re.match(r"^arm_(?:upper|lower)_([FR])(1|2)?_([LR])$", p["name"])
            if not m or (m.group(2) == "2" and m.group(1) == "F") or (m.group(2) == "1" and m.group(1) == "R"):
                p["driver"] = "fixed"
                continue
            corner = m.group(1) + m.group(3)
            if m.group(2) and "wheel_" + corner not in index:
                corner = m.group(1) + m.group(2) + m.group(3)
            wn = full.world[index["wheel_" + corner]][:3, 3]
            pv = np.asarray(p["pivot"], float)
            reach = max(float(np.hypot(wn[0] - pv[0], wn[1] - pv[1])), 0.05)
            up = np.cross(np.asarray(p["axis"], float), wn - pv)[1]
            p["corner"] = ("FL", "FR", "RL", "RR").index(m.group(1) + m.group(3))
            p["reach"] = reach if up >= 0 else -reach
    for p in pieces:
        if p["driver"] == "steer" and re.match(r"^arm_(drop|relay)$", p["name"]):
            # (The game turns a steer piece by -degrees at full lock one way, where the file's pose turns it +degrees
            # with its knuckles' +lock: the same way as them.)
            p["degrees"] = -abs(float(p.get("degrees", 0.0)))
    rams(r, pieces)
    return pieces


# The hydraulic rams: (barrel, rod, the piece the rod's pin is on, barrel's and rod's lengths along the ram, m). The file
# swings a barrel and slides its rod at fixed rates, which leaves the rod off its pin part way (a crane boom lifting,
# a launcher raising) or pulled out of its barrel: instead each aims at the other's pin (the game's `aim:`), and a rod
# too short to stay in its barrel at full reach stretches from its pin (`stretch`, on the ram's job control).
RAMS = {
    "corvane-volley": [("lift_ram_L", "lift_rod_L", "launcher", 0.98, 0.93), ("lift_ram_R", "lift_rod_R", "launcher", 0.98, 0.93),
                       ("cab_ram_L", "cab_ram_rod_L", "cab", 0.335, 0.33), ("cab_ram_R", "cab_ram_rod_R", "cab", 0.335, 0.33)],
    "harlan-ironback": [("crane_ram", "crane_ram_rod", "crane_boom", 0.56, 0.26)],
}
# Pieces that hang plumb from their pin however the arm above them turns (a crane's hook block): `level`.
HANG = {"harlan-ironback": ["crane_hook"]}
OVERLAP = 0.08  # (a rod's end kept this far inside its barrel)
_SLUG = [""]  # (the one being converted)


def _rest_to(pieces, by, name, v):
    """Where the piece `name` carries a point, at job share v of every moving piece's travel: (3x3, shift) in the car
    frame, from its own moves and its parents' (hinges and slides; enough for a ram's two pins)."""
    R, t = np.eye(3), np.zeros(3)
    chain = []
    while name and name in by:
        chain.append(by[name])
        name = by[name]["parent"]
    for p in chain:  # (innermost first: a child's move, then its parent's on top)
        share = v
        tab = p.get("table") or []
        if tab:
            share = float(np.interp(v, [row[0] for row in tab], [row[1] for row in tab]))
        ax = np.asarray(p["axis"], float)
        ax = ax / max(np.linalg.norm(ax), 1e-9)
        pv = np.asarray(p["pivot"], float)
        if p.get("slide"):
            R, t = R, t + ax * float(p["slide"]) * share
        if p.get("degrees") and not p["driver"].startswith(("spin", "aim", "level", "steer", "wheel")):
            a = np.radians(float(p["degrees"]) * share)
            K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
            Q = np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K
            R, t = Q @ R, Q @ (t - pv) + pv
    return R, t


def rams(r, pieces):
    slug = _SLUG[0]
    by = {p["name"]: p for p in pieces}
    for barrel, rod, on, blen, rlen in RAMS.get(slug, []):
        if barrel not in by or rod not in by or on not in by:
            continue
        b, d = by[barrel], by[rod]
        job = d["driver"]
        b["driver"], d["driver"] = "aim:" + rod, "aim:" + barrel
        d["parent"] = on
        for q in (b, d):
            q["degrees"], q["slide"] = 0.0, 0.0
            q.pop("table", None)
        base, pin = np.asarray(b["pivot"], float), np.asarray(d["pivot"], float)
        rows = []
        for v in np.linspace(0.0, 1.0, 11):
            Rb, tb = _rest_to(pieces, by, b["parent"], v)
            Rd, td = _rest_to(pieces, by, on, v)
            reach = np.linalg.norm((Rd @ pin + td) - (Rb @ base + tb))
            rows.append([float(v), max(1.0, (reach - blen + OVERLAP) / rlen)])
        if max(s for _, s in rows) > 1.001 and job.startswith("work:"):
            line = (base - pin) / max(np.linalg.norm(base - pin), 1e-9)
            r.setdefault("_stretches", []).append((rod, job[5:], [float(x) for x in pin], [float(x) for x in line], rows))
        print("ram %s/%s on %s: reach rows %s" % (barrel, rod, on, " ".join("%.2f" % s for _, s in rows)))
    for name in HANG.get(slug, []):
        if name in by:
            by[name]["driver"], by[name]["degrees"], by[name]["slide"] = "level", 0.0, 0.0
            by[name].pop("table", None)


service.finish = finish


def stage(prep, key):
    tmp = tempfile.mkdtemp(prefix="military-")
    d = os.path.join(tmp, key)
    os.makedirs(d)
    for ext in (".glb", "_lods.glb"):
        os.symlink(os.path.abspath(os.path.join(prep, key, key + ext)), os.path.join(d, key + ext))
    spec = json.load(open(os.path.join(prep, key, key + ".json")))
    r = spec["redline"]
    lift = max(0.0, NEED_BUMP - CLEAR[key]) if key in CLEAR else 0.0
    if lift:
        service.BODY_LIFT[key] = round(lift, 3)
    for a in r["axles"]:
        if key in CLEAR:
            a["bump"] = CLEAR[key] + lift
        if a["name"] == "F" and key in LOCK:
            a["steering_lock_deg"] = LOCK[key]
        if a["name"] == "F2" and key in LOCK2:
            a["steering_lock_deg"] = LOCK2[key]
    if key in LOCK:
        r["steer_lock"] = LOCK[key]
        if "knuckle_FL" in r["moving"]:
            r["moving"]["knuckle_FL"]["open"] = r["moving"]["knuckle_FR"]["open"] = LOCK[key]
    service.JOBS[key] = jobs_of(r["moving"], spec.get("poses", {}))
    json.dump(spec, open(os.path.join(d, key + ".json"), "w"))
    return tmp, d


def convert_military(prep, key, out_root, slug):
    tmp, d = stage(prep, key)
    _SLUG[0] = slug
    convert.FLAT_PAINT[0] = True  # (army paint is flat: no clear coat)
    try:
        info = service.convert_service(d, out_root, slug)
        r = json.load(open(os.path.join(d, key + ".json")))["redline"]
        if r.get("tracked"):
            # (How far a track runs round once: the game turns its shoes by the share of it gone, Car::trackRun.)
            parts = os.path.join(out_root, slug, slug + ".parts")
            text = open(parts).read()
            if "\ntracked 1" not in text:
                text += "tracked 1\n"
            text += "track_length %.5g\n" % r["track_length"]
            if "\ndroop " not in text:  # (its road wheels' torsion bars let them hang as well as rise)
                text += "droop %.4g\n" % min(a.get("droop", 0.0) for a in r["axles"])
            open(parts, "w").write(text)
        return info
    finally:
        convert.FLAT_PAINT[0] = False
        shutil.rmtree(tmp)


def fit(slug):
    """({axle: the largest lock (whole degrees) whose sweep at rest clears}, the bump every axle's tyres clear)."""
    import check_heavy as ch
    folder = os.path.join(ch.REPO, "assets", "cars", slug)
    near = ch.read(os.path.join(folder, slug + ".near.carpack"))
    spec = ch.parts(slug)
    rim = spec["tyre"][2]
    beam = lambda nm: spec["pieces"].get(nm, {}).get("driver", "").startswith("wheel:axle")  # noqa: E731
    body = np.concatenate([m["P"] for nm, m in near.items() if not ch.WITH_WHEEL.match(nm) and not beam(nm)])
    locks, clear = {}, 0.15
    for ax in ch.axles_of(slug):
        lock = ax["lock"]
        while lock > 0:
            d, _ = ch.tyre_sweep(body, dict(ax, lock=lock), 0.0, rim, None)
            if d <= ch.CLIP_MM:
                break
            lock -= 1
        if ax["lock"]:
            locks[ax["name"]] = lock
        lo, hi = 0.0, 0.15
        for _ in range(8):
            mid = 0.5 * (lo + hi)
            d, _ = ch.tyre_sweep(body, dict(ax, lock=lock), mid, rim, None)
            lo, hi = (mid, hi) if d <= ch.CLIP_MM else (lo, mid)
        clear = min(clear, lo)
    return locks, round(clear - 0.002, 3)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("prep")
    ap.add_argument("--key", required=True)
    ap.add_argument("--slug", required=True)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--fit", action="store_true")
    a = ap.parse_args()
    i = convert_military(a.prep, a.key, a.out, a.slug)
    print(i["name"], "->", a.slug, i["triangles"], "pieces", len(i["pieces"]))
    if a.fit:
        print("fit", a.key, *fit(a.slug))
