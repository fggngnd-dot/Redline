"""Walk-in plans (game/src/vehicles/WalkIn.h): what the inside of a vehicle you walk in offers, from its packs.

    python tools/cars/walkin.py PACKS SLUG [SLUG ...] [--out assets/walk-in] [--sheet DIR]

PACKS holds <slug>/<slug>.carpack, .near.carpack and .parts (bin/assets/vehicles, or a conversion's output).
For each vehicle it works out, in the car frame (+X left, +Y up, +Z nose):
  box       the box you walk in: inside the body's sides, ends and roof, its floor a little below the lowest
            tread inside the door (the cabin takes only triangles inside it: tools of the aircraft cabin's lesson)
  door      the way in (ENTRY below: its piece and Car::door slot) and the shut door's box (cut out of the cabin)
  outside   where to stand outside it; step: a step outside when the first tread is more than a stride up
  wheel     where to stand to take the wheel: beside and behind the driver's seat, on the floor there
  sit/bed   seats and beds: flat, upward cushions a seat's or a bed's height over the floor under them, with a
            back (a wall or a seat back) along one long side for a seat; the hips over the middle
  headroom  under STAND (1.85 m) over its floor: he walks it stooped (under STOOP, 1.6 m: low, seats only)
  doorway   the top of a caravan's doorway lower than a walker over its floor: he stoops through it
  opening   an open platform instead of a door (PLATFORM below), with `deck` floors over the main one and the
            `stairs` line up to them (F carries him along it)
  use       the pieces that open by hand (lockers, drawers, the fridge, the bed lift; usedoor: a door inside,
            cut out of the cabin and opened as the walker comes to it)
--sheet draws each plan from above over the floor (the game's own geometry) for checking by eye.
"""
import argparse
import math
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "oneoffs"))
import pack  # noqa: E402

