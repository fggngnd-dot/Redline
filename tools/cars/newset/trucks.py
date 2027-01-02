"""Turns one of vvslov's pickups, off-roaders and utility trucks (trucks-models-*.zip: <key>_game.glb,
<key>_lods.glb, <key>.json; guide in trucks-handoff.zip) into the game's packs, through the city service set's
converter (service.py, which runs heavy.py's).

    python3 tools/cars/newset/trucks.py /path/to/folder-with-the-zip's-files --key cayuse --slug harlan-cayuse-71 [--out assets/cars]

What is different from the city service files, and handled here:
  - Front and back tyres are given apart (`tyre_front`, `tyre_rear`, twin tyres on the back one).
  - The files give the tyres' upward room (`suspension_bump`) instead of the whole travel.
  - No mass in the file: MASS below (kg, the real truck each one was studied from).
  - The close-up model is `<key>_game.glb` (the full one is over a million triangles, for photo modes): read as
    `<key>.glb` from a folder of links made here.

No Blender needed. The files stand nose +Z, up +Y, left +X, on the ground: the game's frame.
"""
import argparse
import json
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import service  # noqa: E402

# Curb mass (kg) of the real truck each was studied from (the handoff's research sheets), with what ours adds.
MASS = {
    "bandera": 2050,       # Chevrolet K10 short bed (1984), lifted on 35s
    "banderahd": 3900,     # Ram 3500 crew cab dually, Cummins
    "hundred": 1520,       # Ford F-100 (1956)
    "thunder": 1960,       # Ford SVT Lightning (1993)
    "baja": 2700,          # a trophy truck
    "r6": 3700,            # Hennessey VelociRaptor 6x6
    "yamaneko": 1350,      # Toyota pickup 4WD (1985)
    "haul": 3150,          # Rivian R1T (2025)
    "hako": 760,           # Suzuki Carry kei truck, tipper bed
    "cayuse": 1450,        # Ford Bronco (1966)
    "talus": 2250,         # Bronco / Wrangler four-door (2021)
    "kodiaka1": 1040,      # Willys MB
    "kodiakb2": 1950,      # Land Rover 110 station wagon
    "gila": 2000,          # an Ultra4 rock racer
    "mawler": 5400,        # a monster truck
    "drudge": 2500,        # Kaiser Jeep M715
    "drudgesix": 5900,     # M35A2 2.5 ton truck
    "drudgeii": 3500,      # Hummer H1 wagon
    "drudgeshield": 7700,  # Lenco BearCat
    "fjellraid": 9800,     # Kamaz 4326 rally truck
    "fjelloverland": 7500, # Unimog U4000 with a camper box
    "interstate89": 9000,  # Peterbilt 379 tractor with sleeper, bobtail
    "interstatecoe": 4200, # Ford cab-over car hauler (1940), empty
    "hikari": 11000,       # Mitsubishi Fuso Super Great, decorated
}


# Steering lock (degrees) where the file's 30 touches a fender: the Bandera's lifted front on 35s meets its flare
# lip at 28 (11 mm at 30), the Baja's fibreglass fender at 30 (6 mm).
LOCK = {"bandera": 26.0, "baja": 28.0}

# Hubs drawn on the axle beams: the monster truck's planetary hubs and the camper's portal boxes. On the steered
# front axle they belong to the knuckles (which the files have too, and which steer): the beam, which doesn't steer,
# stops at the tyre's inner face, and a steered tyre no longer turns into a hub that stays put. On the back axles
# their outer edge, drawn bigger than the rim it sits in (0.72 m across inside the monster truck's 25 in rim,
# 0.635 m), is drawn in to the rim's radius less 5 mm: up to 4 cm came through the tyre's bead.
# Which axles are driven, where the file's word doesn't match its own shafts: the rock racer and the monster truck
# run a shaft to the front axle too (four-wheel drive), the show truck and the two tractors have none (back only).
DRIVE = {"gila": "all", "mawler": "all", "hikari": "rear", "interstate89": "rear", "interstatecoe": "rear"}

# How far each truck's tyres rise before they touch anything (m; check_heavy.py, the files give every one 5 cm). Where
# that's under the 9 cm a truck needs over a parking-lot bump (DrivingChecks), the body goes up off its axles by the
# difference (service.BODY_LIFT): the lowered street truck and the dually 3-4 cm, most 1-3 cm.
CLEAR = {"bandera": 0.09, "banderahd": 0.05, "hundred": 0.10, "thunder": 0.06, "baja": 0.09, "r6": 0.07, "yamaneko": 0.06,
         "haul": 0.07, "hako": 0.06, "cayuse": 0.06, "talus": 0.08, "kodiaka1": 0.07, "kodiakb2": 0.06, "gila": 0.13,
         "mawler": 0.15, "drudge": 0.11, "drudgesix": 0.11, "drudgeii": 0.07, "drudgeshield": 0.07, "fjellraid": 0.10,
         "fjelloverland": 0.11, "interstate89": 0.07, "interstatecoe": 0.09, "hikari": 0.07}
