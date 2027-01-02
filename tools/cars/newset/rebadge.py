"""Gives a handed-over vehicle another make's badge or lettering, straight in its glb, where the old one was.

    REDLINE_BADGES=<handoff>/scripts/badges python3 rebadge.py SRC.glb OUT.glb JOB [JOB ...]

JOB is MESH:MATERIAL=MAKE:YEAR:KIND[:TEXT][^AXIS][@OLDMAKE:OLDTEXT], or MESH:MATERIAL=- to take a part away. Every triangle of the named node's mesh in that
material (the old badge or word) goes, and the new one is drawn in its place by vvslov's badge tools
(scripts/badges/redline_badges.py from the handoff, its packs and OFL fonts; a word not in the packs needs shapely,
fonttools and mapbox_earcut): the same plane, the same middle, as wide as the old one at most and no taller. Its
materials are the badge tools' own (badge_enamel_<colour>_<roughness>, badge_metal_...), added to the file, so the
converter reads their colour and shine like any other.

Which way up a flat word lies (on a hood top it could read either way along it) is found by drawing the old word
(@OLDMAKE:OLDTEXT, in the old make's lettering) every way round and keeping the one that covers the old triangles
best (unless ^AXIS, such as ^-z, says which way the letters' tops point in the mesh's frame: the
pushback's old word lay mirrored on its deck, so no fit tells). Without either, `up` is the old badge's taller side, toward +Y (or toward the nose when it lies flat).

Used 12-28 for the pushback tug: the Grizzard Skidder T40 became the Kessel Pushline 40 (the airport set's make).
"""
import json
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.environ["REDLINE_BADGES"])
import redline_badges as rb  # noqa: E402

src, dst, jobs = sys.argv[1], sys.argv[2], sys.argv[3:]
b = open(src, "rb").read()
n = struct.unpack("<I", b[12:16])[0]
j = json.loads(b[20:20 + n])
blen = struct.unpack("<I", b[20 + n:24 + n])[0]
BIN = bytearray(b[28 + n:28 + n + blen])
if len(b) > 28 + n + blen:
    raise SystemExit("only a single-buffer glb is handled")


def acc(i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    k = {"VEC4": 4, "VEC3": 3, "VEC2": 2, "SCALAR": 1}[a["type"]]
    dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a["componentType"]]
    off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = v.get("byteStride", 0)
    item = np.dtype(dt).itemsize * k
    if stride and stride != item:
        rows = np.frombuffer(BIN, np.uint8, (a["count"] - 1) * stride + item, off)
        return np.stack([np.frombuffer(rows[r * stride:r * stride + item].tobytes(), dt) for r in range(a["count"])])
    arr = np.frombuffer(BIN, dt, a["count"] * k, off)
    return arr.reshape(-1, k) if k > 1 else arr


def add(arr, typ, comp, target=None, mm=False):
    while len(BIN) % 4:
        BIN.append(0)
    off = len(BIN)
    BIN.extend(arr.tobytes())
    j["bufferViews"].append(dict(buffer=0, byteOffset=off, byteLength=arr.nbytes, **({"target": target} if target else {})))
    a = dict(bufferView=len(j["bufferViews"]) - 1, componentType=comp, count=len(arr), type=typ)
    if mm:
        a["min"] = arr.min(0).tolist()
        a["max"] = arr.max(0).tolist()
    j["accessors"].append(a)
    return len(j["accessors"]) - 1


def material(name):
    for i, m in enumerate(j["materials"]):
        if m.get("name") == name:
            return i
    hexcol, metal, rough, _ = rb.MATERIALS[name]
    c = [int(hexcol[k:k + 2], 16) / 255.0 for k in (1, 3, 5)]
    lin = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
    j["materials"].append({"name": name, "pbrMetallicRoughness": {"baseColorFactor": lin + [1.0], "metallicFactor": float(metal),
                                                                    "roughnessFactor": float(rough)}})
    return len(j["materials"]) - 1