# The way in: (piece, Car::door slot). A piece not already on that slot (a coach's door on the boot's control, a
# pickup camper's back door) is handed over to it (doorpiece).
# Ridden seated only (none now: the Duchess's front door is its driver's cab; it's boarded at the back, PLATFORM).
SEATED_ONLY = set()
# Boarded by an open platform with no door (an open-platform double-decker), with a deck over its main floor and a
# winding stair up to it (F carries him up and down it: too tight for a walker's capsule). Measured from its light
# body: the platform's open side (x 1.15..1.36, z -3.85..-3.05, floor 0.48), the treads 0.72, 0.96, 1.20 along -x at
# the back, the 1.44 landing, then 1.69..2.65 forward up the offside; its decks have 1.79 and 1.72 m of head room.
PLATFORM = {
    "alder-road-duchess": dict(slot=2, lo=(1.15, 0.48, -3.85), hi=(1.36, 2.40, -3.05), ramp=((2.10, 0.0, -3.40), (1.30, 0.48, -3.40), 0.70),
                               outside=(1.90, -3.40), deck=2.65, headroom=1.72,
                               stairs=[(0.15, 0.48, -3.62), (-0.04, 0.72, -3.75), (-0.70, 1.30, -3.80), (-0.95, 1.44, -3.80),
                                       (-0.80, 1.69, -3.50), (-0.80, 2.65, -2.62), (-0.70, 2.65, -2.40)]),
}
# The cab is apart from the living box (a pickup camper, an expedition truck): no wheel or other front seat from inside.
# (A towed one has no cab at all.)
TOWED = {"larkmoor-skylight-26", "larkmoor-dewdrop", "halloran-summit-ridge-40", "halloran-payload-28", "halloran-pop-top-10"}
CAB_APART = {"harlan-bandera-camper", "nordlund-fjell-polar-6x6", "alder-road-duchess"} | TOWED
COACHES = {"alder-road-duchess", "grassland-silverliner"}
# Built set up in camp and packed down for the road on its `camp` job control (the Pop-Top 10): the plan is the set-up
# one, its roof and tents (pieces on that control, at rest) part of the cabin; it's walked only set up (`camp`).
CAMP = {"halloran-pop-top-10"}
# Its ceiling inside, where the top of its body isn't (a polar crawler's or a moon rover's roof rack, mast and lamps
# over it: measured from the light body's downward faces over the floor); an open troop bay's sky.
ROOF = {"boreas-longnight": 2.85, "selene-rover": 2.85, "boreas-coach": 1.90, "corvane-m-half": 3.20}
# Seats and beds placed by hand, where cushions read wrongly (a snow coach's side benches and a half-track's troop
# benches read as beds; a crawler's bunks over each other): (kind, name, x, y, z, yaw) in the car frame, from the
# file's seat points and its bunks' own faces. They take the place of what the cushions found.
SPOTS = {
    "boreas-longnight": [("bed", "lower_bunk", 0.85, 1.77, -2.10, 180), ("bed", "upper_bunk", 0.67, 2.31, -2.10, 180)],
    "selene-rover": [("sit", "front_seat", -0.43, 1.70, 1.02, 0), ("bed", "bunk", -0.66, 2.55, -0.35, 180)],
    "boreas-coach": [("sit", "front_seat", -0.42, 0.98, 1.12, 0)]
    + [("sit", "side%d_%s" % (i, s), y, 0.83, x + 0.044, -90 if y > 0 else 90)
       for i, x in enumerate((0.33, 0.0, -0.33)) for s, y in (("L", 0.62), ("R", -0.62))]
    + [("sit", "rear%d" % i, y, 0.83, -0.80 + 0.044, 0) for i, y in enumerate((0.56, 0.0, -0.56))],
    "corvane-m-half": [("sit", "front_seat", -0.60, 1.33, 0.37, 0)]
    + [("sit", "troop%d_%s" % (i, s), y, 1.47, x + 0.042, -90 if y > 0 else 90)
       for i, x in enumerate((-1.0, -1.5, -2.0, -2.5)) for s, y in (("L", 0.73), ("R", -0.73))],
}
ENTRY = {
    "halloran-brightwater-34": ("door_front_R", 1), "halloran-brightwater-74": ("door_front_R", 1),
    "ostrander-meridienne-45": ("door_front_R", 1), "ostrander-nocturne": ("door_front_R", 1),
    "redfield-pathway-26": ("door_front_R", 1), "redfield-house-car": ("door_front_R", 1),
    "halloran-cresthaven-31": ("door_rear_R", 3), "halloran-second-bell": ("door_front_R", 1),
    "harlan-nomad-hightop": ("door_rear_R", 3), "hollweg-fernweh-4x4": ("door_rear_R", 3),
    "lindau-wander-e": ("door_rear_R", 3), "lindau-wander": ("door_rear_R", 3),
    "boreas-longnight": ("rear_door", 3), "selene-rover": ("side_hatch", 2), "corvane-m-half": ("rear_door", 3),
    "boreas-coach": ("door_R", 1),
    "minato-hako-camper": ("door_rear_R", 3), "nordlund-fjell-polar-6x6": ("door_rear_L", 2),
    "harlan-bandera-camper": ("trunk", 3),
    "alder-road-duchess": ("door_front_R", 1), "grassland-silverliner": ("entry_door", 1),
    "larkmoor-skylight-26": ("door_front_R", 1), "halloran-summit-ridge-40": ("door_front_R", 1),
    "halloran-payload-28": ("door_front_R", 1), "halloran-pop-top-10": ("door_front_R", 1),
    "larkmoor-dewdrop": ("door_front_R", 1),
    # The military set's carriers: through the door in the back ramp (the ramp stays up), or the Bobr's side door.
    "corvane-palisade-8x8": ("ramp_door", 3), "ardent-portage": ("ramp_door", 3), "ardent-sabreur": ("ramp_door", 3),
    "severnik-bobr": ("door_lower_L", 0),
    "corvane-bastille": ("door_rear", 3),
}
# The Bastille's decks (its own file, tools bas_geo.py: the main deck's floor 3.15, the keep's 5.33 through the main
# roof), and the ship's stair between them: from its foot on the main deck aft up into the keep (car frame).
FORTRESS = {"corvane-bastille": dict(main=3.15, deck=5.33, stairs=[(0.0, 3.15, -1.30), (0.0, 5.33, -2.99), (0.0, 5.33, -3.25)],
                                     # (the ladder down its stern wall, z -10.2; the step 3.17 up, to the door at -9.0)
                                     ladder=[(0.0, 0.0, -10.55), (0.0, 3.20, -10.55), (0.0, 3.17, -10.0)],
                                     # (its driving cab's front wall: the glacis slopes down past it, no floor)
                                     front=7.6)}
