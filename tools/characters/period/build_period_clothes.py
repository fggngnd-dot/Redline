"""Makes the clothes people wore from about 1941 to 1965, in Blender's Python (needs `pip install bpy numpy pillow`).

    python3 tools/characters/period/build_period_clothes.py --assets out/build/unix-release/bin/assets

Reads base.obj, the bone weights and the CC0 Poly Haven fabric photos from a built game's assets folder, and
the people library (assets/characters/people) for the body to cut to. Writes two wardrobes,
assets/characters/fifties_men and fifties_women:

    <pack>.char, <pack>.target     what the game reads, and the body the clothes were cut on
    <name>.garment                 a garment: its mesh, the body points it rides on, what it hides
    wardrobe_<atlas>_*.jpg         colour, normal and AO/roughness, painted at true size

`--picture out.jpg --wear shirt,tie,trousers,jacket --pack men` draws an outfit instead.
The measurements are in garments.py; where they come from is in docs/springfield/SOURCES.md.
"""

import argparse
import math
import os
import struct
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402,F401
from mathutils import Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

import fabric  # noqa: E402
import garments as G  # noqa: E402
from cloth import TAU, blur, unit  # noqa: E402
from form import B, Form, write_target  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
SIZE = {"top": 2048, "bottom": 2048, "small": 1024, "past": 2048}


def log(*a):
    print("[clothes]", *a, flush=True)


class Garment:
    def __init__(self, name, atlas, pieces, bit):
        self.name, self.atlas, self.pieces, self.bit = name, atlas, pieces, bit

    def meshes(self):
        """Every piece's mesh, joined: positions, normals, patch uv, triangles, and where each piece starts."""
        P, N, UV, T, at, tat = [], [], [], [], [0], [0]
        for p in self.pieces:
            a, n, uv, t, used = p.mesh()
            p.used = used
            P.append(a); N.append(n); UV.append(uv); T.append(t + at[-1])
            at.append(at[-1] + len(a))
            tat.append(tat[-1] + len(t))
        self.P, self.N, self.UV, self.T, self.at, self.tat = np.vstack(P), np.vstack(N), np.vstack(UV), np.vstack(T), at, tat


def tree(P, T):
    return BVHTree.FromPolygons([tuple(p) for p in P], [tuple(int(i) for i in t) for t in T])


def pack_atlas(size, items):
    """Shelves of patches (width, height in metres), as big as they fit. Returns pixels per metre and boxes."""
    pad = 4

    def fit(scale):
        boxes, x, y, shelf = {}, pad, pad, 0
        for key, (w, h) in sorted(items.items(), key=lambda k: -k[1][1]):
            pw, ph = max(12, int(math.ceil(w * scale))), max(12, int(math.ceil(h * scale)))
            if pw + 2 * pad > size:
                return None
            if x + pw + pad > size:
                x, y, shelf = pad, y + shelf + 2 * pad, 0
            if y + ph + pad > size:
                return None
            boxes[key] = (x, y, pw, ph)
            x += pw + 2 * pad
            shelf = max(shelf, ph)
        return boxes
    lo, hi = 50.0, 6000.0
    for _ in range(40):
        mid = 0.5 * (lo + hi)
        lo, hi = (mid, hi) if fit(mid) else (lo, mid)
    return lo, fit(lo)


def occlusion(garment, body_tree):
    """How open to the sky each vertex of the outside is (0..1), from rays against the body and the garment."""
    rs = np.random.default_rng(7)
    own = tree(garment.P, garment.T)
    d = unit(rs.normal(size=(20, 3)))
    out = np.ones(len(garment.P))
    for i in range(len(garment.P)):
        n = garment.N[i]
        o = garment.P[i] + n * 0.0025
        v = d * np.where((d @ n) < 0, -1, 1)[:, None]
        v = unit(v + n * 0.6)
        s = 0.0
        for q in v:
            near = 1.0
            for t in (own, body_tree):
                h = t.ray_cast(Vector(o), Vector(q), 0.10)
                if h[0] is not None:
                    near = min(near, h[3] / 0.10)
            s += near
        out[i] = s / len(v)
    return out


