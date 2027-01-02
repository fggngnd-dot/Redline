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

    def put_before(self, first, second):
        """Piece `first`'s line moved to just before piece `second`'s (a parent before its child)."""
        i, _ = self.piece(first)
        line = self.lines.pop(i)
        j, _ = self.piece(second)
        self.lines.insert(j, line)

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


def adopt(r, pieces=None, gap=0.004, max_size=0.35, holders=None):
    """Fittings, hose stubs, brackets and bolts modelled into the frame that sit ON a moving piece (a ram's barrel or
    rod, mostly): the frame held them while the piece they're fixed to turned away, so a hose end floated off its
    fitting and the fitting was left sticking out of the frame. Each small loose part of a holder (the body, or the
    piece's parent) that touches the piece's own surface at rest and stands off the holder's other parts is moved
    on to the piece (in the near pack: the light steps are too far off to show it)."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    spec = sm.parse_path_text("\n".join(r.parts.lines))
    P = spec["pieces"]
    if pieces is None:
        pieces = [n for n, q in P.items() if str(q.get("driver", "")).startswith("aim:") and n in r.near
                  and not n.startswith("tie_rod")]
    moved = 0
    for piece in pieces:
        pin = np.asarray(P[piece]["pivot"], float)
        for holder in (holders or ["body"]):
            if holder not in r.near or holder == piece:
                continue
            pm = r.near[piece]
            PP = points(pm)
            tree = BVHTree.FromPolygons([Vector(x) for x in PP], [tuple(map(int, t)) for t in pm["T"]])
            lab, T, W = pieces_of(r.near[holder])
            hm = r.near[holder]
            HP = points(hm)
            grab = np.zeros(len(hm["T"]), bool)
            for c in np.unique(lab):
                tris = lab == c
                idx = np.unique(hm["T"][tris])
                X = HP[idx]
                if np.linalg.norm(X.max(0) - X.min(0)) > max_size or len(idx) < 4:
                    continue
                if np.linalg.norm(X.mean(0) - pin) < 0.08:
                    continue  # (the pin's own mount: it stays with what holds the pin)
                d = np.array([tree.find_nearest(Vector(x))[3] or 9.0 for x in X[:: max(1, len(X) // 60)]])
                if d.min() > gap or (d < 0.03).mean() < 0.5:
                    continue
                grab |= tris
            if not grab.any():
                continue
            left, got = take(hm, grab)
            base = (points(pm), decode_oct(pm["oct"]), pm["C"], pm["M"], pm["U"], pm["T"])
            add = (points(got), decode_oct(got["oct"]), got["C"], got["M"], got["U"], got["T"])
            r.near[piece] = mesh(*join(base, add))
            r.near[holder] = left
            moved += int(grab.sum())
            r.note("  %s: %d triangles of fittings taken off %s" % (piece, int(grab.sum()), holder))
    return moved


def slot(r, holder, rod, pin, lever="steer", values=None, pad=0.006, box=None):
    """A rod that slides through a part of the frame it's modelled through (the B3's tie rod through the axle's rear
    pivot boss): a slot cut in that part, as wide as the rod and as long as it travels, so it slides in it rather
    than through it. (rod: the moving piece, from its pivot to `pin`, a piece at its other end; box: where to cut.)"""
    spec = sm.parse_path_text("\n".join(r.parts.lines))
    values = values if values is not None else np.linspace(-1.0, 1.0, 21) * 0.7
    Xr = points(r.near[rod])
    a0, b0 = r.parts.pivot(rod), r.parts.pivot(pin)
    u = (b0 - a0) / np.linalg.norm(b0 - a0)
    d = Xr - a0
    radius = float(np.percentile(np.linalg.norm(d - np.outer(d @ u, u), axis=1), 90))
    hm = r.near[holder]
    C = points(hm)[hm["T"]].mean(1)
    lo, hi = (np.asarray(box[0]), np.asarray(box[1])) if box else (C.min(0), C.max(0))
    inb = np.all((C > lo) & (C < hi), 1)
    cut = np.zeros(len(C), bool)
    for v in values:
        po = sm.pose_pieces(spec, {lever: v})
        A = po[rod][0] @ a0 + po[rod][1]
        B = po[pin][0] @ b0 + po[pin][1]
        w = B - A
        t = np.clip(((C - A) @ w) / (w @ w), 0.0, 1.0)
        dist = np.linalg.norm(C - (A + np.outer(t, w)), axis=1)
        cut |= inb & (dist < radius + pad)
    if cut.any():
        r.near[holder] = take(hm, cut)[0]
    r.note("slot for %s in %s: %d faces (rod %.0f mm across)" % (rod, holder, int(cut.sum()), radius * 2000))
    return int(cut.sum())


def plate_opening(r, holder, movers, lever, values, zlo, zhi, box, pad=0.012, wall=0.004):
    """A plate the rams were modelled running through (the R12's steering rams through the rear frame's front plate,
    1:09): a clean rectangular opening in it, as big as everything in `movers` needs as it swings through the plate's
    depth (zlo..zhi, along z) over the moves, plus pad; its inner sides lined with thin walls so the cut reads as a
    slot in a thick plate, not a hole in a skin. box = (lo, hi): only the plate's faces in it are cut."""
    spec = sm.parse_path_text("\n".join(r.parts.lines))
    lo2, hi2 = np.array([1e9, 1e9]), np.array([-1e9, -1e9])
    for v in values:
        po = sm.pose_pieces(spec, {lever: v})
        for mv in movers:
            Tm, Sm = po[mv]
            Y = points(r.near[mv]) @ Tm.T + Sm
            band = Y[(Y[:, 2] > zlo - pad) & (Y[:, 2] < zhi + pad)]
            if len(band):
                lo2, hi2 = np.minimum(lo2, band[:, :2].min(0)), np.maximum(hi2, band[:, :2].max(0))
    if lo2[0] > hi2[0]:
        return 0
    lo2, hi2 = lo2 - pad, hi2 + pad
    blo, bhi = np.asarray(box[0], float), np.asarray(box[1], float)
    hm = r.near[holder]
    C = points(hm)[hm["T"]].mean(1)
    around = np.all((C > blo) & (C < bhi), 1) & np.all(C[:, :2] > lo2 - 0.05, 1) & np.all(C[:, :2] < hi2 + 0.05, 1)
    hm, _ = subdivide(hm, around, max_edge=0.006)
    C = points(hm)[hm["T"]].mean(1)
    inbox = np.all((C > blo) & (C < bhi), 1)
    cut = inbox & np.all(C[:, :2] > lo2, 1) & np.all(C[:, :2] < hi2, 1) & (C[:, 2] > zlo - 0.004) & (C[:, 2] < zhi + 0.004)
    if not cut.any():
        return 0
    colour = np.median(hm["C"][hm["T"][cut].ravel()], 0)
    look = int(np.bincount(hm["M"][hm["T"][cut].ravel()]).argmax())
    kept = take(hm, cut)[0]
    walls = []
    (x0, y0), (x1, y1) = lo2, hi2
    for a, b in (((x0 - wall, y0, zlo), (x0, y1, zhi)), ((x1, y0, zlo), (x1 + wall, y1, zhi)),
                 ((x0 - wall, y0 - wall, zlo), (x1 + wall, y0, zhi)), ((x0 - wall, y1, zlo), (x1 + wall, y1 + wall, zhi))):
        walls.append(block(a, b, colour, look))
    add = join(*walls)
    r.near[holder] = mesh(*join((points(kept), decode_oct(kept["oct"]), kept["C"], kept["M"], kept["U"], kept["T"]), add))
    r.note("opening in %s for %s: x %.3f..%.3f y %.3f..%.3f, %d faces out" % (holder, "+".join(movers), x0, x1, y0, y1,
                                                                             int(cut.sum())))
    return int(cut.sum())


