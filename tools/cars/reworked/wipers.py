"""Wipers that wipe: takes the wipers out of a vehicle's full model as pieces of their own, and adds their sweep to its
.gear file, for the rain. import_vehicle.py calls it at the end; on its own it does the same to packs already made,
without baking them again:

    python wipers.py <builders' folder> <key> --slug <slug>

A builder gives each wiper's spindle, how far it sweeps and, for curved glass, how much the arm lifts at its hinge and
the blade rocks at its clip along the way (the wiper kit's table), so the rubber stays on the glass. A wiper that comes
as one mesh is taken apart here: its blade, its arm, and the head on the spindle.
"""
import argparse, json, os, sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.join(HERE, "../../..")
sys.path[:0] = [HERE, os.path.join(HERE, "../oneoffs")]
from gear import quat, turn, write
from glb import Glb

STEPS = 24
NEAR = 0.0016  # m: a pack's points are 0.1 mm steps, and a thin panel's second side stands 1 mm off


def specs(info):
    """{wiper: dict(pivot, axis, sweep, table, hinge, hinge_axis, clip, clip_axis)} in the model's own frame, parked at 0."""
    r, out = info.get("redline", {}), {}
    for n, w in r.get("wipers", {}).items():
        out[n] = dict(pivot=w["pivot"], axis=w["axis"], sweep=w["limits"][1], table=w["table"], hinge=w["hinge"], hinge_axis=w["hinge_axis"],
                      clip=w["clip_pin"], clip_axis=w["clip_axis"])
    for n, m in r.get("moving", {}).items():
        if not n.startswith("wiper") or n in out or "_" in n:
            continue
        w = out[n] = dict(pivot=m["pivot"], axis=m["axis"], sweep=m["open"], table=[[0, 0, 0], [m["open"], 0, 0]])
        made = info.get("pieces", {})
        made = made.get(n, {}).get("stay_on_glass") if isinstance(made, dict) else None
        if made:  # (a custom car's sheet: x forward, y left, z up, from its own middle)
            game = lambda v: [v[1], v[2], v[0]]
            ahead = np.array([0, 0, m["pivot"][2] - info["pieces"][n]["pivot"][0]])
            w.update(table=made["rows"], hinge=(game(made["hinge"][0]) + ahead).tolist(), hinge_axis=game(made["hinge"][1]),
                     clip=(game(made["clip_pin"][0]) + ahead).tolist(), clip_axis=game(made["clip_pin"][1]))
        elif "lift_table" in m:
            w.update(table=m["lift_table"])
    return {n: {k: np.asarray(v, float) for k, v in w.items()} for n, w in out.items()}


def pins(full, n, w):
    """The hinge and clip of a wiper whose sheet gives only its table: the kit's two pins are bits of their own, one by the
    spindle and one in the middle of the blade. Which way each turns is the way that keeps the rubber on the glass."""
    P, T = [], []
    for Q, _, t, _ in full.nodes[n][1]:
        T.append(t + sum(map(len, P)))
        P.append(Q)
    P, T = np.concatenate(P), np.concatenate(T)
    part, found = bits(P, T), []
    for k in np.unique(part):
        Q = P[np.unique(T[part == k])]
        if (part == k).sum() == 112 and np.ptp(Q, axis=0).max() < .04:
            mid = (Q.min(0) + Q.max(0)) / 2
            found.append((np.linalg.norm(mid - w["pivot"]), mid, np.linalg.svd(Q - mid, full_matrices=False)[2][0]))
    found.sort(key=lambda f: f[0])
    if len(found) == 1:  # (a frameless blade's clip has no pin to see: across the blade, in the middle of it)
        rubber = max((P[np.unique(T[part == k])] for k in np.unique(part)), key=lambda Q: np.linalg.norm(np.ptp(Q, axis=0)))
        mid = (rubber.min(0) + rubber.max(0)) / 2
        across = np.cross(np.linalg.svd(rubber - rubber.mean(0), full_matrices=False)[2][0], w["axis"])
        found.append((np.inf, mid, across / np.linalg.norm(across)))
    if len(found) != 2:
        return w
    (_, hinge, h), (_, clip, c) = found
    best = None
    for a in (1, -1):
        for b in (1, -1):
            v = dict(w, hinge=hinge, hinge_axis=a * h, clip=clip, clip_axis=b * c)
            gaps = off_glass(full, n, v, groups(full, n, v))
            miss = max(max(cut, off, 0) for _, cut, off, _ in gaps)
            if best is None or miss < best[0]:
                best = (miss, v)
    return best[1]


