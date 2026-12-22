"""Looks for clipping the way a player would see it: from many sides, in every pose,
does an inner layer (skin or an inner garment) show where an outer one should be?

  blender -b --factory-startup -P loaded_deck/tools/characters/check_deck64.py -- \\
      worn=<folder written by WardrobeProbe worn> outfits=deck64_outfits.txt pack=<deck64 folder> [names=a,b] [list=5]

For every visible point of an inner layer it asks: is there an outer garment's cloth
just BEHIND it (within 3 cm, facing the same way)? Then the inner layer has come
through. It also counts the places where you would look straight through a surface
from behind (a hole, or cloth without a lining). It prints the share of the visible picture that is wrong, by pair of layers."""

import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import mathutils
import numpy as np

import dk_drape as D

V3 = mathutils.Vector
LEVEL = dict(skin=-1, shoes=0, tabi=0, pumps=0, shirt=1, blouse=1, trousers=2, worktrousers=2, skirt=2, dress=2, tie=3, bowtie=3, waistcoat=4,
             jacket=5, barman=5, student=5, workshirt=5, raincoat=6, raincoat_w=6, fedora=9, cap=9)


def load(path):
    d = open(path, "rb").read()
    n, m = np.frombuffer(d, "<u4", 2)
    return np.frombuffer(d, "<f4", int(n) * 13, 8).reshape(-1, 13).astype(float), np.frombuffer(d, "<u4", int(m), 8 + int(n) * 52).reshape(-1, 3).astype(int)


def garment_uvs(pack):
    out = {}
    for f in os.listdir(pack):
        if f.endswith(".garment"):
            uv = [l.split()[7:9] for l in open(os.path.join(pack, f)) if l.startswith("v ")]
            uv = np.array(uv, float); uv[:, 1] = 1 - uv[:, 1]
            out[f[:-8]] = uv
    return out


def label(V, uvs, worn):
    """Which garment every vertex belongs to: garments are written whole, in a run."""
    who = np.full(len(V), "skin", dtype=object)
    for g in worn:
        uv = uvs[g]; n = len(uv)
        near = np.nonzero(np.abs(V[:len(V) - n + 1, 6:8] - uv[0]).max(1) < 1e-4)[0]
        for s in near:
            if np.abs(V[s:s + n, 6:8] - uv).max() < 2e-4:
                who[s:s + n] = g
                break
        else:
            raise SystemExit("garment %s not found in the mesh" % g)
    return who


def main():
    o = dict(a.split("=", 1) for a in sys.argv[sys.argv.index("--") + 1:])
    uvs = garment_uvs(o["pack"])
    show = int(o.get("list", 0))
    step = float(o.get("step", 0.006))
    total = collections.defaultdict(list)
    for line in open(o["outfits"]):
        if line.startswith("#") or not line.strip(): continue
        t = line.split()
        name, worn = t[0], [g.split("*")[0] for g in t[3].split(",")]
        if o.get("names") and name not in o["names"].split(","): continue
        for f in sorted(os.listdir(o["worn"])):
            if not f.startswith(name + ".") or not f.endswith(".bin"): continue
            pose = f.split(".")[1]
            if o.get("poses") and pose not in o["poses"].split(","): continue
            V, T = load(os.path.join(o["worn"], f))
            T = T[np.isin(V[T[:, 0], 11].round(), [-1], invert=True)]      # not the hair
            who = label(V, uvs, worn)
            rest, _t = load(os.path.join(o["worn"], name + ".drape.bin"))
            top = rest[:, 1].max()
            hand = (who == "skin") & (np.abs(rest[:, 0]) > 0.115 * top) & (rest[:, 1] < 0.56 * top)
            wrist = D.bvh(rest[:, :3], _t[hand[_t].all(1)])
            for i in np.nonzero((who != "skin") & (np.abs(rest[:, 0]) > 0.115 * top) & (rest[:, 1] < 0.62 * top))[0]:
                hand[i] = wrist.find_nearest(V3(rest[i, :3]), 0.02)[0] is not None      # cuffs, not trouser legs
            T = T[~hand[T].any(1)]                     # hands and cuffs may rest on clothes: that is touching, not clipping
            who = who[T[:, 0]]
            lev = np.array([LEVEL[w.removesuffix("_far")] for w in who])
            P = V[:, :3]
            fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
            fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
            tree = D.bvh(P, T)
            lo, hi = P[T.ravel()].min(0), P[T.ravel()].max(0)
            mid, seen, bad = 0.5 * (lo + hi), 0, collections.Counter()
            where = collections.defaultdict(list)
            gone, spot = collections.Counter(), collections.defaultdict(list)
            for yaw, pitch in [(a, 5) for a in range(0, 360, 45)] + [(20, 40), (200, 40)]:
                a, b = np.radians(yaw), np.radians(pitch)
                back = np.array([np.sin(a) * np.cos(b), np.sin(b), np.cos(a) * np.cos(b)])
                right = np.cross([0, 1, 0], back); right /= np.linalg.norm(right); up = np.cross(back, right)
                w, h = 0.65, 0.5 * (hi[1] - lo[1]) + 0.05
                for u in np.arange(-w, w, step):
                    for v in np.arange(-h, h, step):
                        q = mid + right * u + up * v + back * 2
                        first, through = None, None
                        for _ in range(12):            # backs of triangles are not drawn
                            r = tree.ray_cast(V3(q), V3(-back), 5)
                            if r[0] is None: break
                            q = np.array(r[0]) - back * 1e-5
                            if fn[r[2]] @ back > 0:
                                first = r; break
                            if through is None: through = (who[r[2]], np.array(r[0]))
                        if through is not None and first is not None and np.linalg.norm(np.array(first[0]) - through[1]) < 0.02:
                            through = None             # a lining grazing its own cloth: not drawn, and the cloth is right there
                        if through is not None and through[1][1] < hi[1] - 0.20:   # looking at the back of something: a hole, or cloth with no lining
                            gone[through[0]] += 1; spot[through[0]].append(through[1])
                        if first is None: continue
                        seen += 1
                        k = first[2]
                        if lev[k] >= 9 or who[k] == "skin" and P[T[k]].mean(0)[1] > hi[1] - 0.20: continue
                        q = np.array(first[0]); go = 0.0
                        for _ in range(8):
                            r = tree.ray_cast(V3(q - back * 1e-5), V3(-back), 0.03 - go)
                            if r[0] is None: break
                            go += r[3] + 1e-5; q = np.array(r[0])
                            j = r[2]
                            if lev[j] > lev[k] and lev[j] < 9 and fn[j] @ fn[k] > 0.3 and fn[j] @ back > 0.1:
                                bad[(who[k], who[j])] += 1
                                where[(who[k], who[j])].append(np.array(first[0]))
                                break
            share = 100 * sum(bad.values()) / max(seen, 1)
            total[name].append(share)
            print("%-15s %-9s %.3f%%  %s" % (name, pose, share, ", ".join("%s through %s %d" % (*k, n) for k, n in bad.most_common(5))), flush=True)
            if gone and show:
                print("      see-through: %s" % ", ".join("%s %d near %s" % (k, n, np.median(spot[k], 0).round(2)) for k, n in gone.most_common(4)))
            for k in list(where)[:show]:
                print("      %s through %s near %s" % (*k, np.median(where[k], 0).round(2)))
    for k, v in total.items():
        print("%-15s mean %.3f%%, worst %.3f%%" % (k, np.mean(v), np.max(v)))


main()
