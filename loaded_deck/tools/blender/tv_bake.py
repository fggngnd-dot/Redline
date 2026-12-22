"""Unwrapping, baking and writing for the Tokyo vehicles.

A SET is a group of nodes that share one texture sheet (colour, normal, ARM).
Each set bakes on its own and leaves its finished meshes in a cache, so one
prop can be redone without the others; `write_gltf` then gathers them all.
"""
import json
import math
import os

import bmesh
import bpy
import numpy as np
from mathutils.bvhtree import BVHTree

from tv_art import setup_cycles
from tv_geo import ISLE, flat, rad, to_blender
from tv_surface import NOW, build_material


def face_area(p):
    a = 0.0
    for q in p.f:
        for i in range(1, len(q) - 1):
            a += 0.5 * np.linalg.norm(np.cross(p.v[q[i]] - p.v[q[0]], p.v[q[i + 1]] - p.v[q[0]]))
    return a


def islands(p, L):
    """Which texture island each face belongs to, cutting the ones longer than L."""
    c = np.array([np.mean(np.array(q), axis=0) for q in p.uv])
    base = np.round((c[:, 0] + 0.0) / ISLE).astype(int)
    c[:, 0] -= base * ISLE
    key = np.zeros((len(c), 3), int)
    key[:, 0] = base
    for b in np.unique(base):
        sel = base == b
        for ax in (0, 1):
            lo, hi = c[sel, ax].min(), c[sel, ax].max()
            k = max(1, int(math.ceil((hi - lo) / L)))
            key[sel, ax + 1] = np.minimum(k - 1, ((c[sel, ax] - lo) / max(hi - lo, 1e-9) * k).astype(int))
    return [tuple(k) for k in key]


def skyline(boxes, gap):
    """Packs boxes (w, h) into the unit square at the largest scale found.
    Returns (scale, [(x, y, turned)])."""
    order = sorted(range(len(boxes)), key=lambda i: -max(boxes[i]))

    def attempt(k):
        sky = [(0.0, 0.0, 1.0)]  # x, y, width
        out = [None] * len(boxes)
        for i in order:
            best = None
            for turned in (False, True):
                w, h = boxes[i][::-1] if turned else boxes[i]
                w, h = w * k + gap, h * k + gap
                for a in range(len(sky)):
                    x, y, room, b = sky[a][0], 0.0, 0.0, a
                    if x + w > 1.0 - 1e-6:
                        break
                    while room < w - 1e-9 and b < len(sky):
                        y = max(y, sky[b][1])
                        room += sky[b][2]
                        b += 1
                    if y + h <= 1.0 and (best is None or (y + h, x) < best[:2]):
                        best = (y + h, x, y, w, h, turned)
            if best is None:
                return None
            _, x, y, w, h, turned = best
            out[i] = (x + gap / 2, y + gap / 2, turned)
            new = []
            for sx, sy, sw in sky:
                if sx + sw <= x + 1e-9 or sx >= x + w - 1e-9:
                    new.append((sx, sy, sw))
                    continue
                if sx < x:
                    new.append((sx, sy, x - sx))
                if sx + sw > x + w:
                    new.append((x + w, sy, sx + sw - x - w))
            new.append((x, y + h, w))
            # Close the seams: rounding leaves hair-wide steps that would let two pieces share a spot.
            sky, at = [], 0.0
            for sx, sy, sw in sorted(new):
                end = sx + sw
                if end - at > 1e-7:
                    sky.append((at, sy, end - at))
                    at = end
        return out

    hi = 1.0 / max(1e-9, math.sqrt(sum(w * h for w, h in boxes)))
    lo, got = 0.0, None
    for _ in range(14):
        mid = (lo + hi) / 2
        r = attempt(mid)
        if r:
            lo, got = mid, r
        else:
            hi = mid
    return lo, got


