"""vvslov's semi tractors (the semis hand-over), from semis_prep.py's folders into the game's packs.

    python3 semis.py PREP_DIR --key KEY --slug SLUG [--out assets/cars] [--fit]

semis_prep.py (Blender's Python) thins, centres and names each model and writes its `redline` section; this converts it
through service.py (heavy.py's packs, the city service set's tables) with this set's own:

  LOCK   the steering lock where the file's 38 degrees puts a front tyre into the frame, a step or a fender
  CLEAR  how far each tractor's tyres rise before they touch anything (m): under the 9 cm a truck needs over a
         parking-lot bump, its body goes up off its axles by the difference (service.BODY_LIFT)

--fit measures both (check_heavy's own sweep) and prints the entries to put in the tables.
"""
import argparse
import json
import os
import re
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import heavy  # noqa: E402
import service  # noqa: E402

NEED_BUMP = 0.09
# Each tractor's weight running bobtail (kg), from the real trucks each was studied from: a 1930s petrol tractor 4.2 t,
# a day cab 6-7 t, a sleeper 8-9.5 t, the heavy-haul 8x4 and the road-train prime mover 11-12.5 t, the electric 10.4 t
# (its batteries), the race truck at its class minimum of 5.3 t.
MASS = {"showline": 9500, "inter54": 6800, "inter78": 7900, "bullock65": 6400, "bullockheavy": 12500, "yardhand": 7700,
        "wildfire": 6800, "outback": 11000, "slipstream": 8400, "fjellv8": 8200, "fjelltorp": 8000, "fjellgp": 5300,
        "parade39": 4200, "panorama74": 7700, "fernzug73": 6900, "autostrada": 7300, "drayman59": 4800, "kaido": 7000,
        "longhaul": 10400, "phare": 7800}
# Measured with --fit (what the semis' own files give: 38 degrees, 8 cm).
LOCK = {"inter78": 37, "parade39": 30, "panorama74": 37, "fernzug73": 37, "autostrada": 37, "drayman59": 32, "kaido": 37}
CLEAR = {"showline": 0.063, "inter54": 0.057, "inter78": 0.067, "bullock65": 0.069, "bullockheavy": 0.063, "yardhand": 0.063,
         "wildfire": 0.062, "outback": 0.062, "slipstream": 0.036, "fjellv8": 0.086, "fjelltorp": 0.089, "fjellgp": 0.088,
         "parade39": 0.030, "panorama74": 0.067, "fernzug73": 0.081, "autostrada": 0.081, "drayman59": 0.043, "kaido": 0.081,
         "longhaul": 0.036, "phare": 0.086}
# Rear fenders whose skirts hang 8 mm over the outer twin's shoulder (the cab-over 4x2s share one fender): every loose
# part wholly inside the box is stretched out along x about the box's inner side, so its outer edge ends at `outer`.
# The fender's inner end, where it meets its bracket, stays put.
_FENDER = ((0.66, 0.62, -2.75), (1.252, 1.15, -1.39), 1.264)
STRETCH = {k: [_FENDER] for k in ("fernzug73", "autostrada", "kaido")}
# The streamliner trailer's brake bracket on the right, ahead of its axle, sits 16 mm into the inner tyre: 2 cm in.
service.TUCK["streamt"] = [((0.575, 0.43, -2.03), (0.62, 0.47, -1.98), 0.02)]  # (boxes: the left side's, mirrored)
# The Fjell GP's two rear spring-hanger blocks sit 8 mm into the inner twins' inside face: 1.2 cm in towards the frame.
service.TUCK["fjellgp"] = [((0.59, 0.57, -1.85), (0.64, 0.63, -1.79), 0.012)]


