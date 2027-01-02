"""Lamps you can't see through: finds each lamp unit in a vehicle's packs and makes it solid and lit.

    ufo-venv/bin/python -I tools/cars/newset/lamps.py PACK_DIR SLUG... [--dry]

vvslov (2027-01-02, the G14 grader and the other machines at night): the headlights are see-through, and the light
doesn't come from the lamps. Many of the handed-over machines model a lamp as a housing cup, a chrome reflector bowl
and a bulb, with no lens, and the cup and the bowl wound inside out: the game culls their backs, so from in front
you look straight through the lamp at whatever is behind it (on the G14, the indicator pod), and nothing of it
glows, because only the tiny bulb is a lamp surface.

For every mesh of both packs (the near pack and the light pack's levels; wheels left alone):
  - a lamp unit is a round or squarish bowl (a cup or a reflector, 4 to 45 cm across, less deep than it is wide)
    holding a bulb (a lamp surface inside it) or being a bright chrome reflector;
  - its cup and bowl get a copy wound the other way (two-sided: no hole from in front, still right from behind);
  - unless something already closes its mouth, a lens goes across it, facing where it shines, as a lamp surface of the
    bulb's kind (a headlight, kind 0, when the bulb is a running light or a dash lamp or there is none; a tail,
    reverse or indicator lens when the bulb is one);
  - the machines' LED work lamps (--pods: grids of white domes) get a flat lens across their window and are lit
    as work lamps (kind 0). Coloured lamps (beacons) are never made headlights.
Prints each lamp found: where, which way it looks, what it did. Writes the packs in place unless --dry.
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig import decode_oct, join, mesh, pieces_of, points  # noqa: E402
from wear import read_pack, write_pack  # noqa: E402

LAMP, GLASS, CHROME = 14, 13, 12
POD_MODE = False  # (--pods: the machines' LED work lamps, grids of white domes, lit as work lamps with a lens)


WORK = 9  # (the game's work light: LampKind 9, lit with the high beams)


def arrays(m):
    return points(m), decode_oct(m["oct"]), m["C"].astype(float), m["M"].copy(), m["U"].astype(float), m["T"].astype(np.int64)


def reversed_copy(P, N, C, M, U, T, faces):
    """Faces `faces` (bool) again, wound the other way with their normals turned: (P, N, C, M, U, T) to join."""
    used, inv = np.unique(T[faces].ravel(), return_inverse=True)
    Tn = inv.reshape(-1, 3)[:, [0, 2, 1]]
    return P[used], -N[used], C[used], M[used], U[used], Tn


def lens(centre, o, ring, colour, kind):
    """A flat lens across a lamp's mouth, the outline of its rim (points ring, on the plane), both ways round."""
    a = np.cross(o, [0.0, 1.0, 0.0] if abs(o[1]) < 0.9 else [1.0, 0.0, 0.0])
    a /= np.linalg.norm(a)
    b = np.cross(o, a)
    d = ring - centre
    xy = np.c_[d @ a, d @ b]
    # (the rim's outline: its convex hull on the mouth's plane, so a round lamp stays round, a square one square)
    from scipy.spatial import ConvexHull
    try:
        h = ConvexHull(xy).vertices
        R = centre + np.outer(xy[h, 0], a) + np.outer(xy[h, 1], b)
    except Exception:  # (a rim too thin to outline: round, as wide as its widest point)
        rad = max(float(np.linalg.norm(xy, axis=1).max()), 0.005)
        ang = np.linspace(0, 2 * np.pi, 24, endpoint=False)
        R = centre + rad * (np.outer(np.cos(ang), a) + np.outer(np.sin(ang), b))
    P = np.vstack([centre, R])
    n = len(R)
    T = []
    for k in range(n):
        t = (0, 1 + k, 1 + (k + 1) % n)
        g = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
        T.append(t if g @ o > 0 else (t[0], t[2], t[1]))  # (the game's fronts wind counter-clockwise toward the eye)
    T = np.array(T)
    C = np.tile(colour, (len(P), 1))
    M = np.full(len(P), LAMP, np.uint8)
    U = np.tile([float(kind), 0.0], (len(P), 1))
    # (one-sided, facing where it shines with its normals out: the game aims the lamp's beam by them. Behind it the
    # lamp's own cup and reflector, now two-sided, close it off, so it's no hole from inside the housing either.)
    front = (P, np.tile(o, (len(P), 1)), C, M, U, T)
    return front


