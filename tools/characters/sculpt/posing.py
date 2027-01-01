"""Puts a finished pack into a pose the way the game's skinning would, to look for anything that comes through: POSE=walk,
run, sit, kneel, aim, mic or arms (hanging) with portrait.py. Angles are simple ones turned at the rig's own joints."""
import numpy as np

CORE = ["Pelvis", "Spine", "Chest", "Head", "UpperArmL", "ForeArmL", "UpperArmR", "ForeArmR", "ThighL", "ShinL", "FootL", "ThighR", "ShinR", "FootR"]
FING = ["f%d-%d" % (f, j) for f in range(1, 6) for j in (1, 2, 3)]
DETAIL = ["Spine1", "Neck", "ClavL", "ClavR", "HandL"] + [f + "L" for f in FING] + ["HandR"] + [f + "R" for f in FING] + ["ToeL", "ToeR"]; BONES = CORE + DETAIL
RIG = dict(Pelvis=(0, .955, 0), Spine=(0, 1.044, -.033), Chest=(0, 1.318, -.054), Head=(0, 1.530, .008), UpperArmL=(.192, 1.423, .015), ForeArmL=(.192, 1.164, .015), ThighL=(.112, .949, -.011), ShinL=(.112, .511, -.011), FootL=(.112, .068, -.011))
for n_ in [n for n in RIG if n[-1] == "L"]: RIG[n_[:-1] + "R"] = (-RIG[n_][0],) + RIG[n_][1:]
UP = dict(Spine="Pelvis", Chest="Spine", Head="Chest", UpperArmL="Chest", UpperArmR="Chest", ForeArmL="UpperArmL", ForeArmR="UpperArmR", ThighL="Pelvis", ThighR="Pelvis", ShinL="ThighL", ShinR="ThighR", FootL="ShinL", FootR="ShinR")
PAR = dict(Spine1="Spine", Neck="Head", ClavL="Chest", ClavR="Chest", HandL="ForeArmL", HandR="ForeArmR", ToeL="FootL", ToeR="FootR")


def rot(x=0, y=0, z=0):
    """Degrees. x: a limb swings forward, y: turns about its length, z: to its left."""
    a, b, c = np.radians([-x, y, z]); X = np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]]); Y = np.array([[np.cos(b), 0, np.sin(b)], [0, 1, 0], [-np.sin(b), 0, np.cos(b)]]); Z = np.array([[np.cos(c), -np.sin(c), 0], [np.sin(c), np.cos(c), 0], [0, 0, 1]]); return X @ Z @ Y


R = rot
POSES = dict(
    arms=dict(UpperArmL=R(3, 0, 8), UpperArmR=R(3, 0, -8), ForeArmL=R(14), ForeArmR=R(14)),
    walk=dict(ThighL=R(28), ShinL=R(-12), ThighR=R(-22), ShinR=R(-22), FootR=R(-10), UpperArmL=R(-22, 0, 7), ForeArmL=R(18), UpperArmR=R(24, 0, -7), ForeArmR=R(28), Spine=R(0, 4)),
    run=dict(Spine=R(-10, 6), ThighL=R(68), ShinL=R(-85), ThighR=R(-28), ShinR=R(-50), FootR=R(-20), UpperArmL=R(-48, 0, 10), ForeArmL=R(85), UpperArmR=R(45, 0, -8), ForeArmR=R(95)),
    sit=dict(Pelvis=R(12), Spine=R(-4), ThighL=R(78, 0, 8), ShinL=R(-72), ThighR=R(78, 0, -8), ShinR=R(-60), UpperArmL=R(52, 0, 6), ForeArmL=R(38), UpperArmR=R(48, 0, -6), ForeArmR=R(44)),
    kneel=dict(Pelvis=R(-10), Spine=R(-16), Chest=R(-10), ThighL=R(98, 0, 10), ShinL=R(-98), ThighR=R(14, 0, -6), ShinR=R(-104), FootR=R(-40), UpperArmL=R(58, 0, -4), ForeArmL=R(30), UpperArmR=R(62, 0, 4), ForeArmR=R(26)),
    aim=dict(UpperArmL=R(74, 0, -22), ForeArmL=R(24, 0, 0), UpperArmR=R(80, 0, 14), ForeArmR=R(12), ThighL=R(12, 0, 6), ShinL=R(-10), ThighR=R(-8, 0, -6), ShinR=R(-4)),
    mic=dict(UpperArmR=R(34, 62, 10), ForeArmR=R(118, 0, 0), UpperArmL=R(3, 0, 8), ForeArmL=R(14), Head=R(-6, 18, 6), ThighL=R(4), ThighR=R(-4)))


def matrices(bind, pose):
    """Each bone's skinning matrix, sculpt millimetres to sculpt millimetres of the standing person. bind: (n, 3, 4) as the pack keeps them."""
    M = [np.vstack([m, [0, 0, 0, 1]]) for m in bind]; i = BONES.index; P = POSES[pose]; W, rest = {}, {}
    for n in CORE:
        T = np.eye(4); p = UP.get(n); T[:3, 3] = np.array(RIG[n]) - (RIG[p] if p else 0); T[:3, :3] = P.get(n, np.eye(3)); W[n] = (W[p] if p else np.eye(4)) @ T; E = np.eye(4); E[:3, 3] = RIG[n]; rest[n] = E
    for n in DETAIL:
        s = n[-1]; p = PAR.get(n) or ("Hand" + s if n[3] == "1" else "f%s-%d%s" % (n[1], int(n[3]) - 1, s)); L = M[i(p)] @ np.linalg.inv(M[i(n)]); W[n] = W[p] @ L; rest[n] = rest[p] @ L
        if n[0] == "f" and n[1] != "1" and pose in ("aim", "sit", "run"): T = np.eye(4); T[:3, :3] = rot(0, 0, (-38 if s == "L" else 38)); W[n] = W[n] @ T
    low = 0.0; K = np.linalg.norm(np.array(bind[0])[0, :3]); S = np.diag([1 / K] * 3 + [1]); return np.array([S @ W[n] @ M[i(n)] for n in BONES])[:, :3] + low


def skin(V, N, b, w, A):
    B_ = (A[b] * w[..., None, None]).sum(1); P = np.einsum("nij,nj->ni", B_[:, :, :3], V) + B_[:, :, 3]; n = np.einsum("nij,nj->ni", B_[:, :, :3], N) if N is not None else None
    return P, n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9) if n is not None else None