# (Their troop bays are behind the driver's and the engine's bulkheads: no wheel from inside.)
MILITARY = {"corvane-palisade-8x8", "ardent-portage", "ardent-sabreur", "severnik-bobr"}
CAB_APART |= MILITARY
TROOP = re.compile(r"^seat_(left|right|front_left|front_right)(_\d+)?$")
# Pieces that open by hand, by name; doors inside you walk through.
USE = re.compile(r"^(?!slide_(?!locker))(?!.*(hatch|vent|skylight)).*(locker|drawer|fridge|oven|wardrobe|pantry|cupboard|cabinet|vanity_door|sink_door|laundry|toilet_lid|bed_lift|tv_drop|dresser)")
INSIDE_DOOR = re.compile(r"^(bath_door|bedroom_door|half_bath_door|rear_bath_door|cab_door|toilet_door|shower_door|door_cab|door_gun_deck|door_machinery)$")
WORDS = {"fridge_door": "the fridge", "oven_door": "the oven", "bed_lift": "the bed (storage under it)", "tv_drop": "the TV",
         "toilet_lid": "the toilet lid", "rear_toilet_lid": "the toilet lid", "wardrobe_door": "the wardrobe",
         "pantry_door": "the pantry", "sink_door": "the cupboard under the sink", "galley_locker": "the galley locker",
         "cutlery_drawer": "the cutlery drawer", "dresser_drawer": "the dresser drawer", "laundry_door": "the laundry cupboard",
         "vanity_door": "the vanity", "bath_vanity_door": "the vanity", "slide_locker": "the locker", "dinette_locker": "the locker under the seat"}
STAND = 1.85  # m of head room to stand up in (else he stoops, Player::setHeadroom)
STOOP = 1.60  # m of head room to walk in stooped (else the inside is "low": in and out of its seats only)


def tris(m):
    P, N, C, M, U, T = m
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    # (A big triangle, a machine's cabin floor in two halves, is cut in four until no edge is over 0.4 m: what's
    # under a point goes by triangle centres.)
    for _ in range(5):
        e = np.maximum(np.maximum(np.linalg.norm(b - a, axis=1), np.linalg.norm(c - b, axis=1)), np.linalg.norm(a - c, axis=1))
        big = e > 0.4
        if not big.any():
            break
        A, B, C = a[big], b[big], c[big]
        ab, bc, ca = (A + B) / 2, (B + C) / 2, (C + A) / 2
        a = np.concatenate([a[~big], A, ab, ca, ab])
        b = np.concatenate([b[~big], ab, B, bc, bc])
        c = np.concatenate([c[~big], ca, bc, C, ca])
    f = np.cross(b - a, c - a)
    ar = np.linalg.norm(f, axis=1) / 2
    n = f / np.maximum(2 * ar[:, None], 1e-12)
    return (a + b + c) / 3, n, ar


def parts_of(path):
    pieces, seats = {}, {}
    for line in open(path):
        w = line.split()
        if not w:
            continue
        if w[0] == "piece":
            pieces[w[1]] = {"parent": w[2], "driver": w[3]}
        elif w[0] == "seat":
            seats[w[1]] = np.array([float(x) for x in w[2:5]])
        elif w[0] == "size":
            size = np.array([float(x) for x in w[1:4]])
    return pieces, seats, size


class Floor:
    """Upward faces of the light body (the floor, treads, cushions, the bed), for heights under a point."""

    def __init__(self, cen, n, ar):
        up = n[:, 1] > 0.85
        self.c, self.a = cen[up], ar[up]

    def under(self, x, z, below, r=0.18, above=-9.0):
        s = (np.abs(self.c[:, 0] - x) < r) & (np.abs(self.c[:, 2] - z) < r) & (self.c[:, 1] < below) & (self.c[:, 1] > above)
        return float(self.c[s, 1].max()) if s.any() else None


