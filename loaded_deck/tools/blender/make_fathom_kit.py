"""Builds the Fathom Club kit (casino furniture and ship fittings) in Blender, headless.

    blender -b -P make_fathom_kit.py --                      everything
    blender -b -P make_fathom_kit.py -- roulette_bowl bar    only these texture sets, then the kit
    blender -b -P make_fathom_kit.py -- --pack               only gather what is already baked

Options: --size 2048 (texture size), --samples 32, --cache <folder> (default: build/fathom_kit),
--out <folder> (default: loaded_deck/assets/models).

Writes fathom_kit.gltf + .bin, three textures per set (<set>_color, _normal, _arm: ambient
occlusion, roughness, metalness) and fathom_kit.json: where everything goes (pivots,
wheel and reel positions, the printed bets' rectangles). All shapes, artwork and
surfaces are made here by code; the only outside files are the four openly licensed
typefaces in fonts/. Preview renders: preview_fathom_kit.py.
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

import fk_bake  # noqa: E402
from fk_kit import META, SETS  # noqa: E402
import fk_wheel, fk_tables, fk_machines, fk_bar, fk_ship  # noqa: E402,F401,E401


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    root = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
    opt = {"--size": "2048", "--samples": "32", "--cache": os.path.join(root, "build", "fathom_kit"),
           "--out": os.path.join(root, "loaded_deck", "assets", "models")}
    names, pack_only = [], False
    i = 0
    while i < len(argv):
        if argv[i] in opt:
            opt[argv[i]] = argv[i + 1]
            i += 1
        elif argv[i] == "--pack":
            pack_only = True
        else:
            names.append(argv[i])
        i += 1
    cache, out = opt["--cache"], opt["--out"]
    os.makedirs(cache, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    for nm in names:
        if nm not in SETS:
            raise SystemExit(f"no set called {nm}; there are: {', '.join(SETS)}")
    for nm in ([] if pack_only else names or list(SETS)):
        t = time.time()
        bpy.ops.wm.read_factory_settings(use_empty=True)
        fk_bake.reset()
        nodes = SETS[nm](cache)
        objs = fk_bake.bake_set(nm, nodes, out, int(opt["--size"]), int(opt["--samples"]))
        arrays = {k: fk_bake.mesh_arrays(o) for k, o in objs.items()}
        with open(os.path.join(cache, nm + ".pickle"), "wb") as fh:
            pickle.dump((arrays, {k: META[k] for k in arrays if k in META}), fh)
        print(f"[{nm}] " + ", ".join(f"{k} {len(a[3])}" for k, a in arrays.items()) + f" triangles, {time.time() - t:.0f} s", flush=True)

    parts, meta, missing = [], {}, []
    for nm in SETS:
        p = os.path.join(cache, nm + ".pickle")
        if not os.path.exists(p):
            missing.append(nm)
            continue
        with open(p, "rb") as fh:  # our own file, written above
            arrays, md = pickle.load(fh)
        parts += [(k, nm, a) for k, a in arrays.items()]
        meta.update(md)
    if missing:
        print("not baked yet:", ", ".join(missing))
    fk_bake.write_gltf(os.path.join(out, "fathom_kit.gltf"), parts, {})
    sizes = {}
    for k, st, q in parts:
        d = sizes.setdefault(k, {"min": [9.0] * 3, "max": [-9.0] * 3, "triangles": 0, "textures": []})
        d["min"] = [min(o, round(float(w), 4)) for o, w in zip(d["min"], q[0].min(axis=0))]
        d["max"] = [max(o, round(float(w), 4)) for o, w in zip(d["max"], q[0].max(axis=0))]
        d["triangles"] += int(len(q[3]))
        d["textures"].append(st)
    doc = {"about": "Loaded Deck, Fathom Club kit: sizes, pivots and printed positions, in metres in each prop's own frame "
                    "(+Y up, +Z to the player). Written by loaded_deck/tools/blender/make_fathom_kit.py.",
           "nodes": {k: {**sizes[k], **meta.get(k, {})} for k in sizes}}
    with open(os.path.join(out, "fathom_kit.json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(doc, fh, indent=1)
        fh.write("\n")
    print(f"kit: {len(sizes)} nodes, {sum(len(a[3]) for _, _, a in parts)} triangles")


main()
