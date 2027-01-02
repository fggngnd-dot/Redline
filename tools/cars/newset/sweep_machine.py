#!/usr/bin/env python3
"""Works a machine's pack the way the game does (OneOffCars.cpp posePieces, from its .parts) and reports what goes
wrong on the way:

  - rams: each barrel/rod pair (`aim:` partners) along its line, through every lever, the steering and the hood: how
    much of the rod is still inside the barrel at the ram's longest (less than RAM_MIN_MM: it "ends short", the rod
    comes out of its barrel), and how far the rod's inner end stays short of the barrel's far end at its shortest
    (below 0: it pokes out through the back of the barrel).
  - clipping: every pair of pieces (the body counts as one) whose triangles cross in a pose but not at rest (Blender's
    BVH overlap on the posed meshes): the pair, the pose, how many triangle pairs.

    ufo-venv/bin/python -I tools/cars/newset/sweep_machine.py SLUG... [--only lever|steer|hood] [--steps 9]

REDLINE_VEHICLE_PACKS: the packs' folder (else the build's). Needs numpy and bpy (mathutils).
"""
import argparse
import math
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402,F401  (mathutils comes with it)
from mathutils import Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402
from check import read, pack_folder  # noqa: E402

RAM_MIN_MM = 30.0  # rod kept inside its barrel at the longest
CLIP_PAIRS = 6     # crossing triangle pairs a pose adds before it counts


def parse(slug):
    return parse_path(os.path.join(pack_folder(slug), slug + ".parts"))


def parse_path(path):
    return parse_path_text(open(path).read())


def parse_path_text(text):
    pieces, order, work, lock = {}, [], [], 30.0
    reach, lines, hangs, loops, treads, grids = {}, {}, {}, {}, {}, {}
    ranges = {}
    for line in text.splitlines():
        w = line.split()
        if not w or w[0].startswith("#"):
            continue
        if w[0] == "lock":
            lock = float(w[1])
        elif w[0] == "work":
            if w[1] not in work:
                work.append(w[1])
        elif w[0] == "lever_range":
            ranges[int(w[1])] = (float(w[2]), float(w[3]))
        elif w[0] == "reach":
            reach[w[1]] = dict(mine=w[2], other=w[3], control=w[4], table=[(float(w[i]), float(w[i + 1])) for i in range(5, len(w) - 1, 2)])
        elif w[0] == "grid":
            nx, ny = int(w[3]), int(w[4])
            v = [float(x) for x in w[5:]]
            grids[w[1]] = dict(control=w[2], x=v[:nx], y=v[nx:nx + ny], v=np.array(v[nx + ny:]).reshape(ny, nx))
        elif w[0] == "line":
            v = [float(x) for x in w[3:6]] + [float(x) for x in w[7:12]] + [float(x) for x in w[12:18]]
            lines[w[1]] = dict(frm=None if w[2] == "-" else w[2], to=None if w[6] == "-" else w[6],
                               fromAt=np.array(v[0:3]), toAt=np.array(v[3:6]), length=v[6], segs=int(v[7]),
                               fromOut=np.array(v[8:11]) if len(v) >= 14 else None, toOut=np.array(v[11:14]) if len(v) >= 14 else None)
        elif w[0] == "dangle":
            hangs[w[1]] = np.array([float(x) for x in w[2:5]])
        elif w[0] == "loop":
            q = [float(x) for x in w[3:]]
            loops[w[1]] = dict(per=float(w[2]), path=np.array(q).reshape(-1, 2))
        elif w[0] == "tread":
            treads[w[1]] = (w[2], float(w[3]))
        elif w[0] == "piece":
            v = w[4:]
            nums = [float(x) for x in v]
            tab = nums[10:]
            pieces[w[1]] = dict(name=w[1], parent=None if w[2] == "-" else w[2], driver=w[3],
                                pivot=np.array(nums[0:3]), axis=np.array(nums[3:6]) / max(np.linalg.norm(nums[3:6]), 1e-9),
                                degrees=nums[6], slide=nums[7], corner=int(nums[8]), reach=nums[9],
                                table=[(tab[i], tab[i + 1]) for i in range(0, len(tab) - 1, 2)])
            order.append(w[1])
    for p in pieces.values():
        d = p["driver"]
        if d.startswith("work:") and d[5:] not in work:
            work.append(d[5:])
    for n, g in grids.items():
        if n in pieces:
            pieces[n]["grid"] = g
    for n, r in reach.items():
        if n in pieces:
            pieces[n].update(driver="reach", reach=r)
    for n, l in lines.items():
        for k in range(l["segs"]):
            nm = n if l["segs"] == 1 else "%s_%d" % (n, k)
            if nm in pieces:
                pieces[nm].update(driver="strap", line=n, seg=k)
    for n, h in hangs.items():
        if n in pieces:
            pieces[n].update(driver="dangle", hang=h)
    for n, (lp, at) in treads.items():
        if n in pieces and lp in loops:
            pieces[n].update(driver="tread", loop=lp, at=at)
    levers = []
    LEV = ("arm_lift", "arm_swing", "arm_reach", "arm_tilt", "arm_swing2", "arm_reach2")
    for n, lv in enumerate(LEV):
        if lv in work:
            levers.append((lv, ranges.get(n, (-1.0, 1.0))))
    return dict(pieces=pieces, order=order, lock=lock, levers=levers, text=text, lines=lines, loops=loops)


