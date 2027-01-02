"""Turns one of vvslov's handed-over heavy trucks or trailers (redline-heavy-models-*.zip: <key>.glb,
<key>_lods.glb, <key>.json) into the game's packs: the same three files convert.py writes for the cars
(<slug>.carpack, <slug>.near.carpack, <slug>.parts), read by the same game code (NewSetCars.cpp, OneOffCars.cpp).

    python3 tools/cars/newset/heavy.py /path/to/overland_590 [--out assets/cars] --slug freightlurker-roadhog-590

What is different from the cars, and handled here (convert.py itself is left as it is):
  - Axles come as a list (`axles`: name, z, track, tyre, twin, lock, driven, liftable). The game's physics has
    four wheels: a truck's steer axle is the front pair, its driven tandem the back pair (drawn as two axles,
    `tandem` = their spread); a trailer's two axles are its front and back pair.
  - A twin wheel (`wheel_RL`) is one piece holding both tyres: it's drawn once per side, not split in two.
  - Work pieces (a trailer's landing legs, a dump body, a mixer's chute...) move at any distance: they are cut
    out of the light pack's bodies as `lpN:<piece>` meshes (N = 1 near, 2 mid, 3 far) so the game can pose them.
  - New drivers: `steerslide` (drag link, tie rod), `spin:engine` / `spin:drive` (fan, prop shafts), `beam:K`
    (a trailer's suspension arm, following physics wheel pair K), `work:<name>` (a named job control, 0..1,
    with an optional table of control -> share of the piece's travel), and Door/Hood/Trunk with tables.

No Blender needed. The files stand nose +Z, up +Y, left +X, on the ground: the game's frame.
"""
import argparse
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert import (collect, join, opaque, write_pack, paint_colour, beacons_of)  # noqa: E402
from glb import Glb  # noqa: E402


def physics_axles(r):
    """(front, back, tandem spread, lift axle or None): the axles the game's four physics wheels stand for."""
    ax = r["axles"]
    if r.get("towed") or r.get("tracked"):
        # (a tri-axle's outer two: the middle one is drawn on its own arm; on tracks, the first and last road wheels)
        return ax[0], ax[-1], 0.0, None
    front = next(a for a in ax if a["steering_lock_deg"] > 0)
    driven = [a for a in ax if a is not front and not a.get("liftable")]
    lift = next((a for a in ax if a.get("liftable")), None)
    if len(driven) >= 2:
        z = 0.5 * (driven[0]["z"] + driven[1]["z"])
        back = dict(driven[0], z=z)
        return front, back, abs(driven[0]["z"] - driven[1]["z"]), lift
    return front, driven[0], 0.0, lift


def wheel_name(a, side):
    return "wheel_%s%s" % (a["name"], side) if a["name"] != "F" else "wheel_F" + side


def table_share(pairs):
    return [[float(x), float(y)] for x, y in pairs]


# Back doors on a box (the trailer's, a cash truck's): the lock rods turn out over the first 15% of the
# control, then the doors swing.
DOOR_AFTER_RODS = table_share([(0, 0), (0.15, 0), (1, 1)])
RODS_FIRST = table_share([(0, 0), (0.15, 1), (1, 1)])