def subdivide(m, mask, max_edge=0.02, rounds=6):
    """Mesh m with its triangles `mask` split in four (each edge halved) until no edge is longer than max_edge:
    so a cut can follow a curve across a big flat face."""
    P, N = points(m), decode_oct(m["oct"])
    C, M, U, T = m["C"], m["M"], m["U"], m["T"].astype(np.int64)
    mask = np.asarray(mask, bool)
    for _ in range(rounds):
        e = np.stack([np.linalg.norm(P[T[:, i]] - P[T[:, (i + 1) % 3]], axis=1) for i in range(3)], 1).max(1)
        go = mask & (e > max_edge)
        if not go.any():
            break
        S = T[go]
        mids = {}
        newP, newN, newC, newM, newU = [P], [N], [C], [M], [U]
        count = len(P)

        def mid(a, b):
            nonlocal count
            k = (min(a, b), max(a, b))
            if k not in mids:
                mids[k] = count
                count += 1
                newP.append(((P[a] + P[b]) / 2)[None])
                n = N[a] + N[b]
                newN.append((n / max(np.linalg.norm(n), 1e-9))[None])
                newC.append(((C[a] + C[b]) / 2)[None])
                newM.append(M[a:a + 1])
                newU.append(((U[a] + U[b]) / 2)[None])
            return mids[k]
        out = []
        for a, b, c in S:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            out += [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
        P, N = np.concatenate(newP), np.concatenate(newN)
        C, M, U = np.concatenate(newC), np.concatenate(newM), np.concatenate(newU)
        T = np.concatenate([T[~go], np.array(out, np.int64)])
        mask = np.concatenate([mask[~go], np.ones(len(out), bool)])
    return mesh(P, N, C, M, U, T), mask


def window(r, holder, mover, lever, values, pad=0.008, keep_rest=True):
    """A lever that swings through the piece it hangs in (the B3's bellcrank through its loader arm's cross tube as
    the arm rises): a window cut in that piece where the lever passes, as a real Z-bar's cross tube has. Every face
    of `holder` that the moving piece's body passes over in the moves (in the holder's own frame) comes out."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    spec = sm.parse_path_text("\n".join(r.parts.lines))
    hm, mm = r.near[holder], r.near[mover]
    X = points(mm)
    rest = sm.pose_pieces(spec, {})
    # (the holder's faces near where the mover goes split fine first: the window follows the mover's edge)
    C = points(hm)[hm["T"]].mean(1)
    near = np.zeros(len(C), bool)
    for v in values:
        po = sm.pose_pieces(spec, v if isinstance(v, dict) else {lever: v})
        Th, Sh = po[holder] if holder in po else (np.eye(3), np.zeros(3))
        Tm, Sm = po[mover]
        Y = ((X @ Tm.T + Sm) - Sh) @ Th
        Tr = points(hm)[hm["T"]]
        near |= np.all((Tr.max(1) > Y.min(0) - 0.03) & (Tr.min(1) < Y.max(0) + 0.03), 1)
    hm, _ = subdivide(hm, near, max_edge=0.015)
    C = points(hm)[hm["T"]].mean(1)
    cut = np.zeros(len(C), bool)
    for v in values:
        po = sm.pose_pieces(spec, v if isinstance(v, dict) else {lever: v})
        Th, Sh = po[holder] if holder in po else (np.eye(3), np.zeros(3))
        Tm, Sm = po[mover]
        # (the mover as the holder sees it)
        Y = ((X @ Tm.T + Sm) - Sh) @ Th
        lo, hi = Y.min(0) - pad, Y.max(0) + pad
        cand = np.where(np.all((C > lo) & (C < hi), 1))[0]
        if not len(cand):
            continue
        tree = BVHTree.FromPolygons([Vector(p) for p in Y], [tuple(map(int, t)) for t in mm["T"]])
        for i in cand:
            if cut[i]:
                continue
            q = tree.find_nearest(Vector(C[i]))
            if (q[3] is not None and q[3] < pad) or sm.inside(tree, C[i]):
                cut[i] = True
    # (what the mover already passes through at rest is the file's own: leave that, unless that is the fault: a
    # ram built running through a plate, keep_rest=False)
    Tm, Sm = rest[mover]
    Th, Sh = rest[holder] if holder in rest else (np.eye(3), np.zeros(3))
    Y = ((X @ Tm.T + Sm) - Sh) @ Th
    tree = BVHTree.FromPolygons([Vector(p) for p in Y], [tuple(map(int, t)) for t in mm["T"]])
    for i in np.where(cut)[0] if keep_rest else ():
        if sm.inside(tree, C[i]):
            cut[i] = False
    if cut.any():
        r.near[holder] = take(hm, cut)[0]
    r.note("window for %s in %s: %d faces" % (mover, holder, int(cut.sum())))
    return int(cut.sum())


def two_sided(r, lo, hi, mirror_x=True, names=None):
    """Faces that the game culls from where they're seen (a recess's walls, a step's treads modelled one-sided, so
    they show as holes): every triangle in the box given both faces (a reversed copy), in the near pack and the
    light pack's steps. mirror_x: and the same box on the other side."""
    boxes = [(np.asarray(lo, float), np.asarray(hi, float))]
    if mirror_x:
        boxes.append((np.array([-hi[0], lo[1], lo[2]]), np.array([-lo[0], hi[1], hi[2]])))
    added = 0

    def fix(m):
        nonlocal added
        P = points(m)
        c = P[m["T"]].mean(1)
        sel = np.zeros(len(c), bool)
        for a, b in boxes:
            sel |= ((c > a) & (c < b)).all(1)
        if not sel.any():
            return m
        n = len(m["Q"])
        T = m["T"][sel]
        used, inv = np.unique(T.ravel(), return_inverse=True)
        N = decode_oct(m["oct"])
        # (the copy sits 1.5 mm behind the face it backs, so the two never fight for the same depth)
        P2 = np.concatenate([P, P[used] - N[used] * 0.0015])
        out = requant(m, P2)
        out["oct"] = np.concatenate([m["oct"], oct_encode(-N[used])])
        for k in ("C", "M", "U"):
            out[k] = np.concatenate([m[k], m[k][used]])
        out["T"] = np.concatenate([m["T"], (inv.reshape(-1, 3)[:, ::-1] + n).astype(np.uint32)])
        added += int(sel.sum())
        return out
    for k in list(r.near):
        if names is None or k in names:
            r.near[k] = fix(r.near[k])
    for k in list(LIGHT):
        if names is None or k.split(":", 1)[-1] in names or k in ("body",) and names is None:
            LIGHT[k] = fix(LIGHT[k])
    return added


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
    window(r, "loader_arm", "bellcrank", None, [{"work:arm_lift": a, "work:arm_tilt": t}
                                                for a in np.linspace(0.0, 1.0, 9) for t in (-1.0, -0.5, 0.0, 0.5, 1.0)])