def bits(P, T):
    """The separate bits a mesh is made of: a number for each triangle."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    at = np.unique(np.round(P * 2e4).astype(np.int64), axis=0, return_inverse=True)[1].ravel()[T]
    n = at.max() + 1
    return connected_components(coo_matrix((np.ones(2 * len(at)), (np.r_[at[:, 0], at[:, 1]], np.r_[at[:, 1], at[:, 2]])), (n, n)))[1][at[:, 0]]


def groups(full, n, w):
    """{"": head on its spindle, "_arm": .., "_blade": ..}: the triangles' corners (k, 3, 3) of wiper n's stiff pieces."""
    tris = lambda node: np.concatenate([P[T] for P, _, T, _ in full.nodes[node][1]]) if node in full.nodes and full.nodes[node][1] else np.zeros((0, 3, 3))
    out = {s: tris(n + s) for s in ("", "_arm", "_blade")}
    if len(out["_arm"]) or "hinge" not in w:
        return {s: t for s, t in out.items() if len(t)}
    whole = out[""]
    P, T = whole.reshape(-1, 3), np.arange(len(whole) * 3).reshape(-1, 3)
    part = bits(P, T)
    # The blade lies along its rubber, the longest bit of all that has the clip in its middle.
    sizes = {b: np.ptp(whole[part == b].reshape(-1, 3), axis=0) for b in np.unique(part)}
    near_clip = lambda b: np.linalg.norm((whole[part == b].reshape(-1, 3).min(0) + whole[part == b].reshape(-1, 3).max(0)) / 2 - w["clip"])
    rubber = max((b for b in sizes if near_clip(b) < .06), key=lambda b: np.linalg.norm(sizes[b]))
    Q = whole[part == rubber].reshape(-1, 3)
    along = np.linalg.svd(Q - Q.mean(0), full_matrices=False)[2][0]
    t = (Q - Q.mean(0)) @ along
    a, b = Q.mean(0) + along * t.min(), Q.mean(0) + along * t.max()
    def off_blade(P):
        s = np.clip((P - a) @ (b - a) / ((b - a) @ (b - a)), 0, 1)
        return np.linalg.norm(P - a - s[:, None] * (b - a), axis=1).max()
    pin = w["pivot"] - w["hinge"]
    count = {k: int((part == k).sum()) for k in sizes}
    kit = {888, 540} <= set(count.values()) and max(count.values()) > 1056  # (the shared kit's arm: its two bars and the spring; next to them, small pins and clips)
    out = {"": [], "_arm": [], "_blade": []}
    for k in sizes:
        mine = whole[part == k]
        P = mine.reshape(-1, 3)
        mid = (P.min(0) + P.max(0)) / 2
        reach = (P - w["clip"]) @ (w["hinge"] - w["clip"]) / np.linalg.norm(w["hinge"] - w["clip"])
        head = (mid - w["hinge"]) @ pin / (pin @ pin) > .25
        blade = not head and (k == rubber or (off_blade(P) < .045 and reach.max() < .055) or (off_blade(P) < .03 and np.linalg.norm(np.ptp(P, axis=0)) < .3))
        if kit:
            blade = k == rubber or not head and not (count[k] in (888, 540, 72) or count[k] > 1056 or (count[k] in (96, 112) and np.linalg.norm(mid - w["hinge"]) < .15 and off_blade(P) > .02))
        out["" if head else "_blade" if blade else "_arm"].append(mine)
    return {s: np.concatenate(t) for s, t in out.items() if t}


def moves(w, u):
    """{piece: (R, t)}: where each stiff piece is with the wiper at share u of its sweep."""
    def about(p, axis, degrees):
        R = turn(axis, np.radians(degrees))
        return R, p - R @ p
    then = lambda A, B: (A[0] @ B[0], A[0] @ B[1] + A[1])  # B first
    at = w["sweep"] * u
    sweep = about(w["pivot"], w["axis"], at)
    if "hinge" not in w:
        return {"": sweep, "_arm": sweep, "_blade": sweep}
    lift, rock = (float(np.interp(at, w["table"][:, 0], w["table"][:, c])) for c in (1, 2))
    arm = then(sweep, about(w["hinge"], w["hinge_axis"], lift))
    return {"": sweep, "_arm": arm, "_blade": then(arm, about(w["clip"], w["clip_axis"], rock))}


def rows(n, w, pieces, shift):
    """Their lines for the .gear file."""
    out = []
    for s in pieces:
        pivot = {"": w["pivot"], "_arm": w.get("hinge"), "_blade": w.get("clip")}[s]
        poses = []
        for k in range(STEPS + 1):
            R, t = moves(w, k / STEPS)[s]
            poses.append([round(float(v), 4) for v in (*(R @ pivot + t + shift), *quat(R))])
        out.append(dict(piece="gear_" + n + s, on="-", control="wipers", far=False, pivot=[round(float(v), 4) for v in pivot + shift], poses=poses))
    return out


def take_out(near, full, info, shift):
    """Moves the wipers' triangles out of the full model's body into pieces of their own; returns their .gear lines."""
    from scipy.spatial import cKDTree
    lines = []
    for n, w in specs(info).items():
        if n not in full.nodes:
            continue
        if "hinge" not in w and np.abs(w["table"][:, 1:3]).max() > .3:
            w = pins(full, n, w)
        pieces = groups(full, n, w)
        for s, want in pieces.items():
            P, N, C, M, U, T = near["body"]
            tree = cKDTree((want + shift).reshape(-1, 3))
            box = ((P > want.min((0, 1)) + shift - .01) & (P < want.max((0, 1)) + shift + .01)).all(1)
            on = np.zeros(len(P), bool)
            on[box] = tree.query(P[box], distance_upper_bound=NEAR)[0] < NEAR
            mine = on[T].all(1)
            if mine.sum() < .9 * len(want):
                raise SystemExit("%s%s: found only %d of its %d triangles in the pack" % (n, s, mine.sum(), len(want)))
            def cut(keep):
                used = np.zeros(len(P), bool)
                used[T[keep]] = True
                return tuple(a[used] for a in (P, N, C, M, U)) + ((np.cumsum(used) - 1)[T[keep]],)
            near["body"], near["gear_" + n + s] = cut(~mine), cut(mine)
        lines += rows(n, w, pieces, shift)
    return lines


def off_glass(full, n, w, pieces):
    """[(sweep share, mm it cuts in, mm it stands off)]: the blade's rubber against the glass, over the sweep."""
    import bpy  # noqa: F401 (it brings mathutils)
    import mathutils.bvhtree
    from mathutils import Vector
    V, F = [], []
    for node, (_, prims) in full.nodes.items():
        for P, _, T, m in prims:
            if "glass" in m["name"].lower():
                F.extend((T + sum(map(len, V))).tolist())
                V.append(P)
    tree = mathutils.bvhtree.BVHTree.FromPolygons(np.concatenate(V).tolist(), F)
    s = "_blade" if "_blade" in pieces else ""
    P = pieces[s].reshape(-1, 3)
    out = w["axis"] / np.linalg.norm(w["axis"])
    if out[2] < 0:  # (out of the cabin, forward)
        out = -out
    # What lies on the glass parked: the lowest points along the blade.
    hit = lambda p: tree.ray_cast(Vector(p + out * .15), Vector(-out), .3)[0]
    edge = []
    for p in P[np.random.default_rng(0).permutation(len(P))[:1500]]:
        h = hit(p)
        if h is not None:
            edge.append((float((p - np.array(h)) @ out), p))
    if not edge:
        return [(0, 0, 0, "0%")]
    low = min(e[0] for e in edge)
    edge = [p for d, p in edge if d < low + .003]
    found = []
    for u in np.linspace(0, 1, 7):
        R, t = moves(w, u)[s]
        gap = [float((q - np.array(h)) @ out) for q in (R @ p + t for p in edge) for h in [hit(q)] if h is not None]
        found.append((round(float(u), 2), round(-1000 * min(gap, default=0), 1), round(1000 * max(gap, default=0), 1), "%d%%" % (100 * len(gap) / len(edge))))
    return found


