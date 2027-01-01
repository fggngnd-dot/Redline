#!/usr/bin/env python3
"""Rigs a working machine's finished packs (machine.py, then wear.py) the way the real machine is built, from
vvslov's first critique of them (2027-01-01): in place, on <slug>.parts and <slug>.near.carpack.

  - linkages: a loader's bucket is worked by its tilt ram through a bellcrank and a link. The files move each
    piece by its own lever table, so raising the arm stretched the tilt ram out of its barrel (the B3 at full lift:
    8 cm of bare gap). Here the ram holds its length and the linkage follows it (`reach` in the .parts: the game's
    PieceDriver::Reach), so a ram only ever runs its own stroke, as the file's own poses give it.
  - hoses (`line`): the hydraulic hoses modelled into a frame stayed put while the arm they fed moved through them.
    They're cut out of the frame and made again as hoses from a fitting on one piece to a fitting on the other,
    bowing and sagging as long as they are (PieceDriver::Strap).
  - ropes and hooks (`line` straight, `dangle`): a crane's hoist rope runs from its winch to the boom tip and down to
    the hook block, which swings on it (Car::sway: the machine's moves, wind, knocks).
  - tracks (`loop`, `tread`): a crawler's shoes were part of the body; each is cut out and runs round the track's
    loop with the drive, and the idlers and rollers turn at their own size's speed.
  - the rest of each machine's points (hinges that swung a cover into the body, a swing that ran the
    counterweight into the engine, a lock that ran the front frame into the cab...): see RIGS.

    ufo-venv/bin/python -I tools/cars/newset/rig.py PACK_DIR SLUG... [--src ANYKIND_SRC_ROOT]

Run once on packs straight from machine.py + wear.py: it writes `rig 1` into the .parts and won't run again.
"""
import argparse
import math
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from wear import read_pack, write_pack  # noqa: E402
import sweep_machine as sm  # noqa: E402


# --- the .parts ---

class Parts:
    def __init__(self, path):
        self.path = path
        self.lines = open(path).read().splitlines()

    def piece(self, name):
        for i, l in enumerate(self.lines):
            w = l.split()
            if len(w) > 1 and w[0] == "piece" and w[1] == name:
                return i, w
        raise KeyError(name)

    def has(self, name):
        try:
            self.piece(name)
            return True
        except KeyError:
            return False

    def pivot(self, name):
        _, w = self.piece(name)
        return np.array([float(x) for x in w[4:7]])

    def set_piece(self, name, **kw):
        i, w = self.piece(name)
        if "parent" in kw:
            w[2] = kw["parent"]
        if "driver" in kw:
            w[3] = kw["driver"]
        if "pivot" in kw:
            w[4:7] = ["%.4f" % v for v in kw["pivot"]]
        if "axis" in kw:
            w[7:10] = ["%.4f" % v for v in kw["axis"]]
        if "degrees" in kw:
            w[10] = "%g" % kw["degrees"]
        if "table" in kw:
            w = w[:14] + ["%g" % v for row in kw["table"] for v in row]
        self.lines[i] = " ".join(w)

    def add_piece(self, name, parent, driver, pivot, axis=(1, 0, 0), degrees=1.0, slide=0.0):
        self.lines.append("piece %s %s %s %.4f %.4f %.4f %.4f %.4f %.4f %g %.4f -1 0" % (
            name, parent, driver, pivot[0], pivot[1], pivot[2], axis[0], axis[1], axis[2], degrees, slide))

    def add(self, line):
        self.lines.append(line)

    def value(self, key):
        for l in self.lines:
            w = l.split()
            if w and w[0] == key:
                return w[1:]
        return None

    def save(self):
        with open(self.path, "w") as f:
            f.write("\n".join(self.lines) + "\n")


# --- the packs ---

def points(m):
    return m["Q"] * (m["ex"] / 65535.0) + m["lo"]


def oct_encode(N):
    n = N / np.maximum(np.abs(N).sum(1, keepdims=True), 1e-9)
    x, y = n[:, 0].copy(), n[:, 1].copy()
    s = lambda v: np.where(v >= 0, 1.0, -1.0)  # noqa: E731
    b = n[:, 2] < 0
    u = np.where(b, (1 - np.abs(y)) * s(x), x)
    v = np.where(b, (1 - np.abs(x)) * s(y), y)
    return np.stack([np.round((np.clip(q, -1, 1) * 0.5 + 0.5) * 65535).astype(np.uint16) for q in (u, v)], 1)


def decode_oct(E):
    u, v = E[:, 0] / 65535.0 * 2 - 1, E[:, 1] / 65535.0 * 2 - 1
    z = 1 - np.abs(u) - np.abs(v)
    x = np.where(z < 0, (1 - np.abs(v)) * np.sign(u + 1e-12), u)
    y = np.where(z < 0, (1 - np.abs(u)) * np.sign(v + 1e-12), v)
    N = np.stack([x, y, z], 1)
    return N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)


