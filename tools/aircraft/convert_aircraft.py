#!/usr/bin/env python3
"""Turns one of vvslov's handed-over aircraft (aircraft-models-*.zip: <key>.glb, <key>_lods.glb, <key>.json) into
the game's aircraft packs:

  <out>/<slug>/<slug>.airpack        light: LOD1, LOD2 and LOD3, every moving piece on its own ("<piece>@<lod>"),
                                     its windows apart ("<piece>_glass@<lod>": drawn see-through)
  <out>/<slug>/<slug>.near.airpack   the full model ("<piece>@0"), its lounge's dance floor split out by colour
                                     ("dance_<tile>@0" lit, "dance_<tile>_off@0" dark), and "collide@0": the cabin's
                                     floors, stairs, walls and furniture that people walk on and bump into.
  <out>/<slug>/<slug>.air            how the pieces move (pivot, axis, limits, parent), the named points (seats,
                                     lamps, hubs), the ground data and the painted skins.
  <out>/<slug>/skin_<x>_{color,normal,orm}.<jpg|png>
                                     the drawn paint, shrunk to 2048 pixels (the game's texture size).

    python3 tools/aircraft/convert_aircraft.py /tmp/air/sol solstice --slug kestren-solstice --out DIR
    python3 tools/aircraft/convert_aircraft.py --polish DIR/<slug>   (re-polish an aircraft converted before)

The packs are the cars' RLCARPK3 layout (tools/cars/newset/convert.py write_pack), read by readOneOffPack. The files
stand nose +Z, up +Y, the aircraft's left +X (the .json's Blender frame is nose +X, left +Y, up +Z), origin on the
thrust line in level flight: the game keeps that frame and origin. A painted surface carries its real texture
coordinates and the material number 200 + k for skin k (a, b, c), which the game turns into its texture layer.
No Blender needed.
"""
import argparse
import io
import json
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "cars", "newset"))
import convert as car  # noqa: E402
from glb import Glb  # noqa: E402

SKINS = ("skin_a", "skin_b", "skin_c")
SKIN_BASE = 200
TEX_SIZE = 2048
# Lit dance-floor tiles (the Solstice's lounge): drawn lit or dark by the game to the music's beat.
TILES = re.compile(r"^tile_[a-z]$")
# Lamps the game lights itself at the named points (nav lights, beacons, strobes): the lenses keep their colour.
LAMP_GLOW = ("nav_red", "nav_green", "nav_white")


# A model built standing nose up on its wheels (a taildragger: the files' ground "pitch") is levelled as it's read,
# turned nose down about the ground under its main wheels, so its frame is the flying attitude the game expects:
# (rotation, about) in the game frame, or None for one built level.
LEVEL = None


def level(P, direction=False):
    """Positions (or directions) of the model as built, in the game frame, levelled (see LEVEL)."""
    if LEVEL is None:
        return P
    R, c = LEVEL
    P = np.asarray(P, dtype=float)
    return P @ R.T if direction else (P - c) @ R.T + c


def set_level(info):
    """LEVEL for the model its json describes: nose down by its standing pitch, about the ground under the main
    wheels' axle."""
    global LEVEL
    LEVEL = None
    gr = info.get("ground", {})
    if gr.get("pitch"):
        a = np.radians(gr["pitch"])
        mains = [p["pivot"][0] for n, p in info["pieces"].items() if n.startswith("main_wheel")]
        c = np.array([0.0, gr["height"], float(np.mean(mains))])
        LEVEL = (np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]]), c)


def blender_to_game(v, direction=False):
    """Blender (nose +X, left +Y, up +Z) to the game's frame (nose +Z, left +X, up +Y), levelled."""
    x, y, z = v
    return [float(q) for q in level([float(y), float(z), float(x)], direction)]


class Lit:
    """A glTF material as the game draws it: (engine material, sRGB colour, uv.x)."""

    def __init__(self, g):
        self.g = g
        self.cache = {}

    def mean(self, texture, srgb=False):
        """The average of a texture's RGB (0-1; linear, from an sRGB colour texture)."""
        key = ("tex", texture, srgb)
        if key not in self.cache:
            from PIL import Image
            v = self.g.j["bufferViews"][self.g.j["images"][self.g.j["textures"][texture]["source"]]["bufferView"]]
            data = self.g.bin[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
            a = np.asarray(Image.open(io.BytesIO(data)).convert("RGB").resize((64, 64)), np.float64) / 255.0
            if srgb:
                a = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
            self.cache[key] = a.reshape(-1, 3).mean(0)
        return self.cache[key]

    def __call__(self, i):
        if i in self.cache:
            return self.cache[i]
        m = self.g.j["materials"][i] if i >= 0 else {"name": ""}
        name = m.get("name", "")
        pbr = m.get("pbrMetallicRoughness", {})
        info = {"name": name, "color": list(pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1])),
                "metal": pbr.get("metallicFactor", 1.0), "rough": pbr.get("roughnessFactor", 1.0),
                "emit": m.get("emissiveFactor", [0, 0, 0]), "alpha": m.get("alphaMode", "OPAQUE")}
        # A textured material (the Leeward's cabin: fabric, panels, carpet) leaves its factors at glTF's 1.0 and
        # keeps its look in the textures: metallic 1 would draw every seat as chrome. The game draws these in one
        # colour, so they take the textures' averages (the factors multiply them, as glTF says).
        if "baseColorTexture" in pbr:
            c = self.mean(pbr["baseColorTexture"]["index"], srgb=True)
            info["color"] = [info["color"][k] * c[k] for k in range(3)] + [1]
        elif "baseColorFactor" not in pbr:
            info["color"] = [0.8, 0.8, 0.8, 1]
        if "metallicRoughnessTexture" in pbr:
            mr = self.mean(pbr["metallicRoughnessTexture"]["index"])
            info["metal"] *= mr[2]
            info["rough"] *= mr[1]
        if name in SKINS:
            r = (SKIN_BASE + SKINS.index(name), (1.0, 1.0, 1.0), None)
        elif "KHR_materials_transmission" in m.get("extensions", {}) and name not in car.SEE_THROUGH:
            # Lenses and other clear covers: the cars leave them out so the lamp behind shows; here they are
            # mostly window glass and instrument covers, drawn as the see-through glass.
            r = (car.GLASS, tuple(car.srgb(info["color"][:3])), 3.0)
        elif max(info["emit"] or [0, 0, 0]) > 0.01:
            # Lit in its own colour all the time (cabin LEDs, screens, neon, the nav lamps' lenses).
            r = (car.EMIT, tuple(car.srgb(info["emit"])), 0.0)
        else:
            mat, col, u = car.look(info)
            if mat == car.LAMP:  # a car's ignition-lit display: an aircraft's is lit while anyone's aboard
                mat = car.EMIT
            if mat == car.PAINT and u is not None and u >= 0.0:
                # A material named plain "paint" is a car's body colour, tinted per car (white when untinted):
                # an aircraft's is its own fixed colour (the Cranefly's orange tank and intakes).
                col, u = tuple(car.srgb(info["color"][:3])), -1.0 - u
            r = (mat, col, u)
        self.cache[i] = r
        return r


