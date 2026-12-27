"""Seat check: no seat cover cuts through the parts under it.

The era cabin kit (eracab.py) builds each seat as an upholstered cover whose sides turn down onto a pan and a back
shell. A cover that turned down too far cut through them, and in the game the plastic showed through the leather
in torn black patches along the bolsters and a ragged hole in the rear bench (round 6c). This builds the seats of
every car that uses the kit, at full detail, and fails if any cover's triangles cross a pan's or a shell's, or if
a cover can be seen from behind anywhere (pack.face_out would then give it a reversed second side on the same spot,
which shadows itself in the game in the same torn patches: a cover must be a closed slab).

It then builds each such car's whole cabin (dash, console, door cards, pods, mats) and fails on any piece that is
mostly seen from behind from the seats: a closed piece wound inside out (round 8 found the headrests, the bench
base, the console lid, the knee pads, the dash moulding and one side shield that way, drawn only by face_out's
reversed copies in torn grey patches). Open sheets seen a little from behind at their edges are left to face_out.

    /tmp/bpyenv/bin/python check_seats.py [car-key ...]      (needs Blender's Python: mathutils)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import bpy  # noqa: F401  (Blender as a module: brings mathutils)
from mathutils.bvhtree import BVHTree

import build
import eracab
import pack
from kit import Part


def _tree(chunks):
    P, T, o = [], [], 0
    for (p, _n, _c, _m, _u, t) in chunks:
        P.append(p); T.append(t + o); o += len(p)
    P = np.concatenate(P); T = np.concatenate(T)
    return BVHTree.FromPolygons([tuple(v) for v in P], [tuple(int(i) for i in f) for f in T], epsilon=0.0), P, T


def seats_of(S):
    """The car's seats as the kit builds them (front buckets, rear buckets or bench), with the pieces noted."""
    C = S["cab"]; tr = C.get("trim", eracab.LEATHER)
    col = C.get("lea", (.06, .06, .065))
    lea = eracab.trim_look(col, tr); ins = eracab.trim_look(C.get("two", col), C.get("trim2", tr)); th = C.get("thread", (.62, .60, .55))
    hz, hy = C["hip"]; hx = abs(C.get("hx", .37)); sw = C.get("sw", .25)
    eracab.TRACE = []
    seats = []
    for sx in (hx, -hx):
        p = Part("seat"); eracab.bucket(p, (sx, hy, hz), sw, C.get("sback", .62), lea, ins, th, fine=True, side=1 if sx > 0 else -1, headrest=C.get("headrest", True)); seats.append(("front seat x %+.2f" % sx, p))
    if C.get("rear") is not None:
        if C.get("rear_buckets"):
            for sx in (hx - .02, -hx + .02):
                p = Part("seat"); eracab.bucket(p, (sx, hy + .02, C["rear"]), sw - .01, C.get("sback", .62) * .9, lea, ins, th, fine=True, side=0, headrest=True); seats.append(("rear seat x %+.2f" % sx, p))
        else:
            for rw in (.60, .68):   # (the bench's width comes from the car's: both ends of the usual range)
                p = Part("bench"); eracab.bench(p, (0, hy + .02, C["rear"]), rw, C.get("sback", .56) * .96, C, True); seats.append(("rear bench %.2f m" % rw, p))
    tr_ = eracab.TRACE; eracab.TRACE = None
    return seats, tr_


def check(key, S):
    seats, trace = seats_of(S)
    bad = []
    for name, part in seats:
        mine = [t for t in trace if t[2] is part]
        cv = Part("covers"); cv.ch = [ch for l, k, _p, a, b in mine if k == "cover" for ch in part.ch[a:b]]
        did = pack.face_out({"covers": cv}, seats=[np.mean(np.concatenate([ch[0] for ch in cv.ch]), 0) + (0, .05, .1)], rays=24000)
        if did.get("covers"):
            bad.append("%s: %s covers are seen from behind (%d triangles would be doubled)" % (key, name, did["covers"]))
        covers = [(l, _tree(part.ch[a:b])) for l, k, _p, a, b in mine if k == "cover"]
        solids = [(l, _tree(part.ch[a:b])) for l, k, _p, a, b in mine if k == "solid"]
        for lc, (tc, Pc, Tc) in covers:
            for ls, (ts, Ps, Ts) in solids:
                hits = tc.overlap(ts)
                if hits:
                    at = Pc[Tc[hits[0][0]]].mean(0)
                    bad.append("%s: %s %s cuts through the %s in %d places (first near %.3f %.3f %.3f)" % (key, name, lc, ls, len(hits), *at))
    return bad


def check_cabin(key, S):
    """Every piece of the car's cabin, each on its own, through pack.face_out from the seats' eyes."""
    import parts
    from car import Car
    c = Car(S); S = c.S; S.setdefault("_cowl", 1.0); S.setdefault("_tank", .4)
    cab = parts.cabin(S["cab"].get("w", .74), S, True)
    M = {}
    for j, ch in enumerate(cab.ch):
        q = Part("piece"); q.ch = [ch]; M[str(j)] = q
    C = S["cab"]; hip = (abs(C.get("hx", .36)), C["hip"][1], C["hip"][0])
    eyes = [hip, (-hip[0], *hip[1:])] + ([(hip[0], hip[1], C["rear"]), (-hip[0], hip[1], C["rear"])] if C.get("rear") is not None else [])
    did = pack.face_out(M, seats=eyes, rays=60000)
    bad = []
    for k, v in sorted(did.items(), key=lambda kv: -kv[1]):
        P, _n, col, _m, uv, T = M[k].ch[0]; n0 = len(T) - v
        if v >= 20 and v >= .25 * n0:
            at = P[T[-v:]].mean(1).mean(0)
            bad.append("%s: cabin piece %s (colour %.2f %.2f %.2f, %d triangles) is seen from behind on %d%% of it, near %.2f %.2f %.2f: wound inside out?"
                       % (key, k, *col[0], n0, round(100 * v / n0), *at))
    return bad


def main(keys):
    cars = build.load()
    keys = keys or sorted(cars)
    bad, n = [], 0
    for k in keys:
        S = cars[k]()
        if not S.get("cab", {}).get("era"):
            continue
        n += 1; bad += check(k, S) + check_cabin(k, cars[k]())
    for b in bad:
        print("FAIL", b)
    print("seat and cabin check: %d car(s) with kit cabins, %s" % (n, "%d fault(s)" % len(bad) if bad else "all clear"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
