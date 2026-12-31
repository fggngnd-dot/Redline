"""A casino dealer, made from one of the street's people: their own sculpted body, face, hair and clothes, dressed for the tables.

    python3 tools/characters/sculpt/dealer.py <assets>/characters omar dealer_m

Reads <who>/<who>.body (a street person in a collared shirt, trousers and lace-ups) and writes <name>/<name>.body and .char
beside it. Nothing is sculpted again: the shirt is dyed white, the trousers and shoes black, anything carried (a bag) is left
behind, and two pieces are added, cut from the shirt itself so they sit on this body as the shirt does:

    a black waistcoat  the shirt's own torso, eased 5 mm out, with a V at the front, armholes and pointed fronts at the waistband,
                       lined inside, three buttons;
    a bow tie          black satin, at the collar's front.

Needs numpy and scipy only (no Blender). The face, scalp and kit maps are the street person's own, named from the .char.
"""
import os
import struct
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

REC = np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("c", "<f4", 3), ("loose", "<f4"), ("b", "u1", 4), ("w", "<f4", 4)])
WHITE, BLACK, SATIN = (0.95, 0.95, 0.93), (0.035, 0.035, 0.04), (0.02, 0.02, 0.022)
LEATHER, BRASS = (0.03, 0.022, 0.018), (0.55, 0.47, 0.30)


def read(path):
    d = open(path, "rb").read()
    assert d[:4] == b"RLB2", path + " is not a body pack"
    nb, nv, nt, npart, ns = struct.unpack_from("<5I", d, 4)
    o = 24 + nb * 48
    parts = []
    for _ in range(npart):
        v0, nn, t0, ntt = struct.unpack_from("<4I", d, o + 32)
        parts.append([d[o:o + 32].rstrip(b"\0").decode(), v0, nn, t0, ntt]); o += 48
    vs = np.frombuffer(d, REC, nv, o).copy(); o += nv * REC.itemsize
    ts = np.frombuffer(d, "<u4", nt * 3, o).reshape(nt, 3).copy(); o += nt * 12
    return dict(nb=nb, ns=ns, bones=d[24:24 + nb * 48], parts=parts, vs=vs, ts=ts, rest=d[o:])


def write(path, B):
    with open(path, "wb") as f:
        f.write(b"RLB2" + struct.pack("<5I", B["nb"], len(B["vs"]), len(B["ts"]), len(B["parts"]), B["ns"])); f.write(B["bones"])
        for nm, v0, nn, t0, ntt in B["parts"]: f.write(nm.encode().ljust(32, b"\0") + struct.pack("<4I", v0, nn, t0, ntt))
        f.write(B["vs"].tobytes()); f.write(B["ts"].astype("<u4").tobytes()); f.write(B["rest"])


def normals(P, T):
    N = np.zeros_like(P); fn = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    for k in range(3): np.add.at(N, T[:, k], fn)
    return N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)