def texcoords(g, prim_index_map):
    """TEXCOORD_0 of every primitive, keyed (mesh, primitive)."""
    out = {}
    for mi, mesh in enumerate(g.j["meshes"]):
        for pi, p in enumerate(mesh["primitives"]):
            if "TEXCOORD_0" in p["attributes"]:
                out[(mi, pi)] = g._acc(p["attributes"]["TEXCOORD_0"])
    return out


def pieces_of(g, strip=""):
    """[(piece name, [(P, N, UV, T, material)])] in the game frame, every node with a mesh."""
    uvs = texcoords(g, None)
    out = []
    for i, n in enumerate(g.j["nodes"]):
        if "mesh" not in n:
            continue
        w = g.world[i]
        rot = w[:3, :3]
        nrm = np.linalg.inv(rot).T
        prims = []
        for pi, p in enumerate(g.j["meshes"][n["mesh"]]["primitives"]):
            if p.get("mode", 4) != 4:
                continue
            P = g._acc(p["attributes"]["POSITION"])
            N = g._acc(p["attributes"]["NORMAL"]) if "NORMAL" in p["attributes"] else np.zeros_like(P)
            T = g._acc(p["indices"]).reshape(-1, 3) if "indices" in p else np.arange(len(P)).reshape(-1, 3)
            P = level(P @ rot.T + w[:3, 3])
            N = level(N @ nrm.T, True)
            N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
            U = uvs.get((n["mesh"], pi), np.zeros((len(P), 2)))
            prims.append((P, N, U, T, p.get("material", -1)))
        name = n.get("name", "")
        if strip and name.endswith(strip):
            name = name[: -len(strip)]
        out.append((name, prims))
    return out


# Ways in added by hand where a model's inside has none a person can walk (spec "cut" and "add", the full model
# only): "cut" boxes (x0, x1, y0, y1, z0, z1) take the body's surfaces out of a box, clipped at its faces (a
# stairwell through a deck, a doorway through a bulkhead); "add" parts are built here, plain steel in the
# model's own materials: ("stair", x0, x1, y0, y1, z0, z1, steps) climbs from y0 at z0 to y1 at z1 (treads,
# risers, stringers and a handrail each side, or on one: a last (rail x0, rail x1)), ("box", x0, x1, y0, y1, z0, z1, material) a block (a rail, a
# jamb, a step), ("hidden", ...) a block people stand on that isn't drawn.
def _clip(poly, axis, val, keep_below):
    """Sutherland-Hodgman: the part of a convex polygon [(p, n, uv)] on one side of the plane axis = val."""
    out = []
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]
        ina = (a[0][axis] <= val) == keep_below
        inb = (b[0][axis] <= val) == keep_below
        if ina:
            out.append(a)
        if ina != inb:
            t = (val - a[0][axis]) / (b[0][axis] - a[0][axis])
            out.append(tuple(a[k] + t * (b[k] - a[k]) for k in range(3)))
    return out


def cut_prims(prims, boxes):
    res = []
    for P, N, U, T, m in prims:
        tri = P[T]
        lo, hi = tri.min(1), tri.max(1)
        hit = np.zeros(len(T), bool)
        for x0, x1, y0, y1, z0, z1 in boxes:
            hit |= ((lo[:, 0] < x1) & (hi[:, 0] > x0) & (lo[:, 1] < y1) & (hi[:, 1] > y0) & (lo[:, 2] < z1) &
                    (hi[:, 2] > z0))
        if not hit.any():
            res.append((P, N, U, T, m))
            continue
        nP, nN, nU, nT = [P], [N], [U[:, :2]], [T[~hit]]
        n = len(P)
        for t in T[hit]:
            polys = [[(P[i].copy(), N[i].copy(), U[i, :2].copy()) for i in t]]
            for b in boxes:
                nxt = []
                for poly in polys:
                    rest = poly
                    for axis, lo_v, hi_v in ((0, b[0], b[1]), (1, b[2], b[3]), (2, b[4], b[5])):
                        if len(rest) < 3:
                            break
                        nxt.append(_clip(rest, axis, lo_v, True))
                        rest = _clip(rest, axis, lo_v, False)
                        if len(rest) < 3:
                            break
                        nxt.append(_clip(rest, axis, hi_v, False))
                        rest = _clip(rest, axis, hi_v, True)
                polys = [q for q in nxt if len(q) >= 3]
            for poly in polys:
                nP.append(np.array([v[0] for v in poly])); nN.append(np.array([v[1] for v in poly]))
                nU.append(np.array([v[2] for v in poly]))
                nT.append(np.array([[n, n + k, n + k + 1] for k in range(1, len(poly) - 1)], dtype=T.dtype))
                n += len(poly)
        res.append((np.concatenate(nP), np.concatenate(nN), np.concatenate(nU), np.concatenate(nT), m))
    return res


