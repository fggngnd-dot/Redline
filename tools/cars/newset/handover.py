"""Puts one of vvslov's cars from a plain package (the true-to-life sets: <key>.glb, <key>_lods.glb and a
<key>.json with only "pieces", Blender's frame, the origin midway between the axles) into the hand-over form
convert.py reads: the same files, moved so the origin sits at half the overall length (the game's car frame), and
a "redline" block in the json, worked out the way the first-24 package's export.py writes it.

    python3 tools/cars/newset/handover.py SRC_DIR SCRIPTS_DIR OUT_DIR [AS_KEY]

SRC_DIR is the car's folder (<key>.glb, <key>_lods.glb, <key>.json), SCRIPTS_DIR the package's scripts/ folder
(its specs.py gives seats, engine and tyres), OUT_DIR gets <key>/ in hand-over form, or <AS_KEY>/ with the files
named after AS_KEY (the true-to-life set goes in as t1<key>: a few of its keys are taken by earlier cars, whose
fixes in convert.py go by key).
specs.py needs numpy, scipy and shapely (no Blender). Nothing in the package is changed.
"""
import json
import os
import struct
import sys
from math import cos, radians, sin

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb import Glb  # noqa: E402

DRIVE = {"r": "rear", "f": "front", "x": "front", "a": "all", None: "rear"}
AXES = {"Y": (1, 0, 0), "Z": (0, 1, 0), "X": (0, 0, 1)}  # Blender's axis letters, as game-frame vectors


def shifted_glb(src, dst, dz):
    """A copy of a .glb with every root node moved dz along +Z (the glTF frame's nose axis)."""
    raw = open(src, "rb").read()
    magic, version, _ = struct.unpack_from("<III", raw, 0)
    n, kind = struct.unpack_from("<II", raw, 12)
    assert magic == 0x46546C67 and kind == 0x4E4F534A, src
    j = json.loads(raw[20:20 + n])
    rest = raw[20 + n:]
    children = {c for node in j["nodes"] for c in node.get("children", [])}
    roots = j["scenes"][j.get("scene", 0)]["nodes"]
    for r in roots:
        assert r not in children
        node = j["nodes"][r]
        if "matrix" in node:
            node["matrix"][14] += dz
        else:
            t = node.get("translation", [0.0, 0.0, 0.0])
            node["translation"] = [t[0], t[1], t[2] + dz]
    text = json.dumps(j, separators=(",", ":")).encode()
    text += b" " * ((4 - len(text) % 4) % 4)
    out = struct.pack("<III", magic, version, 12 + 8 + len(text) + len(rest)) + struct.pack("<II", len(text), kind) + text + rest
    open(dst, "wb").write(out)


def bounds(g):
    lo, hi = np.full(3, 1e9), np.full(3, -1e9)
    for _, _, prims in g.nodes():
        for P, _, T, _ in prims:
            if len(T):
                Q = P[T.ravel()]
                lo, hi = np.minimum(lo, Q.min(0)), np.maximum(hi, Q.max(0))
    return lo, hi


def exhaust_tips(g, rear_axle):
    """The exhaust's openings, from the model (the package's sheets write them in more than one way): the rearmost
    ring of exhaust-pipe triangles low behind the rear axle, one tip per cluster across the car. Game frame."""
    for mats in (("exhaust",), ("exhaust", "steel", "chrome")):
        C = []
        for _, _, prims in g.nodes():
            for P, _, T, m in prims:
                if m >= 0 and g.material(m)["name"] in mats and len(T):
                    c = P[T].mean(1)
                    C.append(c[(c[:, 2] < rear_axle - 0.3) & (c[:, 1] < 0.7)])
        C = np.vstack(C) if C else np.zeros((0, 3))
        if len(C):
            break
    if not len(C):
        return {}
    C = C[C[:, 2] < C[:, 2].min() + 0.10]
    xs = np.sort(C[:, 0])
    cuts = np.where(np.diff(xs) > 0.06)[0]
    groups = np.split(xs, cuts + 1)
    out = {"exhaust": None}
    for i, gx in enumerate(groups):
        sel = C[(C[:, 0] >= gx[0] - 1e-6) & (C[:, 0] <= gx[-1] + 1e-6)]
        out["exhaust_tip_%d" % (i + 1)] = [round(float(sel[:, 0].mean()), 4), round(float(sel[:, 1].mean()), 4),
                                           round(float(sel[:, 2].min()), 4)]
    del out["exhaust"]
    return out


