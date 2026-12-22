"""Reads the finished packs back and checks them: every hinge opens its piece outward or upward, and nothing is damaged.

    python check_packs.py ../../../assets/cars
"""
import glob, json, os, sys
import numpy as np
import pack
from kit import rot, unit

bad = 0
for j in sorted(glob.glob(os.path.join(sys.argv[1], "*", "*.json"))):
    F = json.load(open(j)); near, light = [pack.read(j[:-5] + e) for e in (".near.carpack", ".carpack")]; out = []
    for k, m in {**near, **light}.items():
        P, N, C, M, U, T = m
        if not (np.isfinite(P).all() and np.isfinite(U).all() and T.max() < len(P) and np.abs(np.linalg.norm(N, axis=1) - 1).max() < .01): out.append(k + " is damaged")
    for nm, h in F["hinges"].items():
        for sd in ("", "_left", "_right"):
            if nm + sd not in near or nm == "steering": continue
            r = sd == "_right"; pv = np.array(h["pivot"]) * ((-1, 1, 1) if r else 1); ax = np.array(h["axis"]) * ((1, -1, -1) if r else 1); P = near[nm + sd][0]; Q = (P - pv) @ np.asarray(rot(ax, h["openDegrees"])).T + pv; mv = (Q - P).mean(0)
            lift = mv[1] if nm in ("hood", "trunk") and abs(ax[1]) < .5 else mv[0] * (-1 if r else 1) if nm.startswith("door") else abs(mv).max()
            if lift < .05: out.append("%s opens the wrong way (%.2f)" % (nm + sd, lift))
            if Q[:, 1].min() < .02: out.append("%s hits the road (%.2f)" % (nm + sd, Q[:, 1].min()))
    print("%-46s %7d triangles, %2d moving parts  %s" % (F["slug"], F["trianglesUpClose"], F["movingParts"], "; ".join(out) or "ok")); bad += len(out)
sys.exit(bad > 0)