def smooth(v, a, b):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def rim(T):
    e = np.sort(np.vstack([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), 1); u, n = np.unique(e, axis=0, return_counts=True)
    return u[n == 1]


def evened(P, T, passes=60):
    """The cut edges (neck, armholes, hem) drawn into clean curves: a Taubin smoothing of the rim alone, carried a little way in."""
    u = rim(T); r = np.unique(u); at = np.full(len(P), -1); at[r] = np.arange(len(r)); a, b = at[u].T; Q = P[r].astype(float); was = Q.copy()
    deg = np.maximum(np.bincount(a, minlength=len(r)) + np.bincount(b, minlength=len(r)), 1)[:, None]
    for _ in range(passes):
        for f in (0.6, -0.62): S = np.zeros_like(Q); np.add.at(S, a, Q[b]); np.add.at(S, b, Q[a]); Q = Q + f * (S / deg - Q)
    d, i = cKDTree(was).query(P, k=4); w = 1 / (d + 1.0) ** 2; w /= w.sum(1, keepdims=True); t = np.clip(1 - d[:, 0] / 18.0, 0, 1)
    return P + ((Q - was)[i] * w[..., None]).sum(1) * (t * t * (3 - 2 * t))[:, None]


def waistcoat(shirt, T, trousers, waist):
    """The shirt's torso, eased out: what a waistcoat covers of it, kept whole triangles only, edges evened."""
    P = shirt["p"].astype(float); x, y, z = P[:, 0], P[:, 1], P[:, 2]; ax = np.abs(x)
    arm = ax > np.interp(y, [960, 1010, 1300, 1490], [240, 180, 170, 132])                        # the armholes: round the shoulder seam to the armpit
    neck = (y > 1515) | ((z > 0) & (y > 1232 + 3.9 * ax))                                # high at the back, a deep V at the front
    hem = y < waist - 20 - (z > 20) * 30 * np.clip(1 - np.abs(ax - 36) / 62, 0, 1)                # to the belt's middle, level at the back, two points over it in front
    keep = ~(arm | neck | hem); t = T[keep[T].all(1)]
    used = np.unique(t); m = np.full(len(P), -1); m[used] = np.arange(len(used)); t = m[t]
    V = shirt[used].copy(); out = 5.0 + 2.5 * smooth(V["p"][:, 2], 60, 110) * smooth(-np.abs(V["p"][:, 0]), -40, -10)      # over the shirt's buttons a little more
    q = V["p"] + V["n"] * out[:, None]
    near = cKDTree(trousers["p"]); d, i = near.query(q); over = np.einsum("ij,ij->i", trousers["p"][i] - q, V["n"])      # where the trousers come up over the tucked shirt: out over them
    q = q + V["n"] * (np.clip(over + 6.5, 0, None) * smooth(-q[:, 1], -(waist + 66), -(waist + 16)))[:, None]   # (and the belt on them)
    q = evened(q, t); V["p"] = q; V["n"] = normals(q, t)
    V["c"] = BLACK; V["loose"] = 0
    inner = V.copy(); inner["p"] = V["p"] - V["n"] * 1.6; inner["n"] = -V["n"]; inner["c"] = np.array(BLACK) * 0.7      # its lining, seen at the armholes and the V
    return np.concatenate([V, inner]), np.vstack([t, t[:, ::-1] + len(V)])


def pieces_of(n, T):
    e = np.vstack([T[:, [0, 1]], T[:, [1, 2]]])
    return connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(n, n)), directed=False)[1]


def sleeves(S, T):
    """Each sleeve's points, its line down the arm (centre, direction, how far along) and which side of it faces the body."""
    lab = pieces_of(len(S), T); out = []
    for sgn in (1, -1):
        m = np.zeros(len(S), bool)
        for k in np.unique(lab):
            q = S["p"][lab == k]
            if len(q) > 200 and (q[:, 0] * sgn).min() > 120: m |= lab == k
        q = S["p"][m].astype(float); c = q.mean(0); u = np.linalg.svd(q - c)[2][0]; u = u if u[0] * sgn > 0 else -u
        w = np.cross(u, (0, 0, 1)); w = w if w[0] * sgn < 0 else -w                                # towards the body (and down)
        out.append((m, c, u, (S["p"].astype(float) - c) @ u, w))
    return out


