"""The wardrobe itself: how each garment of September 1964 is cut, hung and trimmed.

Sizes follow the period: narrow lapels (about 6 cm) and ties (5.5 cm), jackets
about 74 cm down the back, trousers 43 cm round the hem and worn at the natural
waist, women's hems at the knee, hats with a brim under 5 cm."""

import os
import pickle

import numpy as np

import dk_body as B
import dk_cut as C
import dk_drape as D
import dk_trim as T
from dk_form import Form, sm, blur

MEN = "asian-male-young*0.5+caucasian-male-young*0.5"
WOMEN = "asian-female-young*0.5+caucasian-female-young*0.5"


def orient(pieces, main):
    """Turns every trim piece so that its good side faces out."""
    surf = T.Surface(D.Sewn(main)) if main else None
    for p in pieces:
        q = p.P if "leaf_from" not in p.info else p.P[:, p.info["leaf_from"]:]
        a = np.cross(q[1:, :-1] - q[:-1, :-1], q[:-1, 1:] - q[:-1, :-1])
        if p.flip: a = -a
        c = 0.25 * (q[1:, :-1] + q[:-1, :-1] + q[:-1, 1:] + q[1:, 1:])
        a, c = a.reshape(-1, 3), c.reshape(-1, 3)
        if p.info.get("round"):                        # closed shapes: away from their own middle line
            m = p.P.mean(1, keepdims=True) if p.info["round"] == 1 else p.P.mean((0, 1), keepdims=True)
            out = (0.25 * ((p.P - m)[1:, :-1] + (p.P - m)[:-1, :-1] + (p.P - m)[:-1, 1:] + (p.P - m)[1:, 1:])).reshape(-1, 3)
        elif "face" in p.info:
            out = np.tile(np.array(p.info["face"], float), (len(c), 1))
        elif "outward" in p.info:
            out = (c - [0, 0, p.info["outward"]]) * [1, 0, 1]
        elif surf:
            out = surf.near(c)[1]
        else:
            out = c * [1, 0, 1]
        if np.einsum("ij,ij->", a, out) < 0:
            p.flip = not p.flip


class Garment:
    def __init__(self, name, kind, who, main, trims, atlas):
        orient(trims, main)
        if not trims:
            orient(main, None)
        self.name, self.kind, self.who, self.main, self.trims, self.atlas = name, kind, who, main, trims, atlas

    def all(self):
        return self.main + self.trims

    def surface(self):
        return D.Sewn(self.all())


def pair(P):
    return [q for n, p in P.items() for q in (p, p.mirror(n + "R"))]


class Shop:
    def __init__(self, world, cache=None):
        self.world, self.cache, self.made = world, cache, {}
        self.forms = {}

    def form(self, who):
        if who not in self.forms:
            self.forms[who] = Form(self.world, MEN if who == "m" else WOMEN)
        return self.forms[who]

    def get(self, name, fresh=()):
        if name in self.made:
            return self.made[name]
        path = os.path.join(self.cache, name + ".pickle") if self.cache else None
        if path and name not in fresh and os.path.exists(path):
            g = pickle.load(open(path, "rb"))
        else:
            print("making", name, flush=True)
            g = garments()[name](self)
            if path:
                pickle.dump(g, open(path, "wb"))
        self.made[name] = g
        return g

    # --- the common parts of every top ---
    def hang(self, who, pieces, under, pin, rest, gap=0.004, body_gap=None, final_gap=None, keep=None, on_body=True, over_only=(), relax=None, **cloth):
        """Sews, drapes and settles pieces over the body and the garments under them."""
        f = self.form(who)
        sw = D.Sewn(pieces)
        # Sleeves mind the arms and the sleeves under them, everything else minds
        # the trunk: an arm hanging by the hip never dents a coat's skirt.
        slv = of(sw, "sleeve")
        trunk = ~slv | (sw.gather([(np.arange(p.P.shape[0])[:, None] < 4) * np.ones(p.P.shape[:2]) for p in sw.pieces]) > 0.5) & slv
        layers, col = [], []
        if on_body:
            T_ = self.world.tris
            arm = self.world.W[:, [4, 5, 6, 7]].sum(1) + self.world.W[:, 18:50].sum(1)
            hand = self.world.W[:, 18:50].sum(1)[T_].mean(1) > 0.5
            at = arm[T_].mean(1) > 0.5
            col.append((f.Q, T_[~hand], 0.004))
            layers.append((D.bvh(f.Q, T_[~at]), body_gap or gap, trunk))
            layers.append((D.bvh(f.Q, T_[at & ~hand]), body_gap or gap, slv))
        for u in list(under) + list(over_only):
            g = self.get(u)
            s = g.surface()
            if u in under:
                col.append((s.P, s.tris(), 0.0025))
            is_arm = lambda p: p.name.startswith(("sleeve", "cuff", "cb"))
            for keep_arm, m in ((True, slv), (False, trunk)):
                ps = [p for p in g.all() if is_arm(p) == keep_arm]
                if ps:
                    layers.append((D.bvh(*_tri(ps)), final_gap or gap, m))
        pv, rv = pin(sw), rest(sw)
        v = D.drape(sw, pv, rv, col, gap=0.003, **cloth)
        v = D.settle(sw, v, layers, rounds=8, keep=np.clip(pv, 0, 1) if keep is None else keep(sw))
        if relax:                                      # press out what the pushing crumpled, and settle again
            for _ in range(3):
                v = sw.smooth(v, 8, 0.5, 1 - relax(sw))
                v = D.settle(sw, v, layers, rounds=3, keep=np.full(len(v), 0.9))
        sw.scatter(v); sw.P = v
        return sw


