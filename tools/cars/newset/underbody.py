"""The handed-over cars' full visual underbody against the road obstacles of the driving checks.

RedlineDrivingChecks with REDLINE_BUMP_DUMP=DIR drives each handed-over car over a speed hump, a parking-lot bump
and a driveway kerb, writing the body's pose every step (DIR/<slug>-<obstacle>.txt). This takes every point of the
car's near pack (body and pieces at rest, not the wheels or brakes, which are meant to touch), puts it where the
physics had the body, and reports the least gap to the obstacle or the road: below 0, the drawn car goes into it.

    python3 underbody.py DIR [--slugs a b ...]
"""
import argparse
import glob
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check  # noqa: E402

CARS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "assets", "cars")
SKIP = ("wheel_", "brake_", "glass_")


def points(slug):
    near = check.read(os.path.join(CARS, slug, slug + ".near.carpack"))
    P = np.concatenate([m["P"] for k, m in near.items() if not k.startswith(SKIP)])
    # Only what could reach the road: the lowest 25 cm of the car.
    return P[P[:, 1] < P[:, 1].min() + 0.25]


def rotate(q, P):
    w, x, y, z = q
    R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    return P @ R.T


def run(path, P):
    lines = open(path).read().split("\n")
    head = lines[0].split()
    start = float(head[1])
    prof = np.array([float(v) for v in head[2:]]).reshape(-1, 2)
    worst, at = 1e9, None
    for ln in lines[1:]:
        if not ln.strip():
            continue
        t, px, py, pz, qw, qx, qy, qz = map(float, ln.split())
        W = rotate((qw, qx, qy, qz), P) + (px, py, pz)
        ground = np.interp(W[:, 2] - start, prof[:, 0], prof[:, 1], left=0.0, right=0.0)
        gap = W[:, 1] - ground
        k = int(np.argmin(gap))
        if gap[k] < worst:
            worst, at = gap[k], (t, P[k])
    return worst, at


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--slugs", nargs="*")
    a = ap.parse_args()
    bad = 0
    for path in sorted(glob.glob(os.path.join(a.dir, "*.txt"))):
        slug, ob = os.path.basename(path)[:-4].rsplit("-", 1)
        if a.slugs and slug not in a.slugs:
            continue
        P = points(slug)
        worst, (t, p) = run(path, P)
        bad += worst < 0
        print("%-28s %-5s least gap %4.0f mm at %.1f s (car point x %.2f y %.2f z %.2f)%s" % (
            slug, ob, worst * 1000, t, p[0], p[1], p[2], "  TOUCHES" if worst < 0 else ""))
    print("%d run(s) where the drawn car goes into the road or the obstacle" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