def fit_sleeves(S, T):
    """The sleeves made to follow the arm, as a pressed shirt's do. As sculpted, the inside of each sleeve, down to the elbow, is half
    tied to the chest, back and even the thigh beside it: when the arms come down the inner half stays behind, the sleeve balloons
    and its stretched cloth shines pale. Each point under the arm now moves as the top of the sleeve moves at the same place along
    it, and the upper sleeve is taken in where it stands far off the arm."""
    for m, c, u, t, w in sleeves(S, T):
        P = S["p"].astype(float); r = P - c - t[:, None] * u; under = (r @ w > -8) & m; top = (r @ w < -8) & m
        key = lambda i: np.stack([t[i], P[i, 2] * 0.5], -1)                                      # noqa: E731
        ti = np.flatnonzero(top); j = ti[cKDTree(key(ti)).query(key(np.flatnonzero(under)))[1]]
        S["b"][under], S["w"][under] = S["b"][j], S["w"][j]
        rad = np.linalg.norm(r, axis=1); lo = t[m].min()
        take = m & (rad > 50) & (t > lo + 40) & (t < 20)
        k = (1 - 0.45 * smooth(t, lo + 40, lo + 90) * (1 - smooth(t, -40, 20)))[take]          # half of what stands past 5 cm
        P[take] = c + t[take, None] * u + r[take] * ((50 + (rad[take] - 50) * k) / rad[take])[:, None]
        S["p"] = P


def cuffs(S, T):
    """A cuff at each wrist: the last 3 cm of the sleeve, doubled 2 mm out, lined, with a button on the outer side."""
    got = []
    for m, c, u, t, w in sleeves(S, T):
        end = m & (t > t[m].max() - 30); tt = T[end[T].all(1)]
        used = np.unique(tt); at = np.full(len(S), -1); at[used] = np.arange(len(used)); tt = at[tt]
        V = S[used].copy(); V["p"] = V["p"] + V["n"] * 2.2; V["p"] = evened(V["p"].astype(float), tt); V["n"] = normals(V["p"].astype(float), tt)
        inner = V.copy(); inner["p"] = V["p"] - V["n"] * 1.4; inner["n"] = -V["n"]
        q = V["p"].astype(float); r = q - c - ((q - c) @ u)[:, None] * u; k = np.argmin(r @ w); bc = q[k] + V["n"][k] * 1.0   # its outer side
        got.append((np.concatenate([V, inner]), np.vstack([tt, tt[:, ::-1] + len(V)]), bc, V))
    return got


def tuck(S, T, trousers, waist):
    """The shirt tucked in: below the waistband it goes in behind the trousers, just above it it is drawn in to meet them."""
    lab = pieces_of(len(S), T); body = np.zeros(len(S), bool)
    for k in np.unique(lab):
        q = S["p"][lab == k]
        if len(q) > 200 and np.abs(q[:, 0]).min() < 50: body |= lab == k
    P = S["p"].astype(float); d, i = cKDTree(trousers["p"]).query(P); tn = trousers["n"][i].astype(float)
    out = ((P - trousers["p"][i]) * tn).sum(1); f = smooth(-P[:, 1], -(waist + 41), -(waist + 4)) * body
    S["p"] = P - tn * (np.clip(out + 4.0, 0, None) * f)[:, None]


