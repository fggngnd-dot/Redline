"""Readies one of vvslov's tracked military vehicles (the military hand-over's tanks and tracked carriers:
military-01-models-N/<key>/<key>.glb, _lods.glb, .json) for heavy.py, as military_prep.py readies the wheeled ones.

A tracked file differs from a wheeled one in its running gear: each side has a track (one mesh of a few thousand
small parts: the shoes, their pins and pads), a sprocket, an idler, road wheels numbered front to back and, on some,
return rollers; the `.json`'s `track` gives the loop the shoes run round (`path_xz`: forward and up, in the file's
frame), how many shoes there are and their pitch. The game drives it on four physics wheels (the first and last road
wheels of each side, physics/Vehicle.h `tracked`) and turns it by skid steering, so this:

  - thins the close-up model to fit, centres it and renames the first and last road wheels to the game's front and
    back wheels (wheel_FL ... wheel_RR), the others `roadwheel_N_L`;
  - cuts each track into its shoes (`track_L_00` ...), every small part going to the shoe whose stretch of the loop
    it lies on, and gives each shoe its way round the loop: rows of a move and a turn about the axle line, one a
    pitch apart, once round (the game runs them by how far that track has gone: Car::trackRun);
  - gives each sprocket, idler, road wheel and roller its turn with its own track, by the ratio of the physics
    wheel's radius to the radius the track touches it at (return rollers, under the top run, turn backwards);
  - lights the lenses as military_prep.py does, and writes the `redline` section heavy.py reads.

Run with Blender's Python (bpy 5.3):
    v/bin/python tracked_prep.py SRC_DIR KEY OUT_DIR [--budget 700000]
"""
import argparse
import json
import math
import os
import re
import sys

import bpy
import bmesh  # noqa: E402  (bpy's)
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import semis_prep as sp  # noqa: E402
import military_prep as mp  # noqa: E402

RUNNING = re.compile(r"^(sprocket|idler|wheel|return_roller)_?(\d*)_([LR])$")


def verts(o):
    M = o.matrix_world
    P = np.array([tuple(M @ v.co) for v in o.data.vertices])
    return np.c_[P[:, 0], P[:, 2], -P[:, 1]] if len(P) else np.zeros((0, 3))  # (glTF frame)


def road_wheels(side, tail=""):
    ws = [o for o in sp.mesh_objects() if re.match(r"^wheel_\d+_%s%s$" % (side, tail), o.name)]
    return sorted(ws, key=lambda o: -float(np.mean(verts(o)[:, 2])))


def rename():
    """The first and last road wheels of each side as the game's physics wheels, the rest as roadwheel_N (and their
    distance versions, _LODn, the same)."""
    tails = [""] + sorted({m.group(1) for o in sp.mesh_objects() for m in [re.search(r"(_LOD\d)$", o.name)] if m})
    todo = []
    for tail in tails:
        for side in "LR":
            ws = road_wheels(side, tail)
            for i, o in enumerate(ws):
                new = ("wheel_F" + side if i == 0 else "wheel_R" + side if i == len(ws) - 1 else "roadwheel_%d_%s" % (i + 1, side)) + tail
                todo.append((o, new))
                o.name = "__" + new
    for o, new in todo:
        o.name = new
        assert o.name == new


def loop(spec, shift):
    """The loop the shoes' middles run round, in the glTF frame's (z, y) after centring, and its length: turned so a
    shoe that goes on round it runs back along the bottom (as the track does under a tank driving forward)."""
    P = np.asarray(spec["track"]["path_xz"], float)  # (forward, up)
    P = np.c_[P[:, 0] + shift, P[:, 1]]
    bottom = P[:, 1] < P[:, 1].min() + 0.05
    d = np.diff(np.vstack([P, P[:1]]), axis=0)
    if np.mean(d[bottom, 0]) > 0:
        P = P[::-1]
    return P


def arc(P):
    seg = np.linalg.norm(np.diff(np.vstack([P, P[:1]]), axis=0), axis=1)
    return np.concatenate([[0.0], np.cumsum(seg)]), seg