def heavy_driver(name, m, r, poses):
    """(driver word, extra fields) for one moving piece. None = not a piece (drawn as a wheel or brake)."""
    if name.startswith(("knuckle_", "wheel_")):
        return None
    doors = {"door_front_L": "door0", "door_front_R": "door1", "door_rear_L": "door2", "door_rear_R": "door3"}
    if name in doors:
        return doors[name], {}
    simple = {"hood": "hood", "fuel_flap": "flap", "steering_wheel": "steer", "gear_lever": "gear",
              "pedal_brake": "pedal:brake", "pedal_throttle": "pedal:throttle"}
    if name in simple:
        return simple[name], {}
    if name.startswith("wiper") and name[5:].isdigit():
        return "wiper", {}
    if name in ("drag_link_F", "tie_rod_F", "arm_tie_rod_F", "arm_drag_link"):
        return "steerslide", {}
    if name in ("fan", "pump_fan"):  # (the pump's cooling fan runs off its own engine: shown with the truck's)
        return "spin:engine", {"degrees": 1.0}
    if name.startswith("propshaft"):
        return "spin:drive", {"degrees": 1.0}
    # The rig: a tractor's fifth wheel rocks with the trailer; the trailer's legs wind down when it stands alone.
    if name == "fifth_wheel":
        return "work:fifth", {}
    if name in ("landing_leg_L", "landing_leg_R"):
        return "work:landing", {}
    if name == "landing_crank":
        return "work:landing", {"degrees": 360.0 * 14}  # a two-speed crank: ~14 turns in low to wind the legs down
    if name.startswith("suspension_") and name[-1].isdigit():
        return "beam:%d" % (0 if name.endswith("1") else 2), {}
    # What you'd open from the back: the cargo doors, the tractor's luggage boxes, a toolbox or valve cabinet.
    # (A trailer has no switches of its own: its doors are the `cargo` job control. A truck's are its trunk.)
    lid = "work:cargo" if r.get("towed") else "trunk"
    if name.startswith("door_back_"):
        return lid, {"table": DOOR_AFTER_RODS}
    if name.startswith(("lock_rod_", "lock_bar_")):
        return lid, {"table": RODS_FIRST}
    if name.startswith("door_luggage_") or name in ("toolbox_door", "cabinet_door"):
        return lid, {}
    # An armoured car's gun ports: each cover swings open on its own hinge, all on one switch (the turret's own
    # opens with the gunner's hatch); the gunner's step rises with the hatch.
    if name.startswith("gunport_") and m.get("parent") != "turret":
        return "work:gunports", {}
    if name in ("gunport_turret", "gunner_stand"):
        return "work:gunner", {}
    # Anything else that a pose of the file's moves: one job control per pose (the tanker's "loading").
    for pose, vals in poses.items():
        if pose in ("parked", "service", "forward") or name not in vals:
            continue
        full = abs(m.get("open", m.get("slide", 1.0)) or 1.0)
        v = float(vals[name])
        share = (max(min(v / full, 1.0), -1.0)) if "slide" not in m else min(abs(v), 1.0)
        # What you open from the back to load it (a troop truck's tailgate and canvas, a chip box's lockers):
        # the truck's trunk switch. Anything else (a gunner's hatch and ring, a ram) its own job control.
        word = lid if pose in ("loading", "lockers") else "work:" + pose
        return word, {"table": table_share([(0, 0), (1, share)])}
    return "fixed", {}


def pieces_of(r, g, poses, groups, driver=None):
    from convert import owner
    index = {n.get("name", ""): k for k, n in enumerate(g.j["nodes"])}
    out = []
    for name, m in r["moving"].items():
        d = (driver or heavy_driver)(name, m, r, poses)
        if d is None:
            continue
        word, extra = d
        k = index.get(name)
        parent = owner(g, g.parents.get(k), groups) if k is not None else ""
        p = {"name": name, "parent": m.get("parent", parent), "pivot": m["pivot"], "axis": m.get("axis", [0.0, 1.0, 0.0]), "driver": word}
        if "slide" in m:
            p["slide"] = m["slide"]
        else:
            p["degrees"] = m.get("open") or 0.0
        if word.startswith("beam:"):
            # A trailer's trailing arm: a wheel pair rising d metres at the arm's reach r turns it atan(d / r).
            axle = r["points"].get("axle_" + name[-1])
            if axle:
                dv = np.asarray(axle, float) - np.asarray(m["pivot"], float)
                reach = max(float(np.hypot(dv[1], dv[2])), 0.05)
                up = np.cross(np.asarray(m["axis"], float), dv)[1]
                p["reach"] = reach if up >= 0 else -reach
            p["corner"] = int(word.split(":")[1])
        p.update({k2: v for k2, v in extra.items()})
        out.append(p)
    return out