def coverage(old_tris, new_tris, centre, a, c, cell=0.001):
    """How much of the old word's area the new one covers, in the plane (a, c), on a millimetre grid."""
    def raster(tris):
        q = np.stack([(tris - centre) @ a, (tris - centre) @ c], -1)
        return q
    qo, qn = raster(old_tris), raster(new_tris)
    lo = np.minimum(qo.reshape(-1, 2).min(0), qn.reshape(-1, 2).min(0))
    hi = np.maximum(qo.reshape(-1, 2).max(0), qn.reshape(-1, 2).max(0))
    nx, ny = (np.ceil((hi - lo) / cell).astype(int) + 1)
    xs = lo[0] + (np.arange(nx) + 0.5) * cell
    ys = lo[1] + (np.arange(ny) + 0.5) * cell
    X, Y = np.meshgrid(xs, ys)
    P = np.stack([X.ravel(), Y.ravel()], -1)

    def mask(q):
        m = np.zeros(len(P), bool)
        for t in q:
            (x0, y0), (x1, y1), (x2, y2) = t
            d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(d) < 1e-14:
                continue
            bb = (P[:, 0] >= min(x0, x1, x2)) & (P[:, 0] <= max(x0, x1, x2)) & (P[:, 1] >= min(y0, y1, y2)) & (P[:, 1] <= max(y0, y1, y2))
            idx = np.nonzero(bb)[0]
            if not len(idx):
                continue
            px, py = P[idx, 0], P[idx, 1]
            l1 = ((y1 - y2) * (px - x2) + (x2 - x1) * (py - y2)) / d
            l2 = ((y2 - y0) * (px - x2) + (x0 - x2) * (py - y2)) / d
            m[idx[(l1 >= 0) & (l2 >= 0) & (1 - l1 - l2 >= 0)]] = True
        return m
    mo, mn = mask(qo), mask(qn)
    return (mo & mn).sum() / max((mo | mn).sum(), 1)


