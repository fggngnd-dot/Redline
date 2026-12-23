"""Builds the 1940s and 50s cars of 1955's streets in Blender and writes their car packs.

    python tools/cars/period/build_period_car.py [slug ...] [--out assets/cars] [--samples 48]
    python tools/cars/period/build_period_car.py SLUG --picture out.jpg [--view front|rear|side|cabin] [--paint r,g,b]

Runs in headless Blender's Python (pip install bpy numpy scipy). The modern cars' builder
(tools/cars/build_car.py) bends one smooth shell into a car; these were built another way, so this
builder is another one: a body with fenders standing proud of the bonnet, chrome bumpers bolted on in
front of it, a separate greenhouse with its panes framed in stainless steel, bench seats and a painted
steel dash. The measurements are in models.py. The packs are the same format (RLCARPK2: body, glass,
mid, far) and load the same way (game/src/CarModels.cpp loadCarPack).

Every car is our own design drawn to a real car's size: no maker's name, badge or script is copied.
"""

import argparse
import math
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path[:0] = [HERE, os.path.join(HERE, "..")]

import bpy  # noqa: E402,F401  (before mathutils)
import build_car  # noqa: E402
import details as D  # noqa: E402
from body import Car  # noqa: E402
from models import MODELS  # noqa: E402
from shapes import Mesh, Skin, half_round, sweep  # noqa: E402


def assemble(spec, level):
    """Everything on one car at one level of detail: (body, glass) meshes."""
    car = Car(spec)
    b, g = Mesh(), Mesh()
    trial = car.build_lower(max(level, 1))
    skin = Skin(trial)  # whole, before anything is cut out of it
    house = car.greenhouse(skin, level)
    fine_skin = Skin(car.build_lower(level)) if level == 0 else skin

    parts = Mesh()
    holes = []
    if "grille" in spec:
        holes.append(D.grille(parts, car, spec["grille"], level))
    tones = spec.get("tones")
    opening = car.cabin_opening(0.03) if level < 2 else None
    lower = car.build_lower(level, holes, (), opening, tones)
    b.extend(lower)

    for f in spec.get("fenders", []):
        m = car.fender(f, level)
        b.both_sides(m)
    whole = Mesh()
    whole.extend(car.build_lower(level))
    for f in spec.get("fenders", []):
        whole.both_sides(car.fender(f, level))
    outer = Skin(whole) if spec.get("fenders") else fine_skin

    for k in ("pillars", "roof", "trim", "lining"):
        b.extend(house[k])
    (g if level < 2 else b).extend(house["glass"])

    h = spec["headlights"]
    left = Mesh()
    D.headlight(left, car, h, level)
    D.tail_light(left, car, spec["tail_lights"], level)
    for m in spec.get("mouldings", []):
        if level < 2 or m.get("far"):
            D.moulding(left, outer, car, m, level == 0)
    if level < 2:
        for s, y in spec["handles"]:
            D.door_handle(left, outer, car, s, y, level)
        for line in spec["seams"]["side"]:
            D.seam(left, outer, D.side_line(car, line), (-1, 0, 0), n=None if level == 0 else 6)
        for line in spec["seams"]["top"]:
            D.seam(left, outer, D.top_line(car, line), (0, -1, 0), n=None if level == 0 else 8)
        # A bright strip where the glass meets the body.
        loop = car.belt_line
        sweep(left, loop + [0, 0.004, 0], np.tile([0.0, 1.0, 0.0], (len(loop), 1)), half_round(0.020, 0.010, 6 if level == 0 else 4), D.STAINLESS)
    parts.both_sides(left)

    D.bumper(parts, car, 1, spec["front_bumper"], level)
    D.bumper(parts, car, -1, spec["rear_bumper"], level)
    if level < 2:
        for end, key in ((1, "plate_front"), (-1, "plate_rear")):
            if key in spec:
                x, y = spec[key][:2]
                deep = spec[key][2] if len(spec[key]) > 2 else None
                if deep is None:
                    p, n = outer.hit((x, y, end * 5.0), (0, 0, -end))
                    zp = p[2] + end * 0.03
                    if end > 0:
                        zp = car.L * 0.5 + 0.028
                else:
                    zp = end * (car.L * 0.5 - deep)
                D.plate(parts, (x, y, zp), (0, 0.0 if end > 0 else 0.04, end), 7 + sum(map(ord, spec["slug"])), level, **spec.get("plate", {}))
        D.running_gear(parts, car, level)
        D.wheel_wells(parts, car)
        D.cabin(parts, car, level)
    if level == 0:
        w = spec["wipers"]
        D.wipers(parts, car, w["s"], w["x"], w["y"], w["length"], w["slope"])
        if "mirror" in spec:
            D.mirror(parts, outer, car, spec["mirror"], level)
        if "aerial" in spec:
            D.aerial(parts, outer, car, *spec["aerial"])
        if "name" in spec:
            text, y, size = spec["name"]
            D.letters(parts, outer, car, text, 1, y, size)
    if level < 2 and "ornament" in spec:
        D.ornament(parts, outer, car, spec["ornament"], level)
    if "extras" in spec:
        spec["extras"](parts, car, outer, level)
    b.extend(parts)
    b.compact()
    if g.chunks:
        g.compact()
    return car, b, g