def hose_bend(a, ao, b, bo, length, down, segs):
    """tools' copy of the game's hoseBend (OneOffCars.cpp): segs + 1 points along a hose from a to b."""
    a, ao, b, bo, down = (np.asarray(x, float) for x in (a, ao, b, bo, down))

    def at(h, t):
        p1, p2 = a + ao * h + down * (0.5 * h), b + bo * h + down * (0.5 * h)
        u = 1 - t
        return u * u * u * a + 3 * u * u * t * p1 + 3 * u * t * t * p2 + t * t * t * b
    ts = np.linspace(0, 1, 33)

    def run(h):
        P = np.array([at(h, t) for t in ts])
        return np.linalg.norm(np.diff(P, axis=0), axis=1).sum()
    h = 0.0
    if np.linalg.norm(b - a) < length * 0.999:
        lo, hi = 0.0, length
        for _ in range(20):
            mid = 0.5 * (lo + hi)
            if run(mid) < length:
                lo = mid
            else:
                hi = mid
        h = 0.5 * (lo + hi)
    P = np.array([at(h, t) for t in ts])
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]
    want = np.linspace(0, d[-1], segs + 1)
    out = np.array([np.array([np.interp(w, d, P[:, k]) for k in range(3)]) for w in want])
    out[0], out[-1] = a, b
    return out


def loop_point(lp, s):
    path = lp["path"]
    n = len(path)
    seg = np.linalg.norm(np.roll(path, -1, 0) - path, axis=1)
    at = np.r_[0, np.cumsum(seg)]
    s = s % at[-1]
    i = min(int(np.searchsorted(at, s, "right") - 1), n - 1)
    j = (i + 1) % n
    f = (s - at[i]) / max(seg[i], 1e-9)

    def run(a):
        d = path[(a + 1) % n] - path[a]
        L = np.linalg.norm(d)
        return d / L if L > 1e-9 else np.array([0.0, 1.0])
    here = run(i)
    other = run(j) if f >= 0.5 else run((i - 1) % n)
    b = here + (other - here) * (f - 0.5 if f >= 0.5 else 0.5 - f)
    b = b / np.linalg.norm(b) if np.linalg.norm(b) > 1e-9 else here
    return path[i] + (path[j] - path[i]) * f, b