def b3_more(r):
    # The lift rams' hoses off the frame, on to their barrels (they stood still as the barrels turned).
    hose(r, "body", ((-1.0, 0.5, -0.2), (1.0, 1.3, 0.8)), "lift_hose", ends=("-", "loader_lift_barrel"),
         near_to=("loader_lift_barrel", 0.035))
    # The tie rod, from knuckle to knuckle (it turned with the left wheel alone).
    pin = r.parts.pivot("tie_rod") * np.array([-1.0, 1.0, 1.0])
    r.parts.add_piece("tie_rod_pin", "kn_front_R", "fixed", pin)
    r.parts.set_piece("tie_rod", driver="aim:tie_rod_pin")
    r.note("tie rod: knuckle to knuckle")
    # (and it ran through the axle's rear pivot boss as it went: a slot for it there)
    slot(r, "body", "tie_rod", "tie_rod_pin", values=np.radians(np.linspace(-25.0, 25.0, 21)),
         box=((-0.3, 0.42, 1.05), (0.35, 0.66, 1.25)))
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
    # The engine hood tilts up from its front edge, and its exhaust stack and air intake ride on it: at 42 degrees
    # they swung up against the cab's back wall (4:40). 34 degrees keeps them a hand's width clear.
    i, w = r.parts.piece("engine_hood")
    w[10] = "34"
    r.parts.lines[i] = " ".join(w)
    r.note("engine hood opens 34 degrees (was 42): the stack stays clear of the cab")
    # (and the hood's side skirts came down over the rear fenders' inner stays, so the skirts swept through those
    # two bars as the hood rose: the stays go, the fenders hang on their outer brackets)
    drop_parts(r, "body", [((0.40, 1.38, -2.40), (0.86, 1.87, -2.32)), ((-0.86, 1.38, -2.40), (-0.40, 1.87, -2.32))],
               "fender stays under the hood skirts")
    # Its round work lamps on the front frame had no lens, and their reflector bowls faced backwards: see-through.
    for x in (1.02, -1.02):
        lamp_lens(r, "front_frame", (x, 2.40, 0.676), (0.0, 0.0, 1.0), 0.099, kind=0)
    got = linkage(r.parts, r.near, "bellcrank", "tilt_rod", "tilt_barrel", "link", "bucket", "arm_tilt", "boom",
                  rel=(-140.0, 45.0), bell_margin=25.0, stroke=(1.10, 0.16))
    r.note("loader linkage: self-levelling, tilt ram %.2f-%.2f m (barrel lengthened to suit)" % got["stroke"])
    hose(r, "front_frame", ((-0.45, 1.0, 0.1), (0.45, 2.0, 1.5)), "tilt_hose", ends=("front_frame", "tilt_barrel"),
         pick=[(0.009, 1.858, 0.63), (-0.02, 1.926, 0.756)])


