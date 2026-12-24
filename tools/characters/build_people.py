#!/usr/bin/env python3
"""Builds Shy Town's people library (C7): body and face shapes for the
people on the street, as MakeHuman targets blended from MPFB2's CC0 data.

    git clone --depth 1 https://github.com/makehumancommunity/mpfb2 /tmp/mpfb2src
    python tools/characters/build_people.py --mpfb /tmp/mpfb2src/src/mpfb/data [--count 48] [--seed 7]

Every person is their own mix, the way a real crowd is:
  * sex, and an age from early twenties to their seventies;
  * ancestry as a blend (Shy Town is mixed: most people are mostly one of
    MakeHuman's three ancestries, many are a blend of two);
  * build: weight (thin to heavy) and muscle (soft to built), so you see
    skinny kids, dad bods, gym regulars, big guys, curvy and slight women;
  * proportions MakeHuman measures for real bodies (its "ideal" slider low:
    regular people, not models);
  * a face of their own: a dozen or so of the face targets (head shape, jaw,
    chin, cheeks, nose, mouth, eyes, brows, ears, forehead), each a little.

Out (assets/characters/people/):
  pNN.target    base.obj vertex offsets, binary: "RLT1", uint32 vertex count,
                then int16 x y z per vertex in 1/1000 decimetre (0.1 mm); the
                game reads it like a text target (HumanBody.cpp).
  people.txt    one person a line:
                "pNN female older skin_r skin_g skin_b rig hair_r hair_g hair_b build"
                skin/hair sRGB, rig = 0..4 (heights 1.60..1.87 m, Pedestrians.cpp),
                build = 0 slim, 1 average, 2 heavy, 3 muscular.
Nothing here is a real person: every face is a random blend.
"""

import argparse
import gzip
import os

import numpy as np

ETHNIC = ["caucasian", "african", "asian"]
# Skin tones (sRGB) by ancestry, light to dark within each.
SKIN = {
    "caucasian": [(0.90, 0.74, 0.63), (0.84, 0.66, 0.54), (0.78, 0.59, 0.46)],
    "african": [(0.55, 0.37, 0.26), (0.42, 0.27, 0.19), (0.30, 0.19, 0.13)],
    "asian": [(0.88, 0.72, 0.57), (0.82, 0.64, 0.48), (0.74, 0.56, 0.41)],
}
HAIR = [(0.05, 0.04, 0.035), (0.10, 0.07, 0.05), (0.16, 0.10, 0.06), (0.30, 0.20, 0.12),
        (0.55, 0.42, 0.25), (0.62, 0.30, 0.14)]
# Face targets: (folder/name stem, the two sides or None for a one-sided one)
FACE = [
    ("head/head-oval", None), ("head/head-round", None), ("head/head-square", None), ("head/head-triangular", None),
    ("head/head-age", ("decr", "incr")), ("head/head-fat", ("decr", "incr")),
    ("chin/chin-width", ("decr", "incr")), ("chin/chin-prominent", ("decr", "incr")), ("chin/chin-height", ("decr", "incr")),
    ("chin/chin-jaw-drop", ("decr", "incr")), ("chin/chin-bones", ("decr", "incr")),
    ("cheek/l-cheek-bones", ("decr", "incr")), ("cheek/l-cheek-volume", ("decr", "incr")),
    ("nose/nose-width1", ("decr", "incr")), ("nose/nose-hump", ("decr", "incr")), ("nose/nose-point-width", ("decr", "incr")),
    ("nose/nose-scale-vert", ("decr", "incr")), ("nose/nose-flaring", ("decr", "incr")), ("nose/nose-nostrils-width", ("decr", "incr")),
    ("nose/nose-trans", ("down", "up")),
    ("mouth/mouth-scale-horiz", ("decr", "incr")), ("mouth/mouth-lowerlip-volume", ("decr", "incr")),
    ("mouth/mouth-upperlip-volume", ("decr", "incr")), ("mouth/mouth-trans", ("down", "up")),
    ("eyes/l-eye-size", ("small", "big")), ("eyes/l-eye-trans", ("down", "up")), ("eyes/l-eye-bag", ("decr", "incr")),
    ("eyebrows/eyebrows-trans", ("down", "up")), ("eyebrows/eyebrows-angle", ("down", "up")),
    ("forehead/forehead-trans", ("backward", "forward")), ("forehead/forehead-scale-vert", ("decr", "incr")),
    ("ears/l-ear-size", ("small", "big")), ("ears/l-ear-flap", ("decr", "incr")),
    ("neck/neck-scale-horiz", ("decr", "incr")),
]