def mesh(P, N, C, M, U, T):
    lo = P.min(0).astype(np.float32)
    ex = np.maximum(P.max(0) - lo, 1e-6).astype(np.float32)
    Q = np.clip(np.round((P - lo) / ex * 65535), 0, 65535).astype(np.uint16)
    return dict(Q=Q, lo=lo, ex=ex, oct=oct_encode(N), C=np.asarray(C, float), M=np.asarray(M, np.uint8),
                U=np.asarray(U, float), T=np.asarray(T, np.uint32))


def take(m, tris):
    """Split triangles `tris` (bool mask) of mesh m out: (what's left, what was taken), points re-indexed."""
    def sub(mask):
        T = m["T"][mask]
        used, inv = np.unique(T.ravel(), return_inverse=True)
        return dict(Q=m["Q"][used], lo=m["lo"], ex=m["ex"], oct=m["oct"][used], C=m["C"][used], M=m["M"][used],
                    U=m["U"][used], T=inv.reshape(-1, 3).astype(np.uint32))
    return sub(~tris), sub(tris)


def tube(a, b, radius, colour, look, sides=10, cap=True):
    """A round tube from a to b (straight), its ends capped: (P, N, C, M, U, T)."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    u = (b - a) / max(np.linalg.norm(b - a), 1e-9)
    side = np.cross(u, [0, 1, 0] if abs(u[1]) < 0.9 else [1, 0, 0])
    side /= np.linalg.norm(side)
    up = np.cross(side, u)
    P, N, T = [], [], []
    ring = [math.cos(2 * math.pi * k / sides) * side + math.sin(2 * math.pi * k / sides) * up for k in range(sides)]
    for end in (a, b):
        for r in ring:
            P.append(end + r * radius)
            N.append(r)
    for k in range(sides):
        k2 = (k + 1) % sides
        T += [(k, k2, sides + k), (k2, sides + k2, sides + k)]
    if cap:
        for end, nrm, flip in ((a, -u, True), (b, u, False)):
            c = len(P)
            P.append(end)
            N.append(nrm)
            for r in ring:
                P.append(end + r * radius)
                N.append(nrm)
            for k in range(sides):
                t = (c, c + 1 + k, c + 1 + (k + 1) % sides)
                T.append((t[0], t[2], t[1]) if flip else t)
    P, N = np.array(P), np.array(N)
    C = np.tile(colour, (len(P), 1))
    M = np.full(len(P), look, np.uint8)
    U = np.tile([-0.7, -0.7], (len(P), 1))  # (bare: out of the game's own grime, as wear.py leaves steel)
    return P, N, C, M, U, np.array(T, np.uint32)


def join(*parts):
    P, N, C, M, U, T, off = [], [], [], [], [], [], 0
    for p in parts:
        P.append(p[0]), N.append(p[1]), C.append(p[2]), M.append(p[3]), U.append(p[4]), T.append(p[5] + off)
        off += len(p[0])
    return tuple(np.concatenate(x) for x in (P, N, C, M, U, T))


# --- linkages ---

def pose_grid(spec, lever, values, others=None):
    out = []
    for v in values:
        pose = dict(others or {})
        pose["work:" + lever] = v
        out.append((v, sm.pose_pieces(spec, pose)))
    return out


def shared_point(spec, a, b, lever):
    """The pin two pieces share (the same point of each, wherever they go): least squares over the lever's travel."""
    rows, rhs = [], []
    for v, posed in pose_grid(spec, lever, np.linspace(-1, 1, 13)):
        Ta, Sa = posed[a]
        Tb, Sb = posed[b]
        rows.append(Ta - Tb)
        rhs.append(Sb - Sa)
    A, y = np.concatenate(rows), np.concatenate(rhs)
    # (the rest pose gives nothing: lean it toward the two pieces' meshes' shared corner with a little damping)
    x, *_ = np.linalg.lstsq(A.T @ A + 1e-6 * np.eye(3), A.T @ y, rcond=None)
    return x


def ram_limits(near, parts, barrel, rod):
    """How long a ram can stand (pin to pin): its rod kept 3 cm into its barrel at the longest, its rod's inner end
    short of the barrel's far end at the shortest."""
    B, R = points(near[barrel]), points(near[rod])
    b, r = parts.pivot(barrel), parts.pivot(rod)
    u = (r - b) / np.linalg.norm(r - b)
    mouth, rod_in = float(np.percentile((B - b) @ u, 99.5)), float(np.percentile((R - r) @ -u, 99.5))
    return rod_in + 0.02, mouth + rod_in - 0.03