def _block(x0, x1, y0, y1, z0, z1):
    """A box's 24 corners (each face its own four, for flat normals), normals and 12 triangles."""
    c = np.array([[x0, y0, z0], [x1, y0, z0], [x1, y1, z0], [x0, y1, z0],
                  [x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]])
    faces = [((0, 3, 2, 1), (0, 0, -1)), ((4, 5, 6, 7), (0, 0, 1)), ((0, 4, 7, 3), (-1, 0, 0)),
             ((1, 2, 6, 5), (1, 0, 0)), ((0, 1, 5, 4), (0, -1, 0)), ((3, 7, 6, 2), (0, 1, 0))]
    P, N, T = [], [], []
    for k, (f, nrm) in enumerate(faces):
        P += [c[i] for i in f]; N += [nrm] * 4
        T += [[4 * k, 4 * k + 1, 4 * k + 2], [4 * k, 4 * k + 2, 4 * k + 3]]
    return np.array(P, float), np.array(N, float), np.array(T)


def added_blocks(parts):
    """[(box, material name, drawn)] of the spec's "add" parts."""
    out = []
    for part in parts:
        kind = part[0]
        if kind == "stair":
            x0, x1, y0, y1, z0, z1, steps = part[1:8]
            sides = part[8] if len(part) > 8 else (True, True)  # (a rail on the x0 side, on the x1 side)
            rise, run = (y1 - y0) / steps, (z1 - z0) / steps
            for i in range(steps):
                ya, za = y0 + i * rise, z0 + i * run
                zb = za + run
                # The tread (a step top across the stair), and the riser closing the step below it.
                out.append(((x0, x1, ya + rise - 0.04, ya + rise, min(za, zb), max(za, zb)), "tread", True))
                out.append(((x0 + 0.03, x1 - 0.03, ya, ya + rise - 0.04, min(za, za + 0.03 * np.sign(run)),
                             max(za, za + 0.03 * np.sign(run))), "steel", True))
                # Stringers and handrail posts every other step.
                for x, railed in ((x0 - 0.05, sides[0]), (x1, sides[1])):
                    if not railed:  # (left open: stepped off sideways at the top)
                        continue
                    out.append(((x, x + 0.05, ya - 0.12, ya + rise + 0.06, min(za, zb), max(za, zb)), "steel", True))
                    if i % 2 == 0:
                        out.append(((x + 0.01, x + 0.04, ya + rise, ya + rise + 0.95, za + 0.5 * run - 0.015,
                                     za + 0.5 * run + 0.015), "steel", True))
                    out.append(((x + 0.005, x + 0.045, ya + rise + 0.92, ya + rise + 0.96, min(za, zb), max(za, zb)),
                                "steel", True))
        elif kind == "stairx":  # the same, climbing along x: (z0, z1, y0, y1, x0, x1, steps)
            z0, z1, y0, y1, x0, x1, steps = part[1:8]
            for box, name, shown in added_blocks([("stair", z0, z1, y0, y1, x0, x1, steps) + tuple(part[8:])]):
                out.append(((box[4], box[5], box[2], box[3], box[0], box[1]), name, shown))
        elif kind in ("box", "hidden"):
            out.append((tuple(part[1:7]), part[7] if len(part) > 7 else "steel", kind == "box"))
    return out


def edit_body(g, prims, spec, drawn):
    """The body's surfaces with the spec's cuts and added parts (drawn: for the picture, else for walking on)."""
    if spec.get("cut"):
        prims = cut_prims(prims, spec["cut"])
    names = [m.get("name", "") for m in g.j.get("materials", [])]

    def mat(name):
        for want in ((name,) if name != "tread" else ("panel_black", "rubber", "dark")) + ("steel", "alu"):
            if want in names:
                return names.index(want)
        return -1
    for box, name, shown in added_blocks(spec.get("add", ())):
        if drawn and not shown:
            continue
        P, N, T = _block(*box[0:2], *box[2:4], *box[4:6])
        prims = prims + [(P, N, np.zeros((len(P), 2)), T, mat(name))]
    return prims


class Mesh:
    def __init__(self):
        self.P, self.N, self.C, self.M, self.U, self.T = [], [], [], [], [], []
        self.n = 0

    def add(self, P, N, U, T, mat, col, u):
        if not len(T):
            return
        f = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
        keep = (f * f).sum(1) > 1e-16
        T = T[keep]
        if not len(T):
            return
        self.P.append(P); self.N.append(N); self.T.append(T + self.n)
        self.C.append(np.tile(col, (len(P), 1))); self.M.append(np.full(len(P), mat, np.uint8))
        if mat >= SKIN_BASE:
            self.U.append(U[:, :2].astype(np.float64))
        else:
            self.U.append(np.tile([u or 0.0, 0.0], (len(P), 1)))
        self.n += len(P)

    def arrays(self):
        if not self.P:
            return None
        return (np.concatenate(self.P), np.concatenate(self.N), np.concatenate(self.C), np.concatenate(self.M),
                np.concatenate(self.U), np.concatenate(self.T))

    def triangles(self):
        return sum(len(t) for t in self.T)


def compact(a):
    """Drops the points no triangle uses (a primitive keeps all of its points even when its triangles are split)."""
    P, N, C, M, U, T = a
    used = np.zeros(len(P), bool)
    used[T.ravel()] = True
    remap = np.cumsum(used) - 1
    return P[used], N[used], C[used], M[used], U[used], remap[T]