def overlap(faces, n=1024):
    """The share of the sheet that more than one face lands on (checked at texel centres, well inside each face)."""
    hits = np.zeros((n, n), np.uint8)
    for q in faces:
        q = np.asarray(q, float) * n
        for i in range(1, len(q) - 1):
            a, b, c = q[0], q[i], q[i + 1]
            d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
            lo, hi = np.floor(np.min([a, b, c], axis=0)).astype(int), np.ceil(np.max([a, b, c], axis=0)).astype(int)
            if abs(d) < 0.5 or (hi <= lo).any():
                continue
            X, Y = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
            s = ((X - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (Y - a[1])) / d
            t = ((b[0] - a[0]) * (Y - a[1]) - (X - a[0]) * (b[1] - a[1])) / d
            e = 1e-3
            ok = (s > e) & (t > e) & (s + t < 1 - e)
            yy, xx = np.nonzero(ok)
            np.add.at(hits, (np.clip(yy + lo[1], 0, n - 1), np.clip(xx + lo[0], 0, n - 1)), 1)
    return float((hits > 1).mean())


def pack(nodes, name, size):
    """One shared unwrap for every original part of a set: {part: (flip, [uv per face])}."""
    parts, seen = [], set()
    for items in nodes.values():
        for p in items:
            if p.src not in seen and not p.is_dup:
                seen.add(p.src)
                parts.append(p)
    area = sum(face_area(p) * p.dens ** 2 for p in parts)
    L = 0.24 * math.sqrt(area / 0.62)
    v, f, uv, where = [], [], [], {}
    isle = []  # which island every texture vertex belongs to
    nisle = 0
    verts_of_loop = []
    for p in parts:
        where[p.src] = len(f)
        tabs = {}
        for q, w, key in zip(p.f, p.uv, islands(p, L / p.dens)):
            if key not in tabs:
                tabs[key] = {"n": nisle}
                nisle += 1
            tab = tabs[key]  # each island gets its own vertices, so it packs as one piece
            ids = []
            for a, b in zip(q, w):
                k = (a, round(b[0], 6), round(b[1], 6))
                if k not in tab:
                    tab[k] = len(v)
                    v.append((b[0] * p.dens, b[1] * p.dens, 0.0))
                    isle.append(tab["n"])
                ids.append(tab[k])
            f.append(ids)
            verts_of_loop += ids
            uv += [(b[0] * p.dens, b[1] * p.dens) for b in w]
    me = bpy.data.meshes.new("pack")
    me.from_pydata(v, [], f)
    me.uv_layers.new(name="bake").data.foreach_set("uv", np.array(uv, np.float32).ravel())
    o = bpy.data.objects.new("pack", me)
    bpy.context.scene.collection.objects.link(o)
    for s in bpy.context.selected_objects:
        s.select_set(False)
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    bpy.context.scene.tool_settings.use_uv_select_sync = True
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    best = None
    for shape in ("CONCAVE", "AABB"):  # neither is always the better packer: keep the tighter sheet
        bpy.ops.uv.pack_islands(udim_source="CLOSEST_UDIM", rotate=True, rotate_method="CARDINAL", scale=True, merge_overlap=False,
                                margin_method="FRACTION", margin=0.0022, shape_method=shape)
        bpy.ops.object.mode_set(mode="OBJECT")
        res = np.zeros(len(me.loops) * 2, np.float32)
        me.uv_layers["bake"].data.foreach_get("uv", res)
        res = res.reshape(-1, 2)
        k = np.linalg.norm(res[1] - res[0])
        if best is None or k > best[0]:
            best = (k, res, shape)
        bpy.ops.object.mode_set(mode="EDIT")
    V, own = np.array(v)[:, :2], np.array(isle)
    lo, hi = np.full((nisle, 2), 1e9), np.full((nisle, 2), -1e9)
    np.minimum.at(lo, own, V)
    np.maximum.at(hi, own, V)
    k, spots = skyline([tuple(q) for q in hi - lo], 0.0024)
    if spots and k * np.linalg.norm(np.array(uv[1]) - np.array(uv[0])) > best[0]:
        sp = np.array([(x, y) for x, y, _ in spots])[own]
        tn = np.array([t for _, _, t in spots])[own]
        q = (V - lo[own]) * k
        h = ((hi - lo)[:, 1] * k)[own]
        q = np.where(tn[:, None], np.stack([h - q[:, 1], q[:, 0]], axis=1), q) + sp
        best = (k, q[np.array(verts_of_loop)].astype(np.float32), "SKYLINE")
    res = best[1]
    bpy.ops.object.mode_set(mode="OBJECT")
    starts = np.zeros(len(me.polygons), int)
    me.polygons.foreach_get("loop_start", starts)
    used = 0.0
    out = {}
    for p in parts:
        fs = []
        for i, q in enumerate(p.f):
            s = starts[where[p.src] + i]
            w = res[s:s + len(q)].copy()
            fs.append(w)
            used += 0.5 * abs(np.dot(w[:, 0], np.roll(w[:, 1], -1)) - np.dot(np.roll(w[:, 0], -1), w[:, 1]))
        out[p.src] = (p.flip, fs)
    lap = overlap(p2 for _, q in out.values() for p2 in q)
    if lap > 0.002:
        raise RuntimeError(f"{name}: {lap * 100:.1f}% of the sheet is used twice")
    print(f"[{name}] {len(parts)} parts, {area:.2f} m2, {math.sqrt(area / max(used, 1e-9)) / size * 1000:.2f} mm a texel, "
          f"{used * 100:.0f}% of the sheet used ({best[2]}), spans {res.min():.3f}..{res.max():.3f}", flush=True)
    bpy.data.objects.remove(o)
    bpy.data.meshes.remove(me)
    return out


def cull(nodes, around, name):
    """Drops every face nobody can ever see (backs of mouldings, the insides of boxes):
    a face goes when no ray from any of its copies gets out into the open."""
    rng = np.random.default_rng(7)
    d = rng.normal(size=(56, 3))
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    seen, total = {}, 0
    for items in nodes.values():
        v, f = [], []
        for p in items + flat(around or []):
            f += [[a + len(v) for a in q] for q in p.f]
            v += p.v.tolist()
        tree = BVHTree.FromPolygons(v, f)
        for p in items:
            ok = seen.setdefault(p.src, np.zeros(len(p.f), bool))
            for i, q in enumerate(p.f):
                if ok[i]:
                    continue
                c = p.v[list(q)]
                nn = np.cross(c[1] - c[0], c[2] - c[0])
                if len(q) > 3:
                    nn = nn + np.cross(c[2] - c[0], c[3] - c[0])
                ln = np.linalg.norm(nn)
                if ln < 1e-14:
                    continue
                nn = nn / ln
                mid = c.mean(axis=0)
                for o in (mid, *(mid + (k - mid) * 0.85 for k in c)):
                    o = o + nn * 0.0003
                    for r in d:
                        if r @ nn < 0:
                            r = -r
                        if tree.ray_cast(o, r, 4.0)[0] is None:
                            ok[i] = True
                            break
                    if ok[i]:
                        break
    gone = 0
    for k, items in nodes.items():
        out = []
        for p in items:
            ok = seen[p.src]
            total += len(ok)
            gone += int((~ok).sum())
            if ok.any():
                p = p.copy()
                p.f, p.uv = [q for q, o in zip(p.f, ok) if o], [q for q, o in zip(p.uv, ok) if o]
                out.append(p)
        nodes[k] = out
    print(f"[{name}] {gone} of {total} faces can never be seen: dropped", flush=True)


def weld_mesh(me, dist=4e-5):
    """Joins the halves and sheets of a body where they touch, so light runs smoothly across."""
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=dist)
    bm.to_mesh(me)
    bm.free()