def ram_fit(near, parts, barrel, rod, shortest, longest, eye=None):
    """A ram made to run from `shortest` to `longest` pin to pin without its rod ever coming out of its barrel or
    poking through the barrel's far end: the barrel's tube lengthened (its gland at the mouth carried out whole),
    the rod's hidden inner length cut or lengthened to suit (its eye end kept). In place, on the near pack's two
    meshes. Returns the stroke it can now run, or raises if no ram of this build can (its mouth would meet the
    rod's eye when shut)."""
    b, r = parts.pivot(barrel), parts.pivot(rod)
    u = (r - b) / np.linalg.norm(r - b)
    mb, mr = near[barrel], near[rod]
    B, R = points(mb), points(mr)
    tb, tr = (B - b) @ u, (R - r) @ -u
    mouth, rod_in = float(np.percentile(tb, 99.5)), float(np.percentile(tr, 99.5))
    # The rod's eye: what of the rod stands outside its barrel at the ram's shortest in the file (its end fitting).
    eye = eye if eye is not None else max(0.08, min(0.3, 0.25 * rod_in))
    new_mouth = longest - (shortest - 0.03) + 0.03
    new_rod = shortest - 0.03
    if new_mouth > shortest - eye:
        raise ValueError("%s: a %.2f-%.2f m ram needs a %.2f m barrel, past its rod's eye at %.2f" % (
            barrel, shortest, longest, new_mouth, shortest - eye))

    def stretch(m, P, t, old_end, new_end, keep):
        # (keep: the end fitting's length, moved whole; between the pin's end and it, stretched)
        fit = old_end - keep
        k = (new_end - keep - 0.0) / max(fit, 1e-6)
        start = min(0.2 * old_end, fit * 0.5)
        tt = t.copy()
        mid = (t > start) & (t <= fit)
        tt[mid] = start + (t[mid] - start) * ((new_end - keep - start) / max(fit - start, 1e-6))
        tt[t > fit] = t[t > fit] + (new_end - old_end)
        return P + np.outer(tt - t, u if m is mb else -u)
    if abs(new_mouth - mouth) > 1e-3:
        P2 = stretch(mb, B, tb, mouth, new_mouth, keep=min(0.12, 0.2 * mouth))
        near[barrel] = requant(mb, P2)
        for k, m in LIGHT.items():  # (the light pack's steps of the same piece, likewise)
            if k.split(":", 1)[-1] == barrel and ":" in k:
                X = points(m)
                LIGHT[k] = requant(m, stretch(mb, X, (X - b) @ u, mouth, new_mouth, keep=min(0.12, 0.2 * mouth)))
    if abs(new_rod - rod_in) > 1e-3:
        P2 = stretch(mr, R, tr, rod_in, new_rod, keep=0.02)
        near[rod] = requant(mr, P2)
        for k, m in LIGHT.items():
            if k.split(":", 1)[-1] == rod and ":" in k:
                X = points(m)
                LIGHT[k] = requant(m, stretch(mr, X, (X - r) @ -u, rod_in, new_rod, keep=0.02))
    return shortest, new_mouth + new_rod - 0.03


def requant(m, P):
    lo = P.min(0).astype(np.float32)
    ex = np.maximum(P.max(0) - lo, 1e-6).astype(np.float32)
    out = dict(m)
    out.update(Q=np.clip(np.round((P - lo) / ex * 65535), 0, 65535).astype(np.uint16), lo=lo, ex=ex)
    return out