def cabin_box(spec):
    """The fuselage's inside where people walk (game frame): x half width, y range, z range."""
    c = spec.get("cabin")
    return c if c else None


def collision(prims_body, box, passages=()):
    """Triangles of the body inside the cabin box: floors, stairs, walls, seats, bars, the lounge. A passage
    (x0, x1, y0, y1, z0, z1) clears the triangles inside it: a doorway modelled narrower than the walking
    capsule (0.56 m wide, 1.78 m tall) is opened out for it, though it's still drawn as modelled."""
    hx, y0, y1, z0, z1 = box
    Ps, Ts, n = [], [], 0
    for P, N, U, T, m in prims_body:
        c = P[T].mean(1)
        ins = (np.abs(c[:, 0]) < hx) & (c[:, 1] > y0) & (c[:, 1] < y1) & (c[:, 2] > z0) & (c[:, 2] < z1)
        lo, hi = P[T].min(1), P[T].max(1)
        for px0, px1, py0, py1, pz0, pz1 in passages:
            # Any triangle reaching into the passage (a lintel spanning it goes with the jambs' edges).
            ins &= ~((lo[:, 0] < px1) & (hi[:, 0] > px0) & (lo[:, 1] < py1) & (hi[:, 1] > py0) & (lo[:, 2] < pz1) & (hi[:, 2] > pz0))
        if not ins.any():
            continue
        t = T[ins]
        Ps.append(P); Ts.append(t + n); n += len(P)
    P = np.concatenate(Ps); T = np.concatenate(Ts)
    a = compact((P, np.tile([0.0, 1.0, 0.0], (len(P), 1)), np.zeros((len(P), 3)), np.zeros(len(P), np.uint8),
                 np.zeros((len(P), 2)), T))
    return a


def _fill_from(values, weight, blur=6):
    """Each pixel's weighted mean of the values round it, filled in from coarser and coarser levels (push-pull)
    where nothing with weight lies near: values HxWxC float, weight HxW 0..1."""
    from PIL import Image, ImageFilter

    def down(a):
        h, w = a.shape[:2]
        a = a[: h - h % 2, : w - w % 2]
        return 0.25 * (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2])

    def box(a, r, axis):
        pad = [(0, 0)] * a.ndim
        pad[axis] = (r + 1, r)
        cs = np.cumsum(np.pad(a, pad, mode="edge"), axis=axis, dtype=np.float64)
        n = a.shape[axis]
        hi = np.take(cs, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis)
        lo = np.take(cs, np.arange(0, n), axis=axis)
        return ((hi - lo) / (2 * r + 1)).astype(np.float32)

    def blurred(a):
        r = max(1, int(round(blur * 0.58)))  # three box passes: close to a Gaussian of that radius
        for _ in range(3):
            a = box(box(a, r, 0), r, 1)
        return a

    vw = np.concatenate([values * weight[..., None], weight[..., None]], axis=2).astype(np.float32)
    levels = [vw]
    while min(levels[-1].shape[:2]) > 1:  # (down to one texel: a region with no weight anywhere near still gets the mean)
        levels.append(down(levels[-1]))
    filled = None
    for lv in reversed(levels):
        lv = blurred(lv) if lv is levels[0] else lv
        if filled is not None:
            up = np.repeat(np.repeat(filled, 2, axis=0), 2, axis=1)
            h, w = lv.shape[:2]
            up = np.pad(up, ((0, max(0, h - up.shape[0])), (0, max(0, w - up.shape[1])), (0, 0)), mode="edge")[:h, :w]
            for _ in range(2):  # (smoothed: a plain repeat leaves the coarse levels' squares in a big fill)
                up = box(box(up, 1, 0), 1, 1)
            wgt = np.clip(lv[..., -1:] * 4.0, 0.0, 1.0) * (lv[..., -1:] > 1e-3)
            mean = np.where(lv[..., -1:] > 1e-3, lv[..., :-1] / np.maximum(lv[..., -1:], 1e-3), 0.0)  # (summed-area round-off: no tiny weights)
            lv = np.concatenate([mean * wgt + up[..., :-1] * (1.0 - wgt), np.ones_like(wgt)], axis=2)
        else:
            mean = np.where(lv[..., -1:] > 1e-3, lv[..., :-1] / np.maximum(lv[..., -1:], 1e-3), 0.0)  # (summed-area round-off: no tiny weights)
            lv = np.concatenate([mean, np.ones_like(lv[..., -1:])], axis=2)
        filled = lv
    return filled[..., :-1]