def body_jobs(r, pieces):
    """A tipping body's pieces on its job controls: `hoist` (the body, its ram by the file's table, the tailgate kept
    plumb, the latch), `tarp` (the arms, the cloth aimed at the cross tube, the roll paying it off) and the load."""
    by = {p["name"]: p for p in pieces}
    h = r.get("hoist")
    if h and h["body"] in by:
        tip = float(r["moving"][h["body"]]["open"])
        cols = h["table_columns"]
        rows = h["table"]
        def follow(name, col, full, slide=False):
            if name not in by:
                return
            k = cols.index(col)
            q = by[name]
            q["driver"] = "work:hoist"
            q["table"] = [[row[0] / tip, (row[k] if slide else row[k] / full)] for row in rows]
        follow(h["body"], cols[0], tip)
        barrel = [c for c in cols if "ram_barrel" in c][0]
        for name in by:
            if name.startswith("ram_barrel"):
                follow(name, barrel, float(r["moving"][name]["open"]))
            elif name.startswith(("ram_stage", "ram_rod")) and "slide" in r["moving"][name]:
                follow(name, [c for c in cols if "0 to 1" in c][0], 1.0, slide=True)
            elif name.startswith("ram_rod"):
                follow(name, [c for c in cols if "ram_rod" in c][0], float(r["moving"][name]["open"]))
        # The gate hangs from its top pins: turned back by the body's angle (after the latch lets go, early on).
        if "tailgate" in by:
            gate = float(r["moving"]["tailgate"]["open"])
            by["tailgate"].update(driver="work:hoist", table=[[0, 0], [1, min(tip / gate, 1.0)]])
        if "gate_latch" in by:
            by["gate_latch"].update(driver="work:hoist", table=[[0, 0], [0.04, 1], [1, 1]])
        # The load slumps a little toward the tail once the body's well up (stone lets go at 30-35 degrees); it
        # leaves from the top down (its "fill" stretch) and runs out over the floor's end (the game pours it).
        if "load" in by:
            by["load"].update(driver="work:hoist", table=[[0, 0], [0.7, 0], [1, 0.06]])
    t = r.get("tarp")
    if t and t["arms"] in by:
        by[t["arms"]].update(driver="work:tarp")
        for name in (t["cloth"], t["roll"]):
            if name in by:
                by[name].update(driver="work:tarp", degrees=1.0)
    return pieces


def linked_jobs(r, pieces):
    """Pieces that follow another by the file's table (a troop truck's tailgate stays), and pairs that must move
    in turn: a brush guard drops before the hood lifts, an armoured car's ram comes down before it slides out."""
    by = {p["name"]: p for p in pieces}
    tg = r.get("tailgate") if isinstance(r.get("tailgate"), dict) else None
    if tg and "tailgate" in by:
        gate = by["tailgate"]
        top = float(r["moving"]["tailgate"]["open"])
        cols, rows = tg["table_columns"], tg["table"]
        gate["table"] = [[0, 0], [1, 1]]
        for k, col in enumerate(cols[1:], start=1):
            stem = col.split(" ")[0].rstrip("*")
            for name in [n for n in by if n.startswith(stem)]:
                full = float(r["moving"][name].get("open", 1.0)) or 1.0
                by[name].update(driver=gate["driver"], table=[[row[0] / top, row[k] / full] for row in rows])
    for guard in ("brush_guard", "push_bar"):
        if guard in by and "hood" in by:
            g = float(r["moving"][guard]["open"])
            down = min(80.0 / g, 1.0)
            by[guard].update(driver="hood", table=[[0, 0], [0.35, down], [1, down]])
            by["hood"]["table"] = [[0, 0], [0.35, 0], [1, 1]]
    # A work truck's tailgate (not a tipping body's, which hangs plumb): the trunk switch.
    if "tailgate" in by and not r.get("hoist") and not r.get("own_jobs") and by["tailgate"]["driver"].startswith("work:"):
        by["tailgate"].update(driver="trunk", table=[])
    if "ram" in by and "ram_extension" in by:
        ram = by["ram"]
        top = ram["table"][-1][1] if ram.get("table") else 1.0
        ram["table"] = [[0, 0], [0.6, top], [1, top]]
        by["ram_extension"].update(driver=ram["driver"], table=[[0, 0], [0.6, 0], [1, 1]])
    return pieces