def table_at(t, x):
    if not t:
        return 0.0
    if x <= t[0][0]:
        return t[0][1]
    for i in range(1, len(t)):
        if x <= t[i][0]:
            k = (x - t[i - 1][0]) / max(t[i][0] - t[i - 1][0], 1e-6)
            return t[i - 1][1] + (t[i][1] - t[i - 1][1]) * k
    return t[-1][1]


def rot(axis, deg):
    a = np.asarray(axis, float)
    a = a / max(np.linalg.norm(a), 1e-12)
    t = math.radians(deg)
    c, s = math.cos(t), math.sin(t)
    x, y, z = a
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def least_turn(a, b):
    a = a / np.linalg.norm(a)
    b = b / np.linalg.norm(b)
    c = np.cross(a, b)
    s = np.linalg.norm(c)
    d = float(a @ b)
    if s < 1e-9:
        return np.eye(3)
    return rot(c / s, math.degrees(math.atan2(s, d)))


def angle(spec, q, pose):
    d = q["driver"]
    share = lambda v: table_at(q["table"], v) if q["table"] else v  # noqa: E731
    if d.startswith("work:"):
        v = max(-1.0, min(1.0, pose.get(d, 0.0)))
        if q.get("grid"):
            g = q["grid"]
            y = pose.get("work:" + g["control"], 0.0)
            row = [np.interp(v, g["x"], g["v"][j]) for j in range(len(g["y"]))]
            return q["degrees"] * float(np.interp(y, g["y"], row))
        if q["table"] and q["table"][0][0] < 0:
            return q["degrees"] * table_at(q["table"], v)
        return q["degrees"] * (-share(-v) if v < 0 else share(v))
    if d == "hood":
        return q["degrees"] * share(max(0.0, min(1.0, pose.get("hood", 0.0))))
    if re.match(r"^door\d$", d):
        return q["degrees"] * share(max(0.0, min(1.0, pose.get(d, 0.0))))
    if d == "steer":
        return -q["degrees"] * math.degrees(pose.get("steer", 0.0)) / max(spec["lock"], 5.0)
    return 0.0


def slide_share(spec, q, pose):
    d = q["driver"]
    share = lambda v: table_at(q["table"], v) if q["table"] else v  # noqa: E731
    if d.startswith("work:"):
        v = pose.get(d, 0.0)
        lo = -1.0 if q["table"] and q["table"][0][0] < 0 else 0.0
        return share(max(lo, min(1.0, v)))
    if d == "hood":
        return share(max(0.0, min(1.0, pose.get("hood", 0.0))))
    if re.match(r"^door\d$", d):
        return share(max(0.0, min(1.0, pose.get(d, 0.0))))
    if d == "steerslide":
        return max(-1.0, min(1.0, math.degrees(pose.get("steer", 0.0)) / max(spec["lock"], 5.0)))
    return 0.0


