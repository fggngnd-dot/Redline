"""make_batch.py CATALOGUE LIST OUT: gets a list of finished furniture pieces ready for the game, by itself.

Reads each piece as its builder delivered it. The models stay as they are; textures delivered as .png go in as fine .jpg
(under half the size, off by about 1 part in 100 on average). Writes to OUT:
  assets/furniture/<group>/<piece>/   the model, its textures and its moving parts, seats and colours (docs/FURNITURE.md)
  assets/furniture/_shared/<set>/     the texture sets the pieces share, each once
  assets/furniture/stock-LIST.txt     what the game needs to furnish with them: size, middle of the footprint, weight,
                                      height to sit at, what each is for (furniture/FurnitureStock.h reads it)
  packs/*.zip and packs/furniture.txt the same as downloads, and their lines for assets/furniture.txt (cmake/FurniturePacks.cmake
                                      fetches and unpacks them): the models here, the shared sets in packs of their own.
                                      The zips go to the private furniture repository, never into this public one.
  CREDITS.md                          the lines for assets/CREDITS.md
  README.md                           the pieces, sizes, front, node names, sources and licences
Stops with a list of what is wrong if a piece can't go in: a missing file, an outside model, a texture with no source."""
import glob
import hashlib
import json
import os
import re
import shutil
import struct
import sys
import zipfile

from PIL import Image

CATALOGUE, LIST, OUT = sys.argv[1:4]
problems = []


def positions(d, folder, node):
    """The corners of a node's box, from its accessors (the exporter writes min and max)."""
    for p in d["meshes"][node["mesh"]]["primitives"]:
        a = d["accessors"][p["attributes"]["POSITION"]]
        yield a["min"], a["max"]


def flat_top(d, folder, size):
    """The height of the piece's flat top: the highest level that faces up over two fifths of its footprint (0: none)."""
    levels, heights = {}, {}
    blobs = {}
    for n in d["nodes"]:
        if "mesh" not in n or n["name"].startswith(("glow_", "cloth_")) or not (n["name"].endswith("_LOD1")):
            continue
        for p in d["meshes"][n["mesh"]]["primitives"]:
            def read(i):
                a = d["accessors"][i]
                v = d["bufferViews"][a["bufferView"]]
                uri = d["buffers"][v["buffer"]]["uri"]
                blob = blobs.setdefault(uri, open(f"{folder}/{uri}", "rb").read())
                kind, width = {5126: ("f", 4), 5125: ("I", 4), 5123: ("H", 2), 5121: ("B", 1)}[a["componentType"]]
                many = {"SCALAR": 1, "VEC3": 3}[a["type"]]
                step = v.get("byteStride", width * many)
                at = v.get("byteOffset", 0) + a.get("byteOffset", 0)
                return [struct.unpack_from(f"<{many}{kind}", blob, at + k * step) for k in range(a["count"])]
            pos, idx = read(p["attributes"]["POSITION"]), [i[0] for i in read(p["indices"])]
            for k in range(0, len(idx), 3):
                a, b, c = (pos[i] for i in idx[k:k + 3])
                up = ((b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2])) / 2
                if up > 0 and max(a[1], b[1], c[1]) - min(a[1], b[1], c[1]) < 0.004:
                    y = (a[1] + b[1] + c[1]) / 3
                    at = round(y, 2)
                    levels[at] = levels.get(at, 0) + up
                    heights[at] = max(heights.get(at, 0), y)
    best = [y for y in levels if levels[y] + levels.get(round(y - 0.01, 2), 0) + levels.get(round(y + 0.01, 2), 0) > 0.4 * size[0] * size[2]]
    return heights[max(best)] if best else 0.0


def triangles(d, node):
    return sum(d["accessors"][p["indices"] if "indices" in p else p["attributes"]["POSITION"]]["count"] // 3
               for p in d["meshes"][node["mesh"]]["primitives"])


def texture_source(name, piece, facts):
    """Where a shared texture set comes from, in its own words."""
    j = f"{CATALOGUE}/_shared/{name}/{name}.json"
    if os.path.exists(j):
        s = json.load(open(j))
        return s.get("source") or s.get("made_with")
    s = facts.get("texture_sets", {})
    if isinstance(s, dict) and name in s and not s[name].startswith("shared set"):
        return s[name]
    return None


