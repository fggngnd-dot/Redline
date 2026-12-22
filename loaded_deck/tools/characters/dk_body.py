"""The people the clothes are made for: MakeHuman's CC0 base mesh in the shapes
Loaded Deck uses, moved by the game's own bones (WardrobeProbe bones).

Everything a garment is built in is the "drape" pose of the reference body, in
metres, feet at y = 0, facing +Z, left at +X."""

import json
import os

import numpy as np

BONES = ["Pelvis", "Spine", "Chest", "Head", "UpperArmL", "ForeArmL", "UpperArmR", "ForeArmR",
         "ThighL", "ShinL", "FootL", "ThighR", "ShinR", "FootR", "Spine1", "Neck", "ClavicleL", "ClavicleR"]
FINGER0 = {"L": 18, "R": 34}  # each hand, then 15 finger joints
TOE = {"L": 50, "R": 51}
NB = 52


def skeleton_bone(name):
    """skeletonBoneFor in game/src/HumanBody.cpp."""
    s = "L" if name.endswith(".L") else "R"
    st = name.startswith
    if st(("spine03", "spine02")): return 14
    if st("neck"): return 15
    if st(("clavicle", "shoulder")): return 16 if s == "L" else 17
    if st(("wrist", "metacarpal")): return FINGER0[s]
    if st("finger") and len(name) > 8:
        f, j = int(name[6]) - 1, int(name[8]) - 1
        if 0 <= f < 5 and 0 <= j < 3:
            return FINGER0[s] + 1 + f * 3 + j
    if st("toe"): return TOE[s]
    if st(("root", "spine05", "pelvis")): return 0
    if st("spine04"): return 1
    if st(("spine01", "breast")): return 2
    if st("upperarm"): return 4 if s == "L" else 6
    if st("lowerarm"): return 5 if s == "L" else 7
    if st("upperleg"): return 8 if s == "L" else 11
    if st("lowerleg"): return 9 if s == "L" else 12
    if st("foot"): return 10 if s == "L" else 13
    return 3


def load_obj(path):
    V, faces, group, index = [], [], None, 0
    for line in open(path):
        if line.startswith("v "):
            V.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("g "):
            group = line[2:].strip()
        elif line.startswith("f "):
            faces.append((group, [int(t.split("/")[0]) - 1 for t in line.split()[1:]], index))
            index += 1
    return np.array(V), faces


def read_target(path, n):
    d = np.zeros((n, 3))
    raw = open(path, "rb").read()
    if raw[:4] == b"RLT1":
        k = int(np.frombuffer(raw[4:8], "<u4")[0])
        d[:k] = np.frombuffer(raw[8:8 + k * 6], "<i2").reshape(-1, 3) * 0.001
        return d
    for line in raw.decode().splitlines():
        if line and line[0] != "#":
            i, x, y, z = line.split()[:4]
            d[int(i)] += (float(x), float(y), float(z))
    return d


class World:
    """The base mesh, its weights, and every body's bones in every pose."""

    def __init__(self, human, bones_txt):
        self.human = human
        self.V, faces = load_obj(os.path.join(human, "base.obj"))
        self.faces = [f for f in faces if f[0] == "body"]
        self.nfaces = len(faces)
        self.tris = np.array([(v[0], v[k], v[k + 1]) for _g, v, _i in self.faces for k in range(1, len(v) - 1)])
        self.tri_face = np.array([i for _g, v, i in self.faces for _k in range(1, len(v) - 1)])
        self.used = np.unique(self.tris)
        w = json.load(open(os.path.join(human, "default_weights.mhw")))["weights"]
        W = np.zeros((len(self.V), NB))
        for name, lst in w.items():
            b = skeleton_bone(name)
            for vi, x in lst:
                W[int(vi), b] += x
        self.W = W
        self.bodies = {}
        cur = None
        lines = open(bones_txt).read().splitlines()
        i = 0
        while i < len(lines):
            t = lines[i].split()
            if t[0] == "body":
                cur = {"height": float(t[2]), "poses": {}}
                self.bodies[t[1]] = cur
                n = int(t[3])
                i += 1
            else:
                m = np.array([[float(x) for x in l.split()] for l in lines[i + 1:i + 1 + n]]).reshape(n, 3, 4)
                cur["poses"][t[1]] = m
                i += 1 + n

    def shape(self, body):
        """Bind-pose vertices (base-mesh decimetres) of "a*0.5+b*0.5"."""
        P = self.V.copy()
        for part in body.split("+"):
            name, _s, w = part.partition("*")
            P += read_target(os.path.join(self.human, name + ".target"), len(P)) * float(w or 1)
        return P


def top4(W):
    """As the loader does: the four strongest bones, made to add up to 1."""
    W = W.copy()
    kill = np.argsort(-W, axis=1)[:, 4:]
    np.put_along_axis(W, kill, 0, axis=1)
    return W / np.maximum(W.sum(axis=1, keepdims=True), 1e-9)


def blend(W, M):
    return np.einsum("vb,brc->vrc", W, M)


def skin(P, W, M):
    A = blend(W, M)
    return np.einsum("vrc,vc->vr", A[:, :, :3], P) + A[:, :, 3]


def unskin(Q, W, M):
    A = blend(W, M)
    return np.linalg.solve(A[:, :, :3], (Q - A[:, :, 3])[..., None])[..., 0]


def unskin_normals(N, W, M):
    """Bind-pose normals that the game's skinning (mat3 of the blend) turns into N."""
    A = blend(W, M)
    n = np.linalg.solve(A[:, :, :3], N[..., None])[..., 0]
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
