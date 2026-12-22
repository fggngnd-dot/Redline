"""What works on a service vehicle, as rows of poses the game only has to play back.

A builder's `redline` block says how each part turns or slides, on what (parent), and which cylinder halves aim at each
other. PLANS says what one control moves and when; poses() runs that through once and writes down where every part
stands at each step, so a mast, a tipping hopper or a roll-up door is the same few lines in the game (OneOffCars.cpp).
"""
import numpy as np

STEPS = 24  # (25 poses: a roll-up door's slats follow their own 25)

# Which control moves it: the back doors' button, the two front doors, the equipment tile.
BACK, LEFT, RIGHT, GEAR = "back", "left", "right", "gear"

# key: {control: [(part, from, to, how far), ...]}. from/to: its share of the control's travel (the other way
# round: built down at work, lifted when it is not). A part may have several rows, one after another. how far: of its own travel.
PLANS = {
    "crestestate": {BACK: [("liftgate", 0, .55, 1), ("trunk", .45, 1, 1)]},  # (the window half goes up before the gate drops)
    "ambulance": {BACK: [("door_back_L", 0, .8, 1), ("door_back_R", .1, .9, 1), ("door_side", .2, 1, 1)]},
    "kennel": {BACK: [("door_back_L", 0, .9, 1), ("door_back_R", .1, 1, 1)],
               GEAR: [("kennel_%s%d" % (s, k), .06 * (k - 1), .6 + .06 * (k - 1), 1) for s in "LR" for k in range(1, 7)]},
    "livetruck": {BACK: [("door_back_L", 0, .8, 1), ("door_back_R", .1, .9, 1), ("door_side", .2, 1, 1)],
                  GEAR: [("mast_%d" % k, .09 * (7 - k), .09 * (7 - k) + .4, 1) for k in range(1, 8)] + [("mast_dish", .8, 1, .4), ("dish", 0, .8, .85), ("dish_feed", .5, 1, 1)]},
    "mailtruck": {LEFT: [("door_front_L", 0, 1, 1)], RIGHT: [("door_side", 0, 1, 1)],
                  BACK: [("door_cargo", 0, .6, 1)] + [(n, .1, 1, 1) for n in ["door_back"] + ["door_back_%d" % k for k in range(2, 8)]]},
    "melty": {LEFT: [("door_front_L", 0, 1, 1)], RIGHT: [("door_side", 0, 1, 1)], BACK: [("door_back_L", 0, .9, 1), ("door_back_R", .1, 1, 1)],
              GEAR: [("awning", 0, .7, 1), ("counter_bracket_R", .6, .8, 1), ("counter_bracket_F", .6, .8, 1), ("counter_outside", .75, 1, 1)]},
    "patcher": {BACK: [("box_lid", 0, .85, 1), ("box_lid_R", .15, 1, 1)],
                GEAR: [("arrow_board", 0, .6, 1), ("chute", .5, .8, .35), ("gate", .7, 1, 1)]},
    "plow": {BACK: [("screen_L", 0, .85, 1), ("screen_R", .15, 1, 1)],
             GEAR: [("plow_lift", 0, .6, 1), ("plow_blade", .3, .9, 1), ("wing_post", .4, 1, 1), ("wing_plow", .4, 1, 1),
                    ("wing_arm_1", .4, 1, 1), ("wing_arm_2", .4, 1, 1), ("wing_arm_3", .4, 1, 1), ("feed_gate", .8, 1, 1)]},
    "removal": {BACK: [("door_back_L", 0, .8, 1), ("door_back_R", .1, .9, 1), ("door_side", .2, 1, 1)]},
    "schoolbus": {RIGHT: [("door_entry_F", 0, 1, 1), ("door_entry_R", 0, 1, 1)], BACK: [("door_emergency", 0, 1, 1)],
                  GEAR: [("stop_arm", 0, .8, 1), ("crossing_arm", .1, 1, 1)]},
    "sweeper": {BACK: [("mast_1", 0, .45, 1), ("mast_2", .1, .55, 1), ("hopper_lift", .2, .65, 1), ("hopper_lid", .55, .8, 1), ("hopper", .65, 1, 1)],
                GEAR: [("broom_main_arm", 1, 0, 1), ("arm_side_L", 0, 1, 1), ("arm_side_R", 0, 1, 1)]},
    "vanguard": {BACK: [("locker_%s%s" % (s, n), 0, 1, 1) for s, count in (("L1", 5), ("R1", 5), ("L2", 3), ("R2", 3), ("L3", 5), ("R3", 5), ("rear", 5))
                        for n in [""] + ["_%d" % k for k in range(2, count + 1)]],
                 GEAR: [("ladder", 0, .8, 1), ("pump_door", .6, 1, 1), ("monitor_tip", .7, 1, .5)]},
    # The packer's own cycle: the blade swings back, slides down, sweeps the hopper floor forward, slides up and is home again.
    "packer": {BACK: [("latch_L", 0, .1, 1), ("latch_R", 0, .1, 1), ("tailgate", .1, .55, 1), ("eject_stage_1", .5, .8, 1), ("eject_stage_2", .6, .9, 1), ("ejector", .7, 1, 1)],
               GEAR: [("blade_2", 0, .25, 1), ("blade_1", .25, .45, 1), ("blade_2", .45, .7, -141 / 95), ("blade_1", .7, .9, -1), ("blade_2", .9, 1, 46 / 95)]},
    # A dump truck: the gate's latch, then the body on its ram; the gate hangs plumb and the load slides out over the tail.
    "ironhead_quarry_dump": {GEAR: [("gate_latch", 0, .1, 1), ("dump_body", .1, 1, 1)]},
    # A mixer: the chute unfolds, swings to the kerb and tips down over the forms; the drum pours turning the other way.
    "stonebridge_mixer_10": {GEAR: [("chute_2", 0, .4, 1), ("chute_turn", .2, .7, -.6), ("chute_1", .6, 1, .8)]},
    # A boom truck: its legs out and down on the road, then the crane off its rest, over the kerb and out.
    "liftway_40_boom": {GEAR: [("outrigger_" + c, 0, .18, 1) for c in ("FL", "FR", "RL", "RR")] + [("outrigger_jack_" + c, .16, .3, 1) for c in ("FL", "FR", "RL", "RR")]
                              + [("crane_boom_1", .3, .65, .68), ("crane_turret", .45, .85, -.28)] + [("crane_boom_%d" % k, .7, 1, .4) for k in (2, 3, 4)]},
    # A troop carrier: the canvas flap up, the tailgate down on its stays; the roof hatch open and its ring turned to the side.
    "ardent_troop_carrier": {BACK: [("canvas_flap", 0, .5, .95), ("tailgate", .3, 1, 1)],
                             GEAR: [("hatch_roof_L", 0, .6, 1), ("hatch_roof_R", .1, .7, 1), ("gun_ring", .6, 1, .3)]},
    # An armoured car: its door ram comes down level and slides out; the turret looks round to the side with its hatch up.
    "bastion_rampart": {BACK: [("door_back_L", 0, .8, 1), ("door_back_R", .1, .9, 1)],
                        GEAR: [("ram", 0, .5, 90 / 95), ("ram_extension", .5, .8, 1), ("turret", .3, 1, .25), ("hatch_roof", .3, .8, .95)]},
}
# Turns for as long as its control is out: turns a second.
SPIN = {"cone": .25, "auger_L": 1.5, "auger_R": -1.5, "spinner": 4.0, "broom_main": 2.2, "broom_side_L": 1.6, "broom_side_R": -1.6, "drum": -.2, "roller_L": -1.416, "roller_R": -1.416}
FAR = {("livetruck", GEAR), ("melty", GEAR), ("patcher", GEAR), ("plow", GEAR), ("schoolbus", GEAR), ("sweeper", BACK), ("sweeper", GEAR), ("packer", BACK), ("packer", GEAR), ("vanguard", GEAR), ("ironhead_quarry_dump", GEAR), ("stonebridge_mixer_10", GEAR), ("liftway_40_boom", GEAR), ("bastion_rampart", GEAR)}  # seen from down the street


