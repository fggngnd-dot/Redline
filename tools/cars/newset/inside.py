"""Looks round a handed-over car from its seats, the way the game draws it, and says how much is see-through.

The game draws only the front of a triangle. A roof, pillar or windscreen frame built facing only outward
vanishes from inside: from the driver's seat you look straight through it at the sky. Here sight lines go out
from every seat's eyes in every direction (thousands, evenly spread), and from eyes all round the car outside
(the showroom's view, which looks into the cabin through the glass), and the first thing each one meets is
looked at:
  - glass: a window (fine);
  - the front of a triangle: you see that panel (fine);
  - the back of a triangle: that panel is see-through from here (the fault).
The share of sight lines that end on a back is the car's score, counted over all of them and over those that
look up (the roof, the pillars and the windscreen frame, where it shows most). A car fails over MAX_BACK
or MAX_UP from a seat, or MAX_OUT from outside; tools/cars/newset/facing.py (convert.py's faced()) is the cure.
(Until 12-25 only the two front seats were looked from: the Hartwin Baron 3S's rear cabin was never seen.)

    python inside.py SLUG [SLUG ...]      (packs from REDLINE_VEHICLE_PACKS, as check.py finds them)

Needs bpy's mathutils (the ufo venv), like facing.py.
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

EYE = 0.62          # eyes above the seat's hip point, m (a seated adult: 0.6-0.7)
RAYS = 6000         # sight lines from each seat
UP = 0.25           # a sight line "looks up" when it climbs at least this steeply (about 15 degrees)
MAX_BACK = 0.02     # see-through share allowed overall (cars through facing.py: 0.7-1.3%; the Falke One: 3.1%)
MAX_UP = 0.01       # and looking up (through facing.py: 0.2-0.3%; the Falke One: 1.6%)
MAX_OUT = 0.02      # see-through share from outside, of the sight lines that meet the car
OUT_EYES = 48       # eyes round the car outside (16 ways round, three heights)


def sphere(n):
    """n directions evenly over the sphere (a Fibonacci spiral)."""
    i = np.arange(n) + 0.5
    y = 1 - 2 * i / n
    r = np.sqrt(1 - y * y)
    a = np.pi * (1 + 5 ** 0.5) * i
    return np.c_[r * np.cos(a), y, r * np.sin(a)]


def seats_of(folder, slug):
    """Every seat's hip point (car frame) from the .parts file, the driver's first."""
    out = []
    for line in open(os.path.join(folder, slug + ".parts")):
        w = line.split()
        if len(w) == 5 and w[0] == "seat":
            out.append((w[1], np.array([float(w[2]), float(w[3]), float(w[4])])))
    return out


def look(slug, folder=None, rays=RAYS):
    """{eyes: (back share overall, back share looking up, glass share, open share)}: one entry per seat, and
    "outside" for the eyes round the car (its up share is 0)."""
    import check  # (the pack reader)
    import bpy  # noqa: F401 (it brings mathutils)
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    folder = folder or check.pack_folder(slug)
    near = check.read(os.path.join(folder, slug + ".near.carpack"))
    P, T, glass = [], [], []
    at = 0
    for name, m in near.items():
        if not len(m["T"]):
            continue
        P.append(m["P"])
        T.append(m["T"] + at)
        glass.append(np.full(len(m["T"]), name.startswith("glass") or (m["M"] == 13).all()))
        at += len(m["P"])
    P, T, glass = np.concatenate(P).astype(float), np.concatenate(T), np.concatenate(glass)
    tree = BVHTree.FromPolygons([Vector(p) for p in P], T.tolist(), all_triangles=True, epsilon=0.0)
    q = P[T]
    n = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
    mid = q.mean(1)
    top = P[:, 1].max()

    def score(eye, D, through):
        """(back, seen) for sight lines D from eye: what the game draws from there is only triangles whose front
        faces it (the backs are culled); a doubled sheet (facing.py) has both, so its seen side is always there.
        through: sight lines go on through glass (from outside, into the cabin); else they end on it."""
        shown = np.einsum("ij,ij->i", mid - eye, n) < 0.0
        front = BVHTree.FromPolygons([Vector(p) for p in P], T[shown | glass].tolist(), all_triangles=True, epsilon=0.0)
        back = np.zeros(len(D), bool)
        seen = np.zeros(len(D), int)  # 0 nothing (open), 1 a panel, 2 glass
        for k, d in enumerate(D):
            start, left = Vector(eye), 20.0
            loc, _, face, dist = tree.ray_cast(start, Vector(d), left)
            while loc is not None and glass[face]:
                seen[k] = 2
                if not through:
                    break
                start, left = loc + Vector(d) * 0.0005, left - dist - 0.0005
                loc, _, face, dist = tree.ray_cast(start, Vector(d), left)
            if loc is None or glass[face]:
                continue
            got = front.ray_cast(start, Vector(d), left)
            if got[0] is None or got[3] > dist + 0.002:
                back[k] = True  # the nearest panel this way isn't drawn: you see past it
            else:
                seen[k] = max(seen[k], 1)
        return back, seen

    out = {}
    D = sphere(rays)
    up = D[:, 1] > UP
    for name, hip in seats_of(folder, slug):
        eye = hip + np.array([0.0, EYE, 0.0])
        # A low roof: keep the eyes a hand's breadth under whatever is straight above.
        # (From chest height up: the hip point can sit just under the cushion, which isn't the roof.)
        hit = tree.ray_cast(Vector(hip + [0.0, 0.35, 0.0]), Vector((0.0, 1.0, 0.0)), top)
        if hit[0] is not None:
            eye[1] = min(eye[1], hit[0].y - 0.08)
        back, seen = score(eye, D, False)
        out[name] = (back.mean(), back[up].mean(), (seen == 2).mean(), ((seen == 0) & ~back).mean())
    # Outside: eyes 2 m off the car all round at a crouch, a standing adult and a raised view, each looking at
    # points spread through the car's box; the share counts only sight lines that meet the car.
    lo, hi = P.min(0), P.max(0)
    c = (lo + hi) / 2
    reach = np.linalg.norm(hi - lo) / 2 + 2.0
    rng = np.random.default_rng(1)
    backs, met = 0, 0
    for e in range(OUT_EYES):
        a = 2 * np.pi * (e % 16) / 16
        eye = np.array([c[0] + reach * np.cos(a), (1.0, 1.7, 2.6)[e // 16], c[2] + reach * np.sin(a)])
        aim = lo + rng.random((rays // OUT_EYES * 4, 3)) * (hi - lo)
        D = aim - eye
        D /= np.linalg.norm(D, axis=1, keepdims=True)
        back, seen = score(eye, D, True)
        backs += back.sum()
        met += (back | (seen > 0)).sum()
    out["outside"] = (backs / max(met, 1), 0.0, 0.0, 0.0)
    return out


def main(argv):
    bad = 0
    for slug in argv:
        import check
        if not os.path.exists(os.path.join(check.pack_folder(slug), slug + ".near.carpack")):
            print("%-28s (no near pack: not a handed-over car's)" % slug)
            continue
        res = look(slug)
        ok = all(r[0] <= MAX_OUT if s == "outside" else r[0] <= MAX_BACK and r[1] <= MAX_UP for s, r in res.items())
        bad += not ok
        print("%-28s %s  " % (slug, "ok  " if ok else "BAD ") + "; ".join(
            "outside: %.1f%% see-through" % (100 * a) if s == "outside" else
            "%s: %.1f%% see-through (%.1f%% looking up), %.0f%% glass, %.0f%% open" % (s, 100 * a, 100 * u, 100 * g, 100 * o)
            for s, (a, u, g, o) in res.items()))
        sys.stdout.flush()
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