def linkage(parts, near, bell, rod, barrel, link, bucket, lever, arm, rel=None, bell_margin=15.0, stroke=None):
    """A loader's bucket linkage made a real one, self-levelling (as a backhoe loader's and a wheel loader's are):
    the tilt lever sets the bucket's attitude to the ground, which holds as the arm rises, as far as its linkage
    and its tilt ram's stroke let it (a `grid` over both levers). The link keeps its length between its two pins,
    the bellcrank turns to suit it (`reach`), and the tilt ram follows the bellcrank on its own pins, so it never
    comes out of its barrel."""
    spec = sm.parse_path(parts.path)
    P = spec["pieces"]
    pin = shared_point(spec, link, bell, lever)  # (the link's other pin, on the bellcrank)
    q = parts.pivot(link)
    size = float(np.linalg.norm(pin - q))
    _, wa = parts.piece(arm)
    _, wb = parts.piece(bucket)
    assert np.allclose([float(x) for x in wa[7:10]], [float(x) for x in wb[7:10]]), "arm and bucket turn about the same axis"
    arm_lever = wa[3].split(":", 1)[1]
    arm_table = [(float(wa[i]), float(wa[i + 1])) for i in range(14, len(wa) - 1, 2)]
    tilt_table = [(float(wb[i]), float(wb[i + 1])) for i in range(14, len(wb) - 1, 2)]
    # The tilt ram's stroke: as its barrel and rod stand, or (stroke: its shortest, and its eye) a longer barrel
    # made for it, as long as the shortest lets it be.
    if stroke:
        lo, eye = stroke
        hi = 2.0 * lo - eye - 0.06
    else:
        lo, hi = ram_limits(near, parts, barrel, rod)
    # The rig as it will be, the bucket held at `rel` to the arm for each try.
    parts.add_piece(link + "_pin", bell, "fixed", pin)
    parts.set_piece(link, driver="aim:%s_pin" % link)
    parts.add("reach %s %s_pin %s - 0 %.4f" % (bell, link, link, size))
    trial = sm.parse_path_text("\n".join(parts.lines))
    B = trial["pieces"][bucket]

    # (the bucket's stops on the arm: the file's own, or wider where its linkage reaches further, as a real one's)
    rel_lo, rel_hi = rel or (min(v for _, v in tilt_table), max(v for _, v in tilt_table))
    _, wc = parts.piece(bell)
    bell_table = [float(wc[i + 1]) for i in range(14, len(wc) - 1, 2)] or [0.0]
    bell_lo, bell_hi = min(bell_table) - bell_margin, max(bell_table) + bell_margin
    axis = np.array([float(x) for x in wc[7:10]])

    def fits(a, rel):
        # (the bucket against its stops on the arm, the bellcrank within its own swing, the link whole, the ram
        # in its stroke)
        if not rel_lo - 0.01 <= rel <= rel_hi + 0.01:
            return False
        B["table"], B["grid"] = [(-1.0, rel), (1.0, rel)], None
        po = sm.pose_pieces(trial, {"work:" + arm_lever: a})
        turn = po[arm][0].T @ po[bell][0]
        deg = math.degrees(math.atan2(axis @ np.array([turn[2, 1] - turn[1, 2], turn[0, 2] - turn[2, 0], turn[1, 0] - turn[0, 1]]),
                                      np.trace(turn) - 1.0))
        if not bell_lo <= deg <= bell_hi:
            return False
        T, S = po[link]
        far = T @ pin + S
        Tp, Sp = po[link + "_pin"]
        gap = np.linalg.norm(far - (Tp @ pin + Sp))
        Tr, Sr = po[rod]
        Tb, Sb = po[barrel]
        L = np.linalg.norm((Tr @ parts.pivot(rod) + Sr) - (Tb @ parts.pivot(barrel) + Sb))
        if os.environ.get("RIG_DEBUG"):
            print("    a %.2f rel %.1f bell %.1f gap %.1f mm ram %.3f (%.3f..%.3f)" % (a, rel, deg, gap * 1000, L, lo, hi))
        return gap < 0.002 and lo <= L <= hi
    xs = list(np.linspace(-1, 1, 9))
    alo = float(arm_table[0][0])
    ys = list(np.linspace(alo, 1, 9))
    grid = []
    for y in ys:
        alpha = sm.table_at(arm_table, y)
        row = []
        for x in xs:
            want = sm.table_at(tilt_table, x) - alpha
            got = None
            for step in range(0, 240):
                for cand in ((want + 0.5 * step, want - 0.5 * step) if step else (want,)):
                    if fits(y, cand):
                        got = cand
                        break
                if got is not None:
                    break
            row.append(want if got is None else got)
        # (the lever keeps its order: further down the lever never tips it back past the step before)
        for k in range(1, len(row)):
            if (tilt_table[-1][1] - tilt_table[0][1]) * (row[k] - row[k - 1]) < 0:
                row[k] = row[k - 1]
        grid.append(row)
    parts.add("grid %s %s %d %d %s %s %s" % (bucket, arm_lever, len(xs), len(ys), " ".join("%g" % x for x in xs),
                                             " ".join("%g" % y for y in ys), " ".join("%.2f" % v for r in grid for v in r)))
    if stroke:
        ram_fit(near, parts, barrel, rod, lo, hi, eye=stroke[1])
    return dict(pin=pin, stroke=(lo, hi), grid=np.round(np.array(grid), 0))


def four_bar(parts, near, bell, rod, barrel, link, bucket, lever, want, eye=0.12, step=1.0):
    """A bucket on the end of a stick, its link and rocker made a real four-bar: the bucket's angle (want: from its
    most open, at -1, to its most curled, at +1) as far as the linkage truly reaches, the rocker turning to keep
    the link's length, its ram following on its pins and lengthened if its stroke is short. Returns the range."""
    spec = sm.parse_path(parts.path) if not parts.lines else sm.parse_path_text("\n".join(parts.lines))
    pin = shared_point(spec, link, bell, lever)
    size = float(np.linalg.norm(pin - parts.pivot(link)))
    parts.add_piece(link + "_pin", bell, "fixed", pin)
    parts.set_piece(link, driver="aim:%s_pin" % link)
    parts.add("reach %s %s_pin %s - 0 %.4f" % (bell, link, link, size))
    trial = sm.parse_path_text("\n".join(parts.lines))
    B = trial["pieces"][bucket]

    def state(deg):
        B["table"] = [(-1.0, deg), (1.0, deg)]
        po = sm.pose_pieces(trial, {})
        T, S = po[link]
        Tp, Sp = po[link + "_pin"]
        gap = float(np.linalg.norm((T @ pin + S) - (Tp @ pin + Sp)))
        Tr, Sr = po[rod]
        Tb, Sb = po[barrel]
        L = float(np.linalg.norm((Tr @ parts.pivot(rod) + Sr) - (Tb @ parts.pivot(barrel) + Sb)))
        return gap, L
    ends = []
    for target in want:
        d, last = 0.0, 0.0
        sign = 1.0 if target > 0 else -1.0
        while abs(d) < abs(target):
            d += sign * step
            gap, _ = state(d)
            if gap > 0.002:
                break
            last = d
        ends.append(last)
    lengths = [state(d)[1] for d in np.linspace(ends[0], ends[1], 41)]
    lo, hi = min(lengths), max(lengths)
    _, wb = parts.piece(bucket)
    parts.set_piece(bucket, table=[(-1.0, ends[0]), (0.0, 0.0), (1.0, ends[1])])
    rlo, rhi = ram_limits(near, parts, barrel, rod)
    if lo < rlo or hi > rhi:
        ram_fit(near, parts, barrel, rod, min(lo, rlo + 0.03) - 0.01, hi + 0.01, eye=eye)
    return dict(range=tuple(ends), ram=(lo, hi), stroke_was=(rlo, rhi))