def relamp(r, lo, hi, kind_from, kind_to, mirror_x=True, pieces=None):
    """Lamps tagged the wrong kind (a headlight made a daytime light, so it never lights the road): every lamp
    vertex in the box of kind kind_from (uv.x) becomes kind_to, in the near pack and every light-pack step."""
    boxes = [(np.asarray(lo, float), np.asarray(hi, float))]
    if mirror_x:
        boxes.append((np.array([-hi[0], lo[1], lo[2]]), np.array([-lo[0], hi[1], hi[2]])))
    changed = 0

    def fix(m):
        nonlocal changed
        P = points(m)
        # (white lenses only: an amber beacon of the same kind stays as it is)
        sel = (m["M"] == 14) & (np.abs(m["U"][:, 0] - kind_from) < 0.25) & (m["C"].min(1) > 0.85)
        inside = np.zeros(len(P), bool)
        for a, b in boxes:
            inside |= ((P > a) & (P < b)).all(1)
        sel &= inside
        if sel.any():
            m = dict(m)
            m["U"] = m["U"].copy()
            m["U"][sel, 0] = kind_to
            changed += int(sel.sum())
        return m
    for k in list(r.near):
        if pieces is None or k in pieces:
            r.near[k] = fix(r.near[k])
    for k in list(LIGHT):
        if pieces is None or k.split(":", 1)[-1] in pieces:
            LIGHT[k] = fix(LIGHT[k])
    return changed


def drop_parts(r, holder, boxes, why):
    """Loose parts of `holder` lying wholly inside one of `boxes` ((lo), (hi)) taken out: braces modelled across
    the path of a moving piece, with nothing else of the machine resting on them."""
    lab, T, W = pieces_of(r.near[holder])
    m = r.near[holder]
    P = points(m)
    cut = np.zeros(len(m["T"]), bool)
    for c in np.unique(lab):
        tris = lab == c
        X = P[np.unique(m["T"][tris])]
        if any(np.all(X.min(0) > np.asarray(lo)) and np.all(X.max(0) < np.asarray(hi)) for lo, hi in boxes):
            cut |= tris
    if cut.any():
        r.near[holder] = take(m, cut)[0]
    r.note("%s: %d faces of %s taken out" % (why, int(cut.sum()), holder))


def move_parts(r, holder, box, by, why):
    """Loose parts of `holder` lying wholly inside box ((lo), (hi)) moved by `by` (a step ladder standing where a
    steered tyre swings)."""
    lab, T, W = pieces_of(r.near[holder])
    m = r.near[holder]
    P = points(m)
    lo, hi = np.asarray(box[0]), np.asarray(box[1])
    pts = np.zeros(len(P), bool)
    for c in np.unique(lab):
        v = np.unique(m["T"][lab == c])
        X = P[v]
        if np.all(X.min(0) > lo) and np.all(X.max(0) < hi):
            pts[v] = True
    if pts.any():
        P = P.copy()
        P[pts] += np.asarray(by, float)
        r.near[holder] = requant(m, P)
    r.note("%s: %d points of %s moved by %s" % (why, int(pts.sum()), holder, tuple(by)))


def disc(centre, normal, radius, colour, look, uv, sides=28):
    """A flat round face (a lamp's lens) facing along `normal`, wound as the game's fronts: (P, N, C, M, U, T)."""
    n = np.asarray(normal, float) / np.linalg.norm(normal)
    a = np.cross(n, [0.0, 1.0, 0.0] if abs(n[1]) < 0.9 else [1.0, 0.0, 0.0])
    a /= np.linalg.norm(a)
    b = np.cross(n, a)
    ang = np.linspace(0, 2 * np.pi, sides, endpoint=False)
    P = np.vstack([centre, centre + radius * (np.outer(np.cos(ang), a) + np.outer(np.sin(ang), b))])
    T = []
    for k in range(sides):
        t = (0, 1 + k, 1 + (k + 1) % sides)
        g = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
        T.append(t if g @ n < 0 else (t[0], t[2], t[1]))
    return (P, np.tile(n, (len(P), 1)), np.tile(colour, (len(P), 1)), np.full(len(P), look, np.uint8),
            np.tile(uv, (len(P), 1)), np.array(T, np.uint32))


def lamp_lens(r, piece, centre, normal, radius, kind=0, flip_box=None, steps=("", "lp1:")):
    """A lamp modelled without its lens (a housing, a bezel and a reflector bowl wound the wrong way round, so the
    game culled the bowl and you saw straight through the lamp): a lens across its front, a lamp of `kind` (0 the
    headlight), and the bowl inside the box flip_box (lo, hi) turned to face out."""
    made = 0
    for step in steps:
        key = step + piece
        store = r.near if not step else LIGHT
        if key not in store:
            continue
        m = store[key]
        base = (points(m), decode_oct(m["oct"]), m["C"], m["M"], m["U"], m["T"])
        if flip_box is not None:
            lo, hi = np.asarray(flip_box[0]), np.asarray(flip_box[1])
            C = base[0][base[5]].mean(1)
            sel = np.all((C > lo) & (C < hi), 1) & (base[3][base[5][:, 0]] != 14)
            Tn = base[5].copy()
            Nn = base[1].copy()
            # (only the faces that look back into the machine: those are the wrong way round)
            Fn = np.cross(base[0][Tn[:, 1]] - base[0][Tn[:, 0]], base[0][Tn[:, 2]] - base[0][Tn[:, 0]])
            back = sel & ((Fn @ np.asarray(normal, float)) > 0)
            Tn[back] = Tn[back][:, [0, 2, 1]]
            idx = np.unique(base[5][back].ravel())
            Nn[idx] = -Nn[idx]
            base = (base[0], Nn, base[2], base[3], base[4], Tn)
        add = disc(np.asarray(centre, float), normal, radius, np.array([1.0, 1.0, 1.0]), 14, [float(kind), 0.0])
        # (both ways round: lit from the front, and no hole seen from inside the housing either)
        back = (add[0], -add[1], add[2], add[3], add[4], add[5][:, [0, 2, 1]])
        store[key] = mesh(*join(base, add, back))
        made += 1
    r.note("lamp lens on %s at %s (%d packs)" % (piece, np.round(centre, 2), made))


