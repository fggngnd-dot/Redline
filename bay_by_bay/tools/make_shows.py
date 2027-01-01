"""The same vehicles as make_packs.py, taken apart: every door, lid, ram, boom, seat and lever a piece of its own, for
the arena's demonstration (src/Show.cpp).

    python make_shows.py <out folder of make_packs> --hyper F --city F --semis F --originals F --service F [--only key,key]

Writes <slug>/<slug>.show.carpack (a mesh per piece, its glass as glass_<piece>; "body" is what never moves) and
<slug>.show.txt:
  part NAME PARENT|- HOW px py pz ax ay az DEGREES SLIDE   (HOW as in make_packs, or use:CONTROL, steer, steerslide, gear,
                                                            pedal:0|1, needle:0|1, wiper, spin:0|1, axle:0|2, aim:PARTNER)
  path NAME x y z ...        a slide that goes round a corner
  track NAME x y z turn ...  rows in equal steps of the control
  far NAME METRES            how far its own shape goes from its hinge
  both NAME SHARE            it also goes the other way, so far
  scene DEPTH CAPTION | control control ...   what is shown, in order; a deeper one while the one above it stands open
  play CAPTION               a sequence its maker posed (a roof that folds away, legs that walk), key by key:
  key SECONDS LIFT ROLL      (how far the whole vehicle comes up, metres, and leans, degrees)
  move NAME x y z rx ry rz   (on its parent: metres, and a turn about its pivot, degrees)
  own steer                  one of the plays shows the steering
"""
import argparse
import json
import os
import re
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_packs as M  # noqa: E402

C = M.C
AXES = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}
STILL = re.compile(r"^(badge|lettering|livery|load_[LR]|uld_\d_load|plate|spoiler_rib|flank_rib|skin_|seat_(driver|front_L)$)|_bulbs$|^belt|track_[LR]$")
OURS = re.compile(r"(^|_)knuckles?(_|$)|^steer_[FR]?[LR\d]|^steer_F|^arm_(upper|lower|tie_up)|suspension|^shaft_cover|^arm_steer_(\d|ram)|^arm_(drop|relay|drag)|^arm_[FR][LR](_upper)?$|^track_frame_|^arm_ram_\d")
# The sequences the concept cars' maker posed: {car: [(caption, seconds a key, the poses), ...]}; what hangs on what in them.
PLAYS = {
    "stratoline": [("canopy", 2.5, ["open"]), ("air brakes", 2, ["brakes"])],
    "teardrop": [("rear wheel steers", 2, ["turn", "quarter", "pivot"])],
    "tractrice": [("propeller pitch", 1.2, ["forward", "flat", "reverse", "flat", "forward"]), ("steering", 1.6, ["left", "shut", "right"])],
    "balance": [("parking legs", 1.5, ["half", "park"]), ("gyroscope", 1.8, ["left", "shut", "right"])],
    "radial": [("engine turns over", 0.14, ["run%d" % i for i in range(16)] * 3)],
    "vanish": [("folding roof", 1.6, ["deck", "lift", "mid", "drop", "stow", "open"])],
    "courier": [("sideways parking wheels", 1.6, ["half", "park"])],
    "hellbender": [("nose tips up", 1.6, ["half", "nose"]), ("front axle drops", 1.2, ["launch"])],
    "sipario": [("canopy slides", 1.6, ["lamps", "half", "open"])],
    "auszug": [("grows into a long car", 1.8, ["half", "out", "seats", "swing", "long"])],
    "kawasemi": [("leans into corners", 1.6, ["left", "shut", "right"]), ("rear wheel steers", 1.4, ["steer"])],
    "sei": [("six-wheel steering", 1.6, ["left", "shut", "right"])],
    "afterburn": [("body lifts", 1.6, ["half", "up"]), ("afterburner nozzle", 1.6, ["burn"]), ("parachute lid", 1.6, ["stop"])],
    "grebe": [("turns into a submarine", 1.8, ["half", "swim", "dive", "rise", "turn"])],
    "wrencrab": [("wheels turn sideways", 1.6, ["curve", "diag", "spin", "crab"])],
    "merganser": [("turns into a boat", 1.7, ["half", "water", "turn", "reverse"])],
    "vidda": [("skis steer", 1.6, ["steer"]), ("tracks rock", 1.6, ["climb", "shut", "road"]), ("tracks run", 0.09, ["run%d" % i for i in range(8)] * 5)],
    "fieldfare": [("wings unfold", 1.8, ["swing", "unfold", "wings", "takeoff", "fly"])],
    "strider": [("stands up and walks", 1.6, ["stand", "wide", "stand", "step", "crab"])],
}
OWN_STEER = {"teardrop", "tractrice", "balance", "kawasemi", "sei", "wrencrab", "vidda"}
HANGS = {"strider": [("arm_thigh_", "arm_hip_"), ("arm_shank_", "arm_thigh_")], "fieldfare": [("wing_out_", "wing_in_"), ("flap_", "wing_in_"), ("aileron_", "wing_out_")],
         "wrencrab": [(w, "knuckle_turret_") for w in ("knuckle_", "ram_rod_", "ram_", "wheel_")], "merganser": [("knuckle_", "arm_lower_")], "balance": [("leg_wheel_", "leg_")]}