pieces, shared, sources = [], {}, {}
for line in open(LIST):
    w = line.split("#")[0].split()
    if not w:
        continue
    pid, like, use, category, looks, made, kilos = w
    found = glob.glob(f"{CATALOGUE}/*/{pid}/{pid}.gltf")
    if not found:
        problems.append(f"{pid}: no such piece")
        continue
    folder = os.path.dirname(found[0]).replace("\\", "/")
    group = folder.split("/")[-2]
    d = json.load(open(found[0]))
    facts = json.load(open(f"{folder}/{pid}.json"))
    parts = [l.split("#")[0].split() for l in open(f"{folder}/{pid}.parts.txt", encoding="utf8")]
    parts = [p for p in parts if p]
    lo, hi, tris, nodes = [1e9] * 3, [-1e9] * 3, {0: 0, 1: 0, 2: 0}, []
    for n in d["nodes"]:
        if "mesh" not in n:
            continue
        m = re.search(r"_LOD(\d)$", n["name"])
        level = int(m[1]) if m else 0
        tris[level] = tris.get(level, 0) + triangles(d, n)
        if level:
            continue
        nodes.append(n["name"])
        for a, b in positions(d, folder, n):
            lo = [min(x, y) for x, y in zip(lo, a)]
            hi = [max(x, y) for x, y in zip(hi, b)]
    # Files: the model's own, its finishes', and the shared sets they or its colours use.
    keep, sets = set(), set()
    for g in glob.glob(f"{folder}/*.gltf"):
        dd = json.load(open(g))
        keep.add(os.path.basename(g))
        for u in [b["uri"] for b in dd["buffers"]] + [i["uri"] for i in dd.get("images", [])]:
            path = os.path.normpath(os.path.join(folder, u)).replace("\\", "/")
            if not os.path.exists(path):
                problems.append(f"{pid}: {u} is missing")
            elif "/_shared/" in path:
                sets.add(path.split("/_shared/")[1].split("/")[0])
            else:
                keep.add(os.path.basename(path))
    keep.add(f"{pid}.parts.txt")
    variants = [p for p in parts if p[0] == "variant"]
    for v in variants:
        for swap in v[2:]:
            value = swap.split("=", 1)[1]
            if "," not in value and not re.fullmatch(r"[\d.]+", value):
                if os.path.isdir(f"{CATALOGUE}/_shared/{value}"):
                    sets.add(value)
                else:
                    problems.append(f"{pid}: its colour {v[1]} names a texture set that isn't there: {value}")
    colours = [v[1] for v in variants] + [os.path.basename(g)[len(pid) + 1:-5] for g in glob.glob(f"{folder}/{pid}_*.gltf")]
    # Where it came from.
    own = facts.get("sources", {})
    text = json.dumps(facts).lower()
    outside = str(facts.get("outside_assets", "none")).lower()
    if not outside.startswith("none") or (isinstance(own, dict) and own.get("ai_generated", "none") != "none"):
        problems.append(f"{pid}: something from outside to look at: {outside}")
    made_of = list(own.get("textures", [])) if isinstance(own, dict) else []
    for s in sorted(sets):
        src = texture_source(s, pid, facts) or sources.get(s)
        if src:
            sources[s] = src
        shared.setdefault(s, []).append(pid)
    seats = [float(p[2]) for p in parts if p[0] == "seat"]
    say = {p[0]: " ".join(p[1:]) for p in parts if p[0] in ("name", "price")}
    mass = float(kilos) if kilos != "-" else float(facts.get("mass_kg") or 0)
    if mass <= 0:
        problems.append(f"{pid}: no weight")
    if "name" not in say or "price" not in say:
        problems.append(f"{pid}: no name or price")
    size = [b - a for a, b in zip(lo, hi)]
    if abs(lo[1]) > 0.015:
        problems.append(f"{pid}: its lowest point is {lo[1]:.3f} m from the floor")
    top = flat_top(d, folder, size) if like in ("desk", "dining_table", "round_table", "coffee_table", "side_table", "dresser", "sideboard", "nightstand", "workbench") else 0.0
    pieces.append(dict(top=top, id=pid, group=group, folder=folder, like=like, use=use, category=category, looks=looks, made=made, mass=mass,
                       size=size, middle=((lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2), tris=tris, nodes=nodes, colours=colours,
                       moving=[p[1] for p in parts if p[0] in ("hinge", "slide")], seats=seats, keep=keep, sets=sets,
                       name=say.get("name", pid), price=say.get("price", "0"), textures=made_of,
                       design=facts.get("made_from") or facts.get("modelled_from") or "own design"))
for s in shared:
    if s not in sources:
        problems.append(f"shared set {s}: nobody says where its pictures come from ({', '.join(shared[s])})")
if problems:
    print("Not ready:\n  " + "\n  ".join(problems))
    sys.exit(1)

def write_stock(folder):
    """What the game may furnish with by itself (furniture/FurnitureStock.h)."""
    with open(f"{folder}/stock-{batch}.txt", "w", encoding="utf8", newline="\n") as f:
        f.write("# Written by tools/furniture/make_batch.py from the models. What the game may furnish with by itself; the format:\n"
                "# furniture/FurnitureStock.cpp. Pieces not listed are still sold in the furniture shop.\n")
        for p in pieces:
            if p["use"] == "-":
                continue
            f.write(f"stock {p['id']} like={p['like']} use={p['use']} category={p['category']} looks={p['looks']} "
                    f"size={p['size'][0]:.3f},{p['size'][1]:.3f},{p['size'][2]:.3f} middle={p['middle'][0]:.3f},{p['middle'][1]:.3f} "
                    f"kilos={p['mass']:g} made={p['made']}" + (f" sit={max(p['seats']):.3f}" if p["seats"] else "") + (f" top={p['top']:.3f}" if p["top"] else "") + "\n")


batch = os.path.splitext(os.path.basename(LIST))[0]
if "--stock-only" in sys.argv: # to try other uses without packing it all again
    write_stock(OUT)
    sys.exit(0)

def put(source, to):
    """Copies a file; a .png texture becomes a .jpg, and a model's list of textures follows."""
    if source.endswith(".png"):
        Image.open(source).convert("RGB").save(to[:-4] + ".jpg", quality=94, subsampling=0)
    elif source.endswith(".gltf"):
        d = json.load(open(source))
        for i in d.get("images", []):
            if i["uri"].endswith(".png"):
                i["uri"], i["mimeType"] = i["uri"][:-4] + ".jpg", "image/jpeg"
        with open(to, "w", newline="\n") as f:
            json.dump(d, f, separators=(",", ":"))
    else:
        shutil.copyfile(source, to)


# Write it all, from nothing.
shutil.rmtree(f"{OUT}/assets/furniture", ignore_errors=True)
root = f"{OUT}/assets/furniture"
total = 0
for p in pieces:
    to = f"{root}/{p['group']}/{p['id']}"
    os.makedirs(to, exist_ok=True)
    for f in p["keep"]:
        put(f"{p['folder']}/{f}", f"{to}/{f}")
for s in shared:
    os.makedirs(f"{root}/_shared/{s}", exist_ok=True)
    for f in os.listdir(f"{CATALOGUE}/_shared/{s}"):
        put(f"{CATALOGUE}/_shared/{s}/{f}", f"{root}/_shared/{s}/{f}")
for a, _, fs in os.walk(root):
    total += sum(os.path.getsize(f"{a}/{f}") for f in fs)
write_stock(root)
# The packs, named by their content: a set that didn't change is the same file in every batch, a changed one is a new file.
os.makedirs(f"{OUT}/packs", exist_ok=True)
for old in glob.glob(f"{OUT}/packs/*"):
    os.remove(old)


def pack(name, folders):
    path = f"{OUT}/packs/{name}.zip"
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for full in folders:
            files = [full] if os.path.isfile(full) else [f"{a}/{f}" for a, _, fs in os.walk(full) for f in fs]
            for f in sorted(files):
                entry = zipfile.ZipInfo(os.path.relpath(f, f"{OUT}/assets").replace("\\", "/"), (2026, 1, 1, 0, 0, 0))  # the same zip every time
                entry.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(entry, open(f, "rb").read())
    blob = open(path, "rb").read()
    sha = hashlib.sha256(blob).hexdigest()
    os.replace(path, f"{OUT}/packs/{name}-{sha[:8]}.zip")
    with open(f"{OUT}/packs/furniture.txt", "a", newline="\n") as f:
        f.write(f"{name}-{sha[:8]}.zip {sha} {len(blob)}\n")
    return len(blob)


packed = pack(f"furniture-{batch}", [f"{root}/{g}" for g in sorted({p["group"] for p in pieces})] + [f"{root}/stock-{batch}.txt"])
packed += sum(pack(f"furniture-set-{s}", [f"{root}/_shared/{s}"]) for s in sorted(shared))
own_sets = [p for p in pieces if any(re.search(r"_colou?r\.(jpg|png)$", f) for f in p["keep"])]
# ("over a CC0 Poly Haven weave": the bedroom's make_textures2.py lays its printed cloths over stretch_poplin.)
havens = sorted({"stretch_poplin" if m == "weave" else m for m in {m for p in pieces for t in p["textures"] for m in re.findall(r"polyhaven\.com/a/(\w+)", t)} |
                {m for s in shared for m in re.findall(r"polyhaven\.com/a/(\w+)|Poly Haven (\w+)", sources[s]) for m in m if m}})
with open(f"{OUT}/CREDITS.md", "w", encoding="utf8", newline="\n") as f:
    f.write("Lines for `assets/CREDITS.md`:\n\n")
    f.write(f"| Furniture (assets/furniture: {len(pieces)} pieces) | Modelled for Redline in Blender from Python scripts; no outside models | vvslov | Own work |\n")
    for h in havens:
        f.write(f"| Texture source (assets/furniture) | {h} | [Poly Haven](https://polyhaven.com/a/{h}) | CC0 |\n")
with open(f"{OUT}/README.md", "w", encoding="utf8", newline="\n") as f:
    f.write(f"""# Furniture batch: {os.path.splitext(os.path.basename(LIST))[0]}

{len(pieces)} pieces, {sum(len(p['colours']) + 1 for p in pieces)} with their colours and finishes. {total / 1e6:.0f} MB on disk. Unpack over the repo: everything goes under `assets/furniture/`.

All of it is our own Blender work, built from Python scripts. No outside models, nothing AI-made. Outside pictures behind the
textures, all CC0 from Poly Haven: {', '.join(havens)}. The rest of the textures are generated in code.

- Metres, Y up, front +Z, standing on y = 0. Where the footprint's middle isn't the origin, `stock-{batch}.txt` has the offset and the game applies it.
- Detail levels are nodes ending `_LOD0`, `_LOD1` (about a quarter) and `_LOD2` (about a twentieth).
- Drawers, doors and seats are in `<piece>.parts.txt` beside the model, with pivots, travel, collision boxes, seats and colours (`docs/FURNITURE.md`).
- Panes are nodes starting `glass_`; bulbs, shades and screens start `glow_`.
- Textures are 2048 px. {len(shared)} shared sets, plus one own set each for {len(own_sets)} pieces. They load only while in view, into 48 spare places, so none counts against the 256 limit.

| Piece | Shop name | Price | Wide x high x deep (m) | Triangles near / middle / far | Used for | Colours | Moving parts |
|---|---|---|---|---|---|---|---|
""")
    for p in pieces:
        s, t = p["size"], p["tris"]
        f.write(f"| `{p['id']}` | {p['name']} | ${p['price']} | {s[0]:.2f} x {s[1]:.2f} x {s[2]:.2f} | {t[0]:,} / {t[1]:,} / {t[2]:,} | "
                f"{'the shop, or placed by hand' if p['use'] == '-' else p['use'].replace('_', ' ')} | {', '.join(['as made'] + p['colours']).replace('_', ' ')} | {', '.join(p['moving']) or 'none'} |\n")
    f.write("\n## Where each design and texture comes from\n\n")
    for p in pieces:
        bits = "; ".join(p["textures"]) or ("shared sets " + ", ".join(sorted(p["sets"])) if p["sets"] else "own textures generated in code")
        f.write(f"- `{p['id']}`: {p['design']}. Textures: {bits}.\n")
    f.write("\nShared sets:\n\n")
    for s in sorted(shared):
        f.write(f"- `{s}`: {sources[s]}\n")
print(f"{len(pieces)} pieces, {len(shared)} shared sets, {total / 1e6:.0f} MB on disk, {packed / 1e6:.0f} MB to download, in {OUT}")