class Targets:
    def __init__(self, data):
        self.index = {}
        for root, _d, files in os.walk(os.path.join(data, "targets")):
            for fn in files:
                if fn.endswith(".target.gz"):
                    rel = os.path.relpath(os.path.join(root, fn), os.path.join(data, "targets"))[: -len(".target.gz")]
                    self.index[rel] = os.path.join(root, fn)
        self.cache = {}

    def has(self, name):
        return name in self.index

    def get(self, name):
        if name not in self.cache:
            rows = []
            with gzip.open(self.index[name], "rt") as f:
                for line in f:
                    if line.strip() and not line.startswith("#"):
                        p = line.split()
                        rows.append((int(p[0]), float(p[1]), float(p[2]), float(p[3])))
            a = np.array(rows, np.float64) if rows else np.zeros((0, 4))
            self.cache[name] = a
        return self.cache[name]


def mirror_name(n):
    return n.replace("/l-", "/r-") if "/l-" in n else None


def blend3(level):
    """min / average / max weights for a value in -1..1."""
    if level < 0:
        return {"min": -level, "average": 1 + level}
    return {"average": 1 - level, "max": level}


def person(rng, i):
    female = bool(i % 2)
    older = rng.random() < 0.28
    age = rng.uniform(0.62, 1.0) if older else rng.uniform(0.0, 0.42)  # 0 young .. 1 old
    # Ancestry: one main, often a second.
    main = rng.choice(3, p=[0.45, 0.33, 0.22])
    mix = np.zeros(3)
    mix[main] = 1.0
    if rng.random() < 0.4:
        other = (main + rng.integers(1, 3)) % 3
        t = rng.uniform(0.2, 0.5)
        mix[main] -= t
        mix[other] += t
    # Build.
    builds = ["slim", "average", "heavy", "muscular"]
    build = rng.choice(4, p=[0.24, 0.42, 0.22, 0.12] if not older else [0.2, 0.45, 0.33, 0.02])
    weight = {0: rng.uniform(-0.8, -0.3), 1: rng.uniform(-0.25, 0.25), 2: rng.uniform(0.45, 0.95), 3: rng.uniform(-0.1, 0.3)}[build]
    muscle = {0: rng.uniform(-0.5, 0.1), 1: rng.uniform(-0.3, 0.3), 2: rng.uniform(-0.4, 0.2), 3: rng.uniform(0.55, 1.0)}[build]
    # Height: the rig (1.60 .. 1.87 m).
    rig = int(np.clip(round(rng.normal(1.2 if female else 2.9, 0.75)), 0, 4))
    # Skin: by ancestry blend.
    tone = np.zeros(3)
    for k, e in enumerate(ETHNIC):
        if mix[k] > 0:
            choices = SKIN[e]
            tone += mix[k] * np.array(choices[rng.integers(0, len(choices))])
    tone *= rng.uniform(0.96, 1.04)
    # Hair: dark mostly; lighter shades more with caucasian ancestry; grey with age.
    hi = rng.choice(len(HAIR), p=[0.32, 0.26, 0.18, 0.12, 0.08, 0.04]) if mix[0] > 0.5 else rng.choice(3, p=[0.6, 0.3, 0.1])
    hair = np.array(HAIR[hi])
    if older:
        grey = rng.uniform(0.5, 1.0)
        hair = hair * (1 - grey) + np.array([0.6, 0.59, 0.57]) * grey
    return dict(id="p%02d" % i, female=female, older=older, age=age, mix=mix, weight=weight, muscle=muscle,
                rig=rig, skin=np.clip(tone, 0, 1), hair=hair, build=int(build), name_build=builds[build])