PLAIN = re.compile(r"^(door_(front|rear)|hood$|trunk$|window|seat|visor|glovebox|fuel_flap|mirror|steering_wheel)")
# Opened first, and shut after: a piece that is in another's way.
FIRST = {"debris_tank": ["door_clamp", "tank_door"], "hood": ["hose_reel_arm", "pointer"], "cab": [], "engine_cover": ["trunk"]}

# Linkages: what goes along with a piece, {vehicle: {piece: (what goes with it, degrees where its limits are not its share)}}.
ALONG = {
    "paratransit": {"lift_arms": ("lift_arms_lower|lift_link$", {})},
    "cablevan": {"boom_lower": ("bucket$", {})},  # (it stays level)
    "streetcar": {"panto_lower": ("panto_(upper|head|rod)", {"panto_head": 33}), "section_A": ("gangway_floor_A|bellows_A", {}), "section_B": ("gangway_floor_B|bellows_B", {})},
    "volley10": {"cab": ("cab_ram_rod", {})},
    "potable": {"lift_platform": ("lift_ram_rod", {})},
    "wildfire": {"eyelid_left_U": ("eyelid_", {})},
}

# Vehicles that bend in the middle: which wheels are under which piece, by how far forward they stand.
BENDS = {"streetcar": [("section_A", 3.2, 99), ("section_B", -99, -3.2)], "articbus": [("rear_section", -99, -0.9)]}


def turn(axis, deg):
    a = np.radians(deg)
    x, y, z = axis / max(np.linalg.norm(axis), 1e-9)
    K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K