def by_armhole(sw, width=0.055):
    """1 at the seam where sleeve meets body, fading out over `width`."""
    slv = sw.gather([np.full(p.P.shape[:2], float(p.name.startswith("sleeve"))) for p in sw.pieces]) > 0.5
    bod = sw.gather([np.full(p.P.shape[:2], float(not p.name.startswith("sleeve"))) for p in sw.pieces]) > 0.5
    seam = sw.P[slv & bod]
    d = np.concatenate([np.linalg.norm(q[:, None] - seam[None], axis=2).min(1) for q in np.array_split(sw.P, 20)])
    return 1 - sm(0.0, width, d)


def clear(shop, trims, under, gap=0.0022, rounds=8):
    """Moves collars off whatever is worn under them, each piece also off the one before it."""
    ps = [p for u in under for p in shop.get(u).all() if not p.name.startswith(("sleeve", "cuff", "cb"))]
    done = []
    for p in trims:
        sw = D.Sewn([p])
        everyone = np.ones(len(sw.P), bool)
        layers = [(D.bvh(*_tri(ps)), gap, everyone)] + [(D.bvh(*_tri([q])), gap, everyone) for q in done]
        v = sw.P
        for _ in range(3):
            v = D.settle(sw, v, layers, rounds=rounds, smooth=0.3)
            v = sw.smooth(v, 1, 0.35, np.linalg.norm(v - sw.P, axis=1) < 1e-5)
        v = D.settle(sw, v, layers, rounds=3, smooth=0)
        on = np.abs(sw.P[:, 0]) < 1e-6                 # the centre back stays a seam
        v[on, 0] = 0
        sw.scatter(v)
        done.append(p)


def of(sw, *names):
    """1 on the points of the named pieces."""
    return sw.gather([np.full(p.P.shape[:2], float(p.name.rstrip("R") in names)) for p in sw.pieces]) > 0.5


def rows_from_end(sw, name, n):
    return sw.gather([(np.arange(p.P.shape[0])[:, None] >= p.P.shape[0] - n) * np.ones(p.P.shape[:2]) * (p.name.rstrip("R") == name)
                      for p in sw.pieces]) > 0.5


def sleeve_rest(f, sw, r, slack, wide):
    """The sleeves' own cloth is a little longer and fuller than the arm: it folds at the elbow and breaks above the wrist."""
    m0 = of(sw, "sleeve")
    for sd in (1, -1):
        S = np.array([sd, 1, 1]); a, c = f.sh * S, f.wr * S
        d = (c - a) / np.linalg.norm(c - a)
        m = m0 & (sw.P[:, 0] * sd > 0)
        al = (sw.P - a) @ d
        r[m] += np.outer(np.clip(al[m] - 0.12, 0, 1) * (slack - 1), d)
        r[m] += ((sw.P - a - np.outer(al, d)) * (wide * sm(0.08, 0.2, al))[:, None])[m]
    return r


def _tri(pieces):
    s = D.Sewn(pieces)
    return s.P, s.tris()