def bowls(P, M, C, T, lab):
    """The bowl-shaped pieces of a mesh: [(component, faces, centre on the rim plane, opening way, rim radius, rim points,
    depth)]."""
    out = []
    Fc = P[T].mean(1)
    for c in np.unique(lab):
        f = lab == c
        if f.sum() < 24:
            continue
        mats = M[T[f, 0]]
        if (mats == LAMP).mean() > 0.5 or (mats == GLASS).mean() > 0.5:
            continue
        X = P[np.unique(T[f].ravel())]
        mu = X.mean(0)
        w, V = np.linalg.eigh(np.cov((X - mu).T))
        if w[1] <= 1e-9 or w[1] / w[2] < 0.35:
            continue  # (long or flat one way: a bar, a panel)
        a = V[:, 0]
        t = (X - mu) @ a
        r = np.linalg.norm((X - mu) - np.outer(t, a), axis=1)
        dia = 2 * r.max()
        depth = t.max() - t.min()
        if not 0.04 < dia < 0.45 or depth > 0.8 * dia or depth < 0.08 * dia:
            continue
        hi, lo = t > t.max() - 0.2 * depth, t < t.min() + 0.2 * depth
        # (the mouth is the wide end; a lid or a disc, as wide at both ends, is no bowl)
        r_hi, r_lo = np.median(r[hi]), np.median(r[lo])
        if max(r_hi, r_lo) < 1.25 * min(r_hi, r_lo):
            continue
        o = a if r_hi > r_lo else -a
        top = t.max() if r_hi > r_lo else t.min()
        mouth = mu + a * top
        ring = X[hi if r_hi > r_lo else lo]
        ring = ring - np.outer((ring - mouth) @ o, o)
        # (and hollow: looking into it, the middle is further in than the rim)
        mid = r < 0.35 * r.max()
        if not mid.any() or np.median((X[mid] - mouth) @ o) > -0.25 * depth:
            continue
        out.append((c, f, mouth, o, r.max(), ring, depth))
    return out