def stretch(g, boxes):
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
            lab = service.loose_parts(P, orig(prim["indices"]).reshape(-1, 3))
            Q = P.copy()
            for lo, hi, outer in boxes:
                k = (outer - lo[0]) / (hi[0] - lo[0])
                for side in (1.0, -1.0):
                    l = np.array([lo[0] if side > 0 else -hi[0], lo[1], lo[2]]) - 0.005
                    h = np.array([hi[0] if side > 0 else -lo[0], hi[1], hi[2]]) + 0.005
                    inside = np.all((P >= l) & (P <= h), axis=1)
                    for c in np.unique(lab[inside]):
                        sel = lab == c
                        if inside[sel].all():
                            Q[sel, 0] = side * (lo[0] + (side * P[sel, 0] - lo[0]) * k)
            if (Q != P).any():
                done[ia] = (Q - off) @ inv_rot.T
    g._acc = lambda i: done[i] if i in done else orig(i)


_rest_for = service.rest_for


def rest_for(key):
    rest = _rest_for(key)
    if key not in STRETCH:
        return rest

    def both(r, full, lods):  # stretched before the body goes up (the boxes are on the file's own heights)
        stretch(full, STRETCH[key])
        stretch(lods, STRETCH[key])
        if rest:
            rest(r, full, lods)

    return both


service.rest_for = rest_for


# What each kind of piece answers to (service.py's own names cover the rest: doors, wipers, propshafts, the steering).
# A tilt cab, its rams and the halves of a butterfly hood go with the hood switch (a cab-over's cab is its hood); the
# luggage lockers, hatches and service flaps stay on the trunk; the fifth wheel rocks under the trailer by itself.
DRIVERS = [
    (r"^fifth_wheel$", ("work:fifth", None)),
    (r"^(cab|ram|ramrod|ram_[LR]|ramrod_[LR]|hood_[LR]|fender_[LR]|engine_cover|front_trunk)$", ("hood", None)),
    (r"^(fan_.*|cooling_fan_.*|turbine_.*)$", ("spin:engine", {"degrees": 1.0})),
    (r"^gear_selector$", ("gear", None)),
    (r"^(fuel_flap_[LR]|charge_flap_[LR]|filler_flap|fuel_flap)$", ("flap", None)),
    # (No control of the game's own moves these: they stay where the file puts them.)
    (r"^(hand_brake|park_brake|kill_switch|brake_bias|folding_seat|seat|visor|visor_[LR])$", ("fixed", None)),
]


# The Longhaul's driver sits in the middle: its passenger gets the jump seat behind on the left, folded down.
SEATS = {"longhaul": {"seat_passenger": [0.86, 1.80, 1.10]}}
service.REST["longhaul"] = [("folding_seat", 90.0)]


CAB_GROUP = re.compile(r"^(cab|ram|ramrod|ram_[LR]|ramrod_[LR])$")


def jobs_of(moving, poses):
    """Each piece's control. The file's poses give how far each piece of a group goes when the whole group is open
    (a tilt cab's rams and rods turn less than the cab): a cab-over's "open" pose on the hood switch, its front panel
    or hatch first (the file's own note: it opens before the cab tilts), any other pose (a yard truck's boom, a jet
    truck's shutters and parachute lids) on the trunk."""
    out = {}
    for pose, vals in poses.items():
        if pose in ("doors", "work"):
            continue
        first = [n for n in vals if n in moving and not CAB_GROUP.match(n)]
        for name, v in vals.items():
            m = moving.get(name)
            if m is None or name in out:
                continue
            full = abs(m.get("open", m.get("slide", 1.0)) or 1.0)
            share = min(abs(float(v)) / full, 1.0) if "slide" not in m else min(abs(float(v)), 1.0)
            if pose in ("open", "cab"):
                if CAB_GROUP.match(name) and first:
                    tab = [[0, 0], [0.3, 0], [1, share]]
                elif CAB_GROUP.match(name):
                    tab = [[0, 0], [1, share]]
                else:
                    tab = [[0, 0], [0.3, share], [1, share]]
                out[name] = ("hood", {"table": tab})
            else:
                out[name] = ("trunk", {"table": [[0, 0], [1, share]]})
    for name in moving:
        if name in out:
            continue
        for pat, job in DRIVERS:
            if re.match(pat, name):
                out[name] = job
                break
    return out