# --- hoses ---

def pieces_of(m, weld_mm=0.5):
    """Mesh m's loose pieces: (triangle -> piece label, welded point of each corner, welded points' places)."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    P = points(m)
    _, weld = np.unique(np.round(P / (weld_mm * 1e-3)).astype(np.int64), axis=0, return_inverse=True)
    weld = weld.ravel()
    T = weld[m["T"]]
    n = int(weld.max()) + 1
    g = coo_matrix((np.ones(3 * len(T)), (T[:, [0, 1, 2]].ravel(), T[:, [1, 2, 0]].ravel())), shape=(n, n))
    _, lab = connected_components(g, directed=False)
    W = np.zeros((n, 3))
    W[weld] = P
    return lab[T[:, 0]], T, W


def centreline(T, W, tris, bins=24):
    """A tube's middle, end to end (points along it, and its radius), from its triangles: the far ends found by
    walking its surface, rings of points at each distance along it averaged."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import dijkstra
    t = T[tris]
    used, inv = np.unique(t.ravel(), return_inverse=True)
    inv = inv.reshape(-1, 3)
    X = W[used]
    a, b = inv[:, [0, 1, 2]].ravel(), inv[:, [1, 2, 0]].ravel()
    d = np.linalg.norm(X[a] - X[b], axis=1) + 1e-9
    g = coo_matrix((d, (a, b)), shape=(len(X), len(X))).tocsr()
    g = g.maximum(g.T)
    far = int(np.argmax(dijkstra(g, indices=0)))
    along = dijkstra(g, indices=far)
    end = float(along.max())
    # (the walk reaches a ring's far side late by about the tube's girth: a ring shares one "along")
    k = np.clip((along / end * bins).astype(int), 0, bins - 1)
    C = np.array([X[k == i].mean(0) for i in range(bins) if (k == i).any()])
    rings = np.array([np.linalg.norm(X[k == i] - C[j], axis=1).mean()
                      for j, i in enumerate([i for i in range(bins) if (k == i).any()])])
    r = float(np.median(rings))
    centreline.spread = float(np.std(rings[1:-1]) / max(r, 1e-9)) if len(rings) > 3 else 9.0
    # Its ends pushed out to the tube's real ends (the first and last rings sit half a bin in).
    for e, nb in ((0, 1), (len(C) - 1, len(C) - 2)):
        u = C[e] - C[nb]
        u /= max(np.linalg.norm(u), 1e-9)
        C[e] = C[e] + u * max(0.0, float(((X - C[e]) @ u).max()) - r * 0.2)
    return C, r


def arc(C):
    return float(np.linalg.norm(np.diff(C, axis=0), axis=1).sum())


def nearest_piece(near, parts, p, holder=None, own=None):
    """The piece (or "-", the body) whose mesh comes nearest point p: (distance, name). (own: holder's points to
    leave out, the hose's own.)"""
    best = (1e9, None)
    for name, m in near.items():
        if name != "body" and not parts.has(name):
            continue
        X = points(m)
        if name == holder and own is not None:
            X = X[~own]
        if not len(X):
            continue
        d = float(np.linalg.norm(X - p, axis=1).min())
        best = min(best, (d, "-" if name == "body" else name))
    return best