def belt(trousers, waist):
    """A plain leather belt round the waistband, 3 cm deep, with a brass buckle in front: a band drawn round the trousers' outside
    (at each of 120 bearings, the farthest the waistband stands out there), 3 mm off them."""
    p = trousers["p"].astype(float); band = (p[:, 1] > waist - 48) & (p[:, 1] < waist + 2); q = p[band]
    bear = np.arctan2(q[:, 0], q[:, 2]); a = np.linspace(-np.pi, np.pi, 120, endpoint=False); ys = np.linspace(waist - 37, waist - 7, 4)
    rad = np.hypot(q[:, 0], q[:, 2]); R = np.zeros((len(a), len(ys)))
    for i, b in enumerate(a):
        near = np.abs((bear - b + np.pi) % (2 * np.pi) - np.pi) < 0.09
        for k, y in enumerate(ys):
            m = near & (np.abs(q[:, 1] - y) < 14); R[i, k] = rad[m].max() if m.any() else rad[near].max()
    for _ in range(3): R = (np.roll(R, 1, 0) + 2 * R + np.roll(R, -1, 0)) / 4                    # no kinks
    R = np.repeat(R.mean(1, keepdims=True), len(ys), 1) * 0.5 + R * 0.5 + 3.0                  # a belt is straight up and down
    A, Y = np.meshgrid(a, ys, indexing="ij"); P = np.stack([np.sin(A) * R, Y, np.cos(A) * R], -1).reshape(-1, 3)
    n, h = len(a), len(ys); idx = np.arange(n * h).reshape(n, h); nx = np.roll(idx, -1, 0)
    T = np.vstack([np.stack([idx[:, :-1], nx[:, :-1], nx[:, 1:]], -1).reshape(-1, 3), np.stack([idx[:, :-1], nx[:, 1:], idx[:, 1:]], -1).reshape(-1, 3)])
    if np.mean(np.einsum("ij,ij->i", normals(P, T), P * [1, 0, 1])) < 0: T = T[:, ::-1]
    i = cKDTree(p).query(P)[1]; V = np.zeros(len(P), REC); V["p"] = P; V["n"] = normals(P, T); V["uv"] = 1; V["c"] = LEATHER
    V["b"], V["w"] = trousers["b"][i], trousers["w"][i]
    inner = V.copy(); inner["p"] = P * [0.985, 1, 0.985]; inner["n"] = -V["n"]
    bc = np.array([0.0, ys.mean(), R[np.argmin(np.abs(a)), :].mean() + 1.0])
    return (np.concatenate([V, inner]), np.vstack([T, T[:, ::-1] + len(V)])), bc, V


def buckle(centre, like):
    """A flat rounded-rectangle frame, 40 x 32 mm."""
    a = np.linspace(0, 2 * np.pi, 48, endpoint=False); rr = lambda W, H, R: np.stack([np.clip(np.cos(a) * 9, -1, 1) * (W - R) + np.cos(a) * R,  # noqa: E731
                                                                                         np.clip(np.sin(a) * 9, -1, 1) * (H - R) + np.sin(a) * R], -1)
    o, i = rr(20, 16, 5), rr(14, 10, 3); n = len(a); P = []
    for ring, z in ((o, 0), (i, 0), (o, 3.5), (i, 3.5)): P.append(np.c_[ring, np.full(n, z)])
    P = np.vstack(P); k = np.arange(n); j = (k + 1) % n
    quad = lambda A, B: np.vstack([np.stack([A + k, A + j, B + j], -1), np.stack([A + k, B + j, B + k], -1)])          # noqa: E731
    T = np.vstack([quad(2 * n, 3 * n), quad(3 * n, n), quad(n, 0), quad(0, 2 * n)])
    return solid(P + centre, T, like, BRASS)


def ball(centre, r, like, n=10, colour=BLACK):
    """A small button: a flattened ball."""
    th, ph = np.meshgrid(np.linspace(0, np.pi, n), np.linspace(0, 2 * np.pi, 2 * n, endpoint=False), indexing="ij")
    P = np.stack([np.sin(th) * np.cos(ph) * r, np.sin(th) * np.sin(ph) * r, np.cos(th) * r * 0.45], -1).reshape(-1, 3) + centre
    i = np.arange(n - 1)[:, None] * 2 * n + np.arange(2 * n)[None]; j = (i % (2 * n) + 1) % (2 * n) + i // (2 * n) * 2 * n
    T = np.vstack([np.stack([i, i + 2 * n, j], -1).reshape(-1, 3), np.stack([j, i + 2 * n, j + 2 * n], -1).reshape(-1, 3)])
    return solid(P, T, like, colour)