def cuff(sleeve, name, rows, out=0.0024, tuck=0.0, length=0.055, thick=0.002, paint="cloth", **info):
    """A band over the end of a sleeve."""
    G = sleeve.P
    e = G[-1]; c = e[:-1].mean(0); up = G[-6][:-1].mean(0) - c; up /= np.linalg.norm(up)
    v = np.linspace(length, -0.003, rows)
    R = []
    for x in v:
        base = np.array([[np.interp(max(x, 0), dd, G[-1 - np.arange(len(dd)), j, k]) for k in range(3)] for j, dd in _cols(G)])
        o = base - (base[:-1].mean(0)); o /= np.linalg.norm(o, axis=1, keepdims=True)
        R.append(base + o * out + up * min(x, 0))
    R = np.array(R)
    # An even band: round it, but never inside the sleeve it covers.
    m = R.mean(0, keepdims=True) - R.mean(0).mean(0) + R[:, :-1].mean(1)[:, None]
    o = R - R[:, :-1].mean(1)[:, None]
    rad = np.linalg.norm(o, axis=2, keepdims=True); rad2 = np.maximum(rad, np.median(rad, axis=1, keepdims=True) * 0.96)
    R = R + o / rad * (rad2 - rad)
    return C.Piece(name, R, paint=paint, thick=thick, round=1, **info)


def _cols(G):
    k = min(9, G.shape[0])
    for j in range(G.shape[1]):
        q = G[::-1][:k, j]
        yield j, np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])


# ---------------------------------------------------------------- men's basics

def shirt(shop):
    """White broadcloth: a small pointed collar on a stand, placket front, band cuffs, tucked in."""
    f = shop.form("m")
    r = C.top(f, dict(hem=f.waist - 0.046, step=0.0135, ease=lambda y: 0.004 + 0.018 * sm(f.waist - 0.02, f.waist + 0.06, y), ease_top=0.005, hang=0.8, arm_drop=0.115,
                      shoulder=0.006, neck_front=0.058, neck_back=0.006, neck_w=0.064, neck_pow=0.9,
                      sleeve=dict(end=0.006, ease_top=0.012, ease_end=0.013, taper=1.0, min=0.007)))
    r["P"]["front"].info["placket"] = r["P"]["body"].info["placket"] = 1
    r["P"]["back"].info["yoke"] = 1
    pcs = pair(r["P"])
    y0 = f.waist - 0.02

    def pin(sw):
        tor = ~of(sw, "sleeve")
        p = np.where(tor, sm(f.sh[1] - 0.03, f.sh[1] + 0.03, sw.P[:, 1]), 0)
        p = np.maximum(p, np.where(tor, 1 - sm(y0 - 0.03, y0 - 0.005, sw.P[:, 1]), 0))
        return np.maximum(p, rows_from_end(sw, "sleeve", 4))

    def rest(sw):
        q = sleeve_rest(f, sw, sw.P.copy(), 1.10, 0.10)
        tor = ~of(sw, "sleeve")
        q[tor] = q[tor] * [1.07, 1, 1.07]
        q[:, 1] -= np.where(tor, (f.sh[1] - np.minimum(sw.P[:, 1], f.sh[1])) * 0.07, 0)
        return q
    sw = shop.hang("m", pcs, [], pin, rest, gap=0.004, mass=0.12, stiff=12, bend=0.12, frames=50)
    P = {p.name: p for p in pcs}
    surf = T.Surface(D.Sewn([p for p in pcs if not p.name.startswith("sleeve")]))
    path = T.neck_path(P, r["kf"], r["kb"])
    trims = []
    a, b = T.shirt_collar(f, surf, path)
    trims += [a, a.mirror("cs"), b, b.mirror("cl")]
    for n in ("sleeve", "sleeveR"):
        trims.append(cuff(P[n], "cuff" + n[6:], 6, stitch=[("t", 0.006), ("b", 0.008)], lining=1))
    for k in range(1, 7):
        trims.append(T.button(surf, (0.0, path[0, 1] - 0.012 - 0.078 * k, 0), r=0.0052, h=0.002, paint="pearl", name="b%d" % k))
    return Garment("shirt", "tee", "m", pcs, trims, "light")


