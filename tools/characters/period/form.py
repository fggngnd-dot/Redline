"""The dress form: the average body of the game's men or women (the people library in
assets/characters/people), its joints, and where cloth would lie on it.

Metres, Y up, feet at 0, facing +Z, arms out in the bind pose.
"""

import json
import math
import os
import struct

import numpy as np

PHYS = ["pelvis", "spine", "chest", "head", "upperarm_l", "forearm_l", "upperarm_r", "forearm_r",
        "thigh_l", "shin_l", "thigh_r", "shin_r", "foot_l", "foot_r"]
B = {n: i for i, n in enumerate(PHYS)}


def bone_of(name):
    """The game's body part for one of MakeHuman's bones (as in ../build_wardrobe.py)."""
    left = name.endswith(".L")
    side = lambda p: p + ("_l" if left else "_r")
    for p, b in (("root", "pelvis"), ("spine05", "pelvis"), ("pelvis", "pelvis"), ("spine04", "spine"), ("spine03", "spine"),
                 ("spine02", "spine"), ("spine01", "chest"), ("breast", "chest"), ("clavicle", "chest"), ("shoulder", "chest")):
        if name.startswith(p):
            return b
    if name.startswith("upperarm"): return side("upperarm")
    if name.startswith(("lowerarm", "wrist", "metacarpal", "finger")): return side("forearm")
    if name.startswith("upperleg"): return side("thigh")
    if name.startswith("lowerleg"): return side("shin")
    if name.startswith(("foot", "toe")): return side("foot")
    return "head"


def load_obj(path):
    verts, faces, groups = [], [], {}
    group, index = None, 0
    for line in open(path):
        if line.startswith("v "):
            verts.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("g "):
            group = line.split()[1]
        elif line.startswith("f "):
            vs = [int(t.split("/")[0]) - 1 for t in line.split()[1:]]
            groups.setdefault(group, set()).update(vs)
            if group == "body":
                faces.append((index, vs))
            index += 1
    return np.array(verts), faces, {k: sorted(v) for k, v in groups.items()}


def read_target(path):
    d = open(path, "rb").read()
    assert d[:4] == b"RLT1", path
    n = struct.unpack("<I", d[4:8])[0]
    return np.frombuffer(d, "<i2", n * 3, 8).reshape(-1, 3).astype(float) * 0.001


def write_target(path, delta):
    q = np.clip(np.round(delta / 0.001), -32767, 32767).astype("<i2")
    with open(path, "wb") as f:
        f.write(b"RLT1" + struct.pack("<I", len(q)) + q.tobytes())


def convex_hull(pts):
    """2-D convex hull, counter-clockwise."""
    p = sorted(set(map(tuple, np.round(pts, 5))))
    def half(seq):
        out = []
        for q in seq:
            while len(out) >= 2 and (out[-1][0] - out[-2][0]) * (q[1] - out[-2][1]) - (out[-1][1] - out[-2][1]) * (q[0] - out[-2][0]) <= 0:
                out.pop()
            out.append(q)
        return out[:-1]
    return np.array(half(p) + half(p[::-1]))


def hull_radius(pts, centre, ang):
    """How far from `centre` the hull of the 2-D points reaches in each direction (sin, cos)."""
    h = convex_hull(pts) - centre
    a, b = h, np.roll(h, -1, axis=0)
    d = np.column_stack([np.sin(ang), np.cos(ang)])
    e = b - a
    out = np.zeros(len(ang))
    for i, (dx, dy) in enumerate(d):
        den = dx * e[:, 1] - dy * e[:, 0]
        den = np.where(np.abs(den) < 1e-12, 1e-12, den)
        r = (a[:, 0] * e[:, 1] - a[:, 1] * e[:, 0]) / den
        s = (a[:, 0] * dy - a[:, 1] * dx) / den
        ok = (r > 0) & (s >= -1e-6) & (s <= 1 + 1e-6)
        out[i] = r[ok].max() if ok.any() else 0.0
    return out