def make_object(name, items, packed, angle=38):
    """One Blender object from parts, with its baked and its metric texture coordinates."""
    v, f, bake, metric, mats, midx = [], [], [], [], [], []
    base = 0
    for p in items:
        if p.mat not in mats:
            mats.append(p.mat)
        v.append(to_blender(p.v))
        flip0, fs = packed[p.src]
        # Every piece gets its own stretch of the pattern, except where the pattern is a printed sheet.
        jig = (0.0, 0.0) if p.mat.startswith("sheet_") else ((p.src * 0.754877) % 1.0 * 7.0, (p.src * 0.569840) % 1.0 * 7.0)
        off = 1.0 if p.is_dup else 0.0  # copies sit one sheet over: they show the same texels but never bake
        for q, w, s in zip(p.f, p.uv, fs):
            f.append([base + a for a in q])
            if p.flip != flip0:
                s = s[::-1]
            bake += [(a[0] + off, a[1]) for a in s]
            metric += [(a[0] + jig[0], a[1] + jig[1]) for a in w]
            midx.append(mats.index(p.mat))
        base += len(p.v)
    me = bpy.data.meshes.new(name)
    me.from_pydata(np.vstack(v).tolist(), [], f)
    if len(me.loops) != len(bake):
        raise RuntimeError(name + ": Blender dropped faces")
    for ln, dat in (("bake", bake), ("metric", metric)):
        me.uv_layers.new(name=ln).data.foreach_set("uv", np.array(dat, np.float32).ravel())
    me.polygons.foreach_set("material_index", np.array(midx, np.int32))
    for m in mats:
        me.materials.append(build_material(m))
    me.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
    weld_mesh(me)
    me.set_sharp_from_angle(angle=rad(angle))
    me.update()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    wn = o.modifiers.new("wn", "WEIGHTED_NORMAL")
    wn.mode = "FACE_AREA_WITH_ANGLE"
    wn.weight = 100
    wn.keep_sharp = True
    dg = bpy.context.evaluated_depsgraph_get()
    done = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    o.modifiers.clear()
    o.data = done
    done.uv_layers.active = done.uv_layers["bake"]
    done.uv_layers["bake"].active_render = True
    return o