def fix_mesh(name, m, dry, log, lamps=None, found_lamps=None):
    """lamps None: find the lamp units in this mesh (a near pack's) and fix them, adding each to found_lamps.
    lamps a list: the near pack's lamps on this piece, fixed in this (lighter) mesh by where they are."""
    P, N, C, M, U, T = arrays(m)
    lab, _, _ = pieces_of(m)
    Fc = P[T].mean(1)
    G = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    A = np.linalg.norm(G, axis=1) / 2
    Gu = G / np.maximum(2 * A, 1e-12)[:, None]
    lampf = M[T[:, 0]] == LAMP
    add = []
    twosided = np.zeros(len(T), bool)
    found = 0
    relit = False
    if lamps is not None:
        return fix_known(name, P, N, C, M, U, T, lab, Fc, Gu, A, lampf, lamps, dry, m, log)
    found_bowls = bowls(P, M, C, T, lab)
    inner = set()
    for i, (c, f, mouth, o, rad, ring, depth) in enumerate(found_bowls):
        for j, (c2, f2, mouth2, o2, rad2, _, _) in enumerate(found_bowls):
            d2 = mouth2 - mouth
            if i != j and rad2 < rad and o @ o2 > 0.9 and np.linalg.norm(d2 - (d2 @ o) * o) < 0.3 * rad and abs(d2 @ o) < 0.05:
                inner.add(c)  # (c holds a smaller bowl on its axis: c is the cup, the smaller one the lamp)
    for c, f, mouth, o, rad, ring, depth in found_bowls:
        if c in inner:
            continue
        # What's inside it: within its radius of its axis, between its back and just past its mouth.
        d = Fc - mouth
        along = d @ o
        off = np.linalg.norm(d - np.outer(along, o), axis=1)
        inside = (off < rad * 0.95) & (along > -depth - 0.03) & (along < 0.01) & ~f
        bulb = inside & lampf & (off < rad * 0.5)
        col = C[T[f, 0]].mean(0)
        chrome = (M[T[f, 0]] == CHROME).mean() > 0.5 and col.mean() > 0.45
        if not bulb.any() and not (chrome and rad > 0.04):
            continue
        found += 1
        # Wound inside out, seen from the mouth? (the game draws a face's front only: counter-clockwise toward the eye)
        inward = (Gu[f] @ o) < 0  # (these show their backs to an eye in front of the mouth)
        share_out = float((A[f] * inward).sum() / max(A[f].sum(), 1e-12))
        # The cup around it too: same axis, a little wider, its faces also showing their backs to the mouth.
        cup = np.zeros(len(T), bool)
        for c2 in np.unique(lab[(off < rad * 1.6) & (along > -depth - 0.08) & (along < 0.03) & ~f & ~lampf]):
            g = lab == c2
            if ((Gu[g] @ o) < 0).mean() > 0.6 and np.linalg.norm(Fc[g].mean(0) - mouth) < 2.0 * rad + 0.05:
                cup |= g
        for c2 in inner:  # (the cup found as a bowl of its own, round this one)
            g = lab == c2
            if np.linalg.norm(Fc[g].mean(0) - mouth) < 2.0 * rad + 0.05:
                cup |= g
        flip = (f if share_out > 0.3 else np.zeros(len(T), bool)) | cup
        twosided |= flip
        # Is its mouth closed already (a lens there, of any kind)?
        closing = (off < rad * 0.9) & (np.abs(along) < 0.012 + 0.05 * depth) & (np.abs(Gu @ o) > 0.7) & ~f & ~cup
        covered = A[closing].sum() / (np.pi * rad * rad)
        kinds = np.round(U[T[bulb, 0], 0]).astype(int) if bulb.any() else np.array([], int)
        k = int(np.bincount(kinds).argmax()) if len(kinds) else -1
        kind = {1: 1, 7: 1, 2: 2, 3: 3, 8: 8}.get(k, 0)
        if kind == 0 and k >= 0 and C[T[bulb, 0]].mean(0).min() < 0.75:
            kind = k  # (a coloured bulb, an amber beacon's or a blue one's: never a headlight; the lens keeps its kind)
        what = []
        if flip.any():
            what.append("two-sided (%d faces)" % int(flip.sum()))
        colour = np.array([1.0, 1.0, 1.0]) if kind == 0 else C[T[bulb, 0]].mean(0)
        if kind == 0 and bulb.any():
            U[np.unique(T[bulb].ravel()), 0] = 0.0  # (its bulb one lamp with its lens, not a running light of its own)
            relit = True
        if covered < 0.5:
            add.append(lens(mouth + o * 0.002, o, ring, colour, kind))
            what.append("lens, kind %d" % kind)
        if found_lamps is not None:
            found_lamps.append(dict(piece=name, mouth=mouth, o=o, rad=rad, depth=depth, ring=ring, kind=kind,
                                    colour=colour, lens=covered < 0.5))
        log.append("  %s: lamp at %s looking %s, %.0f cm across%s: %s" % (
            name, np.round(mouth, 2), np.round(o, 2), rad * 200, ", bulb kind %d" % k if k >= 0 else ", reflector only",
            ", ".join(what) or "already fine"))
    if POD_MODE:
        # The cab's dome light (a white running-light puck, flat, lying level in the roof lining): it glows inside,
        # it throws no beam, so it's a cabin light (kind 4), not a running light the game aims a beam from.
        relit |= domes(name, C, U, T, lab, Fc, lampf, log)
        for pod in pods(name, P, C, M, U, T, lab, Fc, A, lampf):
            add.append(pod_lens(pod))
            U[np.unique(T[pod["faces"]].ravel()), 0] = WORK  # (its domes lit as the work lamp they are)
            log.append("  %s: LED work lamp at %s looking %s, %d domes: lens, kind 9" % (
                name, np.round(pod["centre"], 2), np.round(pod["o"], 2), len(pod["pts"])))
            if found_lamps is not None:
                found_lamps.append(dict(piece=name, pod=True, centre=pod["centre"], o=pod["o"], pts=pod["pts"],
                                        front=pod["front"]))
            found += 1
    if twosided.any():
        add.append(reversed_copy(P, N, C, M, U, T, twosided))
    if (add or relit) and not dry:
        m2 = mesh(*join((P, N, C, M, U, T), *add))
        m.clear()
        m.update(m2)
    return found, bool(add) or relit


