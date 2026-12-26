"""The Falke One's door cards, dressed like a real supercar's (round 2): the model's broad flat painted and black
bands become a carbon lower, a suede insert and the leather shoulder, with welts and stitched seams between them.

    dress(part, side, C)    part: the door's Part (its chunks in the car's frame, door shut); side +1 left, -1 right;
                            C: the cabin's colours (supercab.FALKE)

Only the door card's own flat face changes (its inward-facing surface within 8 mm of the card in each 2 cm cell):
the pull, the switches, the speaker ring and the ambient light strip stay as modelled.
"""
import numpy as np
from kit import Part
from eracab import line, stitch, in_

CARBON, SUEDE, LEATHER = 11, 3, 1
Y_SHOULDER, Y_INSERT = .665, .505      # where the leather shoulder ends and where the carbon lower begins
X_CARD = .80                           # the card lies inboard of this (|x|)


def _card(P, N, M, side):
    ax = side * P[:, 0]
    inner = (side * N[:, 0] < -.1) & (ax < X_CARD) & (P[:, 1] > .25) & (P[:, 1] < .92) & ((M == 0) | (M == 11))
    key = np.round(P[:, 1] / .02).astype(int) * 100000 + np.round(P[:, 2] / .02).astype(int)
    surf = {}
    for k, a in zip(key[inner], ax[inner]):
        if a > surf.get(k, -9): surf[k] = a
    flat = inner & np.array([ax[i] > surf.get(key[i], 9) - .040 for i in range(len(P))])
    return flat, surf, inner


def _surf_at(surf, y, z):
    return surf.get(int(round(y / .02)) * 100000 + int(round(z / .02)))


def _cut(tris, Mk, yc):
    """Splits every triangle that crosses the plane y = yc into three on its two sides (attributes interpolated)."""
    y = tris[:, :, 1] - yc
    side = y >= 0
    cross = side.any(1) & ~side.all(1)
    out, outM = [tris[~cross]], [Mk[~cross]]
    for t, m in zip(tris[cross], Mk[cross]):
        s = t[:, 1] >= yc
        lone = int(np.nonzero(s if s.sum() == 1 else ~s)[0][0])
        a, b, c = t[lone], t[(lone + 1) % 3], t[(lone + 2) % 3]
        ab = a + (b - a) * ((yc - a[1]) / (b[1] - a[1])); ac = a + (c - a) * ((yc - a[1]) / (c[1] - a[1]))
        out.append(np.array([[a, ab, ac], [ab, b, c], [ab, c, ac]])); outM.append(np.full(3, m))
    return np.concatenate(out, 0), np.concatenate(outM)