def as_part(mesh, name):
    part = build_car.Part(name)
    P, N, C, M, U, T = mesh.arrays()
    part.p, part.n, part.c = P.tolist(), N.tolist(), [tuple(c) for c in C.tolist()]
    part.m, part.uv, part.tris = M.tolist(), U.tolist(), [tuple(t) for t in T.tolist()]
    return part


def build(spec, out_root, samples):
    t0 = time.time()
    _, b, g = assemble(spec, 0)
    body, glass = as_part(b, "body"), as_part(g, "glass")
    print("%s: near %d triangles, glass %d" % (spec["slug"], len(body.tris), len(glass.tris)), flush=True)
    # The glass lets the light in, so it isn't in the way of the sky here.
    ao = np.clip(build_car.bake_ao(body, [], samples), 0, 1)
    raw = build_car.Part("raw")
    raw.extend(body)
    build_car.apply_ao(body, ao)
    _, mb, _ = assemble(spec, 1)
    mid = as_part(mb, "mid")
    build_car.apply_ao(mid, build_car.transfer_ao(mid, raw, ao))
    _, fb, _ = assemble(spec, 2)
    far = as_part(fb, "far")
    build_car.apply_ao(far, build_car.transfer_ao(far, raw, ao), 0.7)
    path = os.path.join(out_root, spec["slug"], spec["slug"] + ".carpack")
    build_car.write_pack(path, [("body", body), ("glass", glass), ("mid", mid), ("far", far)])
    print("  mid %d, far %d; %s %.1f MB in %.0f s" % (len(mid.tris), len(far.tris), os.path.relpath(path, REPO), os.path.getsize(path) / 1e6,
                                                       time.time() - t0), flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("slugs", nargs="*")
    ap.add_argument("--out", default=os.path.join(REPO, "assets", "cars"))
    ap.add_argument("--samples", type=int, default=48)
    ap.add_argument("--picture")
    ap.add_argument("--view", default="front")
    ap.add_argument("--level", type=int, default=0)
    ap.add_argument("--paint", default="0.20,0.42,0.45")
    a = ap.parse_args()
    chosen = [m for m in MODELS if not a.slugs or m["slug"] in a.slugs]
    if a.picture:
        import picture
        for k, m in enumerate(chosen):
            name = a.picture if len(chosen) == 1 else a.picture.replace(".", "-%s." % m["slug"], 1)
            picture.take(m, assemble(m, a.level), name, a.view, [float(v) for v in a.paint.split(",")])
        return
    for m in chosen:
        build(m, a.out, a.samples)


if __name__ == "__main__":
    main()