def moving(spec):
    """{name: {pivot, parent, axis, lo, hi (degrees or metres), kind turn|slide|spin|track|path|aim, ...}}, the game's frame."""
    red = (spec.get("redline") or {}).get("moving") or {}
    pieces = spec.get("pieces") or {}
    shift = None
    if red and pieces:  # (the two lists' origins differ along the car)
        d = [np.array(red[n]["pivot"]) - np.array([pieces[n]["pivot"][1], pieces[n]["pivot"][2], pieces[n]["pivot"][0]]) for n in red if n in pieces and "pivot" in red[n]]
        shift = np.median(d, axis=0) if d else None
    if shift is None:
        shift = np.zeros(3)
    out = {}
    for n, q in red.items():
        if "pivot" not in q:  # (a tread: the game lays it)
            continue
        m = {"pivot": np.array(q["pivot"], float), "parent": q.get("parent", "")}
        word = str(q.get("motion", ""))
        ax = np.array(q.get("axis", (0, 0, 0)), float)
        if word.startswith("slide"):
            v = np.array(json.loads(re.search(r"\[\s*[-\d.]+,\s*(\[.*?\])", word).group(1)), float)[[1, 2, 0]]
            m |= {"kind": "slide", "axis": v / max(np.linalg.norm(v), 1e-9), "lo": 0.0, "hi": float(np.linalg.norm(v))}
        elif word.startswith("column"):
            m |= {"kind": "turn", "axis": np.array([0, 0.5, 0.86]), "lo": -450.0, "hi": 450.0}
        elif word.startswith("aims"):
            m |= {"kind": "aim"}
        elif word.startswith("spin") or q.get("spin") and not q.get("open"):
            m |= {"kind": "spin", "axis": ax if ax.any() else None}
        elif word:
            continue
        elif q.get("track"):
            m |= {"kind": "track", "track": np.array([list(r)[:4] for r in q["track"]], float)}
        elif q.get("path"):
            p = [np.zeros(3)] + [np.array(v, float) for v in q["path"]]
            m |= {"kind": "path", "path": p, "axis": ax, "lo": 0.0, "hi": float(q.get("slide") or 1)}
        elif q.get("slide"):
            m |= {"kind": "slide", "axis": ax, "lo": 0.0, "hi": float(q["slide"])}
        elif q.get("open") is not None and ax.any():
            lo, hi = -float(q.get("back") or 0), float(q["open"])
            lim = q.get("limits")
            if isinstance(lim, list) and len(lim) == 2 and not q.get("back") and min(lim) < 0 < max(lim):
                lo = -min(abs(lim[0]), abs(lim[1])) if abs(abs(hi) - max(map(abs, lim))) < 0.6 else 0.0
            m |= {"kind": "turn", "axis": ax, "lo": lo, "hi": hi}
        else:
            continue
        out[n] = m
    for n, q in pieces.items() if isinstance(pieces, dict) else ():
        if n in out or n in red and "fixed" in str(red[n].get("motion")):
            continue
        lim, a = q.get("limits"), q.get("axis")
        m = {"pivot": np.array(q["pivot"], float)[[1, 2, 0]] + shift, "parent": "" if q.get("parent") in (None, "body") else q["parent"]}
        vec = np.array(AXES.get(a.lower(), q.get("axis_vec", (0, 0, 0))) if isinstance(a, str) else a, float)
        if isinstance(lim, dict) and "vector" in lim:
            v = np.array(lim["vector"], float)
            k = float(np.linalg.norm(v))
            m |= {"kind": "slide", "axis": v / max(k, 1e-9), "lo": lim["range"][0] * k, "hi": lim["range"][1] * k}
        elif lim == "spin":
            m |= {"kind": "spin", "axis": vec if vec.any() else None}
        elif isinstance(lim, list) and len(lim) == 2 and all(isinstance(v, (int, float)) for v in lim) and lim[0] != lim[1]:
            lo, hi = sorted(map(float, lim))
            if isinstance(a, str) and a.startswith("slide"):
                if "in the" in a:
                    m |= {"kind": "aim"}
                    out[n] = m
                    continue
                v = np.array(AXES.get(a[-1].lower()) if len(a) == 7 else (1, 0, 0) if n.startswith("seat") or n == "cipher" else (0, 0, 1), float)
                m |= {"kind": "slide", "axis": v, "lo": lo, "hi": hi}
            elif a == "ram":
                m |= {"kind": "aim"}
            elif a == "column":
                m |= {"kind": "turn", "axis": np.array([0.86, 0, 0.5]), "lo": lo, "hi": hi}
            elif vec.any():
                m |= {"kind": "turn", "axis": vec, "lo": lo, "hi": hi}
            else:
                continue
        else:
            continue
        if m.get("axis") is not None:
            m["axis"] = np.asarray(m["axis"], float)[[1, 2, 0]]
        out[n] = m
    return out