def mixer_jobs(r, pieces, poses, world, index):
    """A mixer: the drum on its tilted axis (`drum`, its turn) with the rollers under it the other way; the chute
    (`chute`: unfold, swing to the kerb, lower, its ram by the file's table); the pusher axle (`lift`) carrying its
    two wheels up 78 mm and squeezing its air bags."""
    by = {p["name"]: p for p in pieces}
    if "drum" in by:
        by["drum"].update(driver="work:drum", degrees=360.0)
        turns = round(float(r.get("rollers", {}).get("turns_per_drum_turn", 7)))  # (whole turns: no jump at the wrap)
        for name in r.get("rollers", {}).get("parts", []):
            if name in by:
                by[name].update(driver="work:drum", degrees=-360.0 * turns)
    ch = r.get("chute")
    pour = poses.get("pour")
    if ch and pour and ch["swing"] in by:
        def ramp(a, b):
            return lambda c: min(max((c - a) / (b - a), 0.0), 1.0)
        unfold, swing, lower = ramp(0.0, 0.4), ramp(0.3, 1.0), ramp(0.4, 1.0)
        xs = [k / 20.0 for k in range(21)]
        one = lambda c: lower(c) * float(pour[ch["lower"]])  # noqa: E731  chute_1 degrees
        cols, rows = ch["table_columns"], ch["table"]
        def from_table(col, deg):
            k = cols.index(col)
            return float(np.interp(deg, [row[0] for row in rows], [row[k] for row in rows]))
        def put(name, f):
            if name in by:
                full = float(r["moving"][name].get("open", 1.0)) or 1.0
                by[name].update(driver="work:chute", table=[[c, f(c) / full] for c in xs])
        put(ch["fold"], lambda c: unfold(c) * float(pour[ch["fold"]]))
        put(ch["swing"], lambda c: swing(c) * float(pour[ch["swing"]]))
        put(ch["lower"], one)
        for name, col in zip(ch["ram"], cols[1:]):
            put(name, lambda c, col=col: from_table(col, one(c)))
        if "swing_pinion" in by:  # (the slewing pinion runs round the ring: ~8 turns of it per turn of the chute)
            by["swing_pinion"].update(driver="work:chute", degrees=1.0,
                                      table=[[c, 8.0 * swing(c) * float(pour[ch["swing"]])] for c in xs])
    la = r.get("lift_axle")
    if la and la["part"] in by:
        m = r["moving"][la["part"]]
        full = float(m["open"] if "open" in m else m["slide"])  # (it swings up on its arms, or slides straight up)
        by[la["part"]].update(driver="work:lift", table=[[0, 0], [1, float(la["deg"]) / full]])
        for w in la.get("wheels", []):
            if w in index:
                at = world[index[w]][:3, 3]
                pieces.append({"name": w, "parent": la["part"], "pivot": [float(v) for v in at], "axis": [1.0, 0.0, 0.0],
                               "driver": "spin:wheel", "degrees": 1.0})
    return pieces


def crane_jobs(r, pieces, poses, world, index):
    """A boom truck: `outriggers` (beams out, then jacks down), `slew` (the turret, -1..1 of a turn), `boom` (the
    first section's lift with its ram by the file's table, the hook kept plumb) and `reach` (the sections out, the
    boom's rope paying off). A crane on a service body (G-750) has the same, without outriggers."""
    by = {p["name"]: p for p in pieces}
    cr = r.get("crane")
    if not cr:
        return pieces
    for name in by:
        if name.startswith("outrigger_jack_"):
            by[name].update(driver="work:outriggers", table=[[0, 0], [0.6, 0], [1, 1]])
        elif name.startswith("outrigger_"):
            by[name].update(driver="work:outriggers", table=[[0, 0], [0.6, 1], [1, 1]])
    if "crane_turret" in by:
        by["crane_turret"].update(driver="work:slew", table=[])
    if "swing_pinion" in by:
        by["swing_pinion"].update(driver="work:slew", degrees=360.0 * 8)
    boom = cr.get("boom", "crane_boom_1")
    cols, rows = cr["table_columns"], cr["table"]
    top = float(r["moving"][boom]["open"])
    def follow(name, k):
        if name in by:
            full = float(r["moving"][name].get("open", 1.0)) or 1.0
            by[name].update(driver="work:boom", table=[[row[0] / top, row[k] / full] for row in rows])
    follow(boom, 0)
    for k, col in enumerate(cols):
        for name in [n for n in by if col.startswith(n + " ") or (col.startswith("hook") and n in ("hook", "hook_cable"))]:
            if k > 0:
                follow(name, k)
    sections = cr.get("sections") or sorted(n for n in by if n.startswith("crane_boom_") and n != boom)
    for name in sections:
        if name in by:
            by[name].update(driver="work:reach", table=[])
    if "winch_drum" in by:
        by["winch_drum"].update(driver="work:reach", degrees=-360.0 * 25)  # (16.5 m of rope off a ~0.2 m drum)
    if "boom_cable" in index:
        k = index["boom_cable"]
        pieces.append({"name": "boom_cable", "parent": boom, "pivot": [float(v) for v in world[k][:3, 3]],
                       "axis": [1.0, 0.0, 0.0], "driver": "work:reach", "degrees": 0.0})
    return pieces