def hose(r, holder, box, name, ends=None, segments=10, slack=1.04, colour=None, fit_pose=True, snap=0.03, pick=None, near_to=None):
    """Each loose tube of mesh `holder` whose middle is in box ((lo), (hi), car frame) made a hose that bends and
    stretches between the two things its ends are fixed to (ends: (from piece, to piece), else the nearest pieces
    to each end): cut out of the holder, re-made as `line` segments name_0.. that follow it."""
    lab, T, W = pieces_of(r.near[holder])
    lo, hi = np.asarray(box[0]), np.asarray(box[1])
    spec = sm.parse_path_text("\n".join(r.parts.lines))
    posed_all = [p for _, p in [("rest", {})] + sm.poses(spec, 5, None)]
    cut = np.zeros(len(T), bool)
    made = []
    before = dict(r.near)
    for c in np.unique(lab):
        tris = lab == c
        mid = W[np.unique(T[tris])].mean(0)
        if not ((mid > lo).all() and (mid < hi).all()) or tris.sum() < 24:
            continue
        C, rad = centreline(T, W, tris)
        # (a hose: round all along, thin, long for its girth)
        if arc(C) < 0.15 or not 0.006 < rad < 0.03 or centreline.spread > 0.45 or arc(C) < 12 * rad:
            continue
        if pick is not None and min(min(np.linalg.norm(C[0] - np.asarray(q)), np.linalg.norm(C[-1] - np.asarray(q)))
                                    for q in pick) > 0.05:
            continue
        if near_to is not None:
            X = points(before["body" if near_to[0] == "-" else near_to[0]])
            if min(np.linalg.norm(X - C[0], axis=1).min(), np.linalg.norm(X - C[-1], axis=1).min()) > near_to[1]:
                continue
        if np.median(before[holder]["U"][before[holder]["T"][tris].ravel()][:, 1]) > -0.5:
            continue  # (painted: a rail or a bar, not a hose)
        cols = before[holder]["C"][before[holder]["T"][tris].ravel()]
        col = colour if colour is not None else np.median(cols, 0)
        a, b = C[0], C[-1]
        look = int(np.median(before[holder]["M"][before[holder]["T"][tris].ravel()]))
        hm = before[holder]
        own = np.zeros(len(hm["Q"]), bool)
        own[np.unique(hm["T"][lab == c])] = True
        if ends:
            # Each end to whichever of the two pieces it's nearer (and onto it, with a fitting, if it floats).
            near2 = {("body" if e == "-" else e): before["body" if e == "-" else e] for e in ends}
            got = []
            for p_ in (a, b):
                row = []
                for e in ends:
                    X = points(near2["body" if e == "-" else e])
                    if e == holder:
                        X = X[~own]
                    k = int(np.argmin(np.linalg.norm(X - p_, axis=1)))
                    row.append((float(np.linalg.norm(X[k] - p_)), e, X[k]))
                got.append(row)
            swap = got[0][0][0] + got[1][1][0] > got[0][1][0] + got[1][0][0]
            (da, fa, qa), (db, fb, qb) = (got[0][1], got[1][0]) if swap else (got[0][0], got[1][1])
            fits = []
            for i_, (d_, f_, q_) in enumerate(((da, fa, qa), (db, fb, qb))):
                if d_ > snap:
                    p_ = C[0] if i_ == 0 else C[-1]
                    w = (p_ - q_) / max(np.linalg.norm(p_ - q_), 1e-9)
                    # (the end set on the piece's face, a short fitting under it, the hose coming straight off it)
                    end = q_ + w * rad * 3.0
                    fits.append((f_, q_ - w * rad, end, rad * 1.5))
                    if i_ == 0:
                        C = np.vstack([end, end + w * rad * 3, C[1:]])
                    else:
                        C = np.vstack([C[:-1], end + w * rad * 3, end])
            a, b = C[0], C[-1]
        else:
            da, fa = nearest_piece(before, r.parts, a, holder, own)
            db, fb = nearest_piece(before, r.parts, b, holder, own)
            fits = []
        if fa == fb or max(da, db) > (0.06 if not ends else 0.25):
            # (both ends on one piece: it moves with it already, and doesn't come apart; or it isn't a hose)
            continue
        r.note("  ends %s (%.0f mm off) and %s (%.0f mm off)" % (fa, da * 1e3, fb, db * 1e3))
        for f_, q0, q1, fr in fits:
            key = "body" if f_ == "-" else f_
            fm = r.near[key]
            add = tube(q0, q1, fr, np.array([0.55, 0.55, 0.52]), int(np.bincount(fm["M"]).argmax()), sides=10)
            base = (points(fm), decode_oct(fm["oct"]), fm["C"], fm["M"], fm["U"], fm["T"])
            r.near[key] = mesh(*join(base, add))
        ao = C[1] - C[0]
        bo = C[-2] - C[-1]
        ao /= np.linalg.norm(ao)
        bo /= np.linalg.norm(bo)
        # Long enough to reach in every pose (and a little over, so it bows rather than snaps straight).
        length = arc(C)
        if fit_pose:
            far_ = 0.0
            for posed in posed_all:
                A = posed[fa][0] @ a + posed[fa][1] if fa in posed else a
                B = posed[fb][0] @ b + posed[fb][1] if fb in posed else b
                if fa in posed and fb in posed and fa == fb:
                    continue
                far_ = max(far_, float(np.linalg.norm(A - B)))
            length = max(length, far_ * slack)
        nm = "%s_%d" % (name, len(made))
        r.parts.add("line %s %s %.4f %.4f %.4f %s %.4f %.4f %.4f %.4f %d %.4f %.4f %.4f %.4f %.4f %.4f" % (
            nm, fa, *a, fb, *b, length, segments, *ao, *bo))
        bend = sm.hose_bend(a, ao, b, bo, length, (0, -1, 0), segments)
        for k in range(segments):
            p0, p1 = bend[k], bend[k + 1]
            u = (p1 - p0) / max(np.linalg.norm(p1 - p0), 1e-9)
            # (each a little long at both ends: the joins between them stay closed where it bends)
            P_, N_, C_, M_, U_, T_ = tube(p0 - u * rad * 0.6, p1 + u * rad * 0.6, rad, col, look, sides=10, cap=False)
            r.near["%s_%d" % (nm, k)] = mesh(P_, N_, C_, M_, U_, T_)
            r.parts.add_piece("%s_%d" % (nm, k), "-", "strap", p0, axis=u, degrees=1.0,
                              slide=float(np.linalg.norm(p1 - p0)))
        cut |= tris
        made.append((nm, fa, fb, length, arc(C)))
    if cut.any():
        full = np.zeros(len(r.near[holder]["T"]), bool)
        full[:len(cut)] = cut
        r.near[holder] = take(r.near[holder], full)[0]
    for nm, fa, fb, length, was in made:
        r.note("hose %s: %s to %s, %.2f m (was %.2f m fixed to %s)" % (nm, fa, fb, length, was, holder))
    return made