def domes(name, C, U, T, lab, Fc, lampf, log):
    kinds_now = np.round(U[T[:, 0], 0]).astype(int)
    hit = False
    for c in np.unique(lab[lampf & (kinds_now == 5)]):
        g = (lab == c) & lampf
        ext = np.ptp(Fc[g], 0)
        if Fc[g][:, 1].mean() > 1.4 and C[T[g, 0]].min(1).mean() > 0.85 and ext[0] > 0.05 and ext[2] > 0.05 and ext[1] < 0.4 * min(ext[0], ext[2]):
            U[np.unique(T[g].ravel()), 0] = 4.0
            hit = True
            log.append("  %s: dome light at %s: cabin light (kind 4), no beam" % (name, np.round(Fc[g].mean(0), 2)))
    return hit


def pods(name, P, C, M, U, T, lab, Fc, A, lampf):
    """LED work lamps: a grid of small white lamp domes (a few mm each, at least four, a few cm apart) on a lamp
    housing. Each grid: the plane it lies in, the way it looks (away from its housing), its outline."""
    kinds = np.round(U[T[:, 0], 0]).astype(int)
    white = C[T[:, 0]].min(1) > 0.85
    small = []
    for c in np.unique(lab[lampf & white & np.isin(kinds, (0, 5))]):  # (not 4: a dash display's dots)
        f = (lab == c) & lampf
        if np.ptp(Fc[f], 0).max() < 0.02:
            small.append((c, Fc[f].mean(0)))
    if len(small) < 4:
        return []
    X = np.array([x for _, x in small])
    left = set(range(len(X)))
    out = []
    while left:
        i = left.pop()
        group, grow = {i}, [i]
        while grow:
            j = grow.pop()
            near = [k for k in left if np.linalg.norm(X[k] - X[j]) < 0.07]
            for k in near:
                left.discard(k)
                group.add(k)
                grow.append(k)
        if not 4 <= len(group) <= 24:
            continue  # (a handful of domes to a lamp; a field of them is a display or a light bar)
        G = X[sorted(group)]
        mu = G.mean(0)
        w, V = np.linalg.eigh(np.cov((G - mu).T))
        if w[1] < 1e-6:
            continue  # (in a line: a light bar or a strip, not a lamp's face)
        n = V[:, 0]
        # (it looks away from its housing: the bulk of the plain faces just round it)
        d = Fc - mu
        body = (~lampf) & (np.linalg.norm(d, axis=1) < 0.12)
        if not body.any():
            continue
        behind = (A[body, None] * Fc[body]).sum(0) / A[body].sum()
        if (mu - behind) @ n < 0:
            n = -n
        faces = np.isin(lab, [small[k][0] for k in group]) & lampf
        front = float(((Fc[faces] - mu) @ n).max())
        out.append(dict(piece=name, centre=mu, o=n, pts=G, front=front, faces=faces))
    return out