def paint_atlas(name, members, folder):
    """Paints every patch of one atlas and saves its three maps. Gives each piece its box."""
    size = SIZE[name]
    items, owner = {}, {}
    for g in members:
        for p in g.pieces:
            root = p
            while root.share is not None:
                root = root.share
            owner[id(p)] = root
            items[id(root)] = root.size
    scale, boxes = pack_atlas(size, items)
    log(name, "atlas: %d patches at %.2f mm a texel" % (len(boxes), 1000 / scale))
    col = np.full((size, size, 3), 0.5, np.float32)
    nor = np.zeros((size, size, 3), np.float32)
    nor[..., 2] = 1
    arm = np.zeros((size, size, 3), np.float32)
    arm[..., 0], arm[..., 1] = 1, 0.85
    done = set()
    for g in members:
        for k, p in enumerate(g.pieces):
            p.box = boxes[id(owner[id(p)])]
            p.atlas_size = size
            if id(p) in done or owner[id(p)] is not p:
                continue
            done.add(id(p))
            x, y, w, h = p.box
            patch = fabric.Patch(w, h, *p.size)
            p.paint(patch)
            c, n, rough, dark = patch.maps()
            ao = np.ones((h, w))
            if hasattr(p, "P"):
                nr, nc = p.P.shape[:2]
                full = np.ones(nr * nc)
                m = p.used < nr * nc
                full[p.used[m]] = g.ao[g.at[k]:g.at[k + 1]][m]
                A = full.reshape(nr, nc)
                if p.repeat > 1:
                    per = (nc - 1) // p.repeat
                    A = np.mean([A[:, i * per:(i + 1) * per + 1] for i in range(p.repeat)], axis=0)
                    A = 0.5 * (A + A[:, ::-1])
                A = blur(blur(A, 1, 0, False), 1, 1, False)
                r = np.linspace(0, A.shape[0] - 1, h)[::-1]
                q = np.linspace(0, A.shape[1] - 1, w)
                r0, q0 = np.minimum(r.astype(int), A.shape[0] - 2), np.minimum(q.astype(int), A.shape[1] - 2)
                fr, fq = (r - r0)[:, None], (q - q0)[None, :]
                ao = (A[r0][:, q0] * (1 - fq) + A[r0][:, q0 + 1] * fq) * (1 - fr) + (A[r0 + 1][:, q0] * (1 - fq) + A[r0 + 1][:, q0 + 1] * fq) * fr
            box = np.stack([ao * dark, rough, np.zeros_like(rough)], -1)
            e = 4   # bleed past the edges
            ys, xs = np.clip(np.arange(-e, h + e), 0, h - 1), np.clip(np.arange(-e, w + e), 0, w - 1)
            sl = (slice(y - e, y + h + e), slice(x - e, x + w + e))
            col[sl], nor[sl], arm[sl] = c[ys][:, xs], n[ys][:, xs], box[ys][:, xs]
    from PIL import Image
    files = []
    for kind, a, q in (("albedo", col, 90), ("normal", nor * 0.5 + 0.5, 91), ("arm", arm, 86)):
        fn = "wardrobe_%s_%s.jpg" % (name, kind)
        Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(folder, fn), quality=q, subsampling=0 if kind == "normal" else 2)
        files.append(fn)
    return files


def atlas_uv(g):
    """Atlas coordinates, v up as Blender has it."""
    uv = np.zeros_like(g.UV)
    for k, p in enumerate(g.pieces):
        x, y, w, h = p.box
        q = g.UV[g.at[k]:g.at[k + 1]]
        uv[g.at[k]:g.at[k + 1], 0] = (x + 0.5 + q[:, 0] * (w - 1)) / p.atlas_size
        uv[g.at[k]:g.at[k + 1], 1] = 1 - (y + 0.5 + (1 - q[:, 1]) * (h - 1)) / p.atlas_size
    return uv