def block(c, pieces, tilt, mid, size, tips):
    """The hand-over block: game frame (metres, +Z nose, +X left, +Y up, origin at half the overall length)."""
    g = lambda p: [round(float(p[1]), 4), round(float(p[2]), 4), round(float(p[0] - mid), 4)]  # noqa: E731
    wb = c["wb"] / 2
    mv = {}
    for n, q in pieces.items():
        if n.startswith(("wheel_", "knuckle_")):
            continue
        d = {"pivot": g(q["pivot"])}
        lim = q["limits"]
        if isinstance(q["axis"], str) and q["axis"] in AXES:
            far = lim[1] if abs(lim[1]) >= abs(lim[0]) else lim[0]
            d["axis"] = [v * (1 if far >= 0 else -1) for v in AXES[q["axis"]]]
            d["open"] = abs(far)
        elif q["axis"] == "slide":
            d["axis"] = [0, -1, 0]
            d["slide"] = abs(lim[0])
            d["parent"] = n.replace("window", "door_front")
        elif q["axis"] == "column":
            d["axis"] = [0, round(sin(radians(tilt)), 4), round(cos(radians(tilt)), 4)]
            d["open"] = lim[1]
        elif isinstance(q["axis"], list):
            a = q["axis"]
            far = lim[1] if abs(lim[1]) >= abs(lim[0]) else lim[0]
            d["axis"] = [round(v * (1 if far >= 0 else -1), 4) for v in (a[1], a[2], a[0])]
            d["open"] = round(abs(far), 1)
            if "sweep_table" in q:
                d["stay_on_glass"] = q["sweep_table"]
        else:
            d["axis"] = [0, 0.5, 0.866]
            d["open"] = lim[1]
        if q.get("ease_out"):
            d["ease_out"] = q["ease_out"]
        mv[n] = d
    e, cab = c["eng"], c["cab"]
    low = [p[0] for p in c["low"]]
    pts = {"engine": g((e["x"], 0, e["z"])), "tow_front": g((max(low) - 0.10, 0.30, 0.30)),
           "tow_rear": g((min(low) + 0.10, 0.30, 0.30))}
    pts.update(tips)
    if tips:
        first = tips["exhaust_tip_1"]
        pts["exhaust"] = [first[0], round(float(first[1]) + 0.02, 4), round(float(first[2]) + 0.15, 4)]
    for a, x, tk in (("F", wb - c["af"] - 0.12, c["trf"]), ("R", -wb + c["ar"] + 0.12, c["trr"])):
        for s, b in ((1, "L"), (-1, "R")):
            pts["jack_%s%s" % (a, b)] = g((x, s * (tk - 0.10), 0.15))
    sx, sz = cab["seat"]
    sy = cab.get("sy", 0.37)
    seats = {"seat_driver": g((sx, sy, sz + 0.10)), "seat_front": g((sx, -sy, sz + 0.10))}
    if cab.get("row2"):
        x2, z2, w2 = cab["row2"]
        seats.update(seat_rear_L=g((x2, w2 * 0.27, z2 + 0.10)), seat_rear_R=g((x2, -w2 * 0.27, z2 + 0.10)))
    tyre = lambda t: {"radius": t[1], "width": t[0], "rim_radius": t[2]}  # noqa: E731
    lock = max(abs(v) for v in pieces["knuckle_FL"]["limits"]) if isinstance(pieces.get("knuckle_FL", {}).get("limits"), list) else 34.0
    return {"size": [round(float(v), 3) for v in size], "wheelbase": c["wb"], "front_axle_z": round(wb - mid, 4),
            "rear_axle_z": round(-wb - mid, 4), "track_front": round(2 * c["trf"], 3), "track_rear": round(2 * c["trr"], 3),
            "tyre_front": tyre(c["tf"]), "tyre_rear": tyre(c["tr"]), "steer_lock": min(lock, 34.0), "suspension_bump": 0.05,
            "drive": DRIVE.get(c.get("drive"), "rear"), "seats": seats, "moving": mv, "points": pts}


def main(src, scripts, out_root, as_key=None):
    key = os.path.basename(os.path.normpath(src))
    name = as_key or key
    sys.path.insert(0, os.path.abspath(scripts))
    import specs  # noqa: E402  (the package's own car sheets)
    c = specs.CARS[key]
    spec = json.load(open(os.path.join(src, key + ".json")))
    full = Glb(os.path.join(src, key + ".glb"))
    lo, hi = bounds(full)
    # glTF frame: +Z nose. The overall length's middle, in Blender's frame (x nose) too.
    mid = float(lo[2] + hi[2]) / 2
    out = os.path.join(out_root, name)
    os.makedirs(out, exist_ok=True)
    shifted_glb(os.path.join(src, key + ".glb"), os.path.join(out, name + ".glb"), -mid)
    shifted_glb(os.path.join(src, key + "_lods.glb"), os.path.join(out, name + "_lods.glb"), -mid)
    size = [hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]]  # width, height, length
    spec["frame"] = ("pieces: Blender metres, +X nose, +Y left, +Z up, origin on the ground midway between the axles. "
                     "redline: glTF metres, +Z nose, +X left, +Y up, origin on the ground at half the overall length")
    moved = Glb(os.path.join(out, name + ".glb"))
    tips = exhaust_tips(moved, -c["wb"] / 2 - mid)
    spec["redline"] = block(c, spec["pieces"], spec.get("column_tilt_deg", 0.0), mid, [size[2], size[0], size[1]], tips)
    json.dump(spec, open(os.path.join(out, name + ".json"), "w"), indent=1)
    print("%s: %.3f x %.3f x %.3f m, origin moved %.3f m" % (key, size[2], size[0], size[1], -mid))


if __name__ == "__main__":
    main(*sys.argv[1:5])