def dress(part, side, C):
    P, N, Co, M, U, T = part.ch[0]
    flat, surf, inner = _card(P, N, M, side)
    y = P[:, 1]
    # the model's flat teal stripes on the card go too, standing proud or not: the light strip and the stitching
    # carry the accent colour now
    teal = (side * N[:, 0] < -.3) & (side * P[:, 0] < X_CARD) & (y > .25) & (y < .92) & (M == 0) & (Co[:, 1] > .35) & (Co[:, 0] < .3)
    flat = flat | teal
    # By triangle, not by vertex (a vertex shared across a join coloured its neighbours half and half: a saw-tooth
    # along every band): a card triangle (most of its corners on the flat card) takes its band by its middle's
    # height, on corners of its own.
    tf = (inner[T].sum(1) >= 2) & (flat[T].sum(1) >= 1)
    sel = np.nonzero(tf)[0]
    # The card's triangles are long strips across the joins: cut them along each join first (a triangle coloured
    # by its middle left a saw-tooth edge), then colour each piece by its band, on corners of its own.
    Mk = M[T[sel, 0]]
    tris = np.concatenate([P[T[sel]], N[T[sel]], Co[T[sel]], U[T[sel]]], 2)   # (n, 3, 11): position, normal, colour, uv
    for yc in (Y_INSERT, Y_SHOULDER):
        tris, Mk = _cut(tris, Mk, yc)
    ty = tris[:, :, 1].mean(1)
    band = np.where(ty < Y_INSERT, 1, np.where(ty < Y_SHOULDER, 2, 0))
    keep = np.ones(len(T), bool); keep[sel] = False
    n0 = len(P); k = len(tris)
    V = tris.reshape(-1, tris.shape[2])
    P = np.r_[P, V[:, 0:3]]; N = np.r_[N, V[:, 3:6]]; Co = np.r_[Co, V[:, 6:9]]; U = np.r_[U, V[:, 9:11]]; M = np.r_[M, np.repeat(Mk, 3)]
    T = np.r_[T[keep], n0 + np.arange(3 * k).reshape(-1, 3)]
    vb = np.r_[np.zeros(n0, int), np.repeat(band, 3)]
    teal_new = np.r_[np.zeros(n0, bool), (V[:, 7] > .35) & (V[:, 6] < .3)]
    vb[(vb == 0) & teal_new] = 3          # a teal stripe up in the shoulder: leather like it
    for b, code, col in ((1, CARBON, (.16, .16, .17)), (2, SUEDE, C["suede"]), (3, LEATHER, C["lea"])):
        v = vb == b
        Co[v] = col; M[v] = 0; U[v, 0] = code; U[v, 1] = -1.
    zf = V[:, 2]
    part.ch[0] = (P, N, Co, M, U, T)
    # welts along the joins and the seams beside them: the card reads as sewn panels, not painted bands
    zs = np.arange(zf.min() + .02, zf.max() - .02, .004)
    extra = Part('door_card_trim')
    for yj, dy in ((Y_SHOULDER, .006), (Y_INSERT, .006)):
        run = []
        for z in list(zs) + [None]:
            a = _surf_at(surf, yj, z) if z is not None else None
            if a is None:
                if len(run) > 8:
                    R = np.array(run); nrm = np.array([-side, 0., 0.])
                    line(extra, R + nrm * .0015, .0028, in_((.06, .06, .065), .25), n=8)      # the welt (piping) over the join
                    for d in (dy, -dy):
                        stitch(extra, R + np.array([0, d, 0]) + nrm * .0012, nrm, col=C["thread"])   # (0.4 mm in fought the card: ragged dashes)
                run = []
                continue
            run.append((side * a, yj, z))
    part.ch += extra.ch
    return int(len(tris))


def frit(glass, width=.055, centre=(0., .60, .30)):
    """The black ceramic band round a windscreen's edge (a real one has it: it hides the bonding and gives the glass
    its frame from the seat). A strip from the glass's open edge inward, 1.5 mm inside it facing the cabin and 1.5 mm
    outside facing out (seen through the glass from the street). Returns a Part."""
    P, N, C, M, U, T = glass
    from collections import defaultdict
    cnt = defaultdict(list)
    for t, tri in enumerate(T):
        for a, b in ((tri[0], tri[1]), (tri[1], tri[2]), (tri[2], tri[0])):
            cnt[(min(a, b), max(a, b))].append((t, a, b))
    edges = [v[0] for v in cnt.values() if len(v) == 1]
    dirs = np.zeros((len(P), 3)); have = np.zeros(len(P), bool)
    for t, a, b in edges:
        c = [v for v in T[t] if v != a and v != b][0]
        e = P[b] - P[a]; e /= np.linalg.norm(e) + 1e-12
        d = P[c] - P[a]; d -= e * d.dot(e); d /= np.linalg.norm(d) + 1e-12   # into the glass, across the edge
        dirs[a] += d; dirs[b] += d; have[a] = have[b] = True
    dirs[have] /= np.linalg.norm(dirs[have], axis=1, keepdims=True) + 1e-12
    out = np.sign(((P - np.asarray(centre)) * N).sum(1, keepdims=True)) * N   # the glass normal pointing out of the cabin
    part = Part('frit')
    blk = (.025, .025, .027)
    for s, lab in ((-1, 'in'), (1, 'out')):
        Q, Nq, Tq = [], [], []
        for t, a, b in edges:
            k = len(Q)
            pa, pb = P[a] + out[a] * .0015 * s, P[b] + out[b] * .0015 * s
            qa, qb = pa + dirs[a] * width, pb + dirs[b] * width
            Q += [pa, pb, qb, qa]; Nq += [out[a] * s, out[b] * s, out[b] * s, out[a] * s]
            # wound to face along out * s
            f = np.cross(pb - pa, qa - pa).dot(out[a] * s) > 0
            Tq += [(k, k + 1, k + 2), (k, k + 2, k + 3)] if f else [(k, k + 2, k + 1), (k, k + 3, k + 2)]
        Q = np.array(Q); n = len(Q)
        Uq = np.zeros((n, 2)); Uq[:, 1] = -1. if s < 0 else 0.
        part.ch.append((Q, np.array(Nq), np.tile(blk, (n, 1)), np.zeros(n, int), Uq, np.array(Tq)))
    return part