def turn(axis, a):
    x, y, z = np.asarray(axis, float) / np.linalg.norm(axis)
    c, s = np.cos(a), np.sin(a)
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def swing(a, b):
    """The shortest turn from direction a to direction b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), float(a @ b)
    n = np.linalg.norm(v)
    return np.eye(3) if n < 1e-9 else turn(v, np.arctan2(n, c))


def quat(R):
    """(x, y, z, w) of a rotation matrix."""
    w = np.sqrt(max(0.0, 1 + R[0, 0] + R[1, 1] + R[2, 2])) / 2
    x = np.sqrt(max(0.0, 1 + R[0, 0] - R[1, 1] - R[2, 2])) / 2
    y = np.sqrt(max(0.0, 1 - R[0, 0] + R[1, 1] - R[2, 2])) / 2
    z = np.sqrt(max(0.0, 1 - R[0, 0] - R[1, 1] + R[2, 2])) / 2
    if max(x, y, z) > w:  # (past a half turn the signs need the biggest one to go by)
        if x >= y and x >= z:
            return np.array([x, (R[0, 1] + R[1, 0]) / (4 * x), (R[0, 2] + R[2, 0]) / (4 * x), (R[2, 1] - R[1, 2]) / (4 * x)])
        if y >= z:
            return np.array([(R[0, 1] + R[1, 0]) / (4 * y), y, (R[1, 2] + R[2, 1]) / (4 * y), (R[0, 2] - R[2, 0]) / (4 * y)])
        return np.array([(R[0, 2] + R[2, 0]) / (4 * z), (R[1, 2] + R[2, 1]) / (4 * z), z, (R[1, 0] - R[0, 1]) / (4 * z)])
    return np.array([np.copysign(x, R[2, 1] - R[1, 2]), np.copysign(y, R[0, 2] - R[2, 0]), np.copysign(z, R[1, 0] - R[0, 1]), w])


def with_tables(r):
    """A builder's truck's `moving`, with the table for its hoist or its chute's ram worked in: "curve" is how far a part has gone at each share of
    another's travel, and what stands on the body moves with it."""
    moving, h = {n: dict(m) for n, m in r.get("moving", {}).items()}, r.get("hoist")
    if "chute" in r:
        T = np.abs(np.asarray(r["chute"]["table"], float))
        for n, c in zip(r["chute"]["ram"], (1, 2)):
            moving[n].update(curve=[r["chute"]["lower"], (T[:, 0] / T[-1, 0]).tolist(), (T[:, c] / T[-1, c]).tolist()], motion="moves with it")
    if "crane" in r:  # its lift ram and its plumb hook go by the boom's angle; the rest rides
        T = np.abs(np.asarray(r["crane"]["table"], float))
        for n, c in (("crane_ram", 1), ("crane_ram_rod", 2), ("hook", 3), ("hook_cable", 3)):
            moving[n].update(curve=["crane_boom_1", (T[:, 0] / T[-1, 0]).tolist(), (T[:, c] / T[-1, c]).tolist()], motion="moves with it")
        moving["boom_cable_out"] = dict(parent="crane_boom_4", motion="moves with it")  # (import_vehicle.py: ropes)
        for n in ("swing_pinion", "winch_drum"):
            moving[n]["motion"] = "moves with it"
    if isinstance(r.get("tailgate"), dict) and "tailgate_stay_upper_L" in moving:  # its two folding stays go by its angle
        T = np.asarray(r["tailgate"]["table"], float)
        for c, n in ((1, "tailgate_stay_upper_"), (2, "tailgate_stay_lower_")):
            for side in "LR":
                m = moving[n + side]
                m.update(curve=["tailgate", (T[:, 0] / T[-1, 0]).tolist(), (T[:, c] / m["open"]).tolist()], motion="moves with it")
    if not h:
        return moving
    T, body = np.abs(np.asarray(h["table"], float)), h["body"]
    share = (T[:, 0] / T[-1, 0]).tolist()
    curves = {"ram_barrel": T[:, 1] / T[-1, 1], "ram_rod": T[:, 3] / T[-1, 3], **{n: T[:, 2] for n in h["stages"]}}
    curves["tailgate"] = T[:, 0] / moving["tailgate"]["open"]
    for n, c in curves.items():
        moving[n]["curve"] = [body, share, c.tolist()]
    moving["load"]["curve"] = [body, [0, .35, .85, 1], [0, 0, 1, 1]]
    for n, m in moving.items():
        if "curve" in m or m.get("parent") == body:
            m.setdefault("motion", "moves with it")
    return moving