def pose_pieces(spec, pose):
    P = spec["pieces"]
    out = {}

    def place(n):
        if n in out:
            return out[n]
        out[n] = (np.eye(3), np.zeros(3))  # (a guard against loops)
        q = P[n]
        pt, ps = np.eye(3), np.zeros(3)
        if q["parent"] in P and q["parent"] != n:
            pt, ps = place(q["parent"])
        turn, shift = np.eye(3), np.zeros(3)
        d = q["driver"]
        if d.startswith("aim:") and d[4:] in P:
            o = P[d[4:]]
            ot, os_ = np.eye(3), np.zeros(3)
            if o["parent"] in P and o["parent"] not in (n, o["name"]):
                ot, os_ = place(o["parent"])
            me, other = pt @ q["pivot"] + ps, ot @ o["pivot"] + os_
            now, rest = pt.T @ (other - me), o["pivot"] - q["pivot"]
            if np.linalg.norm(now) > 1e-4 and np.linalg.norm(rest) > 1e-4:
                turn = least_turn(rest, now)
        elif d == "reach":
            r = q["reach"]
            o = P[r["other"]]
            ot, os_ = np.eye(3), np.zeros(3)
            if o["parent"] in P and o["parent"] != n:
                ot, os_ = place(o["parent"])
            other = pt.T @ (ot @ o["pivot"] + os_ - ps)
            if r["control"] == "-":
                want = r["table"][0][1]
            else:
                want = table_at(r["table"], max(-1.0, min(1.0, pose.get("work:" + r["control"], 0.0))))
            ax = q["axis"]
            arm = P[r["mine"]]["pivot"] - q["pivot"]
            centre = q["pivot"] + ax * (arm @ ax)
            across = arm - ax * (arm @ ax)
            rr = np.linalg.norm(across)
            if rr > 1e-4 and want > 0:
                u = across / rr
                wv = np.cross(ax, u)
                dd = centre - other
                A, B = 2 * rr * (dd @ u), 2 * rr * (dd @ wv)
                K = want * want - dd @ dd - rr * rr
                R = math.hypot(A, B)
                if R > 1e-6:
                    base, spread = math.atan2(B, A), math.acos(max(-1.0, min(1.0, K / R)))
                    wrap = lambda t: math.remainder(t, 2 * math.pi)  # noqa: E731
                    t1, t2 = wrap(base + spread), wrap(base - spread)
                    turn = rot(ax, math.degrees(t1 if abs(t1) <= abs(t2) else t2))
        elif d == "dangle":
            rest = q["hang"] - q["pivot"]
            want = pt.T @ np.array(pose.get("sway:" + n, (0.0, -1.0, 0.0)))
            if np.linalg.norm(rest) > 1e-4:
                turn = least_turn(rest, want)
        elif d == "tread":
            lp = spec["loops"][q["loop"]]
            f, was = loop_point(lp, q["at"])
            t, now = loop_point(lp, q["at"] + pose.get("wheelRun", pose.get("wheelTurn", 0.0)) * lp["per"])
            a = math.atan2(-now[0], now[1]) - math.atan2(-was[0], was[1])
            turn = rot([1.0, 0.0, 0.0], math.degrees(a))
            F = np.array([q["pivot"][0], f[0], f[1]])
            Tt = np.array([q["pivot"][0], t[0], t[1]])
            shift = turn @ (q["pivot"] - F) + Tt - q["pivot"]
        elif d == "strap":
            pass
        elif q["slide"] > 0 and d != "fixed" and not d.startswith("aim:"):
            shift = q["axis"] * (q["slide"] * slide_share(spec, q, pose))
        else:
            a = angle(spec, q, pose)
            if abs(a) > 1e-4:
                turn = rot(q["axis"], a)
        T = pt @ turn
        S = pt @ (q["pivot"] - turn @ q["pivot"] + shift) + ps
        out[n] = (T, S)
        return out[n]

    for n in spec["order"]:
        place(n)
    # Ropes and hoses: each segment stretched along its line (the game's posePieces, after the rest).
    bends = {}
    for n in spec["order"]:
        q = P[n]
        if q["driver"] != "strap":
            continue
        L = spec["lines"][q["line"]]
        if q["line"] not in bends:
            def end(piece, at, way):
                if piece is None or piece not in out:
                    return np.asarray(at), (None if way is None else np.asarray(way))
                Tm, S = out[piece]
                return Tm @ at + S, (None if way is None else Tm @ way)
            a, ao = end(L["frm"], L["fromAt"], L["fromOut"])
            b, bo = end(L["to"], L["toAt"], L["toOut"])
            if ao is not None:
                bends[q["line"]] = hose_bend(a, ao, b, bo, L["length"], (0, -1, 0), L["segs"])
            else:
                bends[q["line"]] = np.array([a + (b - a) * k / L["segs"] for k in range(L["segs"] + 1)])
        pts = bends[q["line"]]
        k = min(max(q["seg"], 0), len(pts) - 2)
        run = pts[k + 1] - pts[k]
        ln = np.linalg.norm(run)
        if ln < 1e-5:
            continue
        u = q["axis"]
        grow = np.eye(3) + (ln / max(q["slide"], 1e-4) - 1) * np.outer(u, u)
        Tm = least_turn(u, run / ln) @ grow
        out[n] = (Tm, pts[k] - Tm @ q["pivot"])
    return out