def cushions(cen, n, ar, floor, lo, hi, kind):
    """Flat, upward patches a seat's (or a bed's) height over the floor under them: (centre, size, axis)."""
    up = (n[:, 1] > 0.9) & np.all(cen > lo, 1) & np.all(cen < hi, 1)
    c, a = cen[up], ar[up]
    g = 0.1
    cells = {}
    for p, w in zip(c, a):
        k = (int(math.floor(p[0] / g)), int(math.floor(p[2] / g)))
        if k not in cells or abs(cells[k][0] - p[1]) > 0.04 and p[1] > cells[k][0]:
            cells[k] = [p[1], w]
        elif abs(cells[k][0] - p[1]) <= 0.04:
            cells[k][1] += w
    out, seen = [], set()
    for k in cells:
        if k in seen:
            continue
        y0 = cells[k][0]
        stack, comp = [k], []
        seen.add(k)
        while stack:
            q = stack.pop()
            comp.append(q)
            for d in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                r = (q[0] + d[0], q[1] + d[1])
                if r in cells and r not in seen and abs(cells[r][0] - y0) < 0.05:
                    seen.add(r)
                    stack.append(r)
        xs = np.array([q[0] for q in comp]) * g + g / 2
        zs = np.array([q[1] for q in comp]) * g + g / 2
        sx, sz = xs.max() - xs.min() + g, zs.max() - zs.min() + g
        cx, cz = (xs.max() + xs.min()) / 2, (zs.max() + zs.min()) / 2
        fl = floor.under(cx, cz, y0 - 0.25, r=0.6)
        if os.environ.get("WALKIN_DEBUG") == kind and len(comp) * g * g > 0.1:
            print("   patch y %.2f at %.2f %.2f size %.2f x %.2f area %.2f floor %s" % (y0, cx, cz, sx, sz, len(comp) * g * g, fl))
        if fl is None:
            continue
        h = y0 - fl
        area = len(comp) * g * g
        if kind == "coach" and 0.2 <= h <= 0.6 and min(sx, sz) >= 0.15 and max(sx, sz) >= 0.35 and area >= 0.09:
            out.append((np.array([cx, y0, cz]), (sx, sz), h, fl))
        if kind == "sit" and 0.36 <= h <= 0.6 and min(sx, sz) >= 0.38 and area >= 0.2:
            out.append((np.array([cx, y0, cz]), (sx, sz), h, fl))
        # (Pillows and a turned-back cover leave less of a mattress flat than its size: a twin bed shows ~0.9 x 1.4.
        # A table is about as high as a bed is over the floor under it, but never that big and that low.)
        table = 0.66 < h < 0.82 and area < 1.2
        if kind == "bed" and 0.2 <= h <= 1.9 and min(sx, sz) >= 0.7 and max(sx, sz) >= 1.3 and area >= 0.7 and not table:
            out.append((np.array([cx, y0, cz]), (sx, sz), h, fl))
    return out