def at(P, run, s):
    """The point on the closed loop at arc length s, and the loop's heading there (radians, atan2(up, forward))."""
    L = run[-1]
    s = s % L
    k = min(int(np.searchsorted(run, s, side="right")) - 1, len(P) - 1)
    a, b = P[k], P[(k + 1) % len(P)]
    f = (s - run[k]) / max(run[k + 1] - run[k], 1e-9)
    return a + (b - a) * f, math.atan2(b[1] - a[1], b[0] - a[0])


def project(P, run, Q):
    """Arc length along the loop of each point of Q (z, y): its nearest point on the loop."""
    A = P
    B = np.roll(P, -1, axis=0)
    AB = B - A
    best = np.full(len(Q), 1e9)
    s = np.zeros(len(Q))
    for k in range(len(A)):
        t = np.clip(((Q - A[k]) @ AB[k]) / max(AB[k] @ AB[k], 1e-12), 0.0, 1.0)
        d = np.linalg.norm(Q - (A[k] + t[:, None] * AB[k]), axis=1)
        m = d < best
        best[m] = d[m]
        s[m] = run[k] + t[m] * np.linalg.norm(AB[k])
    return s, best


def loose_labels(o):
    """A label per vertex of o: the same for vertices joined by edges (its loose parts)."""
    n = len(o.data.vertices)
    E = np.zeros(len(o.data.edges) * 2, dtype=np.int64)
    o.data.edges.foreach_get("vertices", E)
    E = E.reshape(-1, 2)
    lab = np.arange(n)
    while True:
        m = np.minimum(lab[E[:, 0]], lab[E[:, 1]])
        new = lab.copy()
        np.minimum.at(new, E[:, 0], m)
        np.minimum.at(new, E[:, 1], m)
        new = new[new]
        if (new == lab).all():
            return lab
        lab = new


def split_shoes(o, P, run, shoes, side):
    """Cuts one track's mesh into its shoes (objects track_<side>_NN); returns [(name, its middle's arc length)]."""
    L = run[-1]
    pitch = L / shoes
    V = verts(o)
    lab = loose_labels(o)
    parts, inv = np.unique(lab, return_inverse=True)
    cnt = np.bincount(inv).astype(float)
    C = np.c_[np.bincount(inv, V[:, 2]) / cnt, np.bincount(inv, V[:, 1]) / cnt]
    s, _ = project(P, run, C)
    # Where the shoes' middles fall: a shoe's parts lie about its middle, so their arc lengths bunch about it, a
    # pitch apart (a circular mean of each part's arc length over the pitch, weighted by its size).
    ang = 2.0 * np.pi * (s % pitch) / pitch
    phase = (math.atan2(np.sum(cnt * np.sin(ang)), np.sum(cnt * np.cos(ang))) / (2 * np.pi)) % 1.0 * pitch
    shoe_of_vert = (np.round((s - phase) / pitch).astype(int) % shoes)[inv]
    first = np.zeros(len(o.data.polygons), dtype=np.int64)
    o.data.polygons.foreach_get("loop_start", first)
    loops = np.zeros(len(o.data.loops), dtype=np.int64)
    o.data.loops.foreach_get("vertex_index", loops)
    shoe_of_face = shoe_of_vert[loops[first]]
    made = []
    for k in range(shoes):
        if not (shoe_of_face == k).any():
            continue
        x = o.copy()
        x.data = o.data.copy()
        x.name = "track_%s_%02d" % (side, k)
        x.data.name = x.name
        for c in o.users_collection:
            c.objects.link(x)
        bm = bmesh.new()
        bm.from_mesh(x.data)
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if shoe_of_face[f.index] != k], context="FACES")
        bm.to_mesh(x.data)
        bm.free()
        made.append((x.name, phase + k * pitch))
    bpy.data.objects.remove(o)
    return made, phase


