"""Clipping checks for the moving parts and the people inside, on the one-offs' near packs.

    python check_swing.py [ids...]

Doors, hood and trunk: each is swung on its hinge (the pack's .json) from shut to fully open in 12 steps
and must not pass into the body, the glass or the other panels. A point of the moving part counts as inside
when it lies behind every surface point of the rest within 3 cm (against their normals), by more than CLIP_MM. Points already behind it when shut (seals, hinges, latches that
are meant to touch) are left out, and so is everything within 6 cm of the hinge line.

People: a seated adult (a hip block, a torso, a head 0.11 m round, the eye 0.68 m over the hips) at the driver's
hips and in the rear seat, if there is one, must keep the head 2 cm clear of the roof and glass and the torso
clear of the steering wheel.

Needs numpy and scipy. Packs are RLCARPK3, read with pack.read.
"""
import glob, json, math, os, sys
import numpy as np
from scipy.spatial import cKDTree

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "../../..")
sys.path.insert(0, HERE)
import pack

CLIP_MM = 8.0
LID_MM = 4.0   # a shut lid may rest on a seal, a grille top or a lamp's rim by this much, as real panels touch their stops
LID_OK = {("corner-kid", "hood"): "the headlamps sit in cut-outs in the hood's nose and stay with the body; the hood swings clear of them"}
STEPS = 12


def rot(axis, deg):
    a = np.asarray(axis, float); a /= np.linalg.norm(a); t = math.radians(deg); c, s = math.cos(t), math.sin(t); x, y, z = a
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def depth(tree, N, P, k=12):
    """How far each point lies inside the shells around it (m, 0 when clear). A point is inside when it lies behind
    every surface point within 3 cm (a sheet has its paint side and its back, so a point beside or above a thin
    panel is in front of one of them) and there are enough of them to make a surface; the depth is its distance
    behind the nearest of them."""
    d, i = tree.query(P, k=k, distance_upper_bound=.03)
    ok = np.isfinite(d); out = np.zeros(len(P))
    ii = np.where(ok, i, 0); v = P[:, None, :] - tree.data[ii]; dn = np.einsum("ijk,ijk->ij", v, N[ii])
    dn = np.where(ok, dn, -np.inf); behind = np.all(dn < 0, axis=1) & (ok.sum(1) >= 6)   # a few stray points (a trim end, a bolt) make no shell
    out[behind] = -dn[behind, 0]
    return out


def swing(parts, F):
    """[(part, worst mm, at degrees, or % of the way for a sliding door)] for every hinged piece."""
    res = []
    for name, h in F["hinges"].items():
        if name == "steering": continue
        mine = [k for k in parts if k == name or k == name + "_left" or k in ("glass_" + name, "glass_" + name + "_left")]
        if not mine: continue
        P = np.concatenate([parts[k][0] for k in mine])[::3]
        rest = [k for k in parts if k not in mine and not k.startswith(("wheel", "brake", "steering")) and not k.endswith("_right")]
        Q = np.concatenate([parts[k][0] for k in rest]); NQ = np.concatenate([parts[k][1] for k in rest])
        piv = np.array(h["pivot"], float); ax = np.array(h["axis"], float); ax /= np.linalg.norm(ax)
        off = Q - piv; near_axis = np.linalg.norm(off - np.outer(off @ ax, ax), axis=1) < .06
        Q, NQ = Q[~near_axis], NQ[~near_axis]
        oP = P - piv; P = P[np.linalg.norm(oP - np.outer(oP @ ax, ax), axis=1) >= .06]   # the hinge's own knuckle zone, both sides
        tree = cKDTree(Q)
        base = depth(tree, NQ, P) * 1000 > CLIP_MM * .5     # touching when shut: seals, latches
        worst, at = 0.0, 0.0
        for k in range(1, STEPS + 1):
            a = h["openDegrees"] * k / STEPS; R = rot(ax, a); Pk = (P - piv) @ R.T + piv
            if "slide" in h: t = k / STEPS; a = t * 100; Pk = P + np.array(h["slide"]) * (min(1., t * 3), 1., max(0., (t - .2) / .8))   # a sliding door: out, then back
            dd = depth(tree, NQ, Pk)[~base] * 1000
            if len(dd) and dd.max() > worst: worst, at = float(dd.max()), a
        res.append((name, worst, at))
    return res