class Form:
    def __init__(self, human, people, female):
        V, self.faces, groups = load_obj(os.path.join(human, "base.obj"))
        ids = [l.split()[0] for l in open(os.path.join(people, "people.txt")) if l.strip() and l[0] != "#" and int(l.split()[1]) == int(female)]
        self.delta = np.mean([read_target(os.path.join(people, i + ".target")) for i in ids], axis=0)
        P = (V + self.delta) * 0.1
        body = np.array(sorted({v for _i, f in self.faces for v in f}))
        self.min_y = P[body, 1].min()
        P = P - [0, self.min_y, 0]
        self.P, self.body, self.female = P, body, female
        self.height = P[body, 1].max()

        W = np.zeros((len(P), len(PHYS)))
        for name, lst in json.load(open(os.path.join(human, "default_weights.mhw")))["weights"].items():
            for v, w in lst:
                W[v, B[bone_of(name)]] += w
        self.W = W / np.maximum(W.sum(axis=1, keepdims=True), 1e-9)
        self.bone = np.argmax(self.W, axis=1)

        J = {k[6:]: P[v].mean(axis=0) for k, v in groups.items() if k and k.startswith("joint-")}
        self.J = J
        self.left = 1.0 if J["l-shoulder"][0] > 0 else -1.0
        self.neck, self.ankle, self.knee = J["neck"][1], J["l-ankle"][1], J["l-knee"][1]
        self.crotch = self._crotch()

        tris, tf = [], []
        for fi, f in self.faces:
            for k in range(1, len(f) - 1):
                tris.append((f[0], f[k], f[k + 1]))
                tf.append(fi)
        self.tris = np.array(tris)
        self.tri_bone = np.argmax(self.W[self.tris].sum(axis=1), axis=1)
        from mathutils.bvhtree import BVHTree
        self._tree = lambda rows: BVHTree.FromPolygons([tuple(p) for p in P], [tuple(int(i) for i in self.tris[r]) for r in rows])
        arm = [B[b] for b in ("upperarm_l", "forearm_l", "upperarm_r", "forearm_r")]
        t = self.tri_bone
        self.rows = {
            "all": np.arange(len(t)),
            "torso": np.nonzero(~np.isin(t, arm))[0],
            "trunk": np.nonzero(np.isin(t, [B["pelvis"], B["spine"], B["chest"], B["head"]]))[0],
            "bust": np.nonzero(~np.isin(t, [B["forearm_l"], B["forearm_r"]]))[0],
            "head": np.nonzero(t == B["head"])[0],
        }
        for s in "lr":
            self.rows["arm_" + s] = np.nonzero(np.isin(t, [B["upperarm_" + s], B["forearm_" + s], B["chest"]]))[0]
            self.rows["leg_" + s] = np.nonzero(np.isin(t, [B["thigh_" + s], B["shin_" + s], B["pelvis"], B["spine"]]))[0]
            self.rows["foot_" + s] = np.nonzero(np.isin(t, [B["foot_" + s], B["shin_" + s]]))[0]
        self.tree = {k: self._tree(r) for k, r in self.rows.items()}
        self.shoulder_x = abs(J["l-shoulder"][0])
        self.waist = self._waist()

    def _crotch(self):
        """Where the legs part: the lowest skin on the centre line between the thighs."""
        p = self.P[self.body]
        m = (np.abs(p[:, 0]) < 0.012) & (p[:, 1] > self.J["l-knee"][1]) & (p[:, 1] < self.J["l-upper-leg"][1] + 0.05)
        return p[m, 1].min()

    def _waist(self):
        """The narrowest level between the hips and the ribs."""
        ys = np.linspace(self.J["l-upper-leg"][1] + 0.06, self.J["l-upper-leg"][1] + 0.24, 40)
        w = [np.ptp(self.slice("torso", y)[:, 0]) for y in ys]
        return float(ys[int(np.argmin(np.convolve(np.pad(w, 3, "edge"), np.ones(7) / 7, "valid")))])

    def slice(self, part, y, normal=None, origin=None):
        """Points where a level (or any plane) cuts the part's triangles: (x, z) for a level."""
        T = self.P[self.tris[self.rows[part]]]
        if normal is None:
            d = T[:, :, 1] - y
        else:
            d = (T - origin) @ normal
        out = []
        for i, j in ((0, 1), (1, 2), (2, 0)):
            m = d[:, i] * d[:, j] < 0
            t = d[m, i] / (d[m, i] - d[m, j])
            out.append(T[m, i] + t[:, None] * (T[m, j] - T[m, i]))
        p = np.vstack(out)
        return p[:, [0, 2]] if normal is None else p

    def nearest(self, part, p):
        from mathutils import Vector
        loc, nor, idx, d = self.tree[part].find_nearest(Vector(p))
        return np.array(loc), np.array(nor), int(self.rows[part][idx]), d

    def ray(self, part, o, d, far=2.0):
        from mathutils import Vector
        loc, _n, _i, dist = self.tree[part].ray_cast(Vector(o), Vector(d), far)
        return dist


if __name__ == "__main__":
    import sys
    import bpy  # noqa: F401
    for fem in (0, 1):
        f = Form(sys.argv[1], sys.argv[2], fem)
        print("women" if fem else "men", "height %.3f neck %.3f shoulder x %.3f y %.3f waist %.3f hip %.3f crotch %.3f knee %.3f ankle %.3f left %+d" % (
            f.height, f.neck, f.shoulder_x, f.J["l-shoulder"][1], f.waist, f.J["l-upper-leg"][1], f.crotch, f.knee, f.ankle, f.left))
        for y in (f.waist, f.crotch + 0.05, f.J["l-shoulder"][1] - 0.13):
            s = f.slice("torso", y)
            h = convex_hull(s)
            print("  y %.3f x %.3f z %.3f..%.3f girth %.3f" % (y, np.ptp(s[:, 0]), s[:, 1].min(), s[:, 1].max(),
                  np.linalg.norm(np.roll(h, -1, 0) - h, axis=1).sum()))
        print("  elbow", f.J["l-elbow"], "hand", f.J["l-hand"], "neck", f.J["neck"], "head", f.J.get("head"))
