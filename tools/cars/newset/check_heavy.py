#!/usr/bin/env python3
"""check.py for the heavy trucks and trailers (heavy.py makes their packs): the same pack sanity, then

  - every real axle's tyres (twins as two tyres), steered lock to lock on a steer axle, from full droop (against
    the arch outboard of the tyre only) up to full bump, against the full body with everything shut. Only the
    tyre's rubber counts (between the rim and the tread): hubs, drums and axle ends live inside the rim.
  - every door, lid and job piece swung or slid through its travel against the body (points within ~4 mm,
    away from its own hinge line).

    python3 tools/cars/newset/check_heavy.py freightlurker-roadhog-590 great-drain-everlast-53-dry-van ...
Needs only numpy.
"""
import math
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from check import read, sane, parts, rot, touches, REPO, pack_folder  # noqa: E402

# Pieces that ride with the wheels or the steering, so never count against a tyre.
WITH_WHEEL = re.compile(r"^(glass_)?(wheel_|brake_|knuckle_|arm_upper_|arm_lower_|drag_link|tie_rod|track_rod|arm_tie_rod|arm_drag_link|suspension_|lift_axle|axle_bags|tandem|steer_rear|arm_tie|arm_steer_ram)")
DROOP = 0.09  # the files' droop on every axle (unless the .parts gives its own: a "droop" line)
CLIP_MM = 6.0
STEER_BUMP = 0.05  # how far up a steered tyre is tried


def axles_of(slug):
    out = []
    kingpin, knuckles = 0.0, {}
    lines = open(os.path.join(pack_folder(slug), slug + ".parts")).read().splitlines()
    for line in lines:
        w = line.split()
        if w and w[0] == "kingpin":
            kingpin = float(w[1])
        if len(w) > 6 and w[0] == "piece" and w[1].startswith("knuckle_") and w[1].endswith("L"):
            knuckles[w[1][8:-1]] = float(w[4])
    for line in lines:
        w = line.split()
        if w and w[0] == "axle":
            name = w[1]
            z, track, R, width, twin, spacing, lock = map(float, w[2:9])
            lift = int(w[10])
            # How far inboard of the wheel's centre it steers about (the game draws it swung round that pin).
            inset = kingpin if name == "F" else (0.5 * track - knuckles[name]) if name in knuckles and lock > 0 else 0.0
            out.append(dict(name=name, z=z, track=track, R=R, w=width, twin=bool(int(twin)), spacing=spacing, lock=lock, lift=lift,
                            inset=inset))
    return out


def tyre_sweep(P, ax, bump, rim, beams=None, droop=DROOP):
    """Deepest point (mm) of P inside this axle's tyres, and a note. `beams`: the axle beams (wheel:axle_*), which
    ride up and down with the tyres but don't steer: tried with them at rest only (where they stay with a tyre
    that bumps or droops)."""
    worst, note = 0.0, ""
    R, w = ax["R"], ax["w"]
    rubber_in = rim + 0.03
    for side in (1.0, -1.0):
        cx = side * ax["track"] * 0.5
        span = (ax["spacing"] + w) if ax["twin"] else w
        box = lambda Q: Q[(np.abs(Q[:, 0] - cx) < span + R) & (np.abs(Q[:, 2] - ax["z"]) < 1.6 * R) & (Q[:, 1] < 2.0 * R + bump + 0.05)]  # noqa: E731
        near = box(P)
        rest = np.concatenate([near, box(beams)]) if beams is not None and len(beams) else near
        if not len(rest):
            continue
        outboard = near[side * near[:, 0] > side * cx]
        lock = math.radians(ax["lock"])
        # Steered lock to lock at rest and pushed up 5 cm (a wheel at full lock is rarely at full bump too: the
        # handoff's own check, check_wheel_room.py, does the same); at full bump, within a third of the lock.
        for lift, pts in ((-droop, outboard), (0.0, rest), (min(bump, STEER_BUMP), near), (bump, near)):
            if not len(pts):
                continue
            reach = lock if lift <= STEER_BUMP else lock / 3.0
            for a in (np.linspace(-reach, reach, 9) if lock > 0 and lift >= 0 else [0.0]):
                # (Steered about its kingpin, ax["inset"] inboard: the points turned about the pin, seen from the wheel.)
                k = side * ax.get("inset", 0.0)
                q = pts - np.array([cx - k, R + lift, ax["z"]])
                c, s_ = math.cos(a), math.sin(a)
                x = q[:, 0] * c - q[:, 2] * s_ - k
                z = q[:, 0] * s_ + q[:, 2] * c
                rad = np.hypot(q[:, 1], z)
                band = (rad < R) & (rad > rubber_in)
                for off in ((-ax["spacing"] * 0.5, ax["spacing"] * 0.5) if ax["twin"] else (0.0,)):
                    inside = band & (np.abs(x - off) < w * 0.5)
                    if np.any(inside):
                        depth = np.minimum(R - rad[inside], w * 0.5 - np.abs(x[inside] - off)).max() * 1000
                        if depth > worst:
                            worst = depth
                            note = "axle %s %s clips %.0f mm (steer %.0f, lift %.0f mm)" % (
                                ax["name"], "left" if side > 0 else "right", depth, math.degrees(a), lift * 1000)
    return worst, note