def block(lo, hi, colour, look, frame=None):
    """A box lo..hi (in its own frame: rows of `frame` are its x, y, z in the car, about frame's origin `at`),
    outward faces wound as the game's fronts: (P, N, C, M, U, T)."""
    lo, hi = np.asarray(lo, float), np.asarray(hi, float)
    P, N, T = [], [], []
    for ax in range(3):
        for sgn in (-1, 1):
            n = np.zeros(3)
            n[ax] = sgn
            a, b = [k for k in range(3) if k != ax]
            c = len(P)
            for da, db in ((0, 0), (1, 0), (1, 1), (0, 1)):
                q = np.where(n > 0, hi, lo).astype(float)
                q[a] = hi[a] if da else lo[a]
                q[b] = hi[b] if db else lo[b]
                q[ax] = hi[ax] if sgn > 0 else lo[ax]
                P.append(q)
                N.append(n)
            for t in ((c, c + 1, c + 2), (c, c + 2, c + 3)):
                g = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
                T.append(t if g @ n < 0 else (t[0], t[2], t[1]))
    P, N = np.array(P), np.array(N)
    if frame is not None:
        rows, at = frame
        P = P @ rows + at
        N = N @ rows
    return (P, N, np.tile(colour, (len(P), 1)), np.full(len(P), look, np.uint8), np.tile([-0.7, -0.7], (len(P), 1)),
            np.array(T, np.uint32))


def clevis(r, key, pin, axis, out, gap, face, width=0.08, ear=0.014, reach=0.035, pin_r=0.012,
           colour=(0.32, 0.32, 0.3), look=12):
    """A ram's end given a real mount (a ram that ran out of a flat face, 1:26): a clevis on `key` (a piece, or
    "-" for the body), its base plate flat on the face it sits on, two ears either side of the ram's eye (`gap`
    between them, along the pin's `axis`), and the pin through them. out = the way from the face to the pin;
    face = how far behind the pin the face is, along out. Near pack and the light pack's first step."""
    a = np.asarray(axis, float) / np.linalg.norm(axis)
    o = np.asarray(out, float)
    o = o - a * (o @ a)
    o /= np.linalg.norm(o)
    sd = np.cross(a, o)
    rows = np.stack([sd, a, o])  # (local x = side, y = the pin's axis, z = out)
    pin = np.asarray(pin, float)
    h = gap / 2
    parts = [block((-width / 2, -h - ear - 0.012, -face - 0.012), (width / 2, h + ear + 0.012, -face + 0.002),
                   colour, look, (rows, pin))]
    for sg in (-1, 1):
        y0, y1 = (h, h + ear) if sg > 0 else (-h - ear, -h)
        parts.append(block((-width / 2, y0, -face), (width / 2, y1, reach), colour, look, (rows, pin)))
    parts.append(tube(pin - a * (h + ear + 0.012), pin + a * (h + ear + 0.012), pin_r, np.array([0.55, 0.55, 0.55]),
                      12, sides=10))
    name = "body" if key == "-" else key
    add = join(*parts)
    for src, k in ((r.near, name), (LIGHT, name if key == "-" else "lp1:" + name)):
        if k in src:
            m = src[k]
            src[k] = mesh(*join((points(m), decode_oct(m["oct"]), m["C"], m["M"], m["U"], m["T"]), add))
    return len(add[5])


def r12(r):
    # The hood's gas strut pulled its rod 89 mm out of its barrel with the hood up: a strut built for the stroke.
    r.note("hood strut: %s" % (ram_fit(r.near, r.parts, "hood_strut_barrel", "hood_strut_rod", 1.004, 1.415),))
    # The steering rams' barrel ends stood on the tank box's flat face (1:26): each on a clevis.
    for x in (0.27, -0.27):
        n = clevis(r, "-", (x, 0.76, -0.188), (0, 1, 0), (0, 0, 1), gap=0.092, face=0.05)
        r.note("steer ram clevis at x %.2f (%d faces)" % (x, n))
    # 1:09 (critique 2): each steering ram ran through the rear frame's front plate (4.5 cm, z 0.177-0.222) even at
    # rest. A clean opening in the plate where each ram passes, lock to lock, lined like a flame-cut slot.
    locks = [math.radians(a) for a in range(-30, 31, 3)]
    for sx in (1, -1):
        side = "L" if sx > 0 else "R"
        plate_opening(r, "body", ["steer_barrel_" + side, "steer_rod_" + side], "steer", locks, 0.177, 0.222,
                      box=((min(0.15 * sx, 0.41 * sx), 0.5, 0.17), (max(0.15 * sx, 0.41 * sx), 1.12, 0.23)))


def moved(m, rot, at_from, at_to):
    """Mesh m turned by rot about at_from and carried to at_to (a copy)."""
    P = (points(m) - at_from) @ rot.T + at_to
    out = requant(m, P)
    out["oct"] = oct_encode(decode_oct(m["oct"]) @ rot.T)
    return out