def tarp_and_load(r, near, pieces):
    """stretch lines: the tarp's strip aimed at the arms' cross tube and stretched to reach it, the roll turning as it
    pays the cloth off; the load heaped up from the body's floor by `fill`."""
    by = {p["name"]: p for p in pieces}
    out = []
    t = r.get("tarp")
    if t and t["cloth"] in by and t["arms"] in by and t["cloth"] in near:
        cloth, arms = by[t["cloth"]], by[t["arms"]]
        P = np.vstack(near[t["cloth"]][0].P).reshape(-1, 3)
        p0 = np.asarray(cloth["pivot"], float)
        ax = np.asarray(arms["axis"], float)
        ax /= np.linalg.norm(ax)
        # (its far edge across the body: along its length, not its width, which runs with the arms' axis)
        D = (P - p0) - np.outer((P - p0) @ ax, ax)
        far = p0 + D[np.argmax(np.linalg.norm(D, axis=1))]
        a0 = np.asarray(arms["pivot"], float)
        sweep = float(arms["degrees"])
        def rot(v, deg):
            th = np.radians(deg)
            return v * np.cos(th) + np.cross(ax, v) * np.sin(th) + ax * np.dot(ax, v) * (1 - np.cos(th))
        d0 = far - p0
        L0 = float(np.linalg.norm(d0))
        aim, scale = [], []
        for k in range(13):
            x = k / 12.0
            e = a0 + rot(far - a0, sweep * x) - p0
            ang = np.degrees(np.arctan2(np.dot(np.cross(d0, e), ax), np.dot(d0, e)))
            aim.append([x, float(ang)])
            scale.append([x, float(np.linalg.norm(e) / L0)])
        # (unwrap: the cloth turns the long way round over the load)
        for k in range(1, len(aim)):
            while aim[k][1] - aim[k - 1][1] > 180:
                aim[k][1] -= 360
            while aim[k][1] - aim[k - 1][1] < -180:
                aim[k][1] += 360
        cloth["table"] = aim
        out.append((t["cloth"], "tarp", list(p0), list(d0 / L0), scale))
        print("tarp: closed stretch %.2f (file %.2f), aim %.1f deg" % (scale[-1][1], t.get("closed_scale", 0), aim[-1][1]))
        if t["roll"] in by:
            paid = (scale[-1][1] - 1.0) * L0
            by[t["roll"]]["table"] = [[0, 0], [1, float(np.degrees(paid / 0.05))]]  # (the roll: ~50 mm radius with cloth on it)
    if "axle_bags" in by and r.get("lift_axle"):
        out.append(("axle_bags", "lift", by["axle_bags"]["pivot"], [0.0, 1.0, 0.0], [[0, 1], [1, 0.6]]))
    cr = r.get("crane")
    if cr and "boom_cable" in by and "boom_cable" in near:
        P = np.vstack(near["boom_cable"][0].P).reshape(-1, 3)
        # Along the boom: from its winch end (the end nearest the turret) out to the head.
        a, b = P[np.argmax(P[:, 2])], P[np.argmin(P[:, 2])]
        length = float(np.linalg.norm(b - a))
        out_m = float(cr.get("slide_each_m", 0)) * len(cr.get("sections", [])) or float(cr.get("slide_m", 0))
        out.append(("boom_cable", "reach", [float(v) for v in a], [float(v) for v in (b - a) / max(length, 1e-6)],
                    [[0, 1], [1, (length + out_m) / max(length, 1e-6)]]))
    if "load" in by and "load" in near:
        P = np.vstack(near["load"][0].P).reshape(-1, 3)
        q = by["load"]
        c = [q["pivot"][0], float(P[:, 1].min()), q["pivot"][2]]
        # (Full, it's struck level a little under the rails' top, so the tarp lies over all of it: the handed-over
        # heap peaks above them and showed through the cloth.)
        out.append(("load", "fill", c, [0.0, 1.0, 0.0], [[0, 0.03], [1, 0.78]]))
    return out