LIGHT = {}  # (the machine being rigged: its light pack's meshes, for the steps that reshape a piece)


def stretch_ahead(r, root, z0, z1, dz, far_step=None):
    """The machine made longer ahead of z0: everything of `root` and the pieces on it ahead of z1 moved forward by
    dz, what's between z0 and z1 stretched (a frame's rails made longer), in both packs and every point and pin of
    its .parts. (far_step: the light pack's whole-machine far bodies, which don't come apart into pieces, moved
    only ahead of that z: a sharp step there, not a stretch through the cab.)"""
    f = lambda z: z + dz * np.clip((z - z0) / (z1 - z0), 0.0, 1.0)  # noqa: E731
    spec = sm.parse_path_text("\n".join(r.parts.lines))
    P = spec["pieces"]

    def under(n):
        while n in P:
            if n == root:
                return True
            n = P[n]["parent"]
        return False
    moving = {n for n in P if under(n)}
    # (ropes and hoses: pieces of their own, but fixed to something that moves)
    for name, L in spec.get("lines", {}).items():
        pass

    def move(m, fn):
        X = points(m)
        X[:, 2] = fn(X[:, 2])
        return requant(m, X)
    for n in list(r.near):
        if n in moving:
            r.near[n] = move(r.near[n], f)
    for k in list(LIGHT):
        base = k.split(":", 1)[-1]
        if ":" in k and base in moving:
            LIGHT[k] = move(LIGHT[k], f)
        elif k in ("mid", "far") and far_step is not None:
            LIGHT[k] = move(LIGHT[k], lambda z: z + dz * np.clip((z - far_step) / 0.02, 0.0, 1.0))
    out = []
    for l in r.parts.lines:
        w = l.split()
        if not w:
            out.append(l)
            continue
        k = w[0]
        if k == "piece" and w[1] in moving:
            w[6] = "%.4f" % f(float(w[6]))
        elif k == "wheel" and w[1] in ("FL", "FR"):
            w[4] = "%.4f" % f(float(w[4]))
        elif k == "axle" and w[1] == "F":
            w[2] = "%.4f" % f(float(w[2]))
        elif k == "axles":
            w[1] = "%.4f" % f(float(w[1]))
        elif k == "wheelbase":
            w[1] = "%.4f" % (float(w[1]) + dz)
        elif k == "size":
            w[1] = "%.4f" % (float(w[1]) + dz)
        elif k == "tip" and w[1] in moving:
            w[4] = "%.4f" % f(float(w[4]))
        elif k == "point" and float(w[4]) > z1:
            w[4] = "%.4f" % f(float(w[4]))
        elif k == "line":
            if w[2] in moving:
                w[5] = "%.4f" % f(float(w[5]))
            if w[6] in moving:
                w[9] = "%.4f" % f(float(w[9]))
        out.append(" ".join(w))
    r.parts.lines = out
    # Hose segments (fixed to nothing themselves): where they rest, redone from their lines.
    spec = sm.parse_path_text("\n".join(r.parts.lines))
    for name, L in spec["lines"].items():
        segs = [n for n in spec["pieces"] if n.startswith(name + "_")]
        if not segs:
            continue
        a, b = np.asarray(L["fromAt"]), np.asarray(L["toAt"])
        if L["fromOut"] is not None:
            bend = sm.hose_bend(a, L["fromOut"], b, L["toOut"], L["length"], (0, -1, 0), L["segs"])
        else:
            bend = np.array([a + (b - a) * k / L["segs"] for k in range(L["segs"] + 1)])
        for k in range(L["segs"]):
            n = "%s_%d" % (name, k)
            if n not in r.near:
                continue
            old = r.parts.pivot(n)
            p0, p1 = bend[k], bend[k + 1]
            u = (p1 - p0) / max(np.linalg.norm(p1 - p0), 1e-9)
            _, w = r.parts.piece(n)
            ou = np.array([float(x) for x in w[7:10]])
            # (the segment's tube carried to its new rest: moved and turned as the stretch pose would)
            T = sm.least_turn(ou, u)
            X = points(r.near[n])
            r.near[n] = requant(r.near[n], (X - old) @ T.T + p0)
            r.parts.set_piece(n, pivot=p0, axis=u)
            i, w = r.parts.piece(n)
            w[11] = "%.4f" % float(np.linalg.norm(p1 - p0))
            r.parts.lines[i] = " ".join(w)
    return moving