def bow(centre, like):
    """A bow tie: two wings pinched to a knot, 11 cm across, full at the ends; and the knot itself."""
    xs = np.linspace(-54, 54, 37); vs = np.linspace(-1, 1, 13); X, S = np.meshgrid(xs, vs, indexing="ij")
    a = np.abs(X) / 54; h = 8 + 15 * a ** 1.1 * (1 - 0.55 * smooth(a, 0.82, 1.0) ** 2)         # half height: narrow at the knot, rounded at the tips
    Y = S * h; Zf = 4.6 * np.sqrt(np.clip(1 - S * S, 0, 1)) * (0.55 + 0.45 * (1 - a)) + 2.2 * np.cos(np.pi * S) * a * (1 - a) * 2      # puffed, with a fold along each wing
    F = np.stack([X, Y, Zf], -1); Bk = np.stack([X, Y, -0.6 * Zf], -1)
    nx, ny = X.shape; idx = np.arange(nx * ny).reshape(nx, ny)
    q = np.stack([idx[:-1, :-1], idx[1:, :-1], idx[1:, 1:], idx[:-1, 1:]], -1).reshape(-1, 4)
    tf = np.vstack([q[:, [0, 2, 1]], q[:, [0, 3, 2]]]); tb = np.vstack([q[:, [0, 1, 2]], q[:, [0, 2, 3]]]) + nx * ny
    P = np.vstack([F.reshape(-1, 3), Bk.reshape(-1, 3)]); T = np.vstack([tf, tb])
    k, kt = knot()
    return [solid(P + centre, T, like, SATIN), solid(k + centre + [0, 0, 2.5], kt, like, SATIN)]


def knot():
    th, ph = np.meshgrid(np.linspace(0, np.pi, 9), np.linspace(0, 2 * np.pi, 16, endpoint=False), indexing="ij")
    P = np.stack([np.sin(th) * np.cos(ph) * 8.5, np.sin(th) * np.sin(ph) * 10.5, np.cos(th) * 5.0], -1).reshape(-1, 3)
    i = np.arange(8)[:, None] * 16 + np.arange(16)[None]; j = (i % 16 + 1) % 16 + i // 16 * 16
    return P, np.vstack([np.stack([i, i + 16, j], -1).reshape(-1, 3), np.stack([j, i + 16, j + 16], -1).reshape(-1, 3)])


def solid(P, T, like, colour):
    """A piece riding on the body: each point takes the bones of the nearest shirt point."""
    i = cKDTree(like["p"]).query(P)[1]; V = np.zeros(len(P), REC); V["p"] = P; V["n"] = normals(P, T); V["uv"] = 1
    V["c"] = colour; V["b"], V["w"] = like["b"][i], like["w"][i]
    return V, T