def rot_x(a):
    c, s_ = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s_], [0, s_, c]])


def crawler_tracks(r, wheel_r, shoe_width=(0.5, 0.7), side_x=0.8, carry=None):
    """A crawler's tracks made to run (the Ox's didn't move, 0:20-0:48): every track shoe (and the links, pins and
    bolts on it) cut out of the body as its own piece going round its side's `loop` (`tread`, by the road wheels'
    unwrapped run, so a shoe keeps the ground's speed), the loop's hidden gap (the top run under a guard, where
    the model has no shoes) filled with copies at the track's pitch; its rollers, carrier rollers and idler cut
    out to spin at the track's speed over their own radius; its sprocket too. wheel_r: the physics wheels'
    radius (metres of track per degree of wheel turn = wheel_r pi / 180)."""
    body = r.near["body"]
    lab, T, W = pieces_of(body)
    P = points(body)
    tc = P[body["T"]].mean(1)
    groups = {}
    for i, l in enumerate(lab):
        groups.setdefault(int(l), []).append(i)
    info = []
    for g, tris in groups.items():
        V = W[np.unique(T[tris])]
        lo, hi = V.min(0), V.max(0)
        info.append((g, np.array(tris), (lo + hi) / 2, hi - lo))
    per = wheel_r * math.pi / 180.0
    taken = np.zeros(len(body["T"]), bool)
    made = []
    for sx, tag in ((1, "L"), (-1, "R")):
        mine = [x for x in info if x[2][0] * sx > side_x]
        shoes = [x for x in mine if shoe_width[0] < x[3][0] < shoe_width[1] and max(x[3][1], x[3][2]) < 0.3]
        C = np.array([x[2][1:] for x in shoes])
        mid = C.mean(0)
        ang = np.arctan2(C[:, 0] - mid[0], C[:, 1] - mid[1])
        order = np.argsort(ang)
        shoes, C = [shoes[k] for k in order], C[order]
        # (the bottom run goes back as the loop runs on: a shoe on the ground stays still on it)
        b = int(np.argmin(C[:, 0]))
        if C[(b + 1) % len(C), 1] > C[b, 1]:
            shoes, C = shoes[::-1], C[::-1]
        seg = np.linalg.norm(np.roll(C, -1, 0) - C, axis=1)
        pitch = float(np.median(seg))
        gap = int(np.argmax(seg))
        # Links, pins, bolts: each on the shoe it's nearest, if near the loop (not the track frame's).
        small = [x for x in mine if x not in shoes and len(x[1]) < 700 and x[3].max() < 0.32]
        spinners = [x for x in mine if len(x[1]) >= 700 and x[3][0] < 0.45 and abs(x[3][1] - x[3][2]) < 0.02]
        # (a roller's own bolts and caps, not the track's)
        # (critique 2, 0:12: a shoe's link bolts lying near a roller's middle went round with the roller, swinging
        # into the track: only what lies wholly inside a roller's round is its own)
        within = lambda y, x: (np.linalg.norm(y[2][1:] - x[2][1:]) + np.linalg.norm(y[3][1:]) / 2  # noqa: E731
                               < x[3][1] / 2 * 1.02 and abs(y[2][0] - x[2][0]) < x[3][0])
        hub = lambda y: any(within(y, x) for x in spinners)  # noqa: E731
        own = {k: [shoes[k][1]] for k in range(len(shoes))}
        for x in small:
            if hub(x):
                continue
            d = np.linalg.norm(C - x[2][1:], axis=1)
            k = int(np.argmin(d))
            if d[k] < 0.66 * pitch:
                own[k].append(x[1])
        # The gap's new shoes: copies of the shoe at the gap's start (and its links), turned to the run.
        path = [tuple(c) for c in C]
        a0, a1 = C[gap], C[(gap + 1) % len(C)]
        n_new = max(0, int(round(seg[gap] / pitch)) - 1)
        tmpl = np.concatenate(own[gap])
        tmask = np.zeros(len(body["T"]), bool)
        tmask[tmpl] = True
        tmesh = take(body, tmask)[1]
        prev = C[(gap - 1) % len(C)]
        base_dir = a0 - prev
        run = a1 - a0
        turn = math.atan2(run[0], run[1]) - math.atan2(base_dir[0], base_dir[1])
        new_pieces = []
        for j in range(1, n_new + 1):
            q = a0 + run * j / (n_new + 1)
            frm = np.array([sx * 1.0 * shoes[gap][2][0] * sx, a0[0], a0[1]])
            to = np.array([frm[0], q[0], q[1]])
            new_pieces.append((q, moved(tmesh, rot_x(-turn), frm, to)))
        path = path[:gap + 1] + [tuple(q) for q, _ in new_pieces] + path[gap + 1:]
        Pp = np.array(path)
        at = np.r_[0.0, np.cumsum(np.linalg.norm(np.roll(Pp, -1, 0) - Pp, axis=1))]
        loop = "track_%s" % tag
        r.parts.add("loop %s %.6f %s" % (loop, per, " ".join("%.4f %.4f" % (y, z) for y, z in path)))
        x0 = float(shoes[0][2][0])
        k_path = 0
        for k in range(len(shoes)):
            mask = np.zeros(len(body["T"]), bool)
            mask[np.concatenate(own[k])] = True
            taken |= mask
            nm = "shoe_%s_%02d" % (tag, k_path)
            r.near[nm] = take(body, mask)[1]
            r.parts.add_piece(nm, "-", "tread", (x0, C[k][0], C[k][1]))
            r.parts.add("tread %s %s %.4f" % (nm, loop, at[k_path]))
            made.append(nm)
            k_path += 1
            if k == gap:
                for q, m in new_pieces:
                    nm = "shoe_%s_%02d" % (tag, k_path)
                    r.near[nm] = m
                    r.parts.add_piece(nm, "-", "tread", (x0, q[0], q[1]))
                    r.parts.add("tread %s %s %.4f" % (nm, loop, at[k_path]))
                    made.append(nm)
                    k_path += 1
        r.note("track %s: %d shoes (%d added in the hidden gap), pitch %.3f m, loop %.2f m" % (
            tag, k_path, n_new, pitch, at[-1]))
        # Round things the track runs on: turned by the track over their own radius.
        for j, x in enumerate(sorted(spinners, key=lambda x: x[2][2])):
            c, rad = x[2], x[3][1] / 2
            d = np.linalg.norm(C - c[1:], axis=1)
            run_r = float(np.median(np.sort(d)[:3]))  # (the shoes' centres round it: an idler's, a sprocket's)
            # (an idler the track wraps: at the radius its shoes go round; a roller under the rails: its own. A
            # carrier roller turns the same way as the road rollers: the top run goes forward over its top as the
            # bottom run goes back under theirs.)
            ratio = wheel_r / (run_r if rad > 0.3 and run_r < rad + 0.2 else rad)
            mask = np.zeros(len(body["T"]), bool)
            mask[x[1]] = True
            # (its hub's bolts and caps with it)
            for y in small:
                if within(y, x):
                    mask[y[1]] = True
            mask &= ~taken
            taken |= mask
            nm = "roller_%s_%d" % (tag, j)
            r.near[nm] = take(body, mask)[1]
            r.parts.add_piece(nm, "-", "spin:wheel", tuple(c), degrees=round(ratio, 4))
            r.note("  %s r %.3f at y %.2f z %.2f: x%.3f of the wheels' turn" % (nm, rad, c[1], c[2], ratio))
    r.near["body"] = take(body, taken)[0]
    return made


