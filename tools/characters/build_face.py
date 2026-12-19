"""Writes a character pack's facial expression units (no Blender needed).

    python3 tools/characters/build_face.py --spec tools/characters/teo.json \
        --mpfb /tmp/mpfb2/src/mpfb/data --out assets/characters/teo

MakeHuman's 34 expression units (CC0) are FACS-like blendshapes: an eyelid
closing, a brow's inner end lifting, a lip corner pulled up, the jaw
dropping, nostrils flaring... Each comes in African, Asian and Caucasian
variants; the character gets them blended by the same ethnicity mix as its
body (the spec's macrodetails targets), so the shapes fit its face.

Writes <name>.expr (sparse vertex offsets per unit, base-mesh decimetres)
and an "expressions" line in <name>.char. The game (FaceSim.h) blends the
units at run time: blinks, breathing, effort, pain, anger, fear, a smile.
"""

import argparse
import gzip
import json
import os
from collections import defaultdict


def read_target(path):
    out = {}
    with gzip.open(path, "rt") as f:
        for line in f:
            if not line.strip() or line.startswith("#"):
                continue
            p = line.split()
            out[int(p[0])] = (float(p[1]), float(p[2]), float(p[3]))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", required=True)
    ap.add_argument("--mpfb", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    spec = json.load(open(args.spec))
    name = spec["name"]
    # The ethnicity mix, from the body targets (e.g. macrodetails/caucasian-male-young: 0.5).
    mix = defaultdict(float)
    for t, w in spec["targets"].items():
        base = t.split("/")[-1]
        for eth in ("african", "asian", "caucasian"):
            if base.startswith(eth + "-"):
                mix[eth] += w
    total = sum(mix.values()) or 1.0
    mix = {k: v / total for k, v in mix.items()} if mix else {"caucasian": 1.0}
    folder = os.path.join(args.mpfb, "targets", "expression", "units")
    units = sorted(f[:-len(".target.gz")] for f in os.listdir(os.path.join(folder, "caucasian")) if f.endswith(".target.gz"))
    lines = ["# %s's facial expression units: MakeHuman expression targets (CC0), blended %s" %
             (name, ", ".join("%s %.2f" % kv for kv in sorted(mix.items()))),
             "# unit <name>, then: vertex dx dy dz (base-mesh units). Made by tools/characters/build_face.py."]
    count = 0
    for u in units:
        acc = defaultdict(lambda: [0.0, 0.0, 0.0])
        for eth, w in mix.items():
            for i, d in read_target(os.path.join(folder, eth, u + ".target.gz")).items():
                a = acc[i]
                a[0] += d[0] * w
                a[1] += d[1] * w
                a[2] += d[2] * w
        lines.append("unit %s" % u)
        for i in sorted(acc):
            d = acc[i]
            if max(abs(x) for x in d) > 2e-4:
                lines.append("%d %.4f %.4f %.4f" % (i, d[0], d[1], d[2]))
                count += 1
    fn = name + ".expr"
    with open(os.path.join(args.out, fn), "w") as f:
        f.write("\n".join(lines) + "\n")
    cpath = os.path.join(args.out, name + ".char")
    keep = [l for l in open(cpath) if not l.startswith("expressions ")]
    keep.append("expressions %s\n" % fn)
    with open(cpath, "w") as f:
        f.writelines(keep)
    print("%d units, %d vertex offsets -> %s" % (len(units), count, fn))


if __name__ == "__main__":
    main()