def main():
    root, who, name = sys.argv[1:4]
    B = read(os.path.join(root, who, who + ".body")); vs, ts = B["vs"], B["ts"]
    got = {p[0]: p for p in B["parts"]}
    part = lambda n: (vs[got[n][1]:got[n][1] + got[n][2]], ts[got[n][3]:got[n][3] + got[n][4]] - got[n][1])      # noqa: E731
    G = "shirt" if "cloth:shirt/shirt.shirt" in got else "blouse"                                  # a man's shirt or a woman's blouse
    shirt, st = part("cloth:%s/%s.%s" % (G, G, G)); collar, _ = part("cloth:%s/%s.collar" % (G, G))
    for nm, v0, nn, _, _ in B["parts"]:                                                         # dyed: what they wear goes formal
        if nm.startswith("cloth:%s/" % G) or nm.startswith("plain/%s.button" % G): vs["c"][v0:v0 + nn] = WHITE if nm[:6] == "cloth:" else (0.88, 0.88, 0.86)
        elif nm.startswith("cloth:chinos/") or nm.startswith("cloth:jeans/"): vs["c"][v0:v0 + nn] = BLACK
        elif nm.split("/")[0] in ("cloth:derby", "cloth:loafer", "cloth:canvas", "cloth:chelsea") or nm.startswith("plain/laces"): vs["c"][v0:v0 + nn] = (0.03, 0.03, 0.032)
    legs = next(n for n in got if n.startswith("cloth:chinos/") or n.startswith("cloth:jeans/")); trousers, tt = part(legs)
    keep = [p for p in B["parts"] if not any(k in p[0] for k in ("xbag", "xflap", "xclasp", "xstrap", "xhandle", "xpocket"))      # nothing carried at the table,
            and not (p[0].startswith("plain/%s.button" % G) and vs["p"][p[1]:p[1] + p[2], 1].mean() < float(vs["p"][got[legs][1]:got[legs][1] + got[legs][2], 1].max()) + 46)]          # nor a button tucked away
    waist = float(trousers["p"][:, 1].max())                                                     # the waistband's top: the cuts below go by it
    tuck(shirt, st, trousers, waist); fit_sleeves(shirt, st)
    pieces = [("cloth:%s/waistcoat" % G,) + waistcoat(shirt, st, trousers, waist)]
    for k, (V, T, bc, like) in enumerate(cuffs(shirt, st)):
        pieces += [("cloth:%s/%s.cuff%d" % (G, G, k), V, T), ("plain/cuff.button%d" % k,) + ball(bc, 4.2, like, colour=(0.9, 0.9, 0.88))]
    (V, T), bc, like = belt(trousers, waist); pieces += [("plain/belt", V, T), ("plain/belt.buckle",) + buckle(bc, like)]
    front = collar["p"][collar["p"][:, 2] > collar["p"][:, 2].max() - 12]
    centre = np.array([0.0, front[:, 1].min() + 4.0, collar["p"][:, 2].max() + 5.0])
    for k, piece in enumerate(bow(centre, collar)): pieces.append(("plain/bowtie%d" % k,) + piece)
    sp = {got["plain/%s.button%d" % (G, k)][1]: k for k in range(7) if "plain/%s.button%d" % (G, k) in got}
    vest = pieces[0][1]["p"]; tree = cKDTree(vest[: len(vest) // 2])
    for v0, k in sorted(sp.items()):
        c = vs["p"][v0:v0 + got["plain/%s.button%d" % (G, k)][2]].mean(0)
        if waist + 56 < c[1] < waist + 271: d, i = tree.query(c); pieces.append(("plain/waistcoat.button%d" % k,) + ball(vest[i] + [0, 0, 1.2], 6.5, shirt))
    parts = [list(p) for p in keep]; nv, nt = len(vs), len(ts); allv, allt = [vs], [ts]
    for nm, V, T in pieces:
        parts.append([nm, nv, len(V), nt, len(T)]); allv.append(V); allt.append(T + nv); nv += len(V); nt += len(T)
        print("%-26s %6d vertices %6d triangles" % (nm, len(V), len(T)))
    B["vs"], B["ts"], B["parts"] = np.concatenate(allv), np.vstack(allt).astype("<u4"), parts
    out = os.path.join(root, name); os.makedirs(out, exist_ok=True); write(os.path.join(out, name + ".body"), B)
    lines = []
    for line in open(os.path.join(root, who, who + ".char")).read().splitlines():
        w = line.split()
        if not w or w[0] == "#": lines.append(line); continue
        if w[0] == "name": line = "name " + name
        elif w[0] == "body": line = "body %s.body" % name
        elif w[0] in ("skin", "eye", "cloth") and w[0] != "cloth" or (w[0] == "cloth" and w[1] in (G, "chinos", "jeans", "derby", "loafer", "canvas", "chelsea", "xgloss")):
            line = " ".join(w[:2] + [q if q.startswith("../") else "../%s/%s" % (who, q) for q in w[2:]])
        elif w[0] == "cloth": continue                                                          # the bag's cloth
        lines.append(line)
    lines.insert(2, "# A casino dealer: %s, dressed by tools/characters/sculpt/dealer.py" % who)
    open(os.path.join(out, name + ".char"), "w", newline="\n").write("\n".join(lines) + "\n")
    print("written", out)


if __name__ == "__main__":
    main()