def partner(n):
    for a, b in (("_barrel", "_rod"), ("_tube", "_rod"), ("_rod", "_barrel"), ("_rod", "_tube")):
        if n.endswith(a):
            yield n[: -len(a)] + b


def pieces(key, moving, has=None):
    """{part: control} for all that moves: what a plan names, what rides on it by its own rule, and cylinders. has: the
    parts this one was built with (a news van has a mast or a dish)."""
    moving = {n: m for n, m in moving.items() if has is None or n in has}
    out = {}
    for control, rows in PLANS.get(key, {}).items():
        out.update({n: control for n, *_ in rows if n in moving})
    grew = True
    while grew:
        grew = False
        for n, m in moving.items():
            if n in out:
                continue
            to = out.get(m["curve"][0] if "curve" in m else m.get("parent"))
            if n in SPIN and not to:
                to = GEAR
            if not to and "aims" in str(m.get("motion", "")):
                to = next((out[p] for p in partner(n) if p in out), None)
            if to and (n in SPIN or any(w in str(m.get("motion", "")) for w in ("aims", "moves with"))):
                out[n] = to
                grew = True
    return out


def poses(key, moving, at):
    """[{piece, control, far, pivot, poses: [[x, y, z, qx, qy, qz, qw], ...]}]: where each part's pivot is and how it is
    turned, shut to open. spin: [axis, turns a second], about the pivot, before that turn."""
    who = pieces(key, moving, at)
    if not who:
        return []
    when = {}
    for control, rows in PLANS[key].items():
        for n, a, b, k in rows:
            when.setdefault(n, []).append((a, b, k, control))
    P = {n: np.asarray(at[n], float) for n in moving if n in at}

    def gone(n, u, control):
        """How much of its own travel part n has made."""
        if "curve" in moving[n]:
            who, x, y = moving[n]["curve"]
            return float(np.interp(gone(who, u, control), x, y))
        ease = lambda s: float(s * s * (3 - 2 * s))
        return round(sum(k * ease(np.clip((u - a) / (b - a), 0, 1)) for a, b, k, mine in when.get(n, ()) if mine == control), 9)

    def place(n, u, control, seen=()):
        """(R, t): a point p of part n goes to R p + t with `control` at u."""
        m = moving.get(n)
        if m is None or n not in P or n in seen:
            return np.eye(3), np.zeros(3)
        R, t = place(m["parent"], u, control, seen + (n,)) if m.get("parent") in moving else (np.eye(3), np.zeros(3))
        s = gone(n, u, control)
        L, l = np.eye(3), np.zeros(3)
        if s and "track" in m:
            T = np.asarray(m["track"], float)
            row = np.array([np.interp(s * (len(T) - 1), np.arange(len(T)), T[:, c]) for c in range(4)])
            L = turn((1, 0, 0), np.radians(row[3]))
            l = P[n] + row[:3] - L @ P[n]
        elif s and "path" in m:
            Q = np.vstack([np.zeros(3), np.asarray(m["path"], float)])
            far = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(Q, axis=0), axis=1))])
            l = np.array([np.interp(s * far[-1], far, Q[:, c]) for c in range(3)])
        elif s and "slide" in m:
            l = np.asarray(m["axis"], float) * m["slide"] * s
        elif s and "open" in m:
            L = turn(m["axis"], np.radians(m["open"] * s))
            l = P[n] - L @ P[n]
        return R @ L, R @ l + t

    def aimed(n, u, control):
        other = next(p for p in partner(n) if p in moving)
        R, t = place(n, u, control)
        Q, q = place(other, u, control)
        here, there = R @ P[n] + t, Q @ P[other] + q
        S = swing(P[other] - P[n], there - here)
        return S, here - S @ P[n]

    out = []
    for n, control in who.items():
        rows = []
        for k in range(STEPS + 1):
            u = k / STEPS
            R, t = (aimed if "aims" in str(moving[n].get("motion", "")) else place)(n, u, control)
            rows.append([round(float(v), 4) for v in (*(R @ P[n] + t), *quat(R))])
        d = dict(piece="gear_" + n, control=control, far=(key, control) in FAR, pivot=[round(float(v), 4) for v in P[n]], poses=rows)
        up = moving[n].get("parent")
        while up in moving and who.get(up, control) == control:
            up = moving[up].get("parent")
        d["on"] = "gear_" + up if up in moving else "-"  # (what another control moves it with: a packer's blades on its tailgate)
        if n in SPIN:
            d["spin"] = [round(float(v), 4) for v in moving[n]["axis"]] + [SPIN[n]]
        if all(r == rows[0] for r in rows):
            d["poses"] = rows[:1]
        out.append(d)
    return out


def write(path, rows):
    """The game's .gear file: a line for each piece, then its poses."""
    with open(path, "w") as f:
        for d in rows:
            f.write("%s %s %s %d %s %s %d\n" % (d["piece"], d["on"], d["control"], d["far"], " ".join("%g" % v for v in d["pivot"]),
                                             " ".join("%g" % v for v in d.get("spin", (0, 1, 0, 0))), len(d["poses"])))
            f.writelines(" ".join("%g" % v for v in r) + "\n" for r in d["poses"])