def ox(r):
    crawler_tracks(r, 0.3)
    # Its sprockets turned with the engine's drive shaft (so too fast, then stopped): now at the track's speed
    # over the radius the shoes go round them at.
    for tag, sx in (("L", 1), ("R", -1)):
        i, w = r.parts.piece("sprocket_" + tag)
        r.parts.set_piece("sprocket_" + tag, driver="spin:wheel", degrees=round(0.3 / 0.57, 4))
    r.note("sprockets at the track's speed (x%.3f)" % (0.3 / 0.57))
    # Its engine side doors swung on their front hinges straight into the track fender and its step plate (0:48):
    # each door's lower rear part runs down behind the fender's top (y 1.52, sloping down at its front end), where
    # no door could swing out. The door's foot raised to just above that top: its edge follows the fender's line,
    # as a real door's cut-out round a step does, and clears it swinging out.
    # (the fender's top as it runs under the door: flat, then sloping down at its front end; per 2 cm of length)
    bm = r.near["body"]
    BT = points(bm)[bm["T"]]
    BT = BT[(BT[:, :, 1].max(1) > 1.15) & (BT[:, :, 1].min(1) < 1.56) & (BT[:, :, 2].max(1) > 0.29)
            & (BT[:, :, 2].min(1) < 1.07) & (np.abs(BT[:, :, 0]).max(1) > 0.62)]
    g = np.linspace(0, 1, 13)
    wa, wb = np.meshgrid(g, g)
    keep = wa + wb <= 1
    wa, wb = wa[keep], wb[keep]
    # (its faces are few and big: points spread over each, not its corners alone)
    B = (BT[:, None, 0] * (1 - wa - wb)[None, :, None] + BT[:, None, 1] * wa[None, :, None]
         + BT[:, None, 2] * wb[None, :, None]).reshape(-1, 3)
    zs = np.arange(0.3, 1.06, 0.02)
    top = {}
    for sx in (1, -1):
        sel = (B[:, 0] * sx > 0.62) & (B[:, 0] * sx < 1.4) & (B[:, 1] > 1.15) & (B[:, 1] < 1.56) & (B[:, 2] > 0.29) \
            & (B[:, 2] < 1.07)
        Q = B[sel]
        top[sx] = np.array([Q[np.abs(Q[:, 2] - z) < 0.011, 1].max() if (np.abs(Q[:, 2] - z) < 0.011).any() else 0.0
                            for z in zs])
    n = 0
    for tag, sx in (("L", 1), ("R", -1)):
        for k in ["engine_door_" + tag] + ["lp%d:engine_door_%s" % (i, tag) for i in (1, 2, 3)]:
            src = r.near if ":" not in k else LIGHT
            if k not in src:
                continue
            m = src[k]
            P = points(m)
            h = np.interp(P[:, 2], zs, top[sx], left=0.0, right=0.0)
            low = (h > 0) & (P[:, 1] < h + 0.015)
            if low.any():
                # (squeezed up, not cut: the door's skin, louvres and edge stay whole, its foot just follows the step)
                P = P.copy()
                P[low, 1] = h[low] + 0.015
                src[k] = requant(m, P)
                n += int(low.sum())
    r.note("engine doors: %d points of their feet raised to the fender line" % n)
    # 0:30 (critique 2): the blade lift rams' hoses (along the frame from under the cab to each ram's lower port)
    # stayed put as the rams swung with the blade: hoses from the frame to the ram.
    # (only the lift rams' own hoses, each on its own side: the two that wind across the middle in front of the
    # radiator feed the blade's tilt ram and stay where they are)
    hose(r, "body", ((-0.8, 1.3, 1.5), (0.8, 1.8, 2.3)), "lift_hose", ends=("-", "lift_barrel"),
         pick=[(sx * x, y, z) for sx in (1, -1) for x, y, z in ((0.455, 1.32, 0.365), (0.42, 1.32, 0.365),
                                                                  (0.4037, 1.2693, 2.1191), (0.4073, 1.4431, 2.1383))])