def main(argv):
    bad = 0
    for slug in argv:
        folder = pack_folder(slug)
        near, light = read(os.path.join(folder, slug + ".near.carpack")), read(os.path.join(folder, slug + ".carpack"))
        problems = []
        for which, pack in (("near", near), ("light", light)):
            for nm, m in pack.items():
                problems += ["%s %s: %s" % (which, nm, b) for b in sane(nm, m)]
        spec = parts(slug)
        bump = spec["travel"][0]
        rim = spec["tyre"][2]
        beam = lambda nm: spec["pieces"].get(nm, {}).get("driver", "").startswith("wheel:axle")  # noqa: E731
        body = np.concatenate([m["P"] for nm, m in near.items() if not WITH_WHEEL.match(nm) and not beam(nm)])
        beams = [m["P"] for nm, m in near.items() if not WITH_WHEEL.match(nm) and beam(nm)]
        beams = np.concatenate(beams) if beams else None
        clips = []
        deepest = 0.0
        for ax in axles_of(slug):
            # (a back axle on its own tyre size: its own rim)
            own = spec["tyre_rear"][2] if ax["name"] != "F" and "tyre_rear" in spec else rim
            d, note = tyre_sweep(body, ax, bump, own, beams, spec.get("droop", [DROOP])[0])
            deepest = max(deepest, d)
            if d > CLIP_MM:
                clips.append(note)
        problems += clips
        # Doors, lids and job pieces, through their travel.
        fixed = near["body"]["P"]
        swing = []
        for nm, pc in spec["pieces"].items():
            if not re.match(r"^(door\d|hood|trunk|work:.*)$", pc["driver"]) or nm not in near or pc["driver"] == "work:fifth":
                continue
            P = near[nm]["P"]
            P = P[:: max(1, len(P) // 30000)]
            rel = P - pc["pivot"]
            axn = pc["axis"] / np.linalg.norm(pc["axis"])
            off = np.linalg.norm(rel - np.outer(rel @ axn, axn), axis=1)
            P = P[off > 0.08] if pc["degrees"] and "\npath %s " % nm not in open(os.path.join(folder, slug + ".parts")).read() else P
            if not len(P):
                continue
            near_body = fixed[(fixed[:, 0] > P[:, 0].min() - 0.8) & (fixed[:, 0] < P[:, 0].max() + 0.8) &
                              (fixed[:, 2] > P[:, 2].min() - 0.8) & (fixed[:, 2] < P[:, 2].max() + 0.8)]
            worst = 0
            text = open(os.path.join(folder, slug + ".parts")).read()
            slide = float(text.split("piece %s " % nm)[1].split()[9])
            track = None
            if "\npath %s " % nm in text:
                v = [float(x) for x in text.split("\npath %s " % nm)[1].split("\n")[0].split()]
                track = np.asarray(v).reshape(-1, 4)
            for k in range(2, 11):
                if track is not None:
                    f = (len(track) - 1) * k / 10.0
                    a = min(int(f), len(track) - 1)
                    b = min(a + 1, len(track) - 1)
                    row = track[a] + (track[b] - track[a]) * (f - a)
                    Q = (P - pc["pivot"]) @ rot(np.array([1.0, 0.0, 0.0]), row[3]).T + pc["pivot"] + row[:3]
                elif pc["degrees"]:
                    Q = (P - pc["pivot"]) @ rot(pc["axis"], pc["degrees"] * k / 10.0).T + pc["pivot"]
                else:
                    Q = P + axn * slide * k / 10.0
                worst = max(worst, touches(Q, near_body))
            # (What already touches at rest and turns with it, a turret's or gun ring's bearing on its roof ring, a
            # seal, isn't a clash: only what the swing adds counts.)
            worst = max(0, worst - touches(P, near_body))
            swing.append("%s %d" % (nm, worst))
            if worst > 200:
                problems.append("%s touches the body on its way (%d points within 4 mm)" % (nm, worst))
        tris = sum(len(m["T"]) for m in near.values())
        ok = not problems
        print("%-34s %s  %d triangles near; tyres: deepest %.0f mm; swing touches: %s" % (
            slug, "ok  " if ok else "FAIL", tris, deepest, ", ".join(swing)))
        for p in problems[:10]:
            print("    " + p)
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