def convert_heavy(src, out_root, slug=None, prepare=None, driver=None, finish=None, rest=None):
    """prepare(spec), driver(name, m, r, poses), finish(r, pieces, full, index), rest(r, full, lods): the city
    service set's own (service.py) on top of this one's. rest may move pieces' rest places (a plow wing folded
    less far) before anything is read from the files."""
    key = os.path.basename(os.path.normpath(src))
    spec = json.load(open(os.path.join(src, key + ".json")))
    if prepare:
        prepare(spec)
    r = spec["redline"]
    poses = spec.get("poses", {})
    slug = slug or key
    out = os.path.join(out_root, slug)
    os.makedirs(out, exist_ok=True)
    towed = bool(r.get("towed"))
    front, back, tandem, lift = physics_axles(r)

    full = Glb(os.path.join(src, key + ".glb"))
    lods = Glb(os.path.join(src, key + "_lods.glb"))
    if rest:
        rest(r, full, lods)
    index = {n.get("name", ""): k for k, n in enumerate(full.j["nodes"])}
    wheels = [n for n in index if n.startswith("wheel_")]
    groups = set(r["moving"]) | set(wheels) | {n for n in index if n.startswith("knuckle_")}
    la = r.get("lift_axle")
    lift_wheels = set(la.get("wheels", [])) if la else set()
    # The game draws the front axle and the back pair (a trailer's front and back axles); any other axle's wheels (a
    # tri-drive's third, a tri-axle trailer's middle) are pieces of the body, or of their axle's arm, that turn with
    # the road.
    drawn = {front["name"]} | ({"R", "R2"} if tandem else {back["name"]})
    extra = [w for w in wheels if w[6:-1] not in drawn and w not in lift_wheels]
    if la and "axle_bags" in index:
        groups |= {"axle_bags"}
    pieces = body_jobs(r, pieces_of(r, full, poses, groups, driver))
    pieces = mixer_jobs(r, pieces, poses, full.world, index)
    pieces = linked_jobs(r, pieces)
    if r.get("crane") and "boom_cable" in index:
        groups |= {"boom_cable"}
    pieces = crane_jobs(r, pieces, poses, full.world, index)
    if la and "axle_bags" in index:
        pieces.append({"name": "axle_bags", "parent": "", "pivot": [float(v) for v in full.world[index["axle_bags"]][:3, 3]],
                       "axis": [1.0, 0.0, 0.0], "driver": "work:lift", "degrees": 0.0})
    # A second steered axle (an 8x8's): its wheels ride on knuckles of their own that turn with the steering, by
    # that axle's own lock.
    steered = {a["name"]: a["steering_lock_deg"] for a in r["axles"] if a.get("steering_lock_deg", 0) > 0 and a is not front}
    knuckles = set()
    for w in extra:
        arm = "suspension_" + w[7:-1] if w[7:-1] else ""  # (a trailer's wheel rides on its axle's arm)
        parent = arm if arm in r["moving"] else ""
        kn = "knuckle_%s%s" % (w[6:-1], w[-1])
        if w[6:-1] in steered and kn in index:
            m = r["moving"].get(kn, {})
            pivot = m.get("pivot") or [float(v) for v in full.world[index[kn]][:3, 3]]
            # (The steer driver turns a piece by -degrees x the front wheels' angle / their lock.)
            lock = float(steered[w[6:-1]])
            pieces.append({"name": kn, "parent": "", "pivot": [float(v) for v in pivot], "axis": [0.0, 1.0, 0.0],
                           "driver": "steer", "degrees": -lock})
            knuckles.add(kn)
            parent = kn
        pieces.append({"name": w, "parent": parent, "pivot": [float(v) for v in full.world[index[w]][:3, 3]], "axis": [1.0, 0.0, 0.0],
                       "driver": "spin:wheel", "degrees": 1.0})
    lift_wheels |= knuckles
    if finish:
        pieces = finish(r, pieces, full, index)
    lift_wheels |= set(extra)
    work = {p["name"] for p in pieces if p["driver"].startswith(("work:", "beam:", "aim:")) or p["driver"] == "level" or p["driver"] == "trunk" or p.get("track")
            or p.get("cut")} | lift_wheels

    fw, bw = wheel_name(front, "L"), wheel_name(back if not tandem else r["axles"][[a["name"] for a in r["axles"]].index("R")], "L")
    if towed:
        fw, bw = "wheel_%sL" % front["name"], "wheel_%sL" % back["name"]
        if bw not in index:
            bw = fw  # (one axle: both pairs of the game's are its wheels)
    centre = {n: full.world[index[n]][:3, 3].copy() for n in wheels}

    # The full model, piece by piece.
    near = collect(full, groups)
    stretches = tarp_and_load(r, near, pieces) + r.get("_stretches", [])  # (+ a converter's own: a ram's rod)
    meshes = []
    for piece, (solid, glass) in sorted(near.items()):
        if piece.startswith(("wheel_", "knuckle_")) and piece not in lift_wheels:
            continue
        nm = piece or "body"
        if solid.P:
            meshes.append((nm, solid.arrays()))
        if glass.P:
            meshes.append(("glass_" + nm, glass.arrays()))
    meshes.append(("wheel_front", near[fw][0].shifted(centre[fw]).arrays()))
    meshes.append(("wheel_rear", near[bw][0].shifted(centre[bw]).arrays()))
    if "knuckle_FL" in near and not towed:
        meshes.append(("brake_front", near["knuckle_FL"][0].shifted(centre[fw]).arrays()))
    write_pack(os.path.join(out, slug + ".near.carpack"), meshes)
    near_tris = sum(a[5].shape[0] for _, a in meshes)

    # The light pack: LOD1 body and glass, LOD2 mid, LOD3 far, light wheels; work pieces cut out of each level.
    lod = {level: collect(lods, groups, strip="_LOD%d" % level, only="_LOD%d" % level) for level in (1, 2, 3)}
    still = lambda p: not p.startswith(("wheel_", "knuckle_")) and p not in work  # noqa: E731  (lift wheels: in work)
    body1 = join(*[s for p, (s, gl) in lod[1].items() if still(p)])
    glass1 = join(*[gl for p, (s, gl) in lod[1].items() if still(p)])
    mid = opaque(join(*[m for p, (s, gl) in lod[2].items() if still(p) for m in (s, gl)]), "drop")
    far = opaque(join(*[m for p, (s, gl) in lod[3].items() if still(p) for m in (s, gl)]))
    light = [("body", body1.arrays())]
    if glass1.P:
        light.append(("glass", glass1.arrays()))
    light += [("mid", mid.arrays()), ("far", far.arrays())]
    cut = {1: 0, 2: 0, 3: 0}
    for level in (1, 2, 3):
        for p, (s, gl) in sorted(lod[level].items()):
            if p in work:
                m = (join(s, gl) if level == 1 else opaque(join(s, gl), "drop" if level == 2 else "tint"))
                if m.P:
                    light.append(("lp%d:%s" % (level, p), m.arrays()))
                    cut[level] += m.triangles()

    def wheel(level, n):
        return lod[level][n][0].shifted(centre[n]) if n in lod[level] else None

    light.append(("wheel_front", wheel(1, fw).arrays()))
    light.append(("wheel_rear", wheel(1, bw).arrays()))
    light.append(("wheel_front_far", (wheel(2, fw) or wheel(1, fw)).arrays()))
    light.append(("wheel_rear_far", (wheel(2, bw) or wheel(1, bw)).arrays()))
    k = lod[1].get("knuckle_FL")
    if k and k[0].P and not towed:
        light.append(("brake_front", k[0].shifted(centre[fw]).arrays()))
    write_pack(os.path.join(out, slug + ".carpack"), light)

    corners = {"FL": centre[fw], "FR": centre[fw[:-1] + "R"]}
    bl = np.array([centre[bw][0], centre[bw][1], back["z"]])
    corners["RL"], corners["RR"] = bl, bl * np.array([-1, 1, 1])
    tf, tb = front["tyre_radius"], back["tyre_radius"]
    info = {
        "source": key, "name": spec.get("name"), "size": r["size"],
        "wheelbase": front["z"] - back["z"], "axles": [front["z"], back["z"]],
        "track": [front["track"], back["track"]],
        "tyre": [tf, front["tyre_width"], front["rim_radius"]], "tyre_rear": [tb, back["tyre_width"], back["rim_radius"]],
        "corners": corners, "lock": r["steer_lock"],
        # The file's bump: the least of its axles' (a truck's travel is mostly droop: the axle hangs on its springs).
        "travel": min(min(a["bump"] for a in r["axles"]), r["suspension_travel"]),
        "mass": r.get("mass_kg", 0), "load": r.get("load_mass_kg", 0), "towed": towed, "tandem": tandem,
        "hitch": r.get("hitch", 0), "single_axle": bool(r.get("single_axle")),
        "kingpin": float(r.get("kingpin_inset", 0.0)), "tracked": bool(r.get("tracked")),
        # (front only when nothing behind is driven: the Pathway 26's front drive, its back tandem rolling free)
        "drive": "rear" if any(a["driven"] for a in r["axles"] if a is not front) and not front["driven"] or towed else
                 "front" if front["driven"] and not any(a["driven"] for a in r["axles"] if a is not front) else "all",
        "all_axles": r["axles"], "lift": lift,
        "paint": paint_colour(full), "beacons": beacons_of(full), "seats": r["seats"], "points": r["points"], "pieces": pieces,
        "stretches": stretches,
        "triangles": {"near": int(near_tris), "light": int(body1.triangles() + glass1.triangles()), "mid": int(mid.triangles()),
                      "far": int(far.triangles()), "work_cut": cut},
    }
    if any(a["driven"] for a in r["axles"] if a.get("steering_lock_deg", 0) > 0) and info["drive"] != "front":
        info["drive"] = "all"
    write_heavy_parts(os.path.join(out, slug + ".parts"), info)
    return info