def necktie(shop):
    f = shop.form("m"); s = shop.get("shirt")
    surf = T.Surface(D.Sewn([p for p in s.all() if p.paint != "pearl" and "leaf" not in p.name and p.name != "cl"]))
    c = next(p for p in s.trims if p.name == "collar_stand")
    top = c.P[0, 0]
    return Garment("tie", "tie", "m", T.tie(surf, (0, top[1] - 0.004, top[2] + 0.004), f.waist + 0.0), [], "light")


def bowtie(shop):
    s = shop.get("shirt")
    c = next(p for p in s.trims if p.name == "collar_stand")
    m = c.P[2, 0]
    surf = T.Surface(s.surface())
    z = surf.cast((0.0, m[1], 0), (0, 0, 1))[0][2]
    return Garment("bowtie", "tie", "m", T.bow(surf, (0, m[1] - 0.004, z + 0.002)), [], "light")


def trousers(shop, name="trousers", wide=None, hem=0.036, crease=0.10, atlas="tailored"):
    """Flat-fronted, creased, plain hems; high on the waist."""
    f = shop.form("m")
    yw = f.waist - 0.012
    r = C.trousers(f, dict(waist=yw, hem=hem, step=0.0165, ease=lambda y: 0.0085 + 0.004 * sm(yw - 0.03, yw - 0.18, y),
                           width=wide or (lambda v: np.interp(v, [0, .1, .45, 1], [.62, .575, .475, .43])), crease=crease, break_=0.012))
    hip = r["P"]["hip"]; hip.info["trouser_top"] = 1
    r["P"]["leg"].info["leg"] = 1; r["P"]["leg"].lining = 3
    pcs = pair(r["P"]); yc = f.crotch

    def pin(sw):
        return np.maximum(sm(yw - 0.06, yw - 0.035, sw.P[:, 1]), 0.92 * (rows_from_end(sw, "leg", 2)))

    def rest(sw):
        q = sw.P.copy()
        q[:, 1] -= np.where(q[:, 1] < yc, (yc - q[:, 1]) * 0.045, 0)
        return q
    sw = shop.hang("m", pcs, [], pin, rest, over_only=["shirt"] + ([] if name == "worktrousers" else ["shoes"]), gap=0.0045, final_gap=0.0025, mass=0.28, stiff=28, bend=1.2, frames=60)
    if crease:                                         # pressed: a fold down the front and back of each leg
        for p in pcs:
            if p.name.startswith("leg"):
                c = p.P[:, :-1].mean(1)[:, None]; o = p.P - c; o[..., 1] = 0
                a = np.abs(o[..., 2]) / np.maximum(np.linalg.norm(o, axis=2), 1e-6)
                v = np.linspace(0, 1, len(p.P))[:, None]
                fr = np.zeros(p.P.shape[:2])
                for sd in (1, -1):                     # the column furthest front (back) carries the fold
                    j = blur((o[..., 2] * sd).argmax(1).astype(float), 4)
                    fr = np.maximum(fr, np.exp(-np.abs(np.arange(p.P.shape[1])[None] - j[:, None]) / 0.9) * (1.0 if sd > 0 else 0.8))
                p.P = p.P + o / np.maximum(np.linalg.norm(o, axis=2, keepdims=True), 1e-6) * (fr * 0.0075 * sm(0.03, 0.2, v))[..., None]
        sw = D.Sewn(pcs)
    surf = T.Surface(sw)
    trims = []
    a = np.linspace(0, 2 * np.pi, 73)
    rim = np.stack([0.3 * np.sin(a), np.full(73, yw - 0.0185), 0.02 + 0.3 * np.cos(a)], -1)
    d = T.outward()
    band = T.ribbon(surf, rim * [0.4, 1, 0.4] + [0, 0, 0.012], 0.037, "waistband", lift=0.0012, cols=5, d=d, stitch=[("t", 0.003), ("b", 0.003)], thick=0.0045, lining=2)
    band.P[:, -1] = band.P[:, 0]
    band.P[0, :, 1] = yw + 0.0015
    trims.append(band)
    bs = T.Surface(D.Sewn(pcs + [band]))
    for k, an in enumerate((0.42, -0.42, 1.35, -1.35, 2.5, -2.5)):
        dr = np.array([np.sin(an), 0, np.cos(an)]); side = np.array([np.cos(an), 0, -np.sin(an)])
        c = np.array([0, yw - 0.018, 0.02]) + dr * 0.12
        cr = [c - side * 0.0045 + [0, .021, 0], c + side * 0.0045 + [0, .021, 0], c + side * 0.0045 - [0, .023, 0], c - side * 0.0045 - [0, .023, 0]]
        trims.append(T.patch(bs, cr, "loop%d" % k, d=dr, lift=0.002, bulge=0.002, rows=5, cols=3, thick=0.0018))
    trims.append(T.button(bs, (0.004, yw - 0.0175, 0), r=0.0075, h=0.0025))
    return Garment(name, "jeans", "m", pcs, trims, atlas)