NEED_BUMP = 0.09

HUBS = {"mawler", "fjelloverland"}


def clamp_hubs(r, gs):
    """Draws in every axle beam point inside a wheel's width that stands past its rim (see HUBS)."""
    import numpy as np
    wheels = []
    for g in gs[:1]:
        for i, n in enumerate(g.j["nodes"]):
            if n.get("name", "").startswith("wheel_") and i in g.world:
                wheels.append(g.world[i][:3, 3].copy())
    front, rear = r["tyre"], service.REAR_TYRE.get(r["_key"], r["tyre"])
    for gi, g in enumerate(gs):
        orig = g._acc
        done = {}
        for i, n in enumerate(g.j["nodes"]):
            nm = n.get("name", "")
            if "mesh" not in n or nm.startswith(("wheel_", "knuckle_")):
                continue
            if not nm.startswith(("axle_front", "axle_rear")):
                if gi or nm in r["moving"]:
                    continue  # (the body: the close-up model's only)
                nm = "body"
            rot, off = g.world[i][:3, :3], g.world[i][:3, 3]
            inv = np.linalg.inv(rot)
            for prim in g.j["meshes"][n["mesh"]]["primitives"]:
                ia = prim["attributes"]["POSITION"]
                P = (done[ia] if ia in done else orig(ia)) @ rot.T + off
                for c in wheels:
                    t = front if c[2] > 0 else rear
                    rim, half = float(t["rim_radius"]) - 0.005, 0.5 * float(t["width"])
                    q = P - c
                    rad = np.hypot(q[:, 1], q[:, 2])
                    if nm.startswith("body"):
                        # (hub castings drawn in the body, inside the tyre itself: hidden there, and in a steered or
                        # drooped tyre's way. Gathered to the wheel's inner face at its centre: drawn as nothing.)
                        sel = (np.abs(q[:, 0]) < half) & (rad < float(t["radius"]))
                        P[sel] = c + np.array([-np.sign(c[0]) * (half + 0.03), 0.0, 0.0])
                        continue
                    if nm.startswith("axle_front"):
                        # (gathered onto the beam's end at the tyre's inner face, at the hub's centre: drawn as nothing)
                        sel = (np.abs(q[:, 0]) < half + 0.07) & (rad < float(t["radius"]))
                        P[sel] = c + np.array([-np.sign(c[0]) * (half + 0.03), 0.0, 0.0])
                        continue
                    sel = (np.abs(q[:, 0]) < half) & (rad > rim) & (rad < float(t["radius"]))
                    if sel.any():
                        k = rim / rad[sel]
                        P[sel, 1] = c[1] + q[sel, 1] * k
                        P[sel, 2] = c[2] + q[sel, 2] * k
                done[ia] = (P - off) @ inv.T
        g._acc = (lambda o, d: (lambda ia: d[ia] if ia in d else o(ia)))(orig, done)


# Loose parts the steered front tyres sweep through, drawn in towards the middle from their inner end (box on the left
# side, mirrored; the outer edge they end at). The camper's rubber splash shields between the frame and the front
# wheels (46 cm tall, 40 cm out) reach 10 cm past the tyre's inner face: the tyres met them from 17 degrees.
# (The armoured truck's shock towers behind its front wheels, 6 mm in the tyres' way at full lock once the body went up
# 2 cm, likewise.) An entry ("down", m) instead moves the parts down that far: the wide army truck's wishbones are drawn
# in its body, so they went up with it off the knuckles they hold; they go back down to them.
SQUEEZE = {"fjelloverland": [((0.40, 0.58, 1.94), (0.87, 1.10, 2.05), 0.73)],
           "drudgeshield": [((0.47, 0.60, 1.87), (0.89, 0.93, 1.94), 0.79)],
           "drudgeii": [((0.33, 0.10, 1.45), (0.96, 0.82, 2.00), ("down", 0.02)),
                        ((0.33, 0.10, -1.86), (0.96, 0.82, -1.30), ("down", 0.02))]}