def plan(packs, slug):
    L = pack.read(os.path.join(packs, slug, slug + ".carpack"))
    Nr = pack.read(os.path.join(packs, slug, slug + ".near.carpack"))
    pieces, seats, size = parts_of(os.path.join(packs, slug, slug + ".parts"))
    # The light body, and the pieces cut out of it that stand still here (a slide-out room shut: lp1:<piece>):
    # the game's cabin is made of the same.
    still = ("fixed", "work:camp") if slug in CAMP else ("fixed",)
    body = [L["body"]] + [m for k, m in L.items() if k.startswith("lp1:") and pieces.get(k[4:], {}).get("driver") in still]
    got = [tris(m) for m in body]
    cen, n, ar = (np.concatenate([g[i] for g in got]) for i in range(3))
    P = np.concatenate([m[0] for m in body])
    floor = Floor(cen, n, ar)
    half = np.maximum(np.abs(P.min(0)), np.abs(P.max(0)))
    piece, slot = ENTRY[slug]
    # (A coach's door can fold in two leaves: the second is <piece>_2, and the doorway spans both.)
    leaves = [piece] + [piece + "_2"] * (piece + "_2" in Nr)
    dp = np.concatenate([Nr[k][0] for k in leaves])
    dlo, dhi = dp.min(0), dp.max(0)
    side = 1.0 if (dlo[0] + dhi[0]) > 0 else -1.0
    sideDoor = abs((dlo[0] + dhi[0]) / 2) > half[0] * 0.6
    mid = (dlo + dhi) / 2
    # The treads inside the doorway: the lowest one is how high the first stride is.
    # (Upward faces just inside the doorway, between knee height off the ground and the main floor: the lowest
    # level with any area is the first tread.)
    if sideDoor:
        xa, xb = sorted([mid[0], mid[0] - side * 0.6])
        za, zb = dlo[2], dhi[2]
    else:  # a back door (a pickup camper's)
        xa, xb = dlo[0], dhi[0]
        za, zb = dhi[2], dhi[2] + 0.6
    s_ = (n[:, 1] > 0.85) & (cen[:, 0] > xa) & (cen[:, 0] < xb) & (cen[:, 2] > za) & (cen[:, 2] < zb) & (cen[:, 1] > 0.15)
    levels = {}
    for y, w in zip(np.round(cen[s_, 1], 2), ar[s_]):
        levels[y] = levels.get(y, 0.0) + w
    sill = min([y for y, w in levels.items() if w > 0.02] or [dlo[1]])
    # The main floor: the level with the most upward area down its middle (the aisle; a coach's rows of seat
    # cushions outweigh its floor across the whole width).
    # cushions outweigh its floor across the whole width), or across its width if that's lower (an island).
    def biggest(width):
        up = (n[:, 1] > 0.9) & (np.abs(cen[:, 0]) < width) & (cen[:, 1] > 0.25) & (cen[:, 1] < 2.0)
        areas = {}
        for y, w in zip(np.round(cen[up, 1], 2), ar[up]):
            areas[y] = areas.get(y, 0.0) + w
        return max(areas, key=areas.get)
    main = min(biggest(0.35), biggest(half[0] - 0.3)) if slug not in FORTRESS else FORTRESS[slug]["main"]
    roof = ROOF.get(slug, float(np.percentile(P[:, 1], 99.5)) - 0.12)
    lo = np.array([-half[0] + 0.12, min(sill, main) - 0.25, -half[2] + 0.12])
    plat = PLATFORM.get(slug)
    if plat:
        lo[1] = min(main, plat["lo"][1]) - 0.11
    hi = np.array([half[0] - 0.12, roof, half[2] - 0.12])
    if slug in TOWED:
        # (A caravan's bounds reach out over its drawbar to the coupler: the box ends at its body's front wall.)
        walls = L["body"][0][L["body"][0][:, 1] > main + 0.4]
        hi[2] = min(hi[2], float(walls[:, 2].max()) - 0.12)
    if slug in MILITARY:
        # (A carrier's troop bay: from its back door to just in front of its foremost troop seat; the driver's and
        # the engine's compartments ahead of the bulkhead aren't walked.)
        troop = [v for k, v in seats.items() if TROOP.match(k)]
        hi[2] = min(hi[2], max(v[2] for v in troop) + 0.45)
        # Its roof is the bay's own, over its aisle (not the commander's cupola or a turret ahead of it).
        bay = P[(P[:, 2] > lo[2]) & (P[:, 2] < hi[2]) & (np.abs(P[:, 0]) < 0.5) & (P[:, 1] > main + 1.2)]
        if len(bay):
            roof = min(roof, float(np.percentile(bay[:, 1], 10.0)))
            hi[1] = roof
    # Lower than a walker but more than a deep stoop: he walks it stooped (headroom); lower still: seats only.
    low = roof - main < STOOP or slug in SEATED_ONLY
    L1 = [f"# {slug}: tools/cars/walkin.py (car frame, metres)"]
    if slug in FORTRESS and "front" in FORTRESS[slug]:
        hi[2] = min(hi[2], FORTRESS[slug]["front"])
    L1.append("box %.3f %.3f %.3f %.3f %.3f %.3f" % (*lo, *hi))
    L1.append("floor %.3f" % main)
    if slug in CAMP:
        L1.append("camp")
    if low:
        L1.append("low")
    elif roof - main < STAND and not plat:
        L1.append("headroom %.3f" % (roof - main))
    if plat:
        L1.append("door %d %.3f %.3f %.3f %.3f %.3f %.3f" % (plat["slot"], *plat["lo"], *plat["hi"]))
        L1.append("opening")
        L1.append("headroom %.3f" % plat["headroom"])
        foot, top, width = plat["ramp"]
        L1.append("ramp %.3f %.3f %.3f %.3f %.3f %.3f %.3f" % (*foot, *top, width))
        L1.append("outside %.3f 0 %.3f" % plat["outside"])
        L1.append("nowheel")
        L1.append("deck %.3f" % plat["deck"])
        L1.append("stairs " + " ".join("%.3f %.3f %.3f" % p for p in plat["stairs"]))
        leaves = []
    else:
        L1.append("door %d %.3f %.3f %.3f %.3f %.3f %.3f" % (slot, *dlo, *dhi))
    if slug in FORTRESS:
        L1.append("deck %.3f" % FORTRESS[slug]["deck"])
        L1.append("stairs " + " ".join("%.3f %.3f %.3f" % p for p in FORTRESS[slug]["stairs"]))
    for k in leaves:
        if pieces.get(k, {}).get("driver", "") != "door%d" % slot:
            L1.append("doorpiece " + k)
    if sideDoor:
        out = np.array([dlo[0] if side < 0 else dhi[0], 0.0, mid[2]]) + np.array([side * 0.6, 0, 0])
        stepAt = np.array([(dlo[0] if side < 0 else dhi[0]) + side * 0.2, sill * 0.5, mid[2]])
    else:
        out = np.array([mid[0], 0.0, dlo[2] - 0.7])
        stepAt = np.array([mid[0], sill * 0.5, dlo[2] - 0.2])
    # The threshold: the highest level with any area in the door's own footprint, up to just over its bottom edge.
    if sideDoor:
        fa, fb = sorted([(dlo[0] if side < 0 else dhi[0]), mid[0] - side * 0.25])
        t_ = (n[:, 1] > 0.85) & (cen[:, 0] > fa - 0.03) & (cen[:, 0] < fb) & (cen[:, 2] > dlo[2]) & (cen[:, 2] < dhi[2])
    else:
        t_ = (n[:, 1] > 0.85) & (cen[:, 0] > dlo[0]) & (cen[:, 0] < dhi[0]) & (cen[:, 2] > dhi[2] - 0.05) & (cen[:, 2] < dhi[2] + 0.3)
    t_ &= (cen[:, 1] > 0.1) & (cen[:, 1] < dlo[1] + 0.08)
    thresh = float(cen[t_, 1].max()) if t_.any() else sill
    if slug in FORTRESS and "ladder" in FORTRESS[slug]:
        # Its door opens off a step at its stern, over a wall too tall for a ramp: up the ladder on that wall
        # (foot outside on the ground, up its rungs, over onto the step).
        lad = FORTRESS[slug]["ladder"]
        L1.append("ladder " + " ".join("%.3f %.3f %.3f" % p for p in lad))
        out = np.array([lad[0][0], 0.0, lad[0][2] - 0.35])
    elif thresh > 0.4 and not plat:
        # A ramp felt only by walkers from the ground outside up to the threshold, no steeper than ~35 degrees.
        run = max(0.8, thresh / 0.7)
        if sideDoor:
            edge = dlo[0] if side < 0 else dhi[0]
            top = np.array([edge - side * 0.04, thresh, mid[2]])
            foot = np.array([edge + side * run, 0.0, mid[2]])
            width = dhi[2] - dlo[2]
        else:
            top = np.array([mid[0], thresh, dhi[2] + 0.04])
            foot = np.array([mid[0], 0.0, dhi[2] - run])
            width = dhi[0] - dlo[0]
        L1.append("ramp %.3f %.3f %.3f %.3f %.3f %.3f %.3f" % (*foot, *top, width))
        out = foot + (foot - top) * np.array([1, 0, 1]) / max(np.linalg.norm((foot - top)[[0, 2]]), 1e-6) * 0.4
    # A door less than a walker's height over its threshold: he ducks through it with F instead.
    if dhi[1] + 0.3 - max(thresh, dlo[1] - 0.3) < 1.85 and not plat:
        L1.append("duck")
    # A caravan's door piece is its whole doorway (no frame round it): one lower than a walker, he stoops
    # through it.
    elif slug in TOWED and dhi[1] - max(thresh, main) < STAND:
        L1.append("doorway %.3f" % dhi[1])
    if not plat:
        L1.append("outside %.3f 0 %.3f" % (out[0], out[2]))
    # Where to stand to take the wheel: inboard of the seat and a little behind it, on the floor there.
    sd = seats.get("seat_driver")
    if slug in CAB_APART and not plat:
        L1.append("nowheel")
    if sd is not None and slug not in CAB_APART:
        wx, wz = sd[0] * 0.4, sd[2] - 0.6
        wy = floor.under(wx, wz, sd[1] - 0.2, r=0.25) or main
        L1.append("wheel %.3f %.3f %.3f" % (wx, wy, wz))
    spots = []
    # The other front seat, where there is one.
    if "seat_front" in seats and slug not in CAB_APART:
        s = seats["seat_front"]
        spots.append(("sit", "front_seat", s - np.array([0, 0.62, 0.08]), 0.0))
    if slug in FORTRESS:
        # Its crew's seats on the main deck are the file's own (the cab's second driver, the radio and the navigator);
        # the turret's and the towers' turn with their guns, and the rest are stations stood at.
        for k in ("seat_driver_right", "seat_radio", "seat_navigator"):
            if k in seats:
                spots.append(("sit", k[5:], seats[k], 0.0))
    if slug in MILITARY:
        # Its troop seats are the file's own (benches facing each other down the bay): their hips, facing in.
        for k, v in sorted(seats.items()):
            if TROOP.match(k):
                spots.append(("sit", k[5:], v, -90.0 if v[0] > 0 else 90.0))
    behind = (sd[2] - 0.6) if sd is not None else hi[2]
    clo, chi = lo + np.array([0, 0.25, 0]), np.array([hi[0], hi[1] - 0.3, behind])
    taken = []
    for c, (sx, sz), h, fl in sorted(cushions(cen, n, ar, floor, clo, chi, "bed") if slug not in MILITARY | set(FORTRESS) else [], key=lambda t: -t[1][0] * t[1][1]):
        if any(np.linalg.norm((c - t)[[0, 2]]) < 1.0 for t in taken):
            continue
        taken.append(c)
        along = "x" if sx > sz else "z"
        # Head toward the end nearer a wall (the vehicle's side for one lying across, its back for one along it).
        if along == "x":
            yaw = -90.0 if c[0] < 0 else 90.0
        else:
            yaw = 180.0 if c[2] < 0 else 0.0
        top = floor.under(c[0], c[2], c[1] + 0.5, r=0.3) or c[1]
        spots.append(("bed", "bed%d" % len(taken), np.array([c[0], top + 0.12, c[2]]), yaw))
    seatsFound = 0
    coach = slug in COACHES
    found = cushions(cen, n, ar, floor, clo, chi, "coach" if coach else "sit") if slug not in MILITARY | set(FORTRESS) else []
    if coach:
        # A coach's double seats: one place each side of the pair's middle.
        pairs = []
        for c, (sx, sz), h, fl in found:
            if sx >= 0.7:
                for dx in (-sx / 4, sx / 4):
                    pairs.append((c + np.array([dx, 0, 0]), (sx / 2, sz), h, fl))
            else:
                pairs.append((c, (sx, sz), h, fl))
        found = pairs
    backs = sorted(k for k in Nr if k.startswith("seat_back_")) if coach else []
    if backs:
        # Its seat backs are pieces of their own (they recline): two places in front of each pair's back.
        for k in backs:
            m = Nr[k][0]
            a_, b_ = m.min(0), m.max(0)
            for x in (a_[0] + (b_[0] - a_[0]) * 0.25, a_[0] + (b_[0] - a_[0]) * 0.75):
                z = b_[2] + 0.22
                y = floor.under(x, z, a_[1] + 0.3, r=0.12)
                if y is None:
                    continue
                seatsFound += 1
                spots.append(("sit", "seat%d" % seatsFound, np.array([x, y + 0.08, z]), 0.0))
        found = []
    for c, (sx, sz), h, fl in sorted(found, key=lambda t: -t[1][0] * t[1][1]):
        if any(np.linalg.norm((c - t)[[0, 2]]) < (0.35 if coach else 0.9) for t in taken):
            continue
        if coach:
            # (A coach's seats all face its nose.)
            taken.append(c)
            seatsFound += 1
            spots.append(("sit", "seat%d" % seatsFound, c + np.array([0, 0.08, 0.05]), 0.0))
            if seatsFound >= 80:
                break
            continue
        # The back: the side of the cushion with something standing up behind it to ~0.4 m over the cushion.
        best, yaw = 0.0, None
        for ang, d in ((0.0, np.array([0, 0, -1])), (180.0, np.array([0, 0, 1])), (90.0, np.array([-1, 0, 0])), (-90.0, np.array([1, 0, 0]))):
            reach = (sz if d[2] else sx) / 2 + 0.12
            q = c + d * reach
            s = (np.abs(cen[:, 0] - q[0]) < 0.25 + 0.5 * abs(d[2]) * sx) & (np.abs(cen[:, 2] - q[2]) < 0.25 + 0.5 * abs(d[0]) * sz) & \
                (cen[:, 1] > c[1] + 0.15) & (cen[:, 1] < c[1] + 0.7) & (np.abs(n[:, 1]) < 0.5)
            w = ar[s].sum()
            if w > best:
                best, yaw = w, ang
        if yaw is None or best < 0.05:
            continue
        taken.append(c)
        seatsFound += 1
        f = np.array([math.sin(math.radians(yaw)), 0, math.cos(math.radians(yaw))])
        spots.append(("sit", "seat%d" % seatsFound, c + np.array([0, 0.08, 0]) + f * 0.05, yaw))
        if seatsFound >= (80 if coach else 12):
            break
    if low and not spots and slug not in MILITARY:
        # A teardrop: its whole floor is the mattress (no cushion over a floor under it): lie on its middle, the head
        # toward the end nearer the nose (the galley's at the back).
        spots.append(("bed", "bed1", np.array([0.0, main + 0.12, (lo[2] + hi[2]) / 2]), 0.0))
    if slug in SPOTS:
        spots = [(k, nm, np.array([x, y, z]), yaw) for k, nm, x, y, z, yaw in SPOTS[slug]]
    for kind, name, at, yaw in spots:
        if plat and at[1] < main + 0.3:
            continue  # (under the platform's stair: not a seat)
        L1.append("%s %s %.3f %.3f %.3f %.0f" % (kind, name, *at, yaw))
    for name, p in pieces.items():
        if p["driver"] != "fixed" or name not in Nr:
            continue
        m = Nr[name][0]
        a, b = m.min(0), m.max(0)
        if INSIDE_DOOR.match(name):
            L1.append("usedoor %s %.3f %.3f %.3f %.3f %.3f %.3f" % (name, *a, *b))
        elif USE.search(name):
            L1.append("use %s %.3f %.3f %.3f %.3f %.3f %.3f %s" % (name, *a, *b, WORDS.get(name, "")))
    info = dict(lo=lo, hi=hi, door=(dlo, dhi), out=out, spots=spots, main=main, roof=roof, sill=sill, low=low, cen=cen, n=n)
    return "\n".join(L1) + "\n", info