# ---------------------------------------------------------------- jackets

def jacket(shop, name="jacket", under=("shirt", "trousers", "tie"), button_y=None, buttons=2, spacing=0.10, hem=None, cut=0.05, lapel_w=0.064, shawl=False,
           ease=0.021, pocket=True, breast=True, atlas="tailored", who="m", pad=0.002, over=()):
    f = shop.form(who)
    hem = hem if hem is not None else f.sh[1] - 0.625
    yb = button_y if button_y is not None else f.waist + 0.025     # the top button: where the lapels start
    top_y = f.sh[1] + 0.06
    low = yb - spacing * (buttons - 1) - (0.0 if buttons == 2 else 0.02)

    def edge(y):
        if y < low: return -0.019 + ((low - y) / max(low - hem, 1e-3)) ** 1.9 * cut
        if y < yb: return -0.019
        return -0.019 + (0.066 + 0.019) * min(1, (y - yb) / (top_y - yb)) ** 1.08
    r = C.top(f, dict(hem=hem, ease=lambda y: ease + 0.004 * sm(f.hip[1] + 0.05, f.hip[1] - 0.1, y), ease_top=0.0125, hang=0.72, arm_drop=0.128,
                      shoulder=0.002, pad=pad, neck_back=0.010, neck_w=0.066, edge=edge, lift=0.004,
                      hem_dip=lambda t: 0.004 * np.cos(np.pi * t),
                      sleeve=dict(end=-0.014, ease_top=0.0150, ease_end=0.020, taper=1.1, min=0.013, slack=1.0)))
    for n, p in r["P"].items():
        p.lining = {"body": 5, "front": 3, "back": 1, "sleeve": 3}[n]
        p.thick = 0.0028
    r["P"]["body"].info["jacket_body"] = (r["Kf"], r["L"])
    r["P"]["sleeve"].info["two_piece"] = 1
    pcs = pair(r["P"])
    # Left over right: the right front lies a cloth's thickness deeper.
    for p in pcs:
        if p.name in ("bodyR", "frontR"):
            x = -p.P[..., 0]
            p.P[..., 2] -= 0.0042 * (1 - sm(0.0, 0.04, x)) * (p.P[..., 2] > 0.03)

    def pin(sw):
        tor = ~of(sw, "sleeve"); y = sw.P[:, 1]
        p = 0.965 + 0.035 * sm(f.sh[1] - 0.16, f.sh[1] - 0.08, y)
        p = p - 0.12 * (1 - sm(low - 0.13, low, y))
        fr = (np.abs(sw.P[:, 0]) < 0.05) & (sw.P[:, 2] > 0.04)
        p = np.where(fr, 0.995, p)
        return np.where(tor, p, 0.99 * rows_from_end(sw, "sleeve", 2))

    def rest(sw):
        q = sleeve_rest(f, sw, sw.P.copy(), 1.055, 0.03)
        tor = ~of(sw, "sleeve")
        q[:, 1] -= np.where(tor, (f.sh[1] - np.minimum(sw.P[:, 1], f.sh[1])) * 0.02, 0)
        return q
    sw = shop.hang(who, pcs, list(under), pin, rest, over_only=over, body_gap=0.010, final_gap=0.0032, mass=0.35, stiff=35, bend=5, frames=45,
                   keep=lambda s: np.where(of(s, "sleeve"), 0.2, 0.9), relax=lambda s: 0.7 * by_armhole(s))
    # The left front lies on the right one.
    right = D.bvh(*_tri([p for p in pcs if p.name in ("bodyR", "frontR")]))
    m = sw.gather([np.full(p.P.shape[:2], float(p.name in ("body", "front"))) for p in pcs]) > 0.5
    m &= (sw.P[:, 0] < 0.04) & (sw.P[:, 2] > 0.03)
    d_, n_ = D.clearance(sw.P[m], right, 0.02)
    sw.P[m] += np.array([0, 0, 1.0]) * np.where(d_ < 0.0036, 0.0036 - d_, 0)[:, None]
    # Tailoring: the pull from the button, and the soft break at the waist.
    n = sw.normals()
    d = sw.P - np.array([0, yb, sw.P[:, 2].max()])
    ang = np.arctan2(d[:, 1], np.abs(d[:, 0]) + 1e-6); rad = np.hypot(d[:, 0], d[:, 1])
    pull = 0.0016 * np.cos(ang * 9) * np.exp(-((rad - 0.06) / 0.05) ** 2) * sm(0.012, 0.035, rad) * (sw.P[:, 2] > 0.03) * ~of(sw, "sleeve")
    sw.P = sw.P + n * np.maximum(pull, -0.0006)[:, None]
    sw.scatter()
    P = {p.name: p for p in pcs}
    sw.scatter()
    left = T.Surface(D.Sewn([p for p in pcs if not p.name.startswith("sleeve")]))
    trims = []
    line = {1: T.front_line(P), -1: np.vstack([P["frontR"].P[:, 0], P["bodyR"].P[1:, 0]])}
    gorge = f.sh[1] + (0.030 if not shawl else 0.02)
    for sd in (1, -1):
        trims.append(T.lapel(left, line[sd], yb + 0.004, gorge, lapel_w, name="lapel" + ("" if sd > 0 else "R"), side=sd, shawl=shawl))
    s2 = T.Surface(D.Sewn([p for p in pcs if not p.name.startswith('sleeve')] + trims))
    path = T.neck_path(P, 0, r["kb"], gorge - 0.004)
    col = T.coat_collar(s2 if shawl else left, path, stand=0.024, leaf=0.043, tip=0.034, shawl_w=lapel_w * 0.93 if shawl else None)
    trims += [col, col.mirror("collarR")]
    body = left
    for k in range(buttons):
        trims.append(T.button(body, (0.0, yb - spacing * k, 0), r=0.0098, name="button%d" % k))
    out = T.outward()
    if pocket:
        yp = yb - 0.115
        for sd in (1, -1):
            c = lambda a, y: np.array([np.sin(a) * 0.17 * sd, y, 0.02 + np.cos(a) * 0.17])
            trims.append(T.patch(left, [c(0.52, yp + 0.004), c(1.28, yp - 0.002), c(1.29, yp - 0.052), c(0.50, yp - 0.046)], "flap" + ("" if sd > 0 else "R"),
                                 d=out, lift=0.0042, rows=5, cols=9, sink_top=True, flip=sd < 0, stitch=[("b", 0.006), ("l", 0.006), ("r", 0.006)]))
    if breast:
        yq = f.sh[1] - 0.150
        trims.append(T.patch(left, [(0.062, yq + 0.006, 0), (0.128, yq + 0.014, 0), (0.128, yq - 0.007, 0), (0.062, yq - 0.015, 0)], "welt", reach=0.3, lift=0.0042, rows=3, cols=7))
    for sd in (1, -1):                                 # four small buttons at each cuff
        sl = P["sleeve" + ("" if sd > 0 else "R")]
        arm = T.Surface(D.Sewn([sl]))
        j = int(sl.P.shape[1] * 0.82)
        for k in range(3):
            i = sl.P.shape[0] - 2 - k
            a = sl.P[i, j] * (1 - 0) ; c0 = sl.P[i, :-1].mean(0)
            trims.append(T.button(arm, a, d=a - c0, r=0.0068, h=0.0026, name="cb%d%d" % (sd, k), lift=0.0008))
    return Garment(name, "bomber", who, pcs, trims, atlas)


# The order is the pack's: a garment's place here is its bit in the coveredBy masks.
ORDER = ["shirt", "tie", "bowtie", "trousers", "waistcoat", "jacket", "barman", "student", "raincoat", "workshirt", "worktrousers", "shoes", "tabi", "fedora", "cap",
         "blouse", "skirt", "dress", "raincoat_w", "pumps"]


def garments():
    from dk_dress_more import MORE
    return dict(MORE, shirt=shirt, tie=necktie, bowtie=bowtie, trousers=trousers, jacket=jacket)