def shoe_rows(P, run, s0, shoes):
    """A shoe's way once round its loop: rows a pitch apart, each its move from rest (x, y, z) and its turn about +x
    through its rest point (degrees; + turns the nose down, so the heading's own change, negated)."""
    L = run[-1]
    c0, h0 = at(P, run, s0)
    rows, turned, last = [], 0.0, h0
    for k in range(shoes + 1):
        c, h = at(P, run, s0 + k * L / shoes)
        dh = (h - last + math.pi) % (2 * math.pi) - math.pi
        turned += dh
        last = h
        rows.append([0.0, round(float(c[1] - c0[1]), 5), round(float(c[0] - c0[0]), 5), round(-math.degrees(turned), 4)])
    rows[-1] = [0.0, 0.0, 0.0, rows[-1][3]]  # (back where it rests, once round)
    return [float(c0[1]), float(c0[0])], rows


def contact_radius(o, P):
    """Where the track touches a wheel: the nearer of the wheel's own rim and the loop's distance from its axle."""
    c = sp.gltf(o)
    V = verts(o)
    r_mesh = float(np.max(np.hypot(V[:, 1] - c[1], V[:, 2] - c[2]))) if len(V) else 0.3
    d = float(np.min(np.hypot(P[:, 0] - c[2], P[:, 1] - c[1])))
    return min(r_mesh, d), c


def redline_section(key, spec, lo, hi, shift, P, run, shoes_made):
    own = spec["redline"]
    section = sp.redline_section({"pieces": {}, "drive": ""}, lo, hi, key, shift)
    objs = {o.name: o for o in sp.mesh_objects()}
    tracks = [objs[n] for n in objs if n.startswith("track_L")]
    TV = np.vstack([verts(o) for o in tracks]) if tracks else np.zeros((1, 3))
    ground = float(TV[:, 1].min())
    width = float(np.ptp(TV[:, 0]))
    fl, rl = sp.gltf(objs["wheel_FL"]), sp.gltf(objs["wheel_RL"])
    track_w = float(fl[0] - sp.gltf(objs["wheel_FR"])[0])
    rim, _ = contact_radius(objs["wheel_FL"], P)
    phys = float(fl[1] - ground)
    axle = lambda name, c: {"z": float(c[2]), "name": name, "track": track_w, "wheel_centre_height": float(c[1]),  # noqa: E731
                            "tyre_radius": phys, "tyre_width": width, "rim_radius": rim, "twin": False, "twin_spacing": 0.0,
                            "steering_lock_deg": 0.0, "driven": True, "bump": 0.06, "droop": 0.04, "liftable": False}
    section["axles"] = [axle("F", fl), axle("R", rl)]
    section["steer_lock"] = 0.0
    section["tracked"] = True
    section["track_length"] = round(float(run[-1]), 4)
    dz = shift
    moving = {}
    for n, v in own["moving"].items():
        if n in ("track_L", "track_R") or RUNNING.match(n):
            continue
        e = {k: v[k] for k in v if k not in ("pivot", "parent", "limits")}
        e["pivot"] = [round(v["pivot"][0], 4), round(v["pivot"][1], 4), round(v["pivot"][2] + dz, 4)]
        if v.get("parent"):
            e["parent"] = v["parent"]
        if "open" in v:
            lim = v.get("limits") or [0, v["open"]]
            a, b = float(lim[0]), float(lim[1])
            if abs(a) > abs(b):
                e["axis"] = [-x for x in v["axis"]]
            e["open"] = max(abs(a), abs(b))
        moving[n] = e
    # The running gear: each piece turns with its own side's track.
    for n, o in objs.items():
        m = re.match(r"^(sprocket|idler|roadwheel_\d+|return_roller_\d+)_([LR])$", n)
        if not m:
            continue
        r, c = contact_radius(o, P)
        ratio = round(8.0 * phys / max(r, 0.05)) / 8.0
        if m.group(1).startswith("return_roller"):
            ratio = -ratio  # (under the top run, which goes forward: it turns the other way)
        moving[n] = {"pivot": [round(float(x), 4) for x in c], "axis": [1.0, 0.0, 0.0], "spin": True,
                     "track_side": m.group(2), "ratio": ratio}
    for side in "LR":
        for name, s0 in shoes_made[side]:
            (y0, z0), rows = shoe_rows(P, run, s0, int(spec["track"]["shoes"]))
            x0 = float(np.mean(verts(objs[name])[:, 0])) if name in objs else 0.0
            moving[name] = {"pivot": [round(x0, 4), round(y0, 4), round(z0, 4)], "axis": [1.0, 0.0, 0.0],
                            "track_side": side, "track": rows}
    section["moving"] = moving
    shifted = lambda p: [round(p[0], 4), round(p[1], 4), round(p[2] + dz, 4)]  # noqa: E731
    seats = {n: shifted(p) for n, p in own.get("seats", {}).items()}
    for alt in ("seat_commander", "seat_radio", "seat_bow_gunner", "seat_gunner"):
        if alt in seats and "seat_passenger" not in seats:
            seats["seat_passenger"] = seats[alt]
    section["seats"] = seats
    points = {n: shifted(p) for n, p in own.get("points", {}).items()}
    points.update(seats)
    for n in ("exhaust_tip_L", "exhaust_tip_R"):
        section["points"].pop(n, None)
    tips = sorted(n for n in points if n.startswith("exhaust_tip"))
    if tips:
        points["exhaust_tip_L"] = points[tips[0]]
        points["exhaust_tip_R"] = points[tips[-1]]
    section["points"] = points
    section["mass_kg"] = own["mass_kg"]
    return section


