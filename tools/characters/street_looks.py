#!/usr/bin/env python3
"""What each sculpted street person looks like, in the words the game uses for anyone (CharacterLook colours).

The street people (assets/characters/crowd.txt) come as they were sculpted, so the game's old description fields
(shirt, jacket, trousers, hair) say nothing about them: a bail skip's photo, a witness's "wearing a ..." and the
police radio would describe somebody else. This reads each pack's .body (RLB2, game/src/OwnBody.cpp) and maps and
writes assets/characters/crowd-looks.txt: for every person, their hair (colour, length) and the colour of each
garment (its part's vertex colour times its colour map's mean), sRGB.

    python3 tools/characters/street_looks.py PACKS_DIR [--out assets/characters/crowd-looks.txt]

PACKS_DIR is a Redline-Characters checkout's packs/ folder (or the game's assets/characters/).
"""
import argparse
import os
import struct
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))


def read_dyes():
    dyes = {}
    try:
        with open(os.path.join(ROOT, "assets", "characters", "dye.txt")) as f:
            for line in f:
                w = line.split()
                if len(w) >= 5 and not w[0].startswith("#"):
                    dyes[(w[0], w[1])] = [float(x) for x in w[2:5]]
    except OSError:
        pass
    return dyes


DYES = read_dyes()