def sheet(path, slug, info):
    from PIL import Image, ImageDraw
    lo, hi = info["lo"], info["hi"]
    s = 60
    W, H = int((hi[0] - lo[0] + 2) * s), int((hi[2] - lo[2] + 2) * s)
    im = Image.new("RGB", (W, H), (20, 20, 24))
    d = ImageDraw.Draw(im)
    X = lambda x: int((hi[0] + 1 - x) * s)  # left (+x) drawn on the left looking down from above, nose up
    Z = lambda z: int((hi[2] + 1 - z) * s)
    cen, n = info["cen"], info["n"]
    sel = (n[:, 1] > 0.85) & np.all(cen > lo, 1) & np.all(cen < hi, 1)
    for p in cen[sel]:
        v = int(np.clip((p[1] - info["main"] + 0.3) * 120, 30, 255))
        d.point((X(p[0]), Z(p[2])), fill=(v, v, v))
    d.rectangle([X(hi[0]), Z(hi[2]), X(lo[0]), Z(lo[2])], outline=(90, 90, 200))
    a, b = info["door"]
    d.rectangle([X(b[0]), Z(b[2]), X(a[0]), Z(a[2])], outline=(255, 200, 0), width=3)
    for kind, name, at, yaw in info["spots"]:
        col = (80, 220, 120) if kind == "sit" else (230, 90, 200)
        r = 8 if kind == "sit" else 14
        d.ellipse([X(at[0]) - r, Z(at[2]) - r, X(at[0]) + r, Z(at[2]) + r], outline=col, width=3)
        e = (at[0] + math.sin(math.radians(yaw)) * 0.4, at[2] + math.cos(math.radians(yaw)) * 0.4)
        d.line([X(at[0]), Z(at[2]), X(e[0]), Z(e[1])], fill=col, width=3)
    d.text((6, 6), "%s  floor %.2f  roof %.2f  sill %.2f%s" % (slug, info["main"], info["roof"], info["sill"], "  LOW" if info["low"] else ""), fill=(255, 255, 255))
    im.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("packs")
    ap.add_argument("slugs", nargs="+")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "walk-in"))
    ap.add_argument("--sheet")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    for slug in a.slugs:
        text, info = plan(a.packs, slug)
        open(os.path.join(a.out, slug + ".walk"), "w").write(text)
        if a.sheet:
            os.makedirs(a.sheet, exist_ok=True)
            sheet(os.path.join(a.sheet, slug + ".png"), slug, info)
        print(slug, "low" if info["low"] else "", "%d spots" % len(info["spots"]), "floor %.2f roof %.2f sill %.2f" % (info["main"], info["roof"], info["sill"]))


if __name__ == "__main__":
    main()