def compose(T, p, rng, nverts):
    off = np.zeros((nverts, 3))

    def add(name, w):
        if w <= 1e-4:
            return
        if not T.has(name):
            raise SystemExit("missing target " + name)
        a = T.get(name)
        if len(a):
            np.add.at(off, a[:, 0].astype(int), a[:, 1:] * w)

    sex = "female" if p["female"] else "male"
    ages = {"young": 1 - p["age"], "old": p["age"]}
    for k, e in enumerate(ETHNIC):
        for ag, aw in ages.items():
            add("macrodetails/%s-%s-%s" % (e, sex, ag), p["mix"][k] * aw)
    wts, mus = blend3(p["weight"]), blend3(p["muscle"])
    for ag, aw in ages.items():
        for m, mw in mus.items():
            for w, ww in wts.items():
                add("macrodetails/universal-%s-%s-%smuscle-%sweight" % (sex, ag, m, w), aw * mw * ww)
    # Regular proportions, not idealised ones.
    for ag, aw in ages.items():
        for m, mw in mus.items():
            for w, ww in wts.items():
                name = "macrodetails/proportions/%s-%s-%smuscle-%sweight-uncommonproportions" % (sex, ag, m, w)
                if T.has(name):
                    add(name, aw * mw * ww * 0.5)
    # The face: a dozen or so features, each a little, mirrored where it has sides.
    picks = rng.choice(len(FACE), size=rng.integers(10, 16), replace=False)
    used = []
    head_shapes = [j for j in picks if FACE[j][1] is None]
    for j in picks:
        stem, sides = FACE[j]
        if sides is None:
            if j != head_shapes[0]:
                continue  # one head shape
            name, w = stem, rng.uniform(0.2, 0.6)
        else:
            name, w = stem + "-" + sides[rng.integers(0, 2)], rng.uniform(0.15, 0.55)
        if not T.has(name):
            continue
        add(name, w)
        m = mirror_name(name)
        if m and T.has(m):
            add(m, w * rng.uniform(0.85, 1.0))  # faces are never quite symmetric
        used.append("%s %.2f" % (name, w))
    return off, used


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mpfb", default="/tmp/mpfb2src/src/mpfb/data")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "assets", "characters", "people"))
    ap.add_argument("--count", type=int, default=40)
    ap.add_argument("--seed", type=int, default=7)
    a = ap.parse_args()
    T = Targets(a.mpfb)
    nverts = 0
    with open(os.path.join(a.mpfb, "3dobjs", "base.obj")) as f:
        for line in f:
            if line.startswith("v "):
                nverts += 1
    rng = np.random.default_rng(a.seed)
    out = os.path.normpath(a.out)
    os.makedirs(out, exist_ok=True)
    lines = ["# Shy Town's people (tools/characters/build_people.py): id female older skin_rgb rig hair_rgb build"]
    about = []
    for i in range(a.count):
        p = person(rng, i)
        off, used = compose(T, p, rng, nverts)
        # Compact: every vertex's offset in tenths of a millimetre (int16), behind a small header.
        q = np.clip(np.round(off * 1000.0), -32767, 32767).astype("<i2")
        with open(os.path.join(out, p["id"] + ".target"), "wb") as f:
            f.write(b"RLT1")
            f.write(np.array([nverts], "<u4").tobytes())
            f.write(q.tobytes())
        lines.append("%s %d %d %.3f %.3f %.3f %d %.3f %.3f %.3f %d" % (
            p["id"], p["female"], p["older"], *p["skin"], p["rig"], *p["hair"], p["build"]))
        about.append("%s: %s" % (p["id"], "; ".join(used)))
    with open(os.path.join(out, "people.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("%d people written to %s" % (a.count, out))


if __name__ == "__main__":
    main()
