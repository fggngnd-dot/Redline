"""Builds Loaded Deck's 1964 wardrobe, the deck64 pack.

  blender -b --factory-startup -P loaded_deck/tools/characters/make_deck64.py -- \\
      human=<build>/bin/assets/human bones=<bones.txt> out=loaded_deck/assets/characters/deck64 \\
      [cache=<folder>] [fresh=jacket,shirt] [only=...]

bones.txt comes from `WardrobeProbe bones bones.txt` (loaded_deck/docs/WARDROBE.md)."""

import os
import pickle
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import dk_body as B
import dk_dress as DR
import dk_export as X

UNDER = dict(tie=["shirt"], bowtie=["shirt"], trousers=["shoes"], waistcoat=["shirt", "trousers"], jacket=["shirt", "trousers"], barman=["shirt", "trousers"], student=["trousers"],
             raincoat=["trousers"], workshirt=["worktrousers"], skirt=["blouse"], raincoat_w=["dress"])


def main():
    o = dict(a.split("=", 1) for a in sys.argv[sys.argv.index("--") + 1:])
    t0 = time.time()
    out = os.path.abspath(o["out"]); os.makedirs(out, exist_ok=True)
    cache = o.get("cache")
    if cache: os.makedirs(cache, exist_ok=True)
    shop = DR.Shop(B.World(o["human"], o["bones"]), cache)
    fresh = o.get("fresh", "").split(",")
    names = [k for k in DR.ORDER if not o.get("only") or k in o["only"].split(",")]
    built = {}
    for k in names:
        path = os.path.join(cache, k + ".anchored") if cache else None
        g = shop.get(k, fresh)
        src = os.path.join(cache, k + ".pickle") if cache else None
        if path and os.path.exists(path) and os.path.getmtime(path) > os.path.getmtime(src):
            built[k] = pickle.load(open(path, "rb"))
            built[k].g = g
            continue
        b = X.flatten(g)
        X.anchor(shop, g, b)
        X.occlusion(shop, b, [u for u in UNDER.get(k, [])])
        built[k] = b
        if path: pickle.dump(b, open(path, "wb"))
    print("anchored, %.0f s" % (time.time() - t0), flush=True)
    X.masks(shop, built, DR.ORDER)
    print("covers, %.0f s" % (time.time() - t0), flush=True)
    X.atlases(shop, built, out)
    X.write(shop, built, DR.ORDER, out)
    for k, b in built.items():
        print("%-13s %6d vertices %6d triangles  atlas %s" % (k, len(b.P), len(b.T), b.atlas))
    print("done, %.0f s" % (time.time() - t0))


main()