def people(parts, F):
    """[(seat, head clearance mm, torso into the wheel mm)]."""
    Q = np.concatenate([parts[k][0] for k in parts if k in ("body", "glass") or k.startswith(("glass_door", "door_")) and k.endswith("_left")])
    tree = cKDTree(Q); out = []
    seats = [("driver", np.array(F["driverHips"], float))]
    for k, h in [("rear", F.get("rearSeat"))]:
        if h: seats.append((k, np.array(h, float)))
    sw = parts.get("steering")
    for nm, hip in seats:
        head = hip + (0, .68, -.08)
        d, _ = tree.query(head); clear = (d - .11) * 1000
        torso = np.array([hip + (dx, dy, -.10 + .03 * dy) for dx in (-.16, 0, .16) for dy in np.linspace(.15, .55, 5)])
        into = 0.0
        if nm == "driver" and sw is not None:
            ds, _ = cKDTree(sw[0]).query(torso); into = max(0.0, (.10 - ds.min()) * 1000)
        out.append((nm, clear, into))
    return out


def lids(parts, F, detail=False):
    """[(lid, mm)] for each shut hood or trunk that something pokes into or through. Per 2 cm cell of the lid's
    plan, the lid's underside (its faces looking down) and its top (faces looking up) bound the lid; no other
    part may reach above the underside there. Cells within 6 cm of the lid's edge (the rolled hem, where the
    body's shut faces meet it) are left out, and so are vertical lips, which have no underside. The swing test
    moves the lid; this one looks at what is under it while it is shut."""
    out = []; hits = []
    for k, h in F["hinges"].items():
        if k not in ("hood", "trunk") or k not in parts or abs(h["axis"][0]) < .5: continue
        L, N = parts[k][0], parts[k][1]; g = lambda P: np.floor(P[:, [0, 2]] / .02).astype(int)
        lo, hi, cov = {}, {}, set()
        for c_, y, ny in zip(map(tuple, g(L)), L[:, 1], N[:, 1]):
            cov.add(c_)
            if ny < -.3: lo[c_] = min(lo.get(c_, 9.), y)
        for c_, y, ny in zip(map(tuple, g(L)), L[:, 1], N[:, 1]):   # the lid's top skin: the first upward face within 12 cm of its underside (not trim standing on it)
            if ny > .3 and c_ in lo and y < lo[c_] + .12: hi[c_] = max(hi.get(c_, -9.), y)
        inner = {c_ for c_ in lo if c_ in hi and lo[c_] < hi[c_] and all((c_[0] + a, c_[1] + b) in cov for a in (-3, 0, 3) for b in (-3, 0, 3))}
        worst = 0.
        for n, v in parts.items():
            if n == k or n.startswith(("wheel", "brake", "steering", "glass_door")): continue
            P = v[0]
            for i_, (c_, y) in enumerate(zip(map(tuple, g(P)), P[:, 1])):
                if c_ in inner and lo[c_] + .002 < y < hi[c_]:
                    worst = max(worst, (y - lo[c_]) * 1000)
                    if detail: hits.append(((y - lo[c_]) * 1000, k, n, P[i_].round(3), v[2][i_].round(2)))
        if worst > LID_MM and (F.get("id"), k) not in LID_OK: out.append((k + " poked", worst))
    if detail: return out, sorted(hits, key=lambda t: -t[0])
    return out


def mirror(parts):
    """[(part, mm)] for each left moving piece whose right twin is not its mirror image (bounding boxes more than 15 mm apart):
    a fit that reshaped one side only, or squashed a window down into its door."""
    out = []
    for k in parts:
        r = k[:-5] + "_right"
        if k.endswith("_left") and r in parts:
            L, R = parts[k][0], parts[r][0] * (-1, 1, 1); d = max(np.abs(L.min(0) - R.min(0)).max(), np.abs(L.max(0) - R.max(0)).max()) * 1000
            if d > 15: out.append((k[:-5] + " left/right differ", d))
    return out


def main(ids):
    built = {}
    for j in glob.glob(os.path.join(ROOT, "assets/cars/*/*.json")):
        F = json.load(open(j))
        if "id" in F and "hinges" in F: built[F["id"]] = (F, j[:-5])
    bad = 0
    for i in ids or sorted(built):
        F, base = built[i]; parts = pack.read(base + ".near.carpack")
        sw = swing(parts, F); pp = people(parts, F)
        mi = mirror(parts) + lids(parts, F); fail = [s for s in sw if s[1] > CLIP_MM] + [p for p in pp if p[1] < 20 or p[2] > 0] + mi
        bad += bool(fail)
        print("%-40s %s  " % (F["slug"], "FAIL" if fail else "ok  ") + ", ".join("%s %.0f mm@%.0f" % s for s in sw) + "; " + ", ".join("%s head %.0f mm, wheel %.0f mm" % p for p in pp) + "".join("; %s %.0f mm" % m for m in mi), flush=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