def partner(n, names):
    """The other half of a ram."""
    for a, b in (("barrel", "rod"), ("tube", "rod"), ("ram_rod", "ram"), ("ramrod", "ram"), ("liftrod", "lift"), ("ram", "rod"), ("cylinder", "rod"), ("rod", "ram"), ("rod", "barrel"), ("rod", "tube"), ("_rod", "")):
        for x, y in ((a, b), (b, a)):
            if x and x in n:
                for t in (n.replace(x, y, 1), n[::-1].replace(x[::-1], y[::-1], 1)[::-1]):
                    if t != n and t in names and ("ram" in n + t or "rod" in n + t):
                        return t
    return None


def stem(n):
    s = re.sub(r"_?\d+", "", n)
    s = re.sub(r"_(L|R|F|B|U|FL|FR|RL|RR|left|right|front|rear|top|low)(?=_|$)", "", s)
    return re.sub(r"_+", "_", s).strip("_") or n


WORDS = [(r"^door_front$|^door$", "doors"), (r"^window", "windows"), (r"^trunk", "trunk"), (r"^seat", "seats"), (r"^visor", "sun visors"), (r"^bay$", "roll-up bays"), (r"^axle", "axles"),
         (r"^locker", "lockers"), (r"^toolbox", "toolboxes"), (r"^blade$", "blade"), (r"^glovebox", "glovebox"), (r"^cab$", "cab tilts"), (r"^lift_U$", "upper deck")]


def caption(s):
    for a, b in WORDS:
        if re.search(a, s):
            return b
    return s.replace("_", " ")