def stage(prep, key):
    """A copy of the prepared folder with this set's lock and bump in its axles."""
    tmp = tempfile.mkdtemp(prefix="semis-")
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
        if a["steering_lock_deg"] and key in LOCK:
            a["steering_lock_deg"] = LOCK[key]
    if key in LOCK:
        r["steer_lock"] = LOCK[key]
        for name, m in r["moving"].items():
            if name.startswith("knuckle_"):
                m["open"] = LOCK[key]
    service.JOBS[key] = jobs_of(r["moving"], spec.get("poses", {}))
    if key in MASS:
        r["mass_kg"] = MASS[key]
    for name, at in SEATS.get(key, {}).items():
        r["seats"][name] = r["points"][name] = at
    lifts = [a for a in r["axles"] if a.get("liftable")]
    if lifts and "lift_axle" in r["moving"]:
        # A pusher: its wheels ride on the piece, up (the file's full slide) when the tractor runs without a trailer.
        a = lifts[0]
        r["lift_axle"] = {"part": "lift_axle", "deg": r["moving"]["lift_axle"]["slide"],
                          "wheels": ["wheel_%sL" % a["name"], "wheel_%sR" % a["name"]]}
    json.dump(spec, open(os.path.join(d, key + ".json"), "w"))
    return tmp, d


def convert_semi(prep, key, out_root, slug):
    spec = json.load(open(os.path.join(prep, key, key + ".json")))
    if spec["redline"].get("towed"):
        # A trailer: heavy.py's own drivers (landing legs, arms on the physics wheels, the back doors as `cargo`, one
        # job control per pose of the file's), and what touches its tyres moved clear.
        boxes = service.TUCK.get(key)

        def rest(r, full, lods):
            if boxes:
                service.tuck(full, boxes)
                service.tuck(lods, boxes, "body_LOD1")

        return heavy.convert_heavy(os.path.join(prep, key), out_root, slug, rest=rest)
    tmp, d = stage(prep, key)
    try:
        return service.convert_service(d, out_root, slug)
    finally:
        shutil.rmtree(tmp)


def fit(slug):
    """(lock, clear): the largest lock (whole degrees) whose sweep at rest clears, and the bump the tyres clear."""
    import numpy as np
    import check_heavy as ch
    folder = os.path.join(ch.REPO, "assets", "cars", slug)
    near = ch.read(os.path.join(folder, slug + ".near.carpack"))
    spec = ch.parts(slug)
    rim = spec["tyre"][2]
    beam = lambda nm: spec["pieces"].get(nm, {}).get("driver", "").startswith("wheel:axle")  # noqa: E731
    body = np.concatenate([m["P"] for nm, m in near.items() if not ch.WITH_WHEEL.match(nm) and not beam(nm)])
    lock_ok, clear = None, 0.15
    for ax in ch.axles_of(slug):
        lock = ax["lock"]
        while lock > 0:
            d, _ = ch.tyre_sweep(body, dict(ax, lock=lock), 0.0, rim, None)
            if d <= ch.CLIP_MM:
                break
            lock -= 1
        if ax["lock"]:
            lock_ok = lock
        lo, hi = 0.0, 0.15
        for _ in range(8):
            mid = 0.5 * (lo + hi)
            d, _ = ch.tyre_sweep(body, dict(ax, lock=lock), mid, rim, None)
            lo, hi = (mid, hi) if d <= ch.CLIP_MM else (lo, mid)
        clear = min(clear, lo)
    return lock_ok, round(clear - 0.002, 3)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("prep")
    ap.add_argument("--key", required=True)
    ap.add_argument("--slug", required=True)
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--fit", action="store_true")
    a = ap.parse_args()
    i = convert_semi(a.prep, a.key, a.out, a.slug)
    print(i["name"], "->", a.slug, i["triangles"], "pieces", len(i["pieces"]))
    if a.fit:
        print("fit", a.key, *fit(a.slug))