def write_heavy_parts(path, i):
    f = lambda v: " ".join("%.5g" % float(x) for x in v)  # noqa: E731
    L = ["# %s (%s), from tools/cars/newset/heavy.py: how its pieces move" % (i["name"], i["source"]),
         "size " + f(i["size"]), "wheelbase %.5g" % i["wheelbase"], "axles " + f(i["axles"]), "track " + f(i["track"]),
         "tyre " + f(i["tyre"]), "tyre_rear " + f(i["tyre_rear"]), "lock %.5g" % i["lock"], "travel %.5g" % i["travel"],
         "mass %.5g" % i["mass"], "drive " + i["drive"], "heavy 1"]
    if i["towed"]:
        L.append("towed 1")
    if i.get("hitch"):
        L.append("hitch %d" % i["hitch"])  # (a trailer's coupler: 1 a ball, 2 a fifth wheel in a pickup's bed)
    if i.get("single_axle"):
        L.append("single_axle 1")  # (one real axle: the physics pairs stand either side of it, drawn as one)
    if i["load"]:
        L.append("load %.5g" % i["load"])
    if i["tandem"]:
        L.append("tandem %.5g" % i["tandem"])
    if i.get("kingpin"):
        L.append("kingpin %.5g" % i["kingpin"])
    if i.get("tracked"):
        L.append("tracked 1")
    for a in i["all_axles"]:
        # Every real axle, for the record (and the lift axle the game raises): name z track radius width twin spacing lock driven lift
        L.append("axle %s %.5g %.5g %.5g %.5g %d %.5g %.5g %d %d" % (a["name"], a["z"], a["track"], a["tyre_radius"], a["tyre_width"],
                 int(a["twin"]), a["twin_spacing"], a["steering_lock_deg"], int(a["driven"]), int(bool(a.get("liftable")))))
    for red, lo, hi in i.get("beacons", []):
        L.append("beacon %s %s %s" % ("red" if red else "blue", f(lo), f(hi)))
    if i.get("paint") is not None:
        L.append("paint " + f(i["paint"]))
    for c, v in i["corners"].items():
        L.append("wheel %s %s" % (c, f(v)))
    for k, v in i["seats"].items():
        L.append("seat %s %s" % (k, f(v)))
    for k, v in i["points"].items():
        L.append("point %s %s" % (k, f(v)))
    for p in i["pieces"]:
        tab = " ".join(f(t) for t in p.get("table", []))
        L.append("piece %s %s %s %s %s %.5g %.5g %d %.5g%s" % (p["name"], p["parent"] or "-", p["driver"], f(p["pivot"]), f(p["axis"]),
                 p.get("degrees", 0.0), p.get("slide", 0.0), p.get("corner", -1), p.get("reach", 0.0), (" " + tab) if tab else ""))
    for p in i["pieces"]:
        if p.get("track"):
            L.append("path %s %s" % (p["name"], " ".join(f(t) for t in p["track"])))
    for name, control, c, d, tab in i.get("stretches", []):
        L.append("stretch %s %s %s %s %s" % (name, control, f(c), f(d), " ".join(f(t) for t in tab)))
    open(path, "w").write("\n".join(L) + "\n")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--slug")
    a = ap.parse_args()
    i = convert_heavy(a.src, a.out, a.slug)
    print(i["name"], "->", a.slug or i["source"], i["triangles"], "pieces", len(i["pieces"]))