def pod_lens(pod):
    """A lens across an LED work lamp's face: the grid's outline and a margin, just in front of its domes."""
    n = pod["o"]
    mouth = pod["centre"] + n * (pod["front"] + 0.003)
    G = pod["pts"] - np.outer((pod["pts"] - pod["centre"]) @ n, n)
    mu = G.mean(0)
    # (the outline: the grid's own rectangle, 1.6 cm past its outer domes each way, as the lamp's window is)
    w, V = np.linalg.eigh(np.cov((G - mu).T))
    u, v = V[:, 2], V[:, 1]
    xu, xv = (G - mu) @ u, (G - mu) @ v
    ring = np.array([mu + u * x + v * y for x in (xu.min() - 0.016, xu.max() + 0.016) for y in (xv.min() - 0.016, xv.max() + 0.016)])
    ring = ring + np.outer(np.full(len(ring), (mouth - pod["centre"]) @ n), n)
    return lens(mouth, n, ring, np.array([1.0, 1.0, 1.0]), WORK)


def fix_known(name, P, N, C, M, U, T, lab, Fc, Gu, A, lampf, lamps, dry, m, log):
    """The near pack's lamps, in a lighter mesh of the same piece: whatever of its faces make the lamp (within its
    mouth's reach, behind it) two-sided, and the same lens across its mouth."""
    add = []
    twosided = np.zeros(len(T), bool)
    kinds = np.round(U[T[:, 0], 0]).astype(int)
    for L in lamps:
        if L.get("pod"):
            add.append(pod_lens(L))
            span = np.linalg.norm(L["pts"] - L["centre"], axis=1).max() + 0.02
            near = lampf & (np.linalg.norm(Fc - L["centre"], axis=1) < span) & (C[T[:, 0]].min(1) > 0.85) & np.isin(kinds, (5,))
            U[np.unique(T[near].ravel()), 0] = WORK
            log.append("  %s: LED work lamp at %s (from the near pack): lens, kind 9" % (name, np.round(L["centre"], 2)))
            continue
        d = Fc - L["mouth"]
        along = d @ L["o"]
        off = np.linalg.norm(d - np.outer(along, L["o"]), axis=1)
        near = (off < L["rad"] * 1.15) & (along > -L["depth"] - 0.06) & (along < 0.015)
        if not near.any():
            continue
        twosided |= near & ((Gu @ L["o"]) < 0)
        if L["lens"]:
            add.append(lens(L["mouth"] + L["o"] * 0.003, L["o"], L["ring"], L["colour"], L["kind"]))
        log.append("  %s: lamp at %s (from the near pack): %d faces two-sided%s" % (
            name, np.round(L["mouth"], 2), int((near & ((Gu @ L["o"]) < 0)).sum()), ", lens kind %d" % L["kind"] if L["lens"] else ""))
    relit = domes(name, C, U, T, lab, Fc, lampf, log) if POD_MODE else False
    if twosided.any():
        add.append(reversed_copy(P, N, C, M, U, T, twosided))
    if (add or relit) and not dry:
        m2 = mesh(*join((P, N, C, M, U, T), *add))
        m.clear()
        m.update(m2)
    return len(lamps), bool(add) or relit


def work9(name, m, pods_found, log):
    """Packs swept before the work-light kind: each LED work lamp's domes and lens (white lamp faces, kind 0, on the
    lamp's face within its reach) from kind 0 to 9, the game's work light (switched with the high beams)."""
    P, N, C, M, U, T = arrays(m)
    if len(T) == 0:
        return False
    Fc = P[T].mean(1)
    kinds = np.round(U[T[:, 0], 0]).astype(int)
    cand = (M[T[:, 0]] == LAMP) & (kinds == 0) & (C[T[:, 0]].min(1) > 0.85)
    hit = np.zeros(len(T), bool)
    for L in pods_found:
        d = Fc - L["centre"]
        along = d @ L["o"]
        off = np.linalg.norm(d - np.outer(along, L["o"]), axis=1)
        span = np.linalg.norm(L["pts"] - L["centre"], axis=1).max() + 0.03
        h = cand & (off < span) & (along > -0.02) & (along < L["front"] + 0.006)
        if h.any():
            hit |= h
            log.append("  %s: LED work lamp at %s: %d faces to kind 9" % (name, np.round(L["centre"], 2), int(h.sum())))
    if not hit.any():
        return False
    U = U.copy()
    U[np.unique(T[hit].ravel()), 0] = WORK
    m2 = mesh(P, N, C, M, U, T)
    m.clear()
    m.update(m2)
    return True