def dilate(img, mask, steps=10):
    img, mask = img.copy(), mask.astype(np.float32).copy()
    for _ in range(steps):
        acc, cnt = np.zeros_like(img), np.zeros_like(mask)
        for sh in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            m = np.roll(mask, sh, (0, 1))
            acc += np.roll(img, sh, (0, 1)) * m[..., None]
            cnt += m
        new = (mask == 0) & (cnt > 0)
        img[new] = acc[new] / cnt[new][:, None]
        mask[new] = 1
    return img, mask


def push_pull(img, mask):
    """Spreads the painted texels over the empty ones, so far mipmaps never pull in black."""
    levels = [np.concatenate([img * mask[..., None], mask[..., None]], axis=2).astype(np.float32)]
    while levels[-1].shape[0] > 1:
        q = levels[-1]
        levels.append(q.reshape(q.shape[0] // 2, 2, q.shape[1] // 2, 2, q.shape[2]).mean(axis=(1, 3)))
    cur = levels[-1][..., :-1] / np.maximum(levels[-1][..., -1:], 1e-6)
    for q in reversed(levels[:-1]):
        up = np.repeat(np.repeat(cur, 2, axis=0), 2, axis=1)
        w = q[..., -1:]
        cur = np.where(w > 0, q[..., :-1] / np.maximum(w, 1e-6), up)
    return np.where(mask[..., None] > 0, img, cur)


def save_image(px, path, quality):
    h, w = px.shape[:2]
    im = bpy.data.images.new("save", w, h, alpha=False)
    buf = np.ones((h, w, 4), np.float32)
    buf[..., :3] = np.clip(px, 0, 1)
    im.pixels.foreach_set(buf.ravel())
    im.filepath_raw = path
    im.file_format = "JPEG"
    im.save(quality=quality)
    bpy.data.images.remove(im)


def bake_set(name, nodes, out, size=2048, samples=32, variants=()):
    """Unwraps, bakes and saves <name>_color/_normal/_arm.jpg; returns the finished meshes."""
    sc = bpy.context.scene
    # "!" holds the prop's other half (baked in its own set): it only casts shade here.
    around = nodes.pop("!", None)
    nodes = {k: flat(q) for k, q in nodes.items()}
    cull(nodes, around, name)
    packed = pack(nodes, name, size)
    objs = {k: make_object(k, items, packed) for k, items in nodes.items()}
    if around:
        v, f = [], []
        for q in flat(around):
            f += [[a + len(v) for a in face] for face in q.f]
            v += to_blender(q.v).tolist()
        me = bpy.data.meshes.new("around")
        me.from_pydata(v, [], f)
        bpy.context.scene.collection.objects.link(bpy.data.objects.new("around", me))
    setup_cycles(sc, samples)
    sc.cycles.max_bounces = 0
    own = {}
    mask = np.zeros((size, size), np.float32)
    buf = np.zeros(size * size * 4, np.float32)
    for pas in ("color", "arm", "normal", *("color_" + q for q in variants)):
        var = pas[6:] if pas.startswith("color_") else ""
        if var:  # another paint scheme: the same car with its colours mixed again
            NOW["variant"] = var
            for o in objs.values():
                for sl in o.material_slots:
                    sl.material = build_material(sl.material["surface"])
            NOW["variant"] = ""
        im = bpy.data.images.new("bake_" + pas, size, size, alpha=True, float_buffer=True)
        im.colorspace_settings.name = "Non-Color"
        acc = np.zeros((size, size, 3), np.float32)
        for k, o in objs.items():
            for q in objs.values():
                q.hide_render = q is not o  # each node is baked alone: they all share the origin
                q.select_set(q is o)
            bpy.context.view_layer.objects.active = o
            for mt in o.data.materials:
                nt = mt.node_tree
                nt.nodes["BAKE"].image = im
                nt.nodes.active = nt.nodes["BAKE"]
                nt.links.new(nt.nodes["PASS_" + pas.split("_")[0]].outputs[0], nt.nodes["OUT"].inputs[0])
            bpy.ops.object.bake(type="NORMAL" if pas == "normal" else "EMIT", margin=0, use_clear=True,
                                target="IMAGE_TEXTURES", normal_space="TANGENT", uv_layer="bake")
            im.pixels.foreach_get(buf)
            px = buf.reshape(size, size, 4)
            if pas == "color":
                own[k] = px[..., 3] > 0.5
                mask[own[k]] = 1
            acc[own[k]] = px[..., :3][own[k]]
        bpy.data.images.remove(im)
        if pas.startswith("color"):
            acc = np.where(acc <= 0.0031308, acc * 12.92, 1.055 * np.maximum(acc, 1e-9) ** (1 / 2.4) - 0.055)
        a2, m2 = dilate(acc, mask)
        full = push_pull(a2, m2)
        if pas == "normal":
            full = np.where(m2[..., None] > 0, full, np.array([0.5, 0.5, 1.0], np.float32))
        file = f"{name}_{var}_color.jpg" if var else f"{name}_{pas}.jpg"
        save_image(full, os.path.join(out, file), 95 if pas == "normal" else 92)
        if mask.any():
            print(f"[{name}] {pas}: {mask.mean() * 100:.0f}% painted, mean {np.round(acc[mask > 0].mean(axis=0), 3)}", flush=True)
    return objs


def mesh_arrays(o):
    """A finished mesh in the game's frame: positions, normals, uvs, triangles."""
    me = o.data
    me.calc_loop_triangles()
    nl = len(me.loops)
    vi, co = np.zeros(nl, np.int32), np.zeros(len(me.vertices) * 3, np.float32)
    nr, uv = np.zeros(nl * 3, np.float32), np.zeros(nl * 2, np.float32)
    tri = np.zeros(len(me.loop_triangles) * 3, np.int32)
    me.loops.foreach_get("vertex_index", vi)
    me.vertices.foreach_get("co", co)
    me.corner_normals.foreach_get("vector", nr)
    me.uv_layers["bake"].data.foreach_get("uv", uv)
    me.loop_triangles.foreach_get("loops", tri)
    co, nr, uv = co.reshape(-1, 3)[vi], nr.reshape(-1, 3), uv.reshape(-1, 2)
    pos = np.stack([co[:, 0], co[:, 2], -co[:, 1]], axis=1)
    nrm = np.stack([nr[:, 0], nr[:, 2], -nr[:, 1]], axis=1)
    uv = np.stack([uv[:, 0], 1.0 - uv[:, 1]], axis=1)  # glTF's v runs down the picture
    key = np.concatenate([np.round(pos * 1e5), np.round(nrm * 400), np.round(uv * 16384)], axis=1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    idx = inv.reshape(-1)[tri].reshape(-1, 3)
    P, N = pos[first], nrm[first]
    idx = idx[(idx[:, 0] != idx[:, 1]) & (idx[:, 1] != idx[:, 2]) & (idx[:, 0] != idx[:, 2])]
    ar = np.linalg.norm(np.cross(P[idx[:, 1]] - P[idx[:, 0]], P[idx[:, 2]] - P[idx[:, 0]]), axis=1)
    idx = idx[ar > 1e-12]
    N = N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    return P.astype(np.float32), N.astype(np.float32), uv[first].astype(np.float32), idx.astype(np.uint32)


PLAIN = {  # untextured materials for glass and lamps: linear colour, roughness, metalness
    "glass": ((0.80, 0.86, 0.84), 0.03, 0.0), "lamp_head": ((0.78, 0.80, 0.84), 0.1, 0.9),
    "lamp_tail": ((0.42, 0.01, 0.01), 0.15, 0.0), "lamp_amber": ((0.8, 0.36, 0.02), 0.15, 0.0)}
KIND = {"lamp_head": 0.0, "lamp_tail": 1.0, "lamp_amber": 3.0, "glass": 0.0}


def plain_arrays(name, items):
    """Glass and lamp lenses: no texture. A lamp's texture coordinate u says which lamp it is, the way
    Material::Lamp reads it (0 head, 1 tail, 3 indicator, + 0.25 on the vehicle's right, which is -X)."""
    out = []
    for mat in dict.fromkeys(p.mat for p in items):
        v, f, uv, base = [], [], [], 0
        for p in items:
            if p.mat != mat:
                continue
            v.append(to_blender(p.v))
            k = KIND[mat] + (0.25 if p.v[:, 0].mean() < -0.02 and mat != "glass" else 0.0)
            for q in p.f:
                f.append([base + a for a in q])
                uv += [(k, 1.0)] * len(q)
            base += len(p.v)
        me = bpy.data.meshes.new(name)
        me.from_pydata(np.vstack(v).tolist(), [], f)
        me.uv_layers.new(name="bake").data.foreach_set("uv", np.array(uv, np.float32).ravel())
        me.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
        me.set_sharp_from_angle(angle=rad(40))
        me.update()
        o = bpy.data.objects.new(name, me)
        out.append((mat, mesh_arrays(o)))
    return out


def write_gltf(path, parts, pivots):
    """parts: [(node, material, (P, N, UV, I))]. A node may use several materials. pivots: where each
    node's origin sits on its vehicle; its mesh is written round that point. A material that is not in
    PLAIN has <material>_color/_arm/_normal.jpg; "a+b" wears set a's shapes with scheme b's colours."""
    blob = bytearray()
    views, accs, meshes, nodes, done = [], [], [], [], {}

    def view(arr, target):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": arr.nbytes, "target": target})
        blob.extend(arr.tobytes())
        return len(views) - 1

    snames = list(dict.fromkeys(s for _, s, _ in parts))
    for name, st, arr in parts:
        P, N, UV, I = arr
        if id(arr) not in done:
            P = (P - np.array(pivots.get(name, (0, 0, 0)), np.float32)).astype(np.float32)
            small = len(P) < 65536
            ix = I.astype(np.uint16 if small else np.uint32).ravel()
            done[id(arr)] = len(accs)
            accs += [{"bufferView": view(P, 34962), "componentType": 5126, "count": len(P), "type": "VEC3",
                      "min": [float(q) for q in P.min(axis=0)], "max": [float(q) for q in P.max(axis=0)]},
                     {"bufferView": view(N, 34962), "componentType": 5126, "count": len(N), "type": "VEC3"},
                     {"bufferView": view(UV, 34962), "componentType": 5126, "count": len(UV), "type": "VEC2"},
                     {"bufferView": view(ix, 34963), "componentType": 5123 if small else 5125, "count": len(ix), "type": "SCALAR"}]
        a = done[id(arr)]
        prim = {"attributes": {"POSITION": a, "NORMAL": a + 1, "TEXCOORD_0": a + 2}, "indices": a + 3, "material": snames.index(st)}
        old = next((m for m in meshes if m["name"] == name), None)
        if old:
            old["primitives"].append(prim)
            continue
        meshes.append({"name": name, "primitives": [prim]})
        nodes.append({"name": name, "mesh": len(meshes) - 1, **({"translation": [round(float(q), 5) for q in pivots[name]]} if name in pivots else {})})
    images, textures, mats, at = [], [], [], {}

    def tex(uri):
        if uri not in at:
            at[uri] = len(images)
            images.append({"uri": uri, "mimeType": "image/jpeg"})
            textures.append({"source": at[uri], "sampler": 0})
        return {"index": at[uri]}

    for s in snames:
        if s in PLAIN:
            c, r, m = PLAIN[s]
            mats.append({"name": s, "pbrMetallicRoughness": {"baseColorFactor": [*c, 0.25 if s == "glass" else 1.0], "roughnessFactor": r, "metallicFactor": m},
                         **({"alphaMode": "BLEND"} if s == "glass" else {})})
            continue
        base, _, var = s.partition("+")
        mats.append({"name": base + ("_" + var if var else ""),
                     "pbrMetallicRoughness": {"baseColorTexture": tex(f"{base}{'_' + var if var else ''}_color.jpg"), "metallicRoughnessTexture": tex(base + "_arm.jpg")},
                     "normalTexture": tex(base + "_normal.jpg"), "occlusionTexture": tex(base + "_arm.jpg")})
    binname = os.path.splitext(os.path.basename(path))[0] + ".bin"
    g = {"asset": {"version": "2.0", "generator": "Loaded Deck make_tokyo_vehicles.py"}, "scene": 0,
         "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes, "meshes": meshes, "materials": mats, "textures": textures,
         "images": images, "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
         "accessors": accs, "bufferViews": views, "buffers": [{"uri": binname, "byteLength": len(blob)}]}
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(g, fh, indent=1)
        fh.write("\n")
    with open(os.path.join(os.path.dirname(path), binname), "wb") as fh:
        fh.write(bytes(blob))


def reset():
    """Forgets everything that belonged to the last Blender file."""
    import tv_art
    tv_art._fonts.clear()
    tv_art._glyphs.clear()
    tv_art.ART.clear()


def draft(path, nodes):
    """Shapes only, in flat colours, for a quick look (preview_tokyo_vehicles.py --draft)."""
    for k, items in nodes.items():
        mats, v, f, mi, base = [], [], [], [], 0
        for p in items:
            if p.mat not in mats:
                mats.append(p.mat)
            v.append(to_blender(p.v))
            f += [[base + a for a in q] for q in p.f]
            mi += [mats.index(p.mat)] * len(p.f)
            base += len(p.v)
        me = bpy.data.meshes.new(k)
        me.from_pydata(np.vstack(v).tolist(), [], f)
        me.polygons.foreach_set("material_index", np.array(mi, np.int32))
        me.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
        for m in mats:
            me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
        if not k.endswith("_glass"):
            weld_mesh(me)
        me.set_sharp_from_angle(angle=rad(38))
        o = bpy.data.objects.new(k, me)
        bpy.context.scene.collection.objects.link(o)
        wn = o.modifiers.new("wn", "WEIGHTED_NORMAL")
        wn.weight, wn.keep_sharp = 100, True
    bpy.ops.wm.save_as_mainfile(filepath=path)