class Rig:
    """One machine being rigged: its .parts, its near pack's meshes by name (in their order), what's changed."""
    def __init__(self, folder, slug):
        self.folder, self.slug = folder, slug
        self.parts = Parts(os.path.join(folder, slug + ".parts"))
        self.near_path = os.path.join(folder, slug + ".near.carpack")
        self.order = read_pack(self.near_path)
        self.near = dict(self.order)
        self.light_path = os.path.join(folder, slug + ".carpack")
        self.light_order = read_pack(self.light_path)
        LIGHT.clear()
        LIGHT.update(dict(self.light_order))
        self.notes = []

    def note(self, text):
        self.notes.append(text)
        print("  " + text)

    def save(self):
        names = [n for n, _ in self.order] + [n for n in self.near if n not in dict(self.order)]
        write_pack(self.near_path, [(n, self.near[n]) for n in names if n in self.near])
        write_pack(self.light_path, [(n, LIGHT[n]) for n, _ in self.light_order])
        self.parts.save()


def b3(r):
    got = linkage(r.parts, r.near, "bellcrank", "loader_tilt_rod", "loader_tilt_barrel", "loader_link", "loader_bucket",
                  "arm_tilt", "loader_arm")
    r.note("loader linkage: self-levelling, tilt ram %.2f-%.2f m" % got["stroke"])


def b3_more(r):
    # The lift rams' hoses off the frame, on to their barrels (they stood still as the barrels turned).
    hose(r, "body", ((-1.0, 0.5, -0.2), (1.0, 1.3, 0.8)), "lift_hose", ends=("-", "loader_lift_barrel"),
         near_to=("loader_lift_barrel", 0.035))
    # The tie rod, from knuckle to knuckle (it turned with the left wheel alone).
    pin = r.parts.pivot("tie_rod") * np.array([-1.0, 1.0, 1.0])
    r.parts.add_piece("tie_rod_pin", "kn_front_R", "fixed", pin)
    r.parts.set_piece("tie_rod", driver="aim:tie_rod_pin")
    r.note("tie rod: knuckle to knuckle")
    got = four_bar(r.parts, r.near, "rocker", "dig_bucket_ram_rod", "dig_bucket_ram_barrel", "dig_link", "dig_bucket",
                   "arm_swing2", want=(-75.0, 30.0))
    # (its curl held back while the stick is folded right in: there it would curl into the boom)
    r.parts.add("grid dig_bucket arm_reach2 3 3 -1 0 1 -1 -0.3 0 %g 0 %g %g 0 %g %g 0 0" % (
        got["range"][0], got["range"][1], got["range"][0], got["range"][1], got["range"][0]))
    r.note("backhoe bucket: opens %.0f, curls %.0f degrees (not with the stick folded in), ram %.2f-%.2f m (was %.2f-%.2f)" % (
        *got["range"], *got["ram"], *got["stroke_was"]))


def l90(r):
    # Its loader towers stood right against the cab's front: at any lock they swung into it. The front frame made
    # 45 cm longer ahead of the hitch (its rails stretched), the lock 30 degrees (a real L90's is 40).
    stretch_ahead(r, "front_frame", -0.3, -0.2, 0.45, far_step=-0.08)
    i = [k for k, l in enumerate(r.parts.lines) if l.startswith("lock ")][0]
    r.parts.lines[i] = "lock 30"
    for k, l in enumerate(r.parts.lines):
        w = l.split()
        if w[:2] == ["axle", "F"]:
            w[8] = "30"
            r.parts.lines[k] = " ".join(w)
        if w[:2] == ["piece", "front_frame"]:
            w[10] = "-30"
            r.parts.lines[k] = " ".join(w)
    r.note("front frame 45 cm longer ahead of the hitch, lock 30")
    got = linkage(r.parts, r.near, "bellcrank", "tilt_rod", "tilt_barrel", "link", "bucket", "arm_tilt", "boom",
                  rel=(-140.0, 45.0), bell_margin=25.0, stroke=(1.10, 0.16))
    r.note("loader linkage: self-levelling, tilt ram %.2f-%.2f m (barrel lengthened to suit)" % got["stroke"])
    hose(r, "front_frame", ((-0.45, 1.0, 0.1), (0.45, 2.0, 1.5)), "tilt_hose", ends=("front_frame", "tilt_barrel"),
         pick=[(0.009, 1.858, 0.63), (-0.02, 1.926, 0.756)])


RIGS = {"grizzard-b3": [b3, b3_more], "grizzard-l90": [l90]}


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("packs")
    ap.add_argument("slugs", nargs="+")
    a = ap.parse_args(argv)
    for slug in a.slugs:
        r = Rig(os.path.join(a.packs, slug), slug)
        if r.parts.value("rig"):
            print(slug, "already rigged")
            continue
        print(slug)
        for step in RIGS[slug]:
            step(r)
        r.parts.add("rig 1")
        r.save()


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
