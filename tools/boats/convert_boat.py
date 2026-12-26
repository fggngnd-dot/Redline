#!/usr/bin/env python3
"""Turns one of vvslov's handed-over boats (boats-ships-*-models-*.zip: <key>.glb, <key>_lods.glb, <key>.json) into
the game's boat packs:

  <out>/<slug>/<slug>.boatpack        light: LOD1, LOD2 and LOD3, every moving piece on its own ("<piece>@<lod>"),
                                      its windows apart ("<piece>_glass@<lod>": drawn see-through at every distance)
  <out>/<slug>/<slug>.near.boatpack   the full model ("<piece>@0")
  <out>/<slug>/<slug>.boat            how the pieces move (pivot, axis, limits, parent), the named points (helm,
                                      seats, engines, propellers), the size and the painted skins (text)
  <out>/<slug>/skin_<x>_{color,normal,orm}.<jpg|png>   painted skins, if the boat has any

    python3 tools/boats/convert_boat.py /tmp/bsrc/marsh14 marsh14 --slug bayou-craft-marsh-hen-14 --out DIR

The packs are the cars' RLCARPK3 layout (tools/cars/newset/convert.py write_pack), read by readOneOffPack, the way
the aircraft are (tools/aircraft/convert_aircraft.py, whose readers this uses). The files stand bow +Z, port +X,
up +Y with the waterline at y = 0 (the .json's frame is bow +X, port +Y, up +Z): the game keeps that frame, and
sets the pack's waterline on the hull's rest waterline (BoatPacks.h).

Glass stays glass at every distance: the far versions keep their windows as see-through glass ("_glass"), never
turned solid and dark the way the cars' far bodies once were (vvslov's 12-26 playtest: windows black until close).
No Blender needed.
"""
import argparse
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "aircraft"))
sys.path.insert(0, os.path.join(HERE, "..", "cars", "newset"))
import convert as car  # noqa: E402
import convert_aircraft as air  # noqa: E402
from glb import Glb  # noqa: E402

# Glass the boats' files name (README: "glass", "glass_dark", "acrylic"), and the lamps' clear lenses.
GLASS_NAMES = ("glass", "glass_dark", "acrylic", "lens")


class BoatLit(air.Lit):
    """The aircraft's reading of a material, with every kind of the boats' glass drawn as see-through glass."""

    def __call__(self, i):
        if i in self.cache:
            return self.cache[i]
        m = self.g.j["materials"][i] if i >= 0 else {"name": ""}
        name = m.get("name", "")
        if name in GLASS_NAMES:
            pbr = m.get("pbrMetallicRoughness", {})
            col = list(pbr.get("baseColorFactor", [0.8, 0.85, 0.88, 1]))[:3]
            if name == "glass_dark":
                col = [c * 0.45 for c in col]
            r = (car.GLASS, tuple(car.srgb(col)), 3.0)
            self.cache[i] = r
            return r
        return super().__call__(i)


def json_to_game(v):
    """The .json's frame (bow +X, port +Y, up +Z) to the game's (bow +Z, port +X, up +Y)."""
    x, y, z = v
    return [float(y), float(z), float(x)]


def convert(src, key, slug, out_root, name=None):
    full = Glb(os.path.join(src, f"{key}.glb"))
    lods = Glb(os.path.join(src, f"{key}_lods.glb"))
    info = json.load(open(os.path.join(src, f"{key}.json")))
    out = os.path.join(out_root, slug)
    os.makedirs(out, exist_ok=True)
    pieces = set(info["pieces"]) | {"body"}
    stats = {}

    def build(g, lod, strip):
        lit = BoatLit(g)
        meshes = {}
        for pname, prims in air.pieces_of(g, strip):
            if pname not in pieces:
                if "_LOD" not in pname:
                    stats.setdefault("unknown", set()).add(pname)
                continue
            for P, N, U, T, mi in prims:
                mat, col, u = lit(mi)
                target = f"{pname}_glass" if mat == car.GLASS else pname
                meshes.setdefault(target, air.Mesh()).add(P, N, U, T, mat, col, u)
        return [(f"{n}@{lod}", air.compact(mm.arrays())) for n, mm in sorted(meshes.items()) if mm.arrays() is not None]

    near = build(full, 0, "")
    stats["lod0"] = sum(len(a[5]) for _, a in near)
    stats["glass0"] = sum(len(a[5]) for n, a in near if "_glass@" in n)
    car.write_pack(os.path.join(out, f"{slug}.near.boatpack"), near)
    light = []
    for lod in (1, 2, 3):
        got = build(lods, lod, f"_LOD{lod}")
        stats[f"lod{lod}"] = sum(len(a[5]) for _, a in got)
        stats[f"glass{lod}"] = sum(len(a[5]) for n, a in got if "_glass@" in n)
        light += got
    car.write_pack(os.path.join(out, f"{slug}.boatpack"), light)
    skins = air.write_textures(full, out)

    lines = [f"# {info['name']}: written by tools/boats/convert_boat.py from {key}.json",
             f"name {name or info['name']}", f"key {key}"]
    allP = np.concatenate([a[0] for n, a in near])
    lo, hi = allP.min(0), allP.max(0)
    lines.append("bounds %.3f %.3f %.3f %.3f %.3f %.3f" % (*lo, *hi))
    # The hull below the waterline: its length, beam and draft as the model has them (for the physics' hull).
    body = [a for n, a in near if n == "body@0"][0]
    P = body[0]
    wet = P[P[:, 1] < 0.02]
    blo, bhi = P.min(0), P.max(0)
    lines.append("hull %.3f %.3f %.3f %.3f %.3f %.3f" % (*blo, *bhi))
    if len(wet):
        wlo, whi = wet.min(0), wet.max(0)
        lines.append("wet %.3f %.3f %.3f %.3f %.3f %.3f" % (*wlo, *whi))
    for pname, p in sorted(info["pieces"].items()):
        piv = json_to_game(p["pivot"])
        ax = p.get("axis", [0, 0, 1])
        ax = json_to_game(ax) if isinstance(ax, list) else [0.0, 0.0, 1.0]
        lim = p.get("limits")
        parent = p.get("parent", "body")
        if lim == "spin":
            kind = "spin 0 0"
        elif isinstance(lim, list):
            kind = "turn %g %g" % (lim[0], lim[1])
        elif isinstance(lim, dict) and "vector" in lim:
            kind = "slide %g %g %g" % tuple(json_to_game(lim["vector"]))
        else:
            kind = "fixed 0 0"
        lines.append("piece %s %s %.5f %.5f %.5f %.5f %.5f %.5f %s" % (pname, parent, *piv, *ax, kind))
    for pname, v in sorted(info.get("points", {}).items()):
        lines.append("point %s %.4f %.4f %.4f" % (pname, *json_to_game(v)))
    for s, files in sorted(skins.items()):
        lines.append("skin %d %s %s %s" % (air.SKINS.index(s), files.get("color", "-"), files.get("normal", "-"),
                                           files.get("orm", "-")))
    open(os.path.join(out, f"{slug}.boat"), "w").write("\n".join(lines) + "\n")
    unknown = stats.pop("unknown", set())
    print(slug, stats, "meshes", len(near), len(light), "size", np.round(hi - lo, 2), "skipped", sorted(unknown))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("key")
    ap.add_argument("--slug", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--name")
    a = ap.parse_args()
    convert(a.src, a.key, a.slug, a.out, a.name)


if __name__ == "__main__":
    main()