def hull(lo, hi, P):
    """The bounds the lamps are placed by: the hull's nose and tail, not the gun's muzzle out ahead of it (the tracks'
    ends, and a little over: Blender frame, where -y is the nose)."""
    lo, hi = lo.copy(), hi.copy()
    # (A tank's headlamps sit on its glacis or track guards, up to ~1.4 m back from the tracks' front ends.)
    lo[1] = max(lo[1], -(float(P[:, 0].max()) - 0.6))
    hi[1] = min(hi[1], -(float(P[:, 0].min()) + 0.6))
    return lo, hi


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("key")
    ap.add_argument("out")
    ap.add_argument("--budget", type=int, default=700000)
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    spec = json.load(open(os.path.join(a.src, a.key + ".json")))
    dst = os.path.join(a.out, a.key)
    os.makedirs(dst, exist_ok=True)

    sp.load(os.path.join(a.src, a.key + ".glb"))
    lo, hi = sp.bounds()
    shift = 0.5 * (lo[1] + hi[1])
    sp.centre(shift)
    rename()
    lo, hi = sp.bounds()
    P = loop(spec, shift)  # (the file's forward is glTF z, moved by the centring as the pivots are)
    run, _ = arc(P)
    lamps = mp.lens_lamps(*hull(lo, hi, P))
    before, after = sp.decimate(a.budget)
    shoes = int(spec["track"]["shoes"])
    made = {}
    for side in "LR":
        o = bpy.data.objects["track_" + side]
        made[side], phase = split_shoes(o, P, run, shoes, side)
    section = redline_section(a.key, spec, lo, hi, shift, P, run, made)
    sp.export(os.path.join(dst, a.key + ".glb"))

    sp.load(os.path.join(a.src, a.key + "_lods.glb"))
    sp.centre(shift)
    rename()
    l2, h2 = sp.bounds()
    mp.lens_lamps(*hull(l2, h2, P))
    sp.export(os.path.join(dst, a.key + "_lods.glb"))

    spec["redline"] = section
    spec["frame"] = "glTF: metres, Y up, nose +Z, left (driver) +X. Centred on the overall length (tracked_prep.py)."
    json.dump(spec, open(os.path.join(dst, a.key + ".json"), "w"), indent=1)
    print(a.key, "near triangles", before, "->", after, "lamps", lamps, "shoes", {s: len(v) for s, v in made.items()},
          "loop", round(float(run[-1]), 3), "physics radius", round(section["axles"][0]["tyre_radius"], 3))


if __name__ == "__main__":
    main()