def light_targets(name, lamps, light_names):
    """Which near pieces' lamps go in a light-pack mesh: lpN:<piece> holds that piece's, a level's body the rest."""
    if ":" in name:
        return [L for L in lamps if L["piece"] == name.split(":", 1)[1]]
    level = {"body": 1, "glass": 1, "mid": 2, "far": 3}.get(name)
    if level is None or name == "glass":
        return []
    cut = {n.split(":", 1)[1] for n in light_names if n.startswith("lp%d:" % level)}
    return [L for L in lamps if L["piece"] not in cut]


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("packs")
    ap.add_argument("slugs", nargs="+")
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--pods", action="store_true", help="also the LED work lamps (the working machines)")
    ap.add_argument("--work9", action="store_true", help="packs swept already: their LED work lamps to kind 9")
    a = ap.parse_args(argv)
    global POD_MODE
    POD_MODE = a.pods
    if a.work9:
        return main_work9(a)
    for slug in a.slugs:
        total = 0
        found = []
        for suffix in (".near.carpack", ".carpack"):
            path = os.path.join(a.packs, slug, slug + suffix)
            if not os.path.exists(path):
                continue
            meshes = read_pack(path)
            names = [n for n, _ in meshes]
            log, changed = [], False
            for name, m in meshes:
                if name.startswith("wheel") or name.startswith("brake") or name.startswith("glass") or len(m["T"]) == 0:
                    continue
                if suffix == ".near.carpack":
                    n, ch = fix_mesh(name, m, a.dry, log, found_lamps=found)
                    total += n
                else:
                    if name in ("far",):
                        continue  # (past ~40 m a lamp is a point: the far body keeps its own)
                    mine = light_targets(name, found, names)
                    if not mine and not POD_MODE:
                        continue
                    n, ch = fix_mesh(name, m, a.dry, log, lamps=mine)
                changed |= ch
            print("%s%s: %d lamp units" % (slug, suffix, sum(1 for x in log)))
            for line in log:
                print(line)
            if changed and not a.dry:
                write_pack(path, meshes)
        print("%s: %d lamp units in all" % (slug, total))


def main_work9(a):
    for slug in a.slugs:
        near = os.path.join(a.packs, slug, slug + ".near.carpack")
        if not os.path.exists(near):
            continue
        meshes = read_pack(near)
        found = []
        for name, m in meshes:
            if name.startswith(("wheel", "brake", "glass")) or len(m["T"]) == 0:
                continue
            P, N, C, M, U, T = arrays(m)
            lab, _, _ = pieces_of(m)
            Fc = P[T].mean(1)
            A = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1) / 2
            lampf = M[T[:, 0]] == LAMP
            found += pods(name, P, C, M, U, T, lab, Fc, A, lampf)
        for suffix in (".near.carpack", ".carpack"):
            path = os.path.join(a.packs, slug, slug + suffix)
            ms = meshes if suffix == ".near.carpack" else read_pack(path)
            log, changed = [], False
            for name, m in ms:
                if name.startswith(("wheel", "brake", "glass")):
                    continue
                changed |= work9(name, m, found, log)
            print("%s%s: %d work lamps found, %d meshes changed" % (slug, suffix, len(found), len(log)))
            for line in log:
                print(line)
            if changed and not a.dry:
                write_pack(path, ms)


if __name__ == "__main__":
    main(sys.argv[1:])