def poses(spec, steps, only):
    """(label, pose) for each lever swept across its range, the steering lock to lock, the hood and doors."""
    got = []
    if only in (None, "lever"):
        for lv, (lo, hi) in spec["levers"]:
            for k in range(steps):
                v = lo + (hi - lo) * k / (steps - 1)
                if abs(v) > 1e-6:
                    got.append(("%s %+.2f" % (lv, v), {"work:" + lv: v}))
    if only in (None, "steer"):
        L = spec["lock"]
        for k in range(steps):
            v = -L + 2 * L * k / (steps - 1)
            if abs(v) > 1e-6:
                got.append(("steer %+.0f" % v, {"steer": math.radians(v)}))
    if only in (None, "hood"):
        drivers = {q["driver"] for q in spec["pieces"].values()}
        for d in sorted(x for x in drivers if x == "hood" or re.match(r"^door\d$", x)):
            for k in range(1, steps):
                got.append(("%s %.2f" % (d, k / (steps - 1)), {d: k / (steps - 1)}))
    return got


def meshes(slug):
    near = read(os.path.join(pack_folder(slug), slug + ".near.carpack"))
    out = {}
    for nm, m in near.items():
        base = nm[len("glass_"):] if nm.startswith("glass_") else nm
        out.setdefault(base, []).append((m["P"].astype(float), m["T"]))
    return {k: (np.concatenate([p for p, _ in v]),
                np.concatenate([t + sum(len(p) for p, _ in v[:i]) for i, (_, t) in enumerate(v)]))
            for k, v in out.items()}


def bvh(P, T):
    return BVHTree.FromPolygons([Vector(p) for p in P], [tuple(int(i) for i in t) for t in T], all_triangles=True, epsilon=0.0)


def rams(spec, M, posed_all):
    """For each barrel/rod pair: (name, least overlap mm, pose, least tail room mm, pose)."""
    P = spec["pieces"]
    out = []
    for n, q in P.items():
        if not q["driver"].startswith("aim:") or not n.endswith(("_barrel", "_barrel_L", "_barrel_R")) and "_barrel" not in n:
            continue
        rod = q["driver"][4:]
        if rod not in P or n not in M or rod not in M:
            continue
        b, r = q["pivot"], P[rod]["pivot"]
        u = (r - b) / max(np.linalg.norm(r - b), 1e-9)
        bp = (M[n][0] - b) @ u          # barrel points along the line from its pin
        rp = (M[rod][0] - r) @ (-u)     # rod points along the line from its pin, toward the barrel
        # (what lies near the line only: a clevis's cheeks stand off it)
        mouth, rod_in = float(np.percentile(bp, 99.5)), float(np.percentile(rp, 99.5))
        back = float(np.percentile(bp, 0.5))
        worst_o, wo_pose, worst_t, wt_pose = 1e9, "", 1e9, ""
        for label, posed in posed_all:
            Tb, Sb = posed[n]
            Tr, Sr = posed[rod]
            d = float(np.linalg.norm((Tr @ r + Sr) - (Tb @ b + Sb)))
            overlap = mouth + rod_in - d
            tail = d - rod_in - back  # the rod's inner end from the barrel's far end, along the line
            if overlap < worst_o:
                worst_o, wo_pose = overlap, label
            if tail < worst_t:
                worst_t, wt_pose = tail, label
        out.append(dict(ram=n[:n.rfind("_barrel")] + n[n.rfind("_barrel") + 7:], barrel=n, rod=rod,
                        rest=float(np.linalg.norm(r - b)), mouth=mouth, rod_in=rod_in, back=back,
                        overlap=worst_o * 1000, overlap_at=wo_pose, tail=worst_t * 1000, tail_at=wt_pose))
    return out


