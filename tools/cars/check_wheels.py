#!/usr/bin/env python3
"""Checks that every car's wheels fit their arches, the way the game moves them.

    python3 tools/cars/check_wheels.py            # every car with a pack
    python3 tools/cars/check_wheels.py aeon

Each tyre is a solid cylinder (the design's radius and width, at its track and axle) and is
swept through every pose the game can give it: steered to full lock both ways, pushed up to
full bump and dropped to full droop, and the corners of those together. Any body point that
ends up inside the tyre is a clip: the deepest one must stay under CLIP_MM. At rest the tyre's
top must also stay tucked under its fender: the outer face may stand no more than PROUD_MM
past the arch lip above it (the lip is the body's widest point over the top 60 degrees of the
tyre). Wheel sizes, travel, springs and lock come from tools/cars/designs/<slug>.json (the
game writes them: RedlineSandbox --export-car-designs) or, for a car built with its own wheels
(the time travel game's AEON), the measurements its build wrote (assets/cars/<slug>/<slug>.json).
Needs only numpy.
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import check_pack  # noqa: E402

CLIP_MM = 6.0
PROUD_MM = 8.0
# The game's defaults (redline::physics::VehicleSettings) and its suspension set-up (Vehicle.cpp).
DEFAULT_TRAVEL, DEFAULT_LOCK, DEFAULT_HZ = 0.24, 34.0, 1.5
MIN_LENGTH = 0.06
# Cars built with their own wheels: the measurements come from the build's JSON, the ride from
# the game's catalogue entry (CarModels.cpp).
BUILT = {
    "aeon": dict(suspensionTravel=0.067, frontSpringHz=2.8, rearSpringHz=2.9, maxSteerDegrees=30.0),
}


def designs():
    out = {}
    folder = os.path.join(HERE, "designs")
    for name in sorted(os.listdir(folder)):
        if name.endswith(".json"):
            with open(os.path.join(folder, name)) as f:
                d = json.load(f)
            if "frontAxleZ" in d:
                out[d["slug"]] = d
    for slug, ride in BUILT.items():
        path = os.path.join(REPO, "assets", "cars", slug, slug + ".json")
        if os.path.exists(path):
            with open(path) as f:
                j = json.load(f)
            out[slug] = dict(ride, slug=slug, frontAxleZ=j["frontAxleZ"], rearAxleZ=j["rearAxleZ"],
                             frontTrack=j["frontTrack"], rearTrack=j["rearTrack"],
                             wheelRadius=j["frontWheelRadius"], rearWheelRadius=j["rearWheelRadius"],
                             tyreWidth=j["frontTyreWidth"], rearTyreWidth=j["rearTyreWidth"])
    return out


def travel_of(d, front):
    """(bump, droop) in metres: how far the wheel can rise into the arch and drop from rest."""
    travel = d.get("suspensionTravel", DEFAULT_TRAVEL)
    hz = d.get("frontSpringHz" if front else "rearSpringHz", DEFAULT_HZ)
    max_len = MIN_LENGTH + travel
    sag = 9.81 / (2.0 * math.pi * hz) ** 2
    rest = min(max(max_len - sag, MIN_LENGTH + 0.02), max_len - 0.01)
    return rest - MIN_LENGTH, max_len - rest


def check(d, P):
    lock = math.radians(d.get("maxSteerDegrees", DEFAULT_LOCK))
    worst_clip, worst_proud, notes = 0.0, -1e9, []
    for front in (True, False):
        track = d["frontTrack"] if front else d["rearTrack"]
        R = d["wheelRadius"] if front else d.get("rearWheelRadius", d["wheelRadius"])
        w = d["tyreWidth"] if front else d.get("rearTyreWidth", d["tyreWidth"])
        az = d["frontAxleZ"] if front else d["rearAxleZ"]
        bump, droop = travel_of(d, front)
        for side in (1.0, -1.0):
            cx = side * track * 0.5
            near = P[(np.abs(P[:, 0] - cx) < w + R) & (np.abs(P[:, 2] - az) < 2.0 * R) & (P[:, 1] < 2.0 * R + bump + 0.05)]
            near = near[~carried(near, np.array([cx, R, az]), R, w * 0.5)]
            steers = np.linspace(-lock, lock, 9) if front else [0.0]
            for lift in (-droop, 0.0, bump * 0.5, bump):
                for a in steers:
                    # Into the wheel's own frame: axle along x, steered about the vertical through its centre.
                    q = near - np.array([cx, R + lift, az])
                    c, s = math.cos(a), math.sin(a)
                    ax = q[:, 0] * c - q[:, 2] * s
                    az_ = q[:, 0] * s + q[:, 2] * c
                    rad = np.hypot(q[:, 1], az_)
                    inside = (np.abs(ax) < w * 0.5) & (rad < R)
                    if np.any(inside):
                        depth = np.minimum(R - rad[inside], w * 0.5 - np.abs(ax[inside])).max()
                        if depth * 1000.0 > worst_clip:
                            worst_clip = depth * 1000.0
                            notes.append("%s %s clips %.0f mm (steer %.0f deg, %s %.0f mm)" % (
                                "front" if front else "rear", "left" if side > 0 else "right", depth * 1000.0,
                                math.degrees(a), "bump" if lift > 0 else "droop" if lift < 0 else "rest", abs(lift) * 1000.0))
            # Fender cover at rest: the body's widest point over the top of the tyre.
            q = near - np.array([cx, R, az])
            ang = np.degrees(np.arctan2(q[:, 2], q[:, 1]))
            rad = np.hypot(q[:, 1], q[:, 2])
            over = (np.abs(ang) < 30.0) & (rad > R) & (rad < R + 0.12)
            if np.any(over):
                lip = (side * near[over, 0]).max()
                proud = (track * 0.5 + w * 0.5 - lip) * 1000.0
                worst_proud = max(worst_proud, proud)
                if proud > PROUD_MM:
                    notes.append("%s %s stands %.0f mm proud of its fender" % ("front" if front else "rear",
                                                                                 "left" if side > 0 else "right", proud))
    ok = worst_clip <= CLIP_MM and worst_proud <= PROUD_MM
    return ok, worst_clip, worst_proud, notes


def carried(P, c, R, hw):
    """Points inside the rim's circle at rest (hub, brakes, knuckle): they ride with the wheel."""
    q = P - c
    return (np.hypot(q[:, 1], q[:, 2]) < 0.75 * R) & (np.abs(q[:, 0]) < hw + 0.06)


def main(argv):
    ds = designs()
    slugs = argv or sorted(ds)
    bad = 0
    for slug in slugs:
        path = os.path.join(REPO, "assets", "cars", slug, slug + ".carpack")
        if slug not in ds or not os.path.exists(path):
            print("%-28s skipped (no design or pack)" % slug)
            continue
        d = ds[slug]
        P = check_pack.read_pack(path)["body"]["P"]
        ok, clip, proud, notes = check(d, P)
        print("%-28s %s  deepest clip %4.0f mm, tyre past fender %4.0f mm" % (slug, "ok  " if ok else "FAIL", clip, proud))
        for n in notes[-4:]:
            print("    " + n)
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