def read_body(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"RLB2":
        raise ValueError(path + ": not an RLB2 body")
    bones, nv, nt, nparts, nhair = struct.unpack_from("<5I", data, 4)
    at = 24 + bones * 48
    parts = []
    for _ in range(nparts):
        name = data[at:at + 32].split(b"\0", 1)[0].decode()
        fv, cv, ft, ct = struct.unpack_from("<4I", data, at + 32)
        parts.append((name, fv, cv))
        at += 48
    verts = at
    at += nv * 68 + nt * 12
    hair = []
    for _ in range(nhair):
        name = data[at:at + 32].split(b"\0", 1)[0].decode()
        hairs, points = struct.unpack_from("<2I", data, at + 32)
        at += 40 + 4
        box = struct.unpack_from("<6f", data, at)
        at += 24
        q = struct.unpack_from("<%dH" % (hairs * points * 3), data, at)
        at += hairs * points * 6
        col = data[at:at + hairs * 3]
        at += hairs * 3 + hairs * 4 + hairs * 16
        hair.append((name, hairs, points, box, q, col))

    def colour(fv, cv):
        s = [0.0, 0.0, 0.0]
        step = max(1, cv // 4000)
        n = 0
        for i in range(fv, fv + cv, step):
            c = struct.unpack_from("<3f", data, verts + i * 68 + 32)
            for k in range(3):
                s[k] += c[k]
            n += 1
        return [x / max(n, 1) for x in s]

    def lowest(fv, cv):
        step = max(1, cv // 4000)
        return min(struct.unpack_from("<f", data, verts + i * 68 + 4)[0] for i in range(fv, fv + cv, step))

    return parts, colour, lowest, hair


def map_mean(path):
    im = Image.open(path).convert("RGB").resize((64, 64))
    px = [im.getpixel((x, y)) for y in range(64) for x in range(64)]
    return [sum(p[k] for p in px) / len(px) / 255.0 for k in range(3)]


def describe(pack_dir, name):
    char = os.path.join(pack_dir, name, name + ".char")
    maps = {}
    body = None
    with open(char) as f:
        for line in f:
            w = line.split()
            if len(w) >= 3 and w[0] in ("cloth", "skin"):
                maps[w[0] + ":" + w[1]] = os.path.normpath(os.path.join(pack_dir, name, w[2]))
            elif len(w) >= 2 and w[0] == "body":
                body = os.path.join(pack_dir, name, w[1])
    parts, colour, lowest, hair = read_body(body)
    garments = {}
    for pname, fv, cv in parts:
        layer = pname.split("/", 1)[0]
        if not layer.startswith("cloth:") or cv == 0:
            continue
        g = layer[6:]
        if g.startswith("x"):  # trims: clasps, frames, felt, knit, leather, straw, twill details
            continue
        tint = DYES.get((name, g)) or colour(fv, cv)  # (a garment dyed in assets/characters/dye.txt: what the game shows)
        base = map_mean(maps[layer]) if layer in maps and os.path.exists(maps[layer]) else [1.0, 1.0, 1.0]
        rgb = [max(0.0, min(1.0, t * b)) for t, b in zip(tint, base)]
        prev = garments.get(g)
        if prev is None or cv > prev[1]:
            garments[g] = (rgb, cv, lowest(fv, cv))
    # Hair: the scalp set's strands (brows and stubble are short), its colour and how far down it falls.
    hair_rgb, hair_len = None, 0.0
    for hname, hairs, points, box, q, col in hair:
        if any(k in hname for k in ("brow", "lash", "stubble", "beard")) or hairs == 0:
            continue
        lo, hi = box[:3], box[3:]
        drop, n = 0.0, 0
        for h in range(0, hairs, max(1, hairs // 500)):
            ys = [lo[1] + (hi[1] - lo[1]) * q[(h * points + p) * 3 + 1] / 65535.0 for p in range(points)]
            drop += max(ys) - min(ys)
            n += 1
        hair_len = max(hair_len, drop / max(n, 1))
        hair_rgb = [sum(col[i * 3 + k] for i in range(hairs)) / hairs / 255.0 for k in range(3)]
    return garments, hair_rgb, hair_len  # (the strands' own colours: what the game draws, not the .char's haircolour)


TOPS = ("coat", "cardigan", "flannel", "plaidg", "plaidb", "hoodie", "sweater", "shirt", "polo", "blouse", "crew")
JACKETS = ("coat", "cardigan", "flannel", "plaidg", "plaidb")
LEGS = ("jeans", "chinos", "shorts", "skirt")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("packs")
    ap.add_argument("--out", default=os.path.join(ROOT, "assets", "characters", "crowd-looks.txt"))
    a = ap.parse_args()
    people = []
    with open(os.path.join(ROOT, "assets", "characters", "crowd.txt")) as f:
        for line in f:
            w = line.split()
            if w and not w[0].startswith("#"):
                people.append(w[1])
    lines = [
        "# What each street person looks like, for descriptions (a skip's photo, a witness, the radio): made by",
        "# tools/characters/street_looks.py from their packs. Do not edit by hand.",
        "# pack | hair R G B, length (0 short .. 1 to the neck) | top garment R G B | over it (or -) R G B | legs R G B",
    ]
    for name in people:
        try:
            g, hair, length = describe(a.packs, name)
        except (OSError, ValueError, struct.error) as e:
            print("skipped %s: %s" % (name, e), file=sys.stderr)
            continue
        rgb = lambda c: "%.3f %.3f %.3f" % tuple(c)
        under = next((t for t in TOPS if t in g and t not in JACKETS), None)
        over = next((t for t in JACKETS if t in g), None)
        if under is None:
            under, over = over, None
        legs = next((t for t in LEGS if t in g), None)
        hair = hair or [0.12, 0.09, 0.07]
        length01 = max(0.0, min(1.0, (length - 40.0) / 220.0))  # sculpt mm: a crop drops ~4 cm, hair to the neck ~26
        fields = [name, rgb(hair), "%.2f" % length01,
                  (under or "-") + " " + rgb(g[under][0] if under else [0.8, 0.8, 0.8]),
                  (over or "-") + " " + rgb(g[over][0] if over else [0, 0, 0]),
                  (legs or "-") + " " + rgb(g[legs][0] if legs else [0.2, 0.2, 0.3])]
        lines.append(" | ".join(fields))
        print(lines[-1])
    with open(a.out, "w") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