def groups(spec):
    """Each piece's rigid group: pieces that never move against each other (a fixed piece rides its parent)."""
    P = spec["pieces"]

    def root(n):
        q = P[n]
        if q["driver"] == "fixed" and q["parent"] in P:
            return root(q["parent"])
        if q["driver"] == "fixed" and q["parent"] is None:
            return "body"
        return n
    return {n: root(n) for n in P}


PIN_ROOM = 0.12  # a crossing this near a pin of either side belongs to the joint


def pins_of(spec, parts, grp, posed, pair):
    """Where the joints of these two groups are, posed: their pieces' pivots, their children's, rams' partners'."""
    P = spec["pieces"]
    mine = set(parts[pair[0]]) | set(parts[pair[1]])
    out = []
    for n, q in P.items():
        if n in mine or q["parent"] in mine or (q["driver"].startswith("aim:") and q["driver"][4:] in mine):
            if n in posed:
                T, S = posed[n]
                u = T @ np.asarray(q["axis"], float)
                u = u / max(np.linalg.norm(u), 1e-9)
                out.append(np.r_[T @ q["pivot"] + S, u])
    return np.array(out)


PIN_LONG = 0.45  # a joint's pin runs this far each side of its pivot (a hinge's knuckles, an articulation's ears)


def pin_gap(c, pins):
    """Each point's distance to the nearest joint: to its pin (the line through its pivot along its axis, as long
    as a pin runs), not just its pivot."""
    d = c[:, None, :] - pins[None, :, :3]
    along = np.einsum("ijk,jk->ij", d, pins[:, 3:])
    side = np.linalg.norm(d - along[..., None] * pins[None, :, 3:], axis=2)
    gap = np.where(np.abs(along) <= PIN_LONG, side, np.linalg.norm(d, axis=2))
    return gap.min(1)


DEPTH_MM = 8.0  # how deep a crossing goes before it counts


def inside(tree, p, d=Vector((0.5773, 0.5774, 0.5775))):
    """Odd crossings along a ray: p is inside that (closed) mesh."""
    n, at = 0, Vector(p)
    for _ in range(64):
        hit = tree.ray_cast(at, d)
        if hit[0] is None:
            break
        n += 1
        at = hit[0] + d * 1e-4
    return n % 2 == 1


def sink(mesh, tree, tris, cap=400):
    """How deep (mm) the points of these triangles of mesh go into the other tree's mesh, at most."""
    V, T = mesh
    idx = np.unique(T[np.asarray(tris, int)].ravel())
    if len(idx) > cap:
        idx = idx[np.linspace(0, len(idx) - 1, cap).astype(int)]
    deep = 0.0
    for i in idx:
        p = Vector(V[i])
        if inside(tree, p):
            q = tree.find_nearest(p)
            if q[0] is not None:
                deep = max(deep, q[3] * 1000.0)
    return deep