def ride_on(f, g):
    """The three body points each vertex moves with, how much of each, and how free it is to swing."""
    ids = np.zeros((len(g.P), 3), int)
    w = np.zeros((len(g.P), 3))
    loose = np.zeros(len(g.P))
    for k, p in enumerate(g.pieces):
        r = slice(g.at[k], g.at[k + 1])
        P = g.P[r]
        if p.ride == "own":
            ids[r] = p.body[:, None]
            w[r, 0] = 1
            continue
        dist = np.zeros(len(P))
        for i, q in enumerate(P):
            loc, _n, row, d = f.nearest(p.part, q)
            dist[i] = d
            if p.ride is None or (p.ride_below is not None and q[1] >= p.ride_below):
                a, b, c = f.P[f.tris[row]]
                v0, v1, v2 = b - a, c - a, loc - a
                d00, d01, d11, d20, d21 = v0 @ v0, v0 @ v1, v1 @ v1, v2 @ v0, v2 @ v1
                den = d00 * d11 - d01 * d01
                v, u = ((d11 * d20 - d01 * d21) / den, (d00 * d21 - d01 * d20) / den) if abs(den) > 1e-18 else (0, 0)
                ids[g.at[k] + i] = f.tris[row]
                w[g.at[k] + i] = np.clip([1 - v - u, v, u], 0, 1)
        if p.ride is not None:
            i2, w2 = p.ride(P)
            low = P[:, 1] < p.ride_below if p.ride_below is not None else np.ones(len(P), bool)
            at = np.arange(g.at[k], g.at[k + 1])[low]
            ids[at], w[at] = i2[low], w2[low]
        if p.loose is not None:
            loose[r] = np.clip(p.loose(P, dist), 0, 1)
    w /= np.maximum(w.sum(axis=1, keepdims=True), 1e-9)
    return ids, w, loose


def hidden_faces(f, g):
    """Body faces wholly behind the garment, a little in from its edges."""
    T = [g.T[g.tat[k]:g.tat[k + 1]] for k, p in enumerate(g.pieces) if p.hide]
    if not T:
        return []
    T = np.vstack(T)
    t = tree(g.P, T)
    skirt = any(p.ride is not None and p.ride != "own" and p.ride_below is None for p in g.pieces)
    far = 0.42 if skirt else 0.09
    low = g.P[np.unique(T)][:, 1].min()
    own = set()
    for p in g.pieces:
        if p.ride == "own":
            own |= set(p.body.tolist())
    out = []
    for fi, vs in f.faces:
        if own:
            if all(v in own for v in vs):
                out.append(fi)
            continue
        q = f.P[vs]
        if g.name in ("oxfords", "flats", "saddle_shoes"):  # the whole foot, up to the top line
            if q[:, 1].max() < 0.055 and f.bone[vs[0]] in (B["foot_l"], B["foot_r"]):
                out.append(fi)
                continue
        if f.bone[vs[0]] == B["head"] and q[:, 1].max() > f.neck + 0.03 and low < f.neck:
            continue
        n = unit(np.cross(q[1] - q[0], q[2] - q[0]))
        if skirt and q[:, 1].min() < low + 0.10:
            continue
        c = q.mean(axis=0)
        if skirt and f.bone[vs[0]] in (B["forearm_l"], B["forearm_r"]):
            continue
        ok = True
        for s in [c] + [c + (x - c) * 1.15 for x in q]:
            if t.ray_cast(Vector(s - n * 0.004), Vector(n), far if c[1] < f.waist else 0.09)[0] is None:
                ok = False
                break
        if ok:
            out.append(fi)
    return out


def covers(gs):
    """For each garment's triangles, which later ones lie over them."""
    trees = {g.name: tree(g.P, g.T) for g in gs}
    for i, g in enumerate(gs):
        mask = np.zeros(len(g.T), np.uint32)
        c = g.P[g.T]
        mid = c.mean(axis=1)
        n = unit(g.N[g.T].sum(axis=1))
        lo, hi = g.P.min(axis=0), g.P.max(axis=0)
        for o in gs[i + 1:]:
            if (o.P.min(axis=0) > hi + 0.05).any() or (o.P.max(axis=0) < lo - 0.05).any():
                continue
            t = trees[o.name]
            for k in range(len(g.T)):
                d = n[k]
                if (d * (mid[k] - [0, mid[k][1], 0.02])).sum() < 0 and abs(d[1]) < 0.7:
                    d = -d      # the inside of the cloth: look out through it
                ok = True
                for s in (mid[k], *(mid[k] + (c[k] - mid[k]) * 1.8)):
                    if t.ray_cast(Vector(s + d * 0.0004), Vector(d), 0.06)[0] is None:
                        ok = False
                        break
                if ok:
                    mask[k] |= np.uint32(1 << o.bit)
        for k, p in enumerate(g.pieces):
            if not p.hide:      # collars, cuffs, flaps: always drawn whole
                mask[g.tat[k]:g.tat[k + 1]] = 0
        g.mask = mask