def polish_skin(color, orm):
    """Bare polished metal, as it should read in the game (PIL RGB images in, the same out).

    The handed-over skins paint "polish variation" as hard specks a few pixels across: white flecks
    in the colour, and in the ORM map dielectric (metal 0), half-rough dots scattered over metal that
    is otherwise roughness 0, a perfect mirror. In the game the mirror showed the sky's deep blue and
    every speck a hard white blotch (the Hoarfrost and the bare-metal helicopters read as reflected
    clouds broken into pieces). Polished aluminium is never a perfect mirror (roughness ~0.1-0.25)
    and its wear is soft: scuffs and swirls, not holes in the metal. So: specks inside a metal panel
    become metal again, a little rougher where they were, in the panel's own colour; the metal's
    roughness gets a floor and is smoothed. Painted areas and large markings (bigger than the specks)
    are left alone.
    """
    from PIL import Image, ImageFilter
    o = np.asarray(orm, dtype=np.float32).copy()
    size = orm.size
    metal = Image.fromarray(((o[..., 2] > 127) * 255).astype(np.uint8))
    # A speck: dielectric, half rough (the painted areas round it are smoother), with metal all round:
    # the metal's share over ~30 pixels (worked out at an eighth of the size: cheap), so a speck of any
    # size inside a bare panel counts and a painted panel or marking never does.
    share = np.asarray(metal.resize((max(1, size[0] // 8), max(1, size[1] // 8)), Image.BILINEAR)
                       .filter(ImageFilter.GaussianBlur(4)).resize(size, Image.BILINEAR), dtype=np.float32) / 255.0
    # ...and over ~100 pixels: a wing's skin has long bands so thick with specks that metal is the smaller part
    # close by (the Hoarfrost's wing kept its white patches), but the panel round the band is still metal.
    wide = np.asarray(metal.resize((max(1, size[0] // 16), max(1, size[1] // 16)), Image.BILINEAR)
                      .filter(ImageFilter.GaussianBlur(6)).resize(size, Image.BILINEAR), dtype=np.float32) / 255.0
    near = np.asarray(metal.filter(ImageFilter.GaussianBlur(5)), dtype=np.float32) / 255.0
    mixed = near * (1.0 - near) * 4.0  # 1 where metal and specks are interleaved, 0 inside a plain painted area
    c = np.asarray(color, dtype=np.float32)
    lum = c.mean(axis=2)
    # The metal's own brightness round each pixel (metal pixels only), to tell a light speck from a marking.
    isMetal = (o[..., 2] > 127).astype(np.float32)
    metalLum = _fill_from(lum[..., None], isMetal, blur=8)[..., 0]
    # A speck is light (as light as the metal round it or lighter: markings, numbers and painted bands are
    # darker or coloured) and has a fair share of metal round it; the share's bar is low near the edge of
    # a panel, where the strip along a wing's length showed the specks were missed.
    # (Their roughness is their tell, 0.35-0.6: the skins' paint is smoother and their dark markings rougher.)
    core = (o[..., 2] < 128) & (o[..., 1] >= 88) & (o[..., 1] <= 150) & (lum > metalLum - 10.0) & \
        ((share > 0.25) | ((wide > 0.3) & ((mixed > 0.35) | (share > 0.05))))
    # (grown by two pixels: the compressed edge round each speck goes with it)
    speck = np.asarray(Image.fromarray((core * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(5)), dtype=np.float32) / 255.0
    speck *= (share > 0.2) | (wide > 0.25)
    soft = np.asarray(Image.fromarray((speck * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)), dtype=np.float32) / 255.0
    inMetal = np.maximum(o[..., 2] / 255.0, speck)
    # The colour: the specks take the colour of the bare metal round them (never of a marking beside them),
    # filled in from as far as it takes, so a large speck gets no dark hole in the middle.
    around = _fill_from(c, isMetal * (1.0 - speck), blur=6)
    edge = np.asarray(Image.fromarray((speck * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5)), dtype=np.float32) / 255.0
    edge = np.maximum(edge, speck * 0.0)[..., None]  # (a soft rim: no hard bites out of a painted band beside it)
    c = c * (1.0 - edge) + np.clip(around, 0, 255) * edge
    # White flecks painted on the metal where the ORM map has none: brighter than the bare metal round them
    # (metal only: a dark marking beside it would make the metal next to it look like a fleck).
    local = _fill_from(c, isMetal, blur=6)
    excess = (c - local).mean(axis=2)
    fleck = np.clip((excess - 12.0) / 16.0, 0.0, 1.0) * (o[..., 2] > 127)
    c = c * (1.0 - fleck[..., None]) + local * fleck[..., None]
    # Roughness on the metal: a floor of 0.12, a soft scuff where a speck was, smoothed over a few pixels.
    rough = o[..., 1]
    rough = np.where(speck > 0.5, 0.0, rough)  # (the speck's own half-rough value goes)
    rough = np.maximum(rough, 0.12 * 255.0) + soft * 0.10 * 255.0
    smooth = np.asarray(Image.fromarray(np.clip(rough, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(2)), dtype=np.float32)
    o[..., 1] = np.where(inMetal > 0.5, smooth, o[..., 1])
    o[..., 2] = np.where(speck > 0.5, 255.0, o[..., 2])
    return (Image.fromarray(np.clip(c, 0, 255).astype(np.uint8)), Image.fromarray(np.clip(o, 0, 255).astype(np.uint8)))


def polish_dir(out_dir):
    """Polishes the skins of an aircraft already converted (its skin_<x>_color.jpg and _orm.jpg, in place)."""
    from PIL import Image
    for k in "abcdefgh":
        cp, op = os.path.join(out_dir, f"skin_{k}_color.jpg"), os.path.join(out_dir, f"skin_{k}_orm.jpg")
        if os.path.exists(cp) and os.path.exists(op):
            c, o = polish_skin(Image.open(cp).convert("RGB"), Image.open(op).convert("RGB"))
            c.save(cp, quality=92)
            o.save(op, quality=92)


def write_textures(g, out_dir):
    from PIL import Image
    have = {}
    images = {}
    for img in g.j.get("images", []):
        name = img.get("name", "")
        m = re.match(r"^(skin_[a-z])_(color|normal|orm)$", name)
        if not m:
            continue
        v = g.j["bufferViews"][img["bufferView"]]
        data = g.bin[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
        im = Image.open(io.BytesIO(data))
        im = im.convert("RGB")
        if im.size[0] > TEX_SIZE:
            im = im.resize((TEX_SIZE, TEX_SIZE), Image.LANCZOS)
        images[(m.group(1), m.group(2))] = im
    for (skin, kind) in list(images):
        if kind == "color" and (skin, "orm") in images:
            images[(skin, "color")], images[(skin, "orm")] = polish_skin(images[(skin, "color")], images[(skin, "orm")])
    for (skin, kind), im in images.items():
        name = f"{skin}_{kind}"
        if kind == "normal":
            path = f"{name}.png"
            im.save(os.path.join(out_dir, path))
        else:
            path = f"{name}.jpg"
            im.save(os.path.join(out_dir, path), quality=92)
        have.setdefault(skin, {})[kind] = path
    return have


def convert(src, key, slug, out_root, spec):
    full = Glb(os.path.join(src, f"{key}.glb"))
    lods = Glb(os.path.join(src, f"{key}_lods.glb"))
    info = json.load(open(os.path.join(src, f"{key}.json")))
    set_level(info)
    out = os.path.join(out_root, slug)
    os.makedirs(out, exist_ok=True)
    pieces = set(info["pieces"]) | {"body"}

    def build(g, lod, strip):
        lit = Lit(g)
        meshes = {}
        for name, prims in pieces_of(g, strip):
            if name not in pieces:
                continue
            if lod == 0 and name == "body":
                prims = edit_body(g, prims, spec, True)
            m = meshes.setdefault(name, Mesh())
            for P, N, U, T, mi in prims:
                mat, col, u = lit(mi)
                mname = g.j["materials"][mi]["name"] if mi >= 0 else ""
                if lod == 0 and TILES.match(mname):
                    on = meshes.setdefault(f"dance_{mname}", Mesh())
                    off = meshes.setdefault(f"dance_{mname}_off", Mesh())
                    on.add(P, N, U, T, car.EMIT, col, 0.0)
                    off.add(P, N, U, T, car.PLAIN, tuple(np.asarray(col) * 0.12 + 0.02), 0.0)
                    continue
                if mat == car.GLASS:  # drawn see-through, after everything else (the cars' and bikes' "_glass")
                    meshes.setdefault(f"{name}_glass", Mesh()).add(P, N, U, T, mat, col, u)
                    continue
                if lod == 0 and mat == car.METAL and spec.get("matte_inside") and spec.get("cabin"):
                    # Bare metal inside a closed hull (a freighter's deck plates, rollers, rails): the game
                    # lights metal with the sky's reflection, which a windowless deck never sees: what's inside
                    # the cabin is drawn as the dull grey alloy looks under the deck lights.
                    hx, y0, y1, z0, z1 = spec["cabin"]
                    c = P[T].mean(1)
                    ins = (np.abs(c[:, 0]) < hx) & (c[:, 1] > y0) & (c[:, 1] < y1) & (c[:, 2] > z0) & (c[:, 2] < z1)
                    if ins.any():
                        m.add(P, N, U, T[ins], car.PLAIN, tuple(np.asarray(col) * 0.72), 0.0)
                        T = T[~ins]
                m.add(P, N, U, T, mat, col, u)
        return [(f"{n}@{lod}", compact(mm.arrays())) for n, mm in sorted(meshes.items()) if mm.arrays() is not None]

    near = build(full, 0, "")
    box = cabin_box(spec)
    stats = {"near": sum(len(a[5]) for _, a in near)}
    if box:
        body = edit_body(full, [p for n, p in pieces_of(full) if n == "body"][0], spec, False)
        col = collision(body, box, spec.get("passages", ()))
        near.append(("collide@0", col))
        stats["collide"] = len(col[5])
    car.write_pack(os.path.join(out, f"{slug}.near.airpack"), near)
    light = []
    for lod in (1, 2, 3):
        light += build(lods, lod, f"_LOD{lod}")
        stats[f"lod{lod}"] = sum(len(a[5]) for n, a in light if n.endswith(f"@{lod}"))
    car.write_pack(os.path.join(out, f"{slug}.airpack"), light)
    skins = write_textures(full, out)

    # The moving pieces, points and ground, in the game frame.
    lines = [f"# {info['name']}: written by tools/aircraft/convert_aircraft.py from {key}.json",
             f"name {spec.get('name', info['name'])}", f"key {key}"]
    allP = np.concatenate([a[0] for n, a in light if n.endswith("@1")])
    lo, hi = allP.min(0), allP.max(0)
    lines.append("bounds %.3f %.3f %.3f %.3f %.3f %.3f" % (*lo, *hi))
    gr = info.get("ground", {})
    if gr and "main_wheel_centre" in gr:
        mw = blender_to_game(gr["main_wheel_centre"])
        lines.append("ground %.3f %.3f %.3f %.3f %.3f" % (gr.get("nose_up_deg", 0.0), gr["wheel_radius"], *mw))
    elif gr and "height" in gr:  # the helicopters' files give only the ground's height (skids or tyres on it, level)
        lines.append("ground 0.000 0.000 0.000 %.3f 0.000" % gr["height"])
    for name, p in sorted(info["pieces"].items()):
        piv = blender_to_game(p["pivot"])
        axis = p.get("axis", [0, 0, 1])
        ax = blender_to_game(axis if isinstance(axis, list) and len(axis) == 3 else [0, 0, 1], True)  # ("slide": no axis)
        lim = p.get("limits")
        parent = p.get("parent", "body")
        if lim == "spin":
            kind = "spin 0 0"
        elif isinstance(lim, list):
            kind = "turn %g %g" % (lim[0], lim[1])
        elif isinstance(lim, dict) and "vector" in lim:
            v = blender_to_game(lim["vector"], True)
            kind = "slide %g %g %g" % tuple(v)
        elif isinstance(lim, dict) and "path" in lim:
            pts = [blender_to_game(q, True) for q in lim["path"]]  # (offsets of the piece)
            kind = "path " + " ".join("%g %g %g" % tuple(q) for q in pts)
        else:
            kind = "fixed 0 0"
        lines.append("piece %s %s %.5f %.5f %.5f %.5f %.5f %.5f %s" % (name, parent, *piv, *ax, kind))
    for name, v in sorted(info.get("points", {}).items()):
        if name in spec.get("views", ()):  # a picture's standpoint the files name as a seat: no seat there
            name = "view_" + name[len("seat_"):]
        lines.append("point %s %.4f %.4f %.4f" % (name, *blender_to_game(v)))
    for s, files in sorted(skins.items()):
        lines.append("skin %d %s %s %s" % (SKINS.index(s), files.get("color", "-"), files.get("normal", "-"),
                                           files.get("orm", "-")))
    if box:
        lines.append("cabin %.3f %.3f %.3f %.3f %.3f" % tuple(box))
    open(os.path.join(out, f"{slug}.air"), "w").write("\n".join(lines) + "\n")
    print(slug, stats, "meshes", len(near), len(light))


# Per aircraft: the game's name and the cabin's walkable inside (half width, floor-to-ceiling range, length range;
# game frame) for the ones you walk through, and passages opened in the walking collision.
SPECS = {
    "zephyrine": {"name": "Kestren Aerospace Zephyrine"},
    "whinchat": {"name": "Vvslov Aircraft Whinchat"},
    "goldcrest": {"name": "Vvslov Aircraft Goldcrest"},
    "lacewing": {"name": "Orlo Rotorcraft Lacewing"},
    # Helicopters-01 (12-25): seats only, as the Lacewing. The four the files call "Vvslov Aircraft" are KESTREN
    # (as the Brambling; re-exported with Kestren badges and lettering), and the 1946 four-seater is the
    # Phalarope (the files' "Sandpiper" clashed with the Sandpiper 8 boat).
    "shoebill": {"name": "Kestren Aerospace Shoebill"},
    "wryneck": {"name": "Kestren Aerospace Wryneck"},
    "dipper": {"name": "Kestren Aerospace Dipper"},
    "sandpiper": {"name": "Kestren Aerospace Phalarope"},
    "deathwatch": {"name": "Orlo Rotorcraft Deathwatch"},
    "ladybird": {"name": "Orlo Rotorcraft Ladybird"},
    "stonefly": {"name": "Orlo Rotorcraft Stonefly"},
    "midge": {"name": "Orlo Rotorcraft Midge"},
    "goliath_beetle": {"name": "Orlo Rotorcraft Goliath Beetle"},
    "katydid": {"name": "Orlo Rotorcraft Katydid"},
    "cranefly": {"name": "Orlo Rotorcraft Cranefly"},
    "hawkmoth": {"name": "Orlo Rotorcraft Hawkmoth"},
    "june_bug": {"name": "Orlo Rotorcraft June Bug"},
    "luna_moth": {"name": "Orlo Rotorcraft Luna Moth"},
    "bumblebee": {"name": "Orlo Rotorcraft Bumblebee"},
    "carpenter_bee": {"name": "Orlo Rotorcraft Carpenter Bee"},
    "titan_beetle": {"name": "Orlo Rotorcraft Titan Beetle"},
    "cumulus": {"name": "Kestren Aerospace Cumulus"},
    # Planes-01 (12-26): seats only. The eleven the files call "Vvslov Aircraft" are KESTREN, re-exported from the
    # handoff's scripts with Kestren badges and lettering (Redline-Vehicles originals/planes-01-kestren-rework).
    "wheatear": {"name": "Kestren Aerospace Wheatear"},
    "whimbrel": {"name": "Kestren Aerospace Whimbrel"},
    "stonechat": {"name": "Kestren Aerospace Stonechat"},
    "turnstone": {"name": "Kestren Aerospace Turnstone"},
    "redstart": {"name": "Kestren Aerospace Redstart"},
    "sanderling": {"name": "Kestren Aerospace Sanderling"},
    "godwit": {"name": "Kestren Aerospace Godwit"},
    "dabchick": {"name": "Kestren Aerospace Dabchick"},
    "treecreeper": {"name": "Kestren Aerospace Treecreeper"},
    "hoopoe": {"name": "Kestren Aerospace Hoopoe"},
    "whitethroat": {"name": "Kestren Aerospace Whitethroat"},
    "marrable": {"name": "Marrable Brothers No. 1"},
    "graupel": {"name": "Kestren Aerospace Graupel"},
    "foehn": {"name": "Kestren Aerospace Foehn"},
    "hoarfrost": {"name": "Kestren Aerospace Hoarfrost"},
    "afterglow": {"name": "Kestren Aerospace Afterglow"},
    # The heavy freighter: seats only for now. Its model has the cargo deck and the upper deck but no ladder or stair
    # between them, so the flight deck can't be walked to (a walk-in hold waits for one).
    # The heavy freighter: walked from the crew door in the hold up to the flight deck. Its model has the upper
    # deck's hatch but no way up to it a person can walk, so a steel stair is added up the hold's centre line,
    # rising aft through a stairwell cut in the deck beside the flight deck's doorway (a second doorway cut in
    # the bulkhead over it), with a guard rail round the well; the hold's cargo stays where it's lashed.
    "overcast": {"name": "Kestren Aerospace Overcast", "cabin": [3.35, -2.95, 3.7, -8.5, 29.5],
                 "cut": [(0.45, 1.25, 1.2, 1.9, 21.0, 23.5), (0.45, 1.25, 1.75, 3.7, 21.5, 21.7)],
                 "add": [("stair", 0.5, 1.2, -2.89, 1.70, 25.2, 21.0, 15),
                         ("box", 0.40, 0.44, 2.66, 2.70, 21.7, 23.52), ("box", 0.40, 0.44, 2.18, 2.21, 21.7, 23.52),
                         ("box", 1.26, 1.30, 2.66, 2.70, 21.7, 23.52), ("box", 1.26, 1.30, 2.18, 2.21, 21.7, 23.52),
                         ("box", 0.40, 1.30, 2.66, 2.70, 23.48, 23.52), ("box", 0.40, 1.30, 2.18, 2.21, 23.48, 23.52),
                         ("box", 0.405, 0.435, 1.70, 2.66, 22.58, 22.62), ("box", 0.405, 0.435, 1.70, 2.66, 23.47, 23.51),
                         ("box", 1.265, 1.295, 1.70, 2.66, 22.58, 22.62), ("box", 1.265, 1.295, 1.70, 2.66, 23.47, 23.51),
                         ("box", 1.25, 1.31, 1.70, 3.7, 21.55, 21.72, "panel_grey"),
                         ("box", 0.44, 1.31, 3.64, 3.7, 21.55, 21.72, "panel_grey")]},
    # The four-propeller arctic freighter: seats only for now, as the Overcast.
    # The four-propeller freighter: walked from the crew door up to the flight deck and back through the
    # bulkhead's doorway into the hold. The model's way up is a row of rungs on the deck's face; steel steps
    # are added in front of them, climbing across the entry from the door. (A rail stands where the loading ramp
    # starts, as a person goes no further aft on foot.)
    "permafrost": {"name": "Kestren Aerospace Permafrost", "cabin": [1.6, -2.1, 1.95, -2.9, 14.4],
                   # (The rungs' grab hoop over the deck's edge goes: the steps' top lands there.)
                   "cut": [(-0.26, 0.26, -0.36, 0.5, 10.1, 10.42)],
                   "add": [("stairx", 9.2, 10.0, -1.95, -0.38, 1.15, -0.29, 6, (True, False)),
                           ("hidden", -1.6, 1.6, -1.95, 1.0, -2.85, -2.75),
                           ("box", -1.5, 1.5, -0.98, -0.94, -2.82, -2.78), ("box", -1.5, 1.5, -1.45, -1.42, -2.82, -2.78),
                           ("box", -1.52, -1.48, -1.95, -0.94, -2.82, -2.78), ("box", 1.48, 1.52, -1.95, -0.94, -2.82, -2.78),
                           ("box", -0.02, 0.02, -1.95, -0.94, -2.82, -2.78)]},
    # The swing-wing bomber: crew of four up the belly ladder; seats only for now.
    # The swing-wing bomber: up the ladder through the belly hatch into the crew pod's hatch well, and up out
    # of the well on steps added in it (the well is 1.07 m deep, more than a person steps).
    "downburst": {"name": "Kestren Aerospace Downburst", "cabin": [1.45, -1.7, 1.6, 13.85, 20.8],
                  "add": [("stair", -0.37, 0.37, -1.55, -0.48, 14.35, 15.70, 4),
                          ("hidden", -0.43, 0.43, -1.62, -1.55, 14.28, 15.70)]},
    # The single-aisle airliner: walked through from the flight deck to the rear galley, nose door L1 to L2.
    "leeward": {"name": "Kestren Aerospace Leeward", "cabin": [1.8, -1.3, 1.9, -14.2, 17.8],
                # The aisle: 0.48 m between the seats' armrests (a 737's), short of the walking capsule's 0.56: the
                # armrests' aisle edges are opened out for it (Teo brushes them as people do), and so is the
                # fold-down jump seat left across the aisle at the front (z 12.2-12.7).
                "passages": [(-0.31, 0.31, -0.86, 0.16, -12.3, 12.8)]},
    # The twin turboprop (its make Kestren: the files say "Vvslov", vvslov 12-25 asked for a real maker's name):
    # four abreast, boarded by the rear door L2, walked to the front baggage room and the flight deck.
    "brambling": {"name": "Kestren Aerospace Brambling", "cabin": [1.4, -1.3, 1.5, -7.2, 10.0],
                  # (And the low doorway from the cabin to the baggage room ahead, 1.68 m under its lintel: the
                  # lintel and the exit sign under it go, as a person ducks through.)
                  "passages": [(-0.31, 0.31, -0.86, 0.16, -5.0, 6.0), (-0.285, 0.285, 0.5, 1.0, 5.3, 5.85)]},
    # The regional jet: four abreast, walked from the flight deck to the rear galley (doors L1, L2).
    "flurry": {"name": "Kestren Aerospace Flurry", "cabin": [1.5, -1.3, 1.6, -9.8, 15.2],
               # (Its aisle, as the Leeward's: the armrests' aisle edges opened out for the walking capsule.)
               "passages": [(-0.31, 0.31, -0.86, 0.16, -9.0, 12.0)]},
    # The wide-body freighter: walked from the flight deck through the crew area and the crash wall's door
    # (z 19.55) onto the main deck, down the lane the load leaves along the left side to the pallets aft.
    "cloudbreak": {"name": "Kestren Aerospace Cloudbreak", "cabin": [2.45, -1.3, 1.9, -16.5, 25.0],
                   # The cockpit and crash wall doorways (0.6 m between the jambs) are opened out for the
                   # walking capsule.
                   "passages": [(-0.33, 0.33, -0.86, 1.0, 23.25, 23.55), (-0.33, 0.33, -0.86, 1.0, 19.4, 19.75)],
                   "matte_inside": True,
                   # Where the files' pictures were taken from (named as seats; a freighter's deck and holds have none).
                   "views": ["seat_cargo_deck_front", "seat_cargo_deck_middle", "seat_cargo_deck_rear", "seat_front_hold",
                             "seat_rear_hold", "seat_washroom"]},
    "solstice": {"name": "Kestren Aerospace Solstice", "cabin": [3.4, -0.9, 5.0, -27.0, 33.0],
                 # The flight deck's doorway (z 27.3): 0.72 m between its jambs but only 1.3 m under its lintel
                 # (y 3.98, the upper deck's floor at 2.5): the lintel goes and the jambs' inner edges with it.
                 "passages": [(-0.3, 0.3, 2.68, 4.45, 27.1, 27.55)]},
}


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--polish":
        polish_dir(sys.argv[2])  # re-polish the skins of an aircraft converted before (see polish_skin)
        return
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("key")
    ap.add_argument("--slug", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    convert(a.src, a.key, a.slug, a.out, SPECS.get(a.key, {}))


if __name__ == "__main__":
    main()
