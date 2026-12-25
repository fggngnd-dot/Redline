"""One of the street's people (people.py) from the base sculpt they start from: Teo's or Mara's head, body and game mesh with
their own face laid on. The mesh keeps its triangles, texture charts and bone weights, so everything made for the base fits.

    REDLINE_PERSON=otis python derive.py workfolder        reads WORK/teo-*.npz, writes WORK/otis-head.npz, -mesh.npz, ...
"""
import os
import shutil
import sys

import numpy as np
from scipy.spatial import cKDTree

import people
from field import Skin
from head import EYE, warp
from person import BASE, NAME, WHO

EYES = 1684.0


def main():
    work = sys.argv[1]; at = lambda who, what: os.path.join(work, "%s-%s" % (who, what))                                       # noqa: E731
    H = dict(np.load(at(BASE, "head.npz"))); rest, F, was = H["rest"].astype(float), H["head_f"], H["head_v"].astype(float)
    k = Skin(rest, F); people.years(k, WHO["age"], WHO["base"] == "mara"); lined = k.done(); new = warp(lined)
    G = dict(np.load(at(BASE, "mesh.npz"))); V = G["v"].astype(float); up = V[:, 1] > EYES - 152; P = V[up] - [0, EYES, 0]
    d, i = cKDTree(was).query(P, k=4); w = 1 / (d + 0.02) ** 2; w = (w / w.sum(1, keepdims=True))[..., None]
    flat = P + ((rest - was)[i] * w).sum(1); mine = warp(flat + ((lined - rest)[i] * w).sum(1)); gap = np.linalg.norm(warp_base(flat) - P, axis=1)
    fade = people.smooth(P[:, 1], -150, -128)[:, None]; V[up] = P + (mine - warp_base(flat)) * fade + [0, EYES, 0]
    fade = people.smooth(was[:, 1], -150, -128)[:, None]; new = was + (new - was) * fade
    # the eyeballs as they sit in this face
    for s, e in ((1, "eyel_v"), (-1, "eyer_v")): H[e] = H[e] + warp(EYE[None] * [s, 1, 1], ball=True) - warp_base(EYE[None] * [s, 1, 1])
    H["rest"], H["head_v"] = lined.astype(np.float32), new.astype(np.float32); G["v"] = V.astype(np.float32)
    np.savez(at(NAME, "head.npz"), **H); np.savez(at(NAME, "mesh.npz"), **G)
    for q in ("body.npz", "mesh-weights.npy", "mesh-ao.npy"):
        if os.path.exists(at(NAME, q)): os.remove(at(NAME, q))
        if os.path.exists(at(BASE, q)): os.link(at(BASE, q), at(NAME, q)) if q != "mesh-ao.npy" else shutil.copy(at(BASE, q), at(NAME, q))
    move = np.linalg.norm(new - was, axis=1); print("%s from %s: the face moves %.1f mm at most, %.1f on average; the base mesh sat within %.2f mm of its sculpt" % (NAME, BASE, move.max(), move[was[:, 2] > 40].mean(), np.percentile(gap, 99)))


def warp_base(P):
    """The base's own bend: warp without this person's face."""
    import head
    was, head.WHO = head.WHO, None
    if BASE == "teo": os.environ["TEO_FACE"] = "B"
    try: return warp(P)
    finally: head.WHO = was


if __name__ == "__main__": main()