def at60(r):
    # Its swing held to +-135 degrees: past that its counterweight swings into the carrier's engine housing.
    i, w = r.parts.piece("upper")
    r.parts.set_piece("upper", table=[(-1.0, -135.0), (0.0, 0.0), (1.0, 135.0)])
    r.parts.lines = [l for l in r.parts.lines if l.strip() != "swing_wraps"]
    r.note("swing +-135 degrees (no longer round and round)")
    # The hook block and its falls hang from the boom's tip sheaves and swing (wind, the crane's moves, hits).
    r.parts.set_piece("hook_block", driver="dangle")
    r.parts.add("dangle hook_block 0 0.975 5.6973")
    r.note("hook block swings from the tip sheaves")
    # The outrigger beams' ends in the side recesses: bare, near white, they read as a hole through the carrier
    # (8:12). Dark steel, as a beam's end plate is, in every step of both packs.
    n = 0
    for side in ("front_L", "front_R", "rear_L", "rear_R"):
        for k in ["outrigger_%s_inner" % side] + ["lp%d:outrigger_%s_inner" % (i, side) for i in (1, 2, 3)]:
            src = r.near if ":" not in k else LIGHT
            if k not in src:
                continue
            m = dict(src[k])
            P, T = points(m), m["T"]
            g = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
            g /= np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-12)
            end = np.abs(P[:, 0]).max()
            # (critique 2, 1:56: picked by their paint mask, only one of each end quad's two triangles went dark, and
            # the shared corners smeared it: a black triangle. Now the whole end plate, on its own points.)
            cap = (np.abs(g[:, 0]) > 0.9) & (np.abs(P[T].mean(1)[:, 0]) > end - 0.03)
            if not cap.any():
                continue
            rest_m, plate = take(m, cap)
            plate["C"] = np.minimum(plate["C"], 0.22)
            src[k] = mesh(*join((points(rest_m), decode_oct(rest_m["oct"]), rest_m["C"], rest_m["M"], rest_m["U"], rest_m["T"]),
                                (points(plate), decode_oct(plate["oct"]), plate["C"], plate["M"], plate["U"], plate["T"])))
            n += int(cap.sum())
    r.note("outrigger beam end plates dark steel (%d faces)" % n)
    # Its headlights (the two round lamps each side in the carrier's bumper) were tagged daytime lights, and the
    # work lamps on both cabs' roofs too: grey with the lights on, and no light on the road. Headlights now.
    n = relamp(r, (0.7, 0.7, 3.55), (0.99, 0.95, 3.75), 5, 0)
    n += relamp(r, (0.4, 2.3, 2.2), (1.3, 3.3, 3.3), 5, 0, pieces={"body"})
    n += relamp(r, (0.3, 2.8, -2.3), (1.3, 3.8, -0.8), 5, 0, pieces={"upper"})
    r.note("headlights + roof work lamps lit as headlights (%d lamp points)" % n)
    # Those bumper headlamps are a 2 cm bulb in a black bowl behind a thin chrome ring: lit, still a dark hole with
    # a dot in it. A lens across each, lit as the headlight it is.
    # (the inner one's housing plate runs slanting across its inner half, to z 3.657: its lens just proud of that)
    for x, z in ((0.80, 3.660), (0.94, 3.652), (-0.80, 3.660), (-0.94, 3.652)):
        lamp_lens(r, "body", (x, 0.82, z), (0.0, 0.0, 1.0), 0.052, kind=0)
    # 3:07 (critique 2): a black part of the engine (by its fan) standing up through the engine box's lid, a
    # slanted plate poking out of the top: inside the box, nothing of it is seen, so it comes out.
    drop_parts(r, "body", [((-0.06, 1.94, 1.09), (0.27, 2.31, 1.28))], "engine part through the engine box lid")
    # 1:56 (critique 2): the step ladders just ahead of the middle axle stood where its tyres swing when the
    # axles steer, and the rear axle's tyres swung into the back of the middle fender. The ladders moved 7 cm
    # forward, clear of the tyre at its lock; the rear axle's lock held to 8 degrees (it had 14), where it clears.
    for sx in (1, -1):
        lo, hi = sorted((0.5 * sx, 1.25 * sx))
        move_parts(r, "body", ((lo, 0.9, -1.91), (hi, 1.44, -1.27)), (0.0, 0.0, 0.07), "step ladder ahead of the middle axle")
    for tag in ("L", "R"):
        r.parts.set_piece("kn_C_" + tag, degrees=8)
    r.note("rear axle lock 8 degrees")


def gx33(r):
    # 3:35 (critique 2): it drove, but its tracks stood still under it. Its shoes made to run round their loops,
    # its rollers and idlers to turn at the track's speed, as the Ox's; the sprockets at the track's speed too.
    crawler_tracks(r, 0.3, side_x=1.0)
    for tag in ("L", "R"):
        r.parts.set_piece("sprocket_" + tag, driver="spin:wheel", degrees=round(0.3 / GX33_SPROCKET_RUN, 4))
    r.note("sprockets at the track's speed (x%.3f)" % (0.3 / GX33_SPROCKET_RUN))


GX33_SPROCKET_RUN = 0.43  # (the radius its shoes run round the sprocket at, measured off the shoes)


def fittings(r):
    # (last, once every ram is where it'll be: the fittings and hose stubs on each, off the frame and on to it)
    adopt(r)


RIGS = {"grizzard-ox": [ox, fittings], "grizzard-at60": [at60, fittings], "grizzard-r12": [r12, fittings], "grizzard-b3": [b3, b3_more, fittings],
        "grizzard-l90": [l90, fittings], "grizzard-gx33": [gx33]}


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