def write_garment(path, f, g, uv, ids, w, loose, hides):
    """RLG1: a small binary, little endian. See registerPack() in game/src/HumanDetail.cpp."""
    P = g.P.copy()
    P[:, 1] += f.min_y
    P *= 10   # base-mesh units
    nv, nt = len(P), len(g.T)
    assert nv < 65536, (g.name, nv)
    v = np.zeros(nv, dtype=[("p", "<i2", 3), ("n", "i1", 3), ("l", "u1"), ("uv", "<u2", 2), ("b", "<u2", 3), ("w", "u1", 2)])
    v["p"] = np.round(P * 1500)
    v["n"] = np.round(g.N * 127)
    v["l"] = np.round(loose * 255)
    v["uv"] = np.round(np.clip(uv, 0, 1) * 65535)
    v["b"] = ids
    v["w"] = np.round(w[:, :2] * 255)
    t = np.zeros(nt, dtype=[("t", "<u2", 3), ("m", "<u4")])
    t["t"], t["m"] = g.T, g.mask
    with open(path, "wb") as o:
        o.write(b"RLG1" + struct.pack("<IIIi", nv, nt, len(hides), g.bit) + v.tobytes() + t.tobytes() + np.array(hides, "<u2").tobytes())


def build(pack, assets, out, only=None):
    t0 = time.time()
    f = Form(os.path.join(assets, "human"), os.path.join(ROOT, "assets", "characters", "people"), pack == "women")
    gs = []
    for bit, (name, make, atlas) in enumerate(G.WOMEN if f.female else G.MEN):
        if only and name not in only:
            continue
        g = Garment(name, atlas, make(f), bit)
        g.meshes()
        assert np.isfinite(g.P).all() and np.isfinite(g.N).all(), name
        gs.append(g)
        log("%-15s %6d points %6d triangles  %.0f s" % (name, len(g.P), len(g.T), time.time() - t0))
    return f, gs


def finish(pack, f, gs, folder):
    t0 = time.time()
    os.makedirs(folder, exist_ok=True)
    name = "fifties_" + pack
    body = f.tree["all"]
    for g in gs:
        g.ao = occlusion(g, body)
    log("shadows %.0f s" % (time.time() - t0))
    lines = ["# Redline wardrobe, made by tools/characters/period/build_period_clothes.py. Do not edit by hand.", "name " + name, "target %s.target" % name]
    write_target(os.path.join(folder, name + ".target"), f.delta)
    for a in SIZE:
        m = [g for g in gs if g.atlas == a]
        if m:
            lines.append("wardrobe " + a + " " + " ".join(paint_atlas(a, m, folder)))
    log("painted %.0f s" % (time.time() - t0))
    covers(gs)
    for g in gs:
        uv = atlas_uv(g)
        g.uv = uv
        ids, w, loose = ride_on(f, g)
        g.hides = hidden_faces(f, g)
        write_garment(os.path.join(folder, g.name + ".garment"), f, g, uv, ids, w, loose, g.hides)
        lines.append("garment %s %s.garment %s %s" % (g.name, g.name, g.name, g.atlas))
    open(os.path.join(folder, name + ".char"), "w").write("\n".join(lines) + "\n")
    log("%s written, %.1f MB, %.0f s" % (folder, sum(os.path.getsize(os.path.join(folder, x)) for x in os.listdir(folder)) / 1e6, time.time() - t0))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--assets", required=True, help="a built game's assets folder (human/ and textures/)")
    ap.add_argument("--out", default=os.path.join(ROOT, "assets", "characters"))
    ap.add_argument("--pack", choices=["men", "women"], help="only this one")
    ap.add_argument("--only", help="comma list of garments (for trying things)")
    ap.add_argument("--picture")
    ap.add_argument("--wear", help="for --picture: comma list, each name or name:r/g/b (its dye)")
    ap.add_argument("--view", default="front,rear")
    args = ap.parse_args()
    fabric.FOLDER = os.path.join(args.assets, "textures")
    if args.picture:
        import picture
        wear = [(w.split(":")[0], [float(x) for x in w.split(":")[1].split("/")] if ":" in w else (1, 1, 1)) for w in args.wear.split(",")]
        f, gs = build(args.pack or "men", args.assets, None, {n for n, _ in wear})
        folder = os.path.join("/tmp", "period_clothes")
        finish(args.pack or "men", f, gs, folder)
        picture.draw(f, gs, dict(wear), folder, args.picture, args.view.split(","))
        return
    for pack in ([args.pack] if args.pack else ["men", "women"]):
        f, gs = build(pack, args.assets, args.out, set(args.only.split(",")) if args.only else None)
        finish(pack, f, gs, os.path.join(args.out, "fifties_" + pack))


if __name__ == "__main__":
    main()