def with_wipers(path, lines):
    """The .gear file again, its wipers' lines replaced by these."""
    kept = []
    if os.path.exists(path):
        text = open(path).read().splitlines()
        at = 0
        while at < len(text):
            head = text[at].split()
            if head[2] != "wipers":
                kept += text[at:at + 1 + int(head[-1])]
            at += 1 + int(head[-1])
    write(path, lines)
    with open(path) as f:
        added = f.read()
    with open(path, "w") as f:
        f.write("".join(l + "\n" for l in kept) + added)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder"); ap.add_argument("key"); ap.add_argument("--slug", required=True)
    ap.add_argument("--check", action="store_true", help="only how the blades lie on the glass")
    a = ap.parse_args()
    import pack
    from import_vehicle import pick, placed
    from kit import Part
    base = os.path.join(a.folder, a.key)
    full, info = Glb(base + ".glb"), json.load(open(base + ".json"))
    if a.check:
        for n, w in specs(info).items():
            if "hinge" not in w and np.abs(w["table"][:, 1:3]).max() > .3:
                w = pins(full, n, w)
            print(a.key, n, off_glass(full, n, w, groups(full, n, w)))
        return
    here = os.path.join(REPO, "assets/cars", a.slug, a.slug)
    near = pack.read(here + ".near.carpack")
    for name in [k for k in near if k.startswith("gear_wiper")]:  # (done before: back into the body first)
        B, W = near["body"], near.pop(name)
        near["body"] = tuple(np.concatenate([x, y]) for x, y in zip(B[:5], W[:5])) + (np.concatenate([B[5], W[5].astype(np.int64) + len(B[0])]),)
    lines = take_out(near, full, info, placed(full, pick(full, "")))
    parts = {}
    for name, m in near.items():
        parts[name] = Part(name)
        parts[name].ch = [m]
    pack.write(here + ".near.carpack", parts)
    with_wipers(here + ".gear", lines)
    print(a.slug, {l["piece"]: len(near[l["piece"]][5]) for l in lines})


if __name__ == "__main__":
    main()