def squeeze(g, boxes):
    """Scales each loose part of the body lying wholly inside a box along x, about its inner end, to end at the outer x
    (or moves it down, for a ("down", m) entry)."""
    import numpy as np
    orig = g._acc
    done = {}
    for i, n in enumerate(g.j["nodes"]):
        if not re.match(r"^body(_LOD\d)?$", n.get("name", "")) or "mesh" not in n:
            continue
        rot, off = g.world[i][:3, :3], g.world[i][:3, 3]
        inv_rot = np.linalg.inv(rot)
        for prim in g.j["meshes"][n["mesh"]]["primitives"]:
            ia = prim["attributes"]["POSITION"]
            P = orig(ia) @ rot.T + off
            T = orig(prim["indices"]).reshape(-1, 3)
            _, inv = np.unique(np.round(P, 5), axis=0, return_inverse=True)
            inv = inv.ravel()
            e = np.r_[T[:, [0, 1]], T[:, [1, 2]]]
            a, b = inv[e[:, 0]], inv[e[:, 1]]
            lab = np.arange(inv.max() + 1)
            while True:
                m = np.minimum(lab[a], lab[b])
                new = lab.copy()
                np.minimum.at(new, a, m)
                np.minimum.at(new, b, m)
                new = new[new]
                if (new == lab).all():
                    break
                lab = new
            lab = lab[inv]
            Q = P.copy()
            for lo, hi, outer in boxes:
                for side in (1.0, -1.0):
                    l = np.array([lo[0] if side > 0 else -hi[0], lo[1], lo[2]]) - 0.005
                    h = np.array([hi[0] if side > 0 else -lo[0], hi[1], hi[2]]) + 0.005
                    inside = np.all((P >= l) & (P <= h), axis=1)
                    for c in np.unique(lab[inside]):
                        sel = lab == c
                        if inside[sel].all() and isinstance(outer, tuple):
                            Q[sel, 1] -= outer[1]
                        elif inside[sel].all():
                            x = side * P[sel, 0]
                            k = (outer - x.min()) / max(x.max() - x.min(), 1e-6)
                            if k < 1.0:
                                Q[sel, 0] = side * (x.min() + (x - x.min()) * k)
            if (Q != P).any():
                done[ia] = (Q - off) @ inv_rot.T
    g._acc = lambda i: done[i] if i in done else orig(i)


_rest_for = service.rest_for


def rest_for(key):
    rest = _rest_for(key)
    if key not in HUBS and key not in SQUEEZE:
        return rest

    def both(r, full, lods):
        if rest:
            rest(r, full, lods)
        if key in SQUEEZE:
            squeeze(full, SQUEEZE[key])
            squeeze(lods, SQUEEZE[key])
        if key in HUBS:
            clamp_hubs(r, (full, lods))

    return both


service.rest_for = rest_for


def stage(src, key):
    """A folder named <key> holding <key>.glb (the game version), <key>_lods.glb and <key>.json."""
    tmp = tempfile.mkdtemp(prefix="trucks-")
    d = os.path.join(tmp, key)
    os.makedirs(d)
    os.symlink(os.path.abspath(os.path.join(src, key + "_game.glb")), os.path.join(d, key + ".glb"))
    os.symlink(os.path.abspath(os.path.join(src, key + "_lods.glb")), os.path.join(d, key + "_lods.glb"))
    spec = json.load(open(os.path.join(src, key + ".json")))
    r = spec["redline"]
    front, rear = r.pop("tyre_front"), r.pop("tyre_rear")
    r["tyre"] = dict(front, rear_twin=bool(rear.get("rear_twin")))
    service.REAR_TYRE[key] = rear
    r["suspension_travel"] = 2.0 * float(r.pop("suspension_bump"))
    r["mass_kg"] = MASS[key]
    r["_key"] = key
    if key in LOCK:
        service.LOCK[key] = LOCK[key]
    if key in DRIVE:
        r["drive"] = DRIVE[key]
    if key in CLEAR:
        service.BUMP[key] = CLEAR[key]
        if CLEAR[key] < NEED_BUMP:
            service.BODY_LIFT[key] = round(NEED_BUMP - CLEAR[key], 3)
    r.pop("more_axles_z", None)  # (the second back axle: its beam, axle_rear2, gives its place)
    json.dump(spec, open(os.path.join(d, key + ".json"), "w"))
    return tmp, d


def convert_truck(src, key, out_root, slug):
    tmp, d = stage(src, key)
    try:
        return service.convert_service(d, out_root, slug)
    finally:
        shutil.rmtree(tmp)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--key", required=True)
    ap.add_argument("--slug", required=True)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    a = ap.parse_args()
    i = convert_truck(a.src, a.key, a.out, a.slug)
    print(i["name"], "->", a.slug, i["triangles"], "pieces", len(i["pieces"]))