def one(job):
    folder, key, out_root, (group, like, *name) = job
    at = M.source(folder, key)
    spec = json.load(open(at + ".json", encoding="utf8"))
    name = name[0] if name else re.sub(r" \(\d{4}\)$", "", spec["name"])
    slug = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
    text0 = open(os.path.join(out_root, slug, slug + ".txt"), encoding="utf8").read()
    g = M.Glb(at + "_lods.glb")
    C.DROP = set(M.DROP.get(key, ()))
    C.ARCHES[:] = []
    bare = [re.sub(r"_LOD\d$", "", n.get("name", "")) for n in g.j["nodes"]]
    tracked = key in M.TRACKED
    wheels = sorted({n for n in bare if (M.WHEEL.search(n) or tracked and re.match(r"sprocket|idler|return_", n)) and not M.NOT_WHEEL.search(n)})
    levers = M.MOVES.get(key, {})
    rolls = tracked and "track" in spec
    mv = {n: m for n, m in moving(spec).items() if n in bare and n not in wheels and not STILL.search(n)}
    steered = [n for n in bare if re.search(r"(^|_)knuckles?_|^steer_", n) and n in (spec.get("pieces") or (spec.get("redline") or {}).get("moving") or {})]
    poses = spec.get("poses") or {}
    plays = PLAYS.get(key, [])
    busy = {n for _, _, ps in plays for p in ps for n, q in poses[p].items() if isinstance(q, dict) and (max(map(abs, q["move"])) > 1e-3 or abs(q["degrees"]) > 0.05)}
    posed = {n for n in busy if n in bare and n not in wheels}
    mv = {n: m for n, m in mv.items() if (not OURS.search(n) or n in levers) and not (n in posed and not PLAIN.search(n))}
    parts = C.collect(g, set(wheels) | set(mv) | set(levers) | set(steered) | posed | ({"track_L", "track_R"} if rolls else set()), strip="_LOD1", only="_LOD1")
    # The pack's own origin: its first wheel's place tells how far its maker moved everything.
    own = [x.split() for x in text0.splitlines()]
    first = [w for w in wheels if w in parts and parts[w][0].P][0]
    P = np.concatenate(parts[first][0].P)
    mid = (P.min(0) + P.max(0)) / 2
    spots = np.array([[float(v) for v in x[2:5]] for x in own if x and x[0] == "wheel"])
    order = [w for w in wheels if w in parts and parts[w][0].P]
    assert len(order) == len(spots), "%d wheels, %d in the pack" % (len(order), len(spots))
    move = mid - spots[0]
    move[0] = 0.0

    index = {n: i for i, n in enumerate(bare)}

    def parent_of(n):  # the nearest piece it hangs on that moves
        for a, b in HANGS.get(key, ()):
            if n in busy and n.startswith(a) and b + n[len(a):] in busy and n != b + n[len(a):]:
                return b + n[len(a):]
        p = mv.get(n, {}).get("parent") or ""
        while p and p not in mv and p not in levers:
            p = (spec.get("pieces") or {}).get(p, {}).get("parent") or ""
        if p and p != n:
            return p
        i = g.parents.get(index[n])
        while i is not None:
            if bare[i] in mv or bare[i] in levers or bare[i] in posed:
                return bare[i]
            i = g.parents.get(i)
        return ""

    f = lambda *v: " ".join("%.5g" % float(x) for x in v)  # noqa: E731
    lines, used = [], {}
    axis_of = lambda n: np.asarray(mv[n]["axis"], float)  # noqa: E731

    def full(n):  # where a piece that turns or slides by itself goes when it stands open
        m = mv[n]
        if m["kind"] == "turn":
            R = turn(axis_of(n), m["hi"] if abs(m["hi"]) >= abs(m["lo"]) else m["lo"])
            return lambda p: m["pivot"] + R @ (p - m["pivot"])
        if m["kind"] == "slide":
            return lambda p: p + axis_of(n) * (m["hi"] if abs(m["hi"]) >= abs(m["lo"]) else m["lo"])
        return None

    def part(n, how, axis=(0, 1, 0), deg=0.0, slide=0.0):
        axis = np.asarray(axis, float)
        axis = axis / max(np.linalg.norm(axis), 1e-9)
        pivot = mv[n]["pivot"] - move
        lines.append("part %s %s %s %s %s" % (n, parent_of(n) or "-", how, f(*pivot), f(*axis, deg, slide)))

    lock = float((spec.get("redline") or {}).get("steer_lock") or 34)
    ready = {x[1]: " ".join(x) for x in own if x and x[0] == "part"}
    scenes = []  # (control, piece)
    for n in levers:
        lines.append(ready[n])
    for n in sorted(steered):
        if n not in parts or n in posed or key in OWN_STEER:
            continue
        q = (spec.get("pieces") or {}).get(n) or spec["redline"]["moving"][n]
        lim = q.get("limits")
        turns = isinstance(lim, list) or "open" in q
        pv = np.array(q["pivot"], float)[[1, 2, 0]] if "pieces" in spec and n in spec["pieces"] else np.array(q["pivot"], float)
        if turns and not re.search(r"_R[LR\d]?$|rear", n):  # (with the road wheels: +y turns the front to the left)
            lines.append("part %s - steer %s 0 -1 0 %.5g 0" % (n, f(*(pv - move)), lock))
    for n, m in mv.items():
        if n in levers:
            continue
        k = m["kind"]
        if n.startswith("steering_wheel"):
            q = parts.get(n)
            ax = np.array([0, 0.5, 0.86])
            if q and q[0].P:  # square to its own rim
                V = np.concatenate(q[0].P)
                V = V[np.linalg.norm(V - V.mean(0), axis=1) > 0.7 * np.linalg.norm(V - V.mean(0), axis=1).max()]
                ax = np.linalg.svd(V - V.mean(0), full_matrices=False)[2][2]
                ax = ax if ax[2] > 0 or abs(ax[2]) < 0.2 and ax[1] < 0 else -ax
            part(n, "steer", ax, 450)
        elif re.match(r"(arm_)?(drag_link|tie_rod|tie|track_rod)", n) and k == "slide":
            part(n, "steerslide", m["axis"], 0, max(abs(m["lo"]), abs(m["hi"])))
        elif n.startswith("pedal_") and k == "turn":
            part(n, "pedal:%d" % ("brake" in n), (1, 0, 0), max(abs(m["lo"]), abs(m["hi"])))
        elif n.startswith("needle_") and k == "turn":
            part(n, "needle:%d" % ("tach" in n), (0, 0, 1), 240)
        elif re.match(r"(gear_|lever_gear|shift)", n) and k == "turn":
            part(n, "gear", m["axis"], max(abs(m["lo"]), abs(m["hi"])))
        elif re.match(r"wiper(_?[LR\d])?$", n) and k == "turn":
            deg = m["hi"] if abs(m["hi"]) >= abs(m["lo"]) else m["lo"]
            part(n, "wiper", np.asarray(m["axis"]) * np.sign(deg), abs(deg))
        elif re.match(r"axle_(front|rear|middle)", n) and k == "turn":
            part(n, "axle:%d" % (0 if "front" in n else 2), (0, 0, 1))
        elif k == "spin" and re.search(r"fan|propshaft|driveshaft|pulley|shaft|engine", n):
            ax = m["axis"]
            if ax is None:  # along itself
                V = np.concatenate(parts[n][0].P) if n in parts and parts[n][0].P else np.eye(3)
                ax = np.linalg.svd(V - V.mean(0), full_matrices=False)[2][0]
                m["pivot"] = (V.min(0) + V.max(0)) / 2 if n in parts else m["pivot"]
            part(n, "spin:%d" % (0 if re.search("fan|engine|pulley", n) else 1), ax)
        elif k == "spin":
            if m["axis"] is None:
                m["axis"] = np.array([1.0, 0, 0])
            part(n, "use:" + n, m["axis"], 1080)
            scenes.append(n)
        elif k == "aim" or k == "turn" and partner(n, mv) and re.search(r"ram|rod|barrel|tube", n):
            o = partner(n, mv)
            if o and np.linalg.norm(mv[o]["pivot"] - m["pivot"]) > 0.02:
                part(n, "aim:" + o)
            else:  # (rides along)
                part(n, "fixed")
        elif k == "track":
            used[n] = None  # (whose control it follows: below)
        elif k == "path":
            part(n, "use:" + n, m["axis"], 0, 1)
            lines.append("path %s %s" % (n, f(*np.concatenate(m["path"]))))
            scenes.append(n)
        elif k in ("turn", "slide"):
            lo, hi = m["lo"], m["hi"]
            big = hi if abs(hi) >= abs(lo) else lo
            other = lo if big == hi else hi
            if abs(big) < 1e-4:
                continue
            s = np.sign(big)
            part(n, "use:" + n, np.asarray(m["axis"]) * s, abs(big) if k == "turn" else 0, abs(big) if k == "slide" else 0)
            if other * big < 0 and abs(other) > 0.05 * abs(big):  # both ways: out, back through the middle, the other way, home
                lines.append("both %s %.5g" % (n, other / big))
                m["both"] = True
            scenes.append(n)
    for n in used:  # a shutter's slats move together; a ram with what it lifts
        m = mv[n]
        base = re.sub(r"_\d+$", "", n)
        who = base if base in mv and mv[base]["kind"] == "track" else n
        rod = partner(n, mv)
        best = 0.05
        for q in (n, rod):
            if not q or mv[q]["kind"] != "track" or who != n:
                continue
            for o in scenes:
                F = full(o)
                if not F or mv[o].get("both") or parent_of(o) != parent_of(q):
                    continue
                end = mv[q]["track"][-1][:3]
                if np.linalg.norm(end) < 0.03:
                    continue
                e = float(np.linalg.norm(F(mv[q]["pivot"]) - mv[q]["pivot"] - end))
                if e < best:
                    best, who = e, o
        m["with"] = who
    for n in used:
        who = mv[n]["with"]
        if who in used and mv[who]["with"] != who:
            who = mv[who]["with"]
        if who in used and who not in scenes:
            scenes.append(who)
        part(n, "use:" + who)
        lines.append("track %s %s" % (n, f(*mv[n]["track"].ravel())))
    # A bendy bus: its back half, the turntable and the folds go together.
    bend = [n for n in scenes if re.match(r"bellows_|turntable_floor|rear_section", n)]
    if "rear_section" in scenes:
        lines = [re.sub(r" use:(%s) " % "|".join(map(re.escape, bend)), " use:rear_section ", x) if x.startswith("part") else x for x in lines]
        scenes = [n for n in scenes if n not in bend or n == "rear_section"]

    for who, (what, degrees) in ALONG.get(key, {}).items():
        if who not in scenes:
            continue
        with_it = [n for n in scenes if n != who and re.match(what, n)]
        for i, x in enumerate(lines):
            x = x.split()
            if x[0] == "part" and x[3][4:] in with_it and x[3].startswith("use:"):
                x[10] = str(degrees.get(x[1], x[10]))
                lines[i] = " ".join(x[:3] + ["use:" + who] + x[4:])
        scenes = [n for n in scenes if n not in with_it]

    if key in BENDS:  # (the wheels under a piece that swings go with it)
        for k, n in enumerate(order):
            who = next((p for p, a, b in BENDS[key] if a < spots[k][2] < b), None)
            if who:
                lines.append("part %s %s spot:%d %s 0 1 0 0 0" % (n, who, k, f(*spots[k])))

    # The posed sequences.
    at_rest = {n: np.array(spec["pieces"][n]["pivot"], float)[[1, 2, 0]] - move for n in busy if n in (spec.get("pieces") or {})}
    for n in sorted(busy):
        if n in at_rest and (n in posed and n not in mv or n in order):
            lines.append("part %s %s %s %s 0 1 0 0 0" % (n, parent_of(n) or "-", "spot:%d" % order.index(n) if n in order else "posed", f(*at_rest[n])))
    for title, seconds, names in plays:
        lines.append("play " + title)
        had = {}
        for p in names:
            G = {}
            for n in busy:
                q = poses[p].get(n)
                if q and n in at_rest:
                    a = np.array(q["axis"], float)[[1, 2, 0]]
                    G[n] = (np.array(q["move"], float)[[1, 2, 0]], a / max(np.linalg.norm(a), 1e-9) * q["degrees"])
            down = [G[n][0][1] for n in order if n in G]
            lift = max(0.0, -min(down)) if down else 0.0
            roll = 0.0
            if key == "kawasemi" and p in ("left", "right"):
                lift, y = 0.0, {n[-1]: G[n][0][1] for n in order if n in G and n[-2:] in ("FL", "FR")}
                roll = float(np.degrees(np.arctan2(y.get("L", 0) - y.get("R", 0), 2 * abs(spots[0][0]))))
            lines.append("key %s %s %s" % (f(0.01 if key == "vidda" and p == "run0" and had else seconds), f(lift), f(roll)))
            for n, (mvd, rot) in sorted(G.items()):
                up = parent_of(n)
                if up in G:  # (as its parent sees it)
                    pr = turn(G[up][1], np.linalg.norm(G[up][1]))
                    R = pr.T @ turn(rot, np.linalg.norm(rot))
                    mvd = pr.T @ (at_rest[n] + mvd - at_rest[up] - G[up][0]) + at_rest[up] - at_rest[n]
                    ang = np.degrees(np.arccos(np.clip((np.trace(R) - 1) / 2, -1, 1)))
                    v = np.array([R[2, 1] - R[1, 2], R[0, 2] - R[2, 0], R[1, 0] - R[0, 1]])
                    rot = v / max(np.linalg.norm(v), 1e-9) * ang if ang > 0.05 else np.zeros(3)
                old = had.get(n, np.zeros(3))
                size = np.linalg.norm(rot)
                if size > 1e-6 or np.linalg.norm(old) > 180:  # (the same way round as it was going)
                    way = rot / size if size > 1e-6 else old / np.linalg.norm(old)
                    rot = min((rot + way * 360 * k for k in range(-6, 7)), key=lambda r: np.linalg.norm(r - old) + 1e-3 * np.linalg.norm(r))
                had[n] = rot
                if np.abs(mvd).max() > 5e-4 or np.linalg.norm(rot) > 0.03:
                    lines.append("move %s %s" % (n, f(*mvd, *rot)))
    if key in OWN_STEER:
        lines.append("own steer")

    # How far a piece goes from its hinge, for how long it takes to open.
    for n in scenes:
        if n in parts and parts[n][0].P and mv[n].get("axis") is not None and np.any(mv[n]["axis"]):
            d = np.concatenate(parts[n][0].P) - mv[n]["pivot"]
            a = np.asarray(mv[n]["axis"], float)
            a = a / np.linalg.norm(a)
            lines.append("far %s %.3g" % (n, np.linalg.norm(d - np.outer(d @ a, a), axis=1).max()))

    # What is shown, in order: the pieces of a kind on the same parent together, what rides on them while they stand open.
    def rank(n):
        for i, w in enumerate((r"^door", r"^window", r"hood|bonnet", r"trunk|tailgate|liftgate|hatch", r"flap|cap", r"seat|visor|glove|blind|mirror|bench", r"locker|toolbox|lid|cover|panel|bay|drawer|tray")):
            if re.search(w, n):
                return i
        return 8 if n != "cab" else 9
    kids = {}
    for n in scenes:
        p = parent_of(n)
        while p and p not in scenes:
            p = parent_of(p) if p in mv else ""
        m = re.match(r"tray_(.*)", n)
        if m and "locker_" + m.group(1) in scenes:
            p = "locker_" + m.group(1)
        kids.setdefault(p, []).append(n)
    told = []

    def tell(p, depth):
        sets = {}
        for n in sorted(kids.get(p, []), key=rank):
            sets.setdefault(stem(n), []).append(n)
        for s, ns in sets.items():
            if all(n in told for n in ns):
                continue
            before = [x for w in FIRST.get(ns[0], []) for x in scenes if x.startswith(w) and x not in told and x != ns[0]]
            d = depth
            for x in before:
                lines.append("scene %d %s | %s" % (d, caption(stem(x)), x))
                told.append(x)
                d += 1
                tell(x, d)
            lines.append("scene %d %s | %s" % (d, caption(s), " ".join(ns)))
            told.extend(ns)
            # (what hangs on any of them, one kind at a time)
            under = [k for n in ns for k in kids.get(n, [])]
            if under:
                kids["+" + s + p] = under
                tell("+" + s + p, d + 1)
    tell("", 0)
    meshes = []
    for n, (solid, glass) in sorted(parts.items()):
        if n in wheels or rolls and n in ("track_L", "track_R"):
            continue
        for pre, mesh in (("", solid), ("glass_", glass)):
            if mesh.P:
                meshes.append((pre + (n or "body"), mesh.shifted(move).arrays()))
    meshes = C.mark_inside(meshes, ref=None)
    at = os.path.join(out_root, slug, slug + ".show")
    C.write_pack(at + ".carpack", meshes)
    open(at + ".txt", "w", encoding="utf8", newline="\n").write("# %s, from bay_by_bay/tools/make_shows.py\n" % key + "\n".join(lines) + "\n")
    return "%-34s %3d pieces, %2d scenes, %dk triangles, %.1f MB" % (slug, len([x for x in lines if x.startswith("part")]), len([x for x in lines if x.startswith("scene")]),
                                                                       sum(len(a[5]) for _, a in meshes) // 1000, os.path.getsize(at + ".carpack") / 1e6)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    for w in ("hyper", "city", "semis", "originals", "service"):
        ap.add_argument("--" + w, default="")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    only = set(filter(None, a.only.split(",")))
    jobs = [(d, k, a.out, v) for d, t in ((a.hyper, M.HYPER), (a.city, M.CITY), (a.semis, M.SEMIS), (a.originals, M.ARMY | M.MORE), (a.service, M.SERVICE)) if d for k, v in t.items() if not only or k in only]
    bad = 0
    with ProcessPoolExecutor(a.jobs) as pool:
        for job, done in [(j, pool.submit(one, j)) for j in jobs]:
            try:
                print(done.result(), flush=True)
            except Exception as e:  # noqa: BLE001 (say which, go on with the rest)
                bad += 1
                print("FAILED", job[1], repr(e), flush=True)
    sys.exit(bad > 0)
