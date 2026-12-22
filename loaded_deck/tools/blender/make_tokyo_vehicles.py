"""Builds the 1964 Tokyo vehicles in Blender, headless.

    blender -b -P make_tokyo_vehicles.py --                      everything
    blender -b -P make_tokyo_vehicles.py -- taxi_small tram      only these, then gather the kit
    blender -b -P make_tokyo_vehicles.py -- --pack               only gather what is already baked

Options: --size 2048 (texture size), --samples 32, --draft (no texture bake, shapes only),
--parts (list where the triangles go),
--cache <folder> (default: build/tokyo_vehicles), --out <folder> (default: loaded_deck/assets/models).

Writes tokyo_vehicles.gltf + .bin, three textures per vehicle (<name>_color, _normal, _arm:
ambient occlusion, roughness, metalness), one more colour sheet per extra paint scheme, and
tokyo_vehicles.json: pivots, steering axes, lamps, seats, sizes. All shapes, artwork and
surfaces are made here by code; the only outside files are the openly licensed typefaces in
fonts/. Preview renders: preview_tokyo_vehicles.py. The node list is in docs/VEHICLES.md.
"""
import json
import os
import pickle
import sys
import time

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

import tv_bake  # noqa: E402
from tv_kit import VEHICLES  # noqa: E402
import tv_cars, tv_trucks, tv_transit, tv_small  # noqa: E402,F401,E401


def triangles(items):
    return sum(len(q) - 2 for p in items for q in p.f)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    root = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
    opt = {"--size": "2048", "--samples": "32", "--cache": os.path.join(root, "build", "tokyo_vehicles"),
           "--out": os.path.join(root, "loaded_deck", "assets", "models")}
    names, flags, pack_only, draft = [], set(), False, False
    i = 0
    while i < len(argv):
        if argv[i] in opt:
            opt[argv[i]] = argv[i + 1]
            i += 1
        elif argv[i] == "--pack":
            pack_only = True
        elif argv[i] == "--draft":
            draft = True
        elif argv[i].startswith("--"):
            flags.add(argv[i])
        else:
            names.append(argv[i])
        i += 1
    cache, out = opt["--cache"], opt["--out"]
    os.makedirs(cache, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    for nm in names:
        if nm not in VEHICLES:
            raise SystemExit(f"no vehicle called {nm}; there are: {', '.join(VEHICLES)}")
    for nm in ([] if pack_only else names or list(VEHICLES)):
        t = time.time()
        bpy.ops.wm.read_factory_settings(use_empty=True)
        tv_bake.reset()
        build, variants = VEHICLES[nm]
        V = build(cache)
        plain = {k: q for k, q in V.nodes.items() if k.endswith(("_glass", "_lamps"))}
        baked = {k: q for k, q in V.nodes.items() if k not in plain}
        print(f"[{nm}] modelled: " + ", ".join(f"{k[len(nm) + 1:]} {triangles(q)}" for k, q in V.nodes.items())
              + f"; {sum(triangles(q) for q in V.nodes.values())} in all, {time.time() - t:.0f} s", flush=True)
        if "--parts" in flags:
            tally = {}
            for p in V.nodes[nm + "_body"]:
                c = tally.setdefault((p.mat, len(p.f)), [0, 0])
                c[0] += 1
                c[1] += triangles([p])
            for (m, n), (k, q) in sorted(tally.items(), key=lambda a: -a[1][1])[:45]:
                print(f"    {q:6d}  {m} x{k}")
        if draft:
            tv_bake.draft(os.path.join(cache, nm + "_draft.blend"), V.nodes)
            continue
        objs = tv_bake.bake_set(nm, baked, out, int(opt["--size"]), int(opt["--samples"]), variants)
        rows = []
        for k, o in objs.items():
            a = tv_bake.mesh_arrays(o)
            rows.append((k, nm, a))
            if k == nm + "_body":
                rows += [(f"{k}_{v}", f"{nm}+{v}", a) for v in variants]
        for k, items in plain.items():
            rows += [(k, mat, a) for mat, a in tv_bake.plain_arrays(k, items)]
        with open(os.path.join(cache, nm + ".pickle"), "wb") as fh:
            pickle.dump((rows, V.pivots, V.facts), fh)
        print(f"[{nm}] " + ", ".join(f"{k[len(nm) + 1:]} {len(a[3])}" for k, _, a in rows) + f" triangles, {time.time() - t:.0f} s", flush=True)
    if draft:
        return
    parts, pivots, doc = [], {}, {}
    for nm in VEHICLES:
        p = os.path.join(cache, nm + ".pickle")
        if not os.path.exists(p):
            print("not baked yet:", nm)
            continue
        with open(p, "rb") as fh:  # our own file, written above
            rows, piv, facts = pickle.load(fh)
        parts += rows
        pivots.update(piv)
        lo, hi, tris = [9e9] * 3, [-9e9] * 3, 0
        for _, st, a in rows:
            if "+" in st:
                continue
            lo = [min(q, float(w)) for q, w in zip(lo, a[0].min(axis=0))]
            hi = [max(q, float(w)) for q, w in zip(hi, a[0].max(axis=0))]
            tris += len(a[3])
        doc[nm] = {"size": {"width": round(hi[0] - lo[0], 3), "height": round(hi[1], 3), "length": round(hi[2] - lo[2], 3)}, "triangles": tris,
                   "nodes": list(dict.fromkeys(k for k, _, _ in rows)),
                   "pivots": {k: [round(q, 4) for q in v] for k, v in piv.items()}, **facts}
    tv_bake.write_gltf(os.path.join(out, "tokyo_vehicles.gltf"), parts, pivots)
    with open(os.path.join(out, "tokyo_vehicles.json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump({"about": "Loaded Deck, 1964 Tokyo vehicles. Metres, each vehicle's own frame: +Z the nose, +X its left, +Y up, origin on the ground "
                            "under the middle (the launch: on the waterline). Written by loaded_deck/tools/blender/make_tokyo_vehicles.py.", "vehicles": doc}, fh, indent=1)
        fh.write("\n")
    for nm, d in doc.items():
        print(f"{nm}: {d['triangles']} triangles, {d['size']}")


main()