for job in jobs:
    where, what = job.split("=", 1)
    mesh_node, mat_name = where.split(":", 1)
    if what == "-":  # the old badge's other part (a second colour of it): only taken away
        mesh = j["meshes"][[nd for nd in j["nodes"] if nd.get("name") == mesh_node][0]["mesh"]]
        gone = [p for p in mesh["primitives"] if j["materials"][p["material"]]["name"] == mat_name]
        if len(gone) != 1:
            raise SystemExit(f"{mesh_node}:{mat_name}: {len(gone)} primitives")
        mesh["primitives"].remove(gone[0])
        print(f"{mesh_node}:{mat_name}: taken away")
        continue
    template = None
    forced_up = None
    if "^" in what:  # ^+x ^-z ...: which way the letters' tops point, in the mesh's own frame
        what, ax = what.split("^", 1)
        forced_up = np.zeros(3)
        forced_up["xyz".index(ax[1])] = -1.0 if ax[0] == "-" else 1.0
    if "@" in what:
        what, t = what.split("@", 1)
        template = t.split(":", 1)
    parts = what.split(":")
    make, year, kind = parts[0], int(parts[1]), parts[2]
    text = parts[3] if len(parts) > 3 else None
    node = [nd for nd in j["nodes"] if nd.get("name") == mesh_node][0]
    mesh = j["meshes"][node["mesh"]]
    old = [p for p in mesh["primitives"] if j["materials"][p["material"]]["name"] == mat_name]
    if len(old) != 1:
        raise SystemExit(f"{mesh_node}:{mat_name}: {len(old)} primitives")
    pr = old[0]
    P = acc(pr["attributes"]["POSITION"]).astype(np.float64)
    N = acc(pr["attributes"]["NORMAL"]).astype(np.float64)
    I = acc(pr["indices"]).astype(np.int64).reshape(-1, 3)
    tris = P[I]
    # The plane: the badge's outward face (its normals' mean), its two sides from the points' spread across it.
    # (The plane is the points' thinnest direction: a flat word drawn two-sided has normals that cancel out.)
    _, _, vt = np.linalg.svd(P - P.mean(0))
    long_ax, short_ax, normal = vt[0], vt[1], vt[2]
    out_dir = N.sum(0)
    if np.linalg.norm(out_dir) < 0.1 * len(N):  # two-sided: it faces up, or out from the middle of the vehicle
        out_dir = np.array([0, 1.0, 0]) if abs(normal[1]) > 0.7 else P.mean(0) * np.array([1.0, 0, 1.0])
    if normal @ out_dir < 0:
        normal = -normal
    flat = P - P.mean(0)
    flat -= np.outer(flat @ normal, normal)
    back = P[np.argmin(P @ normal)] @ normal  # where its back sits on the panel
    w_old = np.ptp(flat @ long_ax)
    h_old = np.ptp(flat @ short_ax)
    mid = P.mean(0)
    centre = mid - normal * (mid @ normal - back)
    # Which way is up.
    if kind == "word" and w_old < h_old:
        long_ax, short_ax, w_old, h_old = short_ax, long_ax, h_old, w_old
    ups = [short_ax, -short_ax] if kind == "word" else [long_ax if w_old < h_old else short_ax]
    mirror_new = False
    if forced_up is not None:
        up = forced_up - normal * (forced_up @ normal)
        up /= np.linalg.norm(up)
    elif template is None:
        pref = np.array([0, 1.0, 0]) if abs(normal[1]) < 0.7 else np.array([0, 0, 1.0])
        ups = [max(ups + [-u for u in ups], key=lambda u: u @ pref)]
        up = ups[0]
    else:
        best = None
        for u in ups + [-u for u in ups]:
            for mirror in (False, True):
                V, W, T, L = rb.placed(template[0], year, "word", centre, normal, u, w_old, text=template[1])
                V = np.asarray(V)
                if mirror:  # a word that reads backwards from this side (the file's own mirror)
                    r = np.cross(u, normal)
                    V = V - 2 * np.outer((V - centre) @ r, r)
                T = np.asarray(T).reshape(-1, 3)
                score = coverage(tris, V[T], centre, np.cross(u, normal), u)
                print(f"  up {np.round(u, 2)}{' mirrored' if mirror else ''}: {score:.2f}")
                if best is None or score > best[0]:
                    best = (score, u, mirror)
        print(f"{mesh_node}:{mat_name}: the old word fits best up {np.round(best[1], 2)}{' mirrored' if best[2] else ''} "
              f"({best[0]:.2f} of its area)")
        up, mirror_new = best[1], best[2]
    # Size: as wide as the old one, no taller than it.
    V, W, T, L = rb.placed(make, year, kind, centre, normal, up, 1.0, text=text)
    V = np.asarray(V)
    r = np.cross(up, normal)
    wd, ht = np.ptp((V - centre) @ r), np.ptp((V - centre) @ up)
    width = min(w_old / wd, (h_old if kind == "word" else max(w_old, h_old)) / ht)
    V, W, T, L = rb.placed(make, year, kind, centre, normal, up, width, text=text)
    V = np.asarray(V, np.float32)
    W = np.asarray(W, np.float32)
    T = np.asarray(T, np.uint32).reshape(-1, 3)
    if mirror_new:
        V = (V - 2 * np.outer((V - centre) @ r, r)).astype(np.float32)
        W = (W - 2 * np.outer(W @ r, r)).astype(np.float32)
        T = T[:, ::-1].copy()
    L = [L] * len(T) if isinstance(L, str) else list(L)
    # Into the node's own frame (the points came in the mesh's frame already: the node's matrix stays as it is).
    mesh["primitives"].remove(pr)
    for look in sorted(set(L)):
        sel = np.array([x == look for x in L])
        t = T[sel]
        used = np.unique(t)
        remap = np.zeros(len(V), np.uint32)
        remap[used] = np.arange(len(used), dtype=np.uint32)
        Vs, Ws = V[used], W[used]
        mesh["primitives"].append({"attributes": {"POSITION": add(Vs, "VEC3", 5126, 34962, True), "NORMAL": add(Ws, "VEC3", 5126, 34962),
                                                  "TEXCOORD_0": add(np.zeros((len(Vs), 2), np.float32), "VEC2", 5126, 34962)},
                                   "indices": add(remap[t].reshape(-1), "SCALAR", 5125, 34963), "material": material(look), "mode": 4})
    print(f"{mesh_node}:{mat_name} -> {make} {kind} {text or ''}: {len(I)} triangles out, {len(T)} in, "
          f"{np.ptp((V - centre) @ r):.3f} x {np.ptp((V - centre) @ up):.3f} m (old {w_old:.3f} x {h_old:.3f})")

while len(BIN) % 4:
    BIN.append(0)
j["buffers"][0]["byteLength"] = len(BIN)
js = json.dumps(j, separators=(",", ":")).encode()
while len(js) % 4:
    js += b" "
open(dst, "wb").write(b"glTF" + struct.pack("<II", 2, 12 + 8 + len(js) + 8 + len(BIN)) + struct.pack("<I", len(js)) + b"JSON" + js
                      + struct.pack("<I", len(BIN)) + b"BIN\0" + bytes(BIN))