def clips(spec, M, posed_all, skip=()):
    P = spec["pieces"]
    grp = groups(spec)
    names = ["body"] + [n for n in spec["order"] if n in M and n not in skip]
    # Whole groups as one mesh each (body + the fixed pieces on it).
    parts = {}
    for n in names:
        g = "body" if n == "body" else grp[n]
        parts.setdefault(g, []).append(n)
    # Pairs that share a pin (parent and child, barrel and rod, siblings on one parent) touch at rest by design;
    # only what a pose adds over rest counts.
    def world(g, posed):
        pts, tris, off = [], [], 0
        for n in parts[g]:
            V, T = M[n]
            if n != "body" and n in posed:
                Tm, S = posed[n]
                V = V @ Tm.T + S
            pts.append(V)
            tris.append(T + off)
            off += len(V)
        return np.concatenate(pts), np.concatenate(tris)

    rest = pose_pieces(spec, {})
    keys = list(parts)
    # Bounding boxes to skip far pairs quickly.
    base = {}
    for g in keys:
        V, T = world(g, rest)
        base[g] = (bvh(V, T), set())
    rest_pairs = {}
    for i, a in enumerate(keys):
        for b in keys[i + 1:]:
            rest_pairs[(a, b)] = set(base[a][0].overlap(base[b][0]))
    found = {}
    for label, posed in posed_all:
        trees, boxes = {}, {}
        moved = set()
        for g in keys:
            if g == "body":
                continue
            if any(not np.allclose(posed[n][0], rest[n][0], atol=1e-5) or not np.allclose(posed[n][1], rest[n][1], atol=1e-5)
                   for n in parts[g] if n in posed):
                moved.add(g)
        for g in keys:
            V, T = world(g, posed) if g in moved else world(g, rest)
            boxes[g] = (V.min(0), V.max(0))
            trees[g] = (V, T)
        for i, a in enumerate(keys):
            for b in keys[i + 1:]:
                if a not in moved and b not in moved:
                    continue
                (la, ha), (lb, hb) = boxes[a], boxes[b]
                if (la > hb + 0.01).any() or (lb > ha + 0.01).any():
                    continue
                ta = bvh(*trees[a]) if a in moved else base[a][0]
                tb = bvh(*trees[b]) if b in moved else base[b][0]
                hits = set(ta.overlap(tb)) - rest_pairs[(a, b)]
                if hits:
                    # (Away from the pins only: a pin turning in its bore crosses new triangles all the time.)
                    pins = pins_of(spec, parts, grp, posed, (a, b))
                    Va, Ta = trees[a]
                    c = Va[Ta[np.fromiter((i for i, _ in hits), int)]].mean(1)
                    far = pin_gap(c, pins) > PIN_ROOM if len(pins) else np.ones(len(c), bool)
                    hits = [h for h, f in zip(hits, far) if f]
                if len(hits) >= CLIP_PAIRS:
                    depth = max(sink(trees[a], tb, [i for i, _ in hits]), sink(trees[b], ta, [j for _, j in hits]))
                    k = (a, b)
                    if depth >= DEPTH_MM and (k not in found or depth > found[k][2]):
                        found[k] = (len(hits), label, depth)
    return found, parts


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("slugs", nargs="+")
    ap.add_argument("--only", choices=("lever", "steer", "hood"))
    ap.add_argument("--steps", type=int, default=9)
    ap.add_argument("--no-clip", action="store_true")
    ap.add_argument("--skip", default="", help="pieces to leave out of the clip test (comma list, regex)")
    a = ap.parse_args(argv)
    bad = 0
    for slug in a.slugs:
        spec = parse(slug)
        M = meshes(slug)
        posed_all = [(lb, pose_pieces(spec, p)) for lb, p in poses(spec, a.steps, a.only)]
        print("== %s  (%d pieces, %d poses)" % (slug, len(spec["pieces"]), len(posed_all)))
        for r in rams(spec, M, posed_all):
            ok = r["overlap"] >= RAM_MIN_MM and r["tail"] >= -5
            bad += 0 if ok else 1
            print("  ram %-28s %s  inside at longest %6.0f mm (%s), room at shortest %6.0f mm (%s)" % (
                r["ram"], " ok " if ok else "FAIL", r["overlap"], r["overlap_at"], r["tail"], r["tail_at"]))
        if not a.no_clip:
            skip = {n for n in spec["pieces"] if a.skip and re.match(a.skip, n)}
            found, parts = clips(spec, M, posed_all, skip)
            for (x, y), (cnt, lb, dp) in sorted(found.items(), key=lambda kv: -kv[1][2]):
                bad += 1
                print("  clip %-24s x %-24s %4.0f mm deep (%d triangle pairs) at %s" % (x, y, dp, cnt, lb))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
