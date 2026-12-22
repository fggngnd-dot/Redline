"""The rest of the wardrobe: work clothes, coats, women's clothes, shoes and hats."""

import numpy as np

import dk_cut as C
import dk_drape as D
import dk_feet_hats as FH
import dk_trim as T
from dk_dress import Garment, _tri, by_armhole, clear, cuff, jacket, of, pair, rows_from_end, sleeve_rest, trousers
from dk_form import blur, sm


def trunk_of(pcs, *more):
    """What pockets, buttons and belts are laid on: never a sleeve that hangs in the way."""
    return T.Surface(D.Sewn([p for p in pcs if not p.name.startswith("sleeve")] + list(more)))


def strip(surf, x0, x1, ys, lifts, name, **info):
    """A straight band down the front."""
    k, n = len(lifts), len(ys)
    p = np.stack([np.tile(np.linspace(x0, x1, k), n), np.repeat(ys, k), np.zeros(n * k)], -1)
    return C.Piece(name, surf.cast(p, (0, 0, 1), np.tile(lifts, n)).reshape(n, k, 3), **info)


def around(r, y, sd=1):
    """Points at an angle round the trunk (0 front), to be cast onto the cloth."""
    return lambda a, dy=0.0: np.array([np.sin(a) * r * sd, y + dy, 0.02 + np.cos(a) * r])


def belt_ring(surf, y, width, zc, name="belt", lift=0.0032, cols=4, even=0.001, **info):
    """A belt pulled taut: level, and never sinking into the folds it gathers."""
    a = np.linspace(-np.pi, np.pi, 73)
    ring = np.stack([0.14 * np.sin(a), np.full(73, y), zc + 0.14 * np.cos(a)], -1)
    b = T.ribbon(surf, ring, width, name, lift=lift, cols=cols, d=T.outward(zc), **info)
    b.P[:, :, 1] = np.linspace(y + width / 2, y - width / 2, cols)[:, None]
    q = b.P - [0, 0, zc]
    rr = np.hypot(q[..., 0], q[..., 2])
    r2 = np.maximum(rr.max(0, keepdims=True) - even, rr)
    r3 = blur(r2[:, :-1], 1.2, 1, True)
    r3 = np.maximum(np.concatenate([r3, r3[:, :1]], 1), rr)
    b.P[..., 0] *= r3 / rr
    b.P[..., 2] = zc + q[..., 2] * r3 / rr
    b.P[:, -1] = b.P[:, 0]
    return b


def lay_left(sw, pcs, gap=0.0034):
    """The left front lies on the right one."""
    right = D.bvh(*_tri([p for p in pcs if p.name in ("bodyR", "frontR")]))
    m = sw.gather([np.full(p.P.shape[:2], float(p.name in ("body", "front"))) for p in pcs]) > 0.5
    m &= (sw.P[:, 0] < 0.04) & (sw.P[:, 2] > 0.03)
    d, _n = D.clearance(sw.P[m], right, 0.02)
    sw.P[m] += np.array([0, 0, 1.0]) * np.where(d < gap, gap - d, 0)[:, None]
    sw.scatter()


# ---------------------------------------------------------------- men at work

def waistcoat(shop):
    """The house waistcoat: five buttons, a V to the breastbone, points in front."""
    f = shop.form("m")
    hem, yb, top_y = f.waist - 0.062, f.waist + 0.135, f.sh[1] + 0.06
    low = yb - 0.043 * 4

    def edge(y):
        if y < low: return -0.013 + ((low - y) / max(low - hem, 1e-3)) ** 1.4 * 0.020
        if y < yb: return -0.013
        return -0.013 + 0.085 * min(1, (y - yb) / (top_y - yb)) ** 1.05
    r = C.top(f, dict(hem=hem, step=0.0145, ease=lambda y: 0.0255 - 0.004 * (1 - sm(f.waist - 0.02, f.waist + 0.03, y)), ease_top=0.0165, hang=0.8, arm_drop=0.165, shoulder=-0.046,
                      neck_back=0.030, neck_w=0.080, edge=edge, lift=0.003, scoop=0.022, chest=0.128,
                      hem_dip=lambda t: -0.040 * np.exp(-((t - 0.13) / 0.10) ** 2) - 0.006 * (t > 0.6)))
    for p in r["P"].values():
        p.lining, p.thick = 3, 0.0024
    r["P"]["body"].info["darts"] = 1
    pcs = pair(r["P"])
    D.round_opening(D.Sewn(pcs), lambda v: (np.abs(v[:, 0]) > 0.085) & (v[:, 1] > r["ya"] - 0.01))
    for p in pcs:
        if p.name in ("bodyR", "frontR"):
            p.P[..., 2] -= 0.0036 * (1 - sm(0.0, 0.04, -p.P[..., 0])) * (p.P[..., 2] > 0.03)

    def pin(sw):
        return np.where((np.abs(sw.P[:, 0]) < 0.05) & (sw.P[:, 2] > 0.04), 0.995, 0.95)
    sw = shop.hang("m", pcs, ["shirt", "trousers"], pin, lambda s: s.P.copy(), over_only=["bowtie"], body_gap=0.008, final_gap=0.0028,
                   mass=0.3, stiff=35, bend=5, frames=25, keep=lambda s: np.full(len(s.P), 0.85),
                   relax=lambda s: 0.9 * sm(f.sh[1] - 0.16, f.sh[1] - 0.05, s.P[:, 1]))
    lay_left(sw, pcs)
    left = T.Surface(sw)
    trims = [T.button(left, (0.0, yb - 0.008 - 0.043 * k, 0), r=0.0072, h=0.003, name="button%d" % k) for k in range(5)]
    for sd in (1, -1):
        for k, y in enumerate((f.waist - 0.012, f.waist + 0.118)):
            if k and sd < 0: continue                  # one breast pocket, on the left
            c = around(0.15, y, sd)
            trims.append(T.patch(left, [c(0.42), c(1.02, 0.008), c(1.02, -0.010), c(0.42, -0.018)], "welt%d%d" % (k, sd > 0), d=T.outward(), lift=0.0022, rows=3, cols=7))
    return Garment("waistcoat", "bomber", "m", pcs, trims, "tailored")


def barman(shop):
    """A white bar jacket: shorter, three buttons, a shawl collar, no flaps."""
    f = shop.form("m")
    return jacket(shop, "barman", under=("shirt", "trousers"), button_y=f.waist + 0.085, buttons=3, spacing=0.082, hem=f.sh[1] - 0.555, cut=0.03,
                  lapel_w=0.052, shawl=True, ease=0.020, pocket=False, breast=True, atlas="light", over=("bowtie",))


def student(shop):
    """The black high-collared uniform: five brass buttons, a stiff collar with a white liner."""
    f = shop.form("m")
    hem = f.sh[1] - 0.60
    r = C.top(f, dict(hem=hem, ease=lambda y: 0.021 + 0.004 * (1 - sm(f.hip[1] - 0.1, f.hip[1] + 0.05, y)), ease_top=0.0125, hang=0.75, arm_drop=0.128, shoulder=0.002,
                      pad=0.002, neck_front=0.046, neck_back=0.002, neck_w=0.068, neck_pow=0.9,
                      sleeve=dict(end=0.004, ease_top=0.015, ease_end=0.019, taper=1.1, min=0.013)))
    for n, p in r["P"].items():
        p.lining, p.thick = {"body": 3, "sleeve": 3}.get(n, 0), 0.0026
    pcs = pair(r["P"])

    def pin(sw):
        return np.where(~of(sw, "sleeve"), 0.955 + 0.045 * sm(f.sh[1] - 0.16, f.sh[1] - 0.08, sw.P[:, 1]), 0.99 * rows_from_end(sw, "sleeve", 2))
    shop.hang("m", pcs, ["trousers"], pin, lambda s: sleeve_rest(f, s, s.P.copy(), 1.06, 0.03), body_gap=0.009, final_gap=0.003, mass=0.35, stiff=35, bend=4, frames=45,
              keep=lambda s: np.where(of(s, "sleeve"), 0.2, 0.9), relax=lambda s: 0.7 * by_armhole(s))
    P = {p.name: p for p in pcs}
    left = trunk_of(pcs)
    path = T.neck_path(P, r["kf"], r["kb"])
    a, _leaf = T.shirt_collar(f, left, path, stand=0.043, off=0.0085, front_drop=0.008)
    a.thick, a.lining, a.info["liner"] = 0.0028, 1, 1
    y0 = path[0, 1] - 0.004
    placket = strip(left, 0.016, -0.017, np.linspace(y0, hem + 0.003, 34), [0.0026, 0.0028, 0.0024, 0.0004], "placket", thick=0.002)
    trims = [a, a.mirror("cs"), placket]
    s2 = trunk_of(pcs, placket)
    for k in range(5):
        trims.append(T.button(s2, (0, y0 - 0.035 - 0.098 * k, 0), r=0.0105, h=0.0035, dome=0.55, paint="brass", name="button%d" % k))
    for sd in (1, -1):
        sl = P["sleeve" + ("" if sd > 0 else "R")]
        s3, j = T.Surface(D.Sewn([sl])), int(sl.P.shape[1] * 0.82)
        for k in range(2):
            i = sl.P.shape[0] - 3 - 2 * k
            trims.append(T.button(s3, sl.P[i, j], d=sl.P[i, j] - sl.P[i, :-1].mean(0), r=0.0075, h=0.003, dome=0.5, paint="brass", name="cb%d%d" % (sd > 0, k)))
    return Garment("student", "bomber", "m", pcs, trims, "tailored")


def workshirt(shop):
    """A labourer's round-necked, wide-sleeved cotton shirt, worn loose over the trousers."""
    f = shop.form("m")
    r = C.top(f, dict(hem=f.hip[1] - 0.055, step=0.0145, ease=lambda y: 0.026 + 0.010 * (1 - sm(0.9, 1.1, y)), ease_top=0.007, hang=0.95, arm_drop=0.15, shoulder=0.022,
                      neck_front=0.085, neck_back=0.010, neck_w=0.072, neck_pow=0.8, hem_dip=lambda t: 0.012 * np.exp(-((t - 0.45) / 0.12) ** 2),
                      sleeve=dict(end=-0.115, ease_top=0.030, ease_end=0.040, taper=1.0, min=0.012, round=0.75)))
    for n, p in r["P"].items():
        p.lining = {"body": 3, "sleeve": 5}.get(n, 0)
    r["P"]["body"].info["hem"] = r["P"]["sleeve"].info["hem"] = 0.02
    pcs = pair(r["P"])

    def pin(sw):
        return np.where(~of(sw, "sleeve"), sm(f.sh[1] - 0.04, f.sh[1] + 0.02, sw.P[:, 1]), 0.55 * rows_from_end(sw, "sleeve", 1))

    def rest(sw):
        q = sleeve_rest(f, sw, sw.P.copy(), 1.04, 0.06)
        q[~of(sw, "sleeve")] *= [1.05, 1, 1.05]
        return q
    shop.hang("m", pcs, ["worktrousers"], pin, rest, gap=0.004, body_gap=0.005, final_gap=0.0035, mass=0.2, stiff=15, bend=0.4, frames=60)
    P = {p.name: p for p in pcs}
    left = trunk_of(pcs)
    path = T.neck_path(P, r["kf"], r["kb"])
    S = C.resample(path, n=26)
    d = S - [0, 0, 0.5 * (S[0, 2] + S[-1, 2])]; d[:, 1] = 0; d /= np.linalg.norm(d, axis=1, keepdims=True)
    up = np.array([0, 1.0, 0])
    band = C.Piece("neckband", np.stack([S - d * 0.004 + up * 0.011, S + d * 0.0012 + up * 0.007, S + d * 0.004 + up * 0.001, left.near(S + d * 0.010 - up * 0.004, 0.0022)[0]]),
                   thick=0.002, stitch=[("b", 0.003)])
    y0 = path[0, 1] - 0.002
    placket = strip(left, 0.016, -0.016, np.linspace(y0, y0 - 0.33, 20), [0.0018, 0.0022, 0.0022, 0.0018], "placket", thick=0.0016, stitch=[("l", 0.003), ("r", 0.003), ("b", 0.003)])
    trims = [band, band.mirror("nb"), placket]
    s2 = trunk_of(pcs, placket)
    for k in range(5):
        trims.append(T.button(s2, (0, y0 - 0.018 - 0.07 * k, 0), r=0.0062, h=0.0026, name="button%d" % k))
    for sd in (1, -1):
        c = around(0.17, f.waist - 0.06, sd)
        trims.append(T.patch(left, [c(0.38), c(1.0), c(0.98, -0.125), c(0.40, -0.125)], "pocket%d" % (sd > 0), d=T.outward(), lift=0.0022, rows=9, cols=8,
                             stitch=[("t", 0.016), ("b", 0.003), ("l", 0.003), ("r", 0.003)]))
    return Garment("workshirt", "tee", "m", pcs, trims, "light")


def worktrousers(shop):
    """A labourer's wide cotton trousers, caught in at the shin."""
    return trousers(shop, "worktrousers", wide=lambda v: np.interp(v, [0, .12, .4, .68, .86, 1], [.68, .70, .74, .68, .46, .30]), hem=0.136, crease=0, atlas="light")


# ---------------------------------------------------------------- the raincoats

def raincoat(shop, name="raincoat", who="m", under=("trousers", "jacket"), hem=0.505, over=("tie", "shirt"), flare=0.03, wide=0.036):
    """A single-breasted, belted raincoat with a fly front and a broad collar."""
    f, man = shop.form(who), who == "m"
    belt = f.waist
    pinch = lambda y: np.exp(-((y - belt) / 0.045) ** 2)
    skirt = lambda y: 1 - sm(hem, belt, y)             # 0 at the belt .. 1 at the hem
    r = C.top(f, dict(hem=hem, step=0.0175, ease=lambda y: wide - 0.010 * pinch(y) + flare * skirt(y), ease_top=0.0235 if man else 0.017, hang=0.85,
                      arm_drop=0.150 if man else 0.134, shoulder=0.010 if man else 0.002, pad=0.002, neck_front=0.056, neck_back=0.006, neck_w=0.084 if man else 0.070, neck_pow=0.9,
                      sleeve=dict(end=0.012, ease_top=0.025 if man else 0.018, ease_end=0.034 if man else 0.026, taper=1.0, min=0.021 if man else 0.012)))
    for n, p in r["P"].items():
        p.lining, p.thick = {"body": 4, "sleeve": 4}.get(n, 0), 0.0024
    r["P"]["body"].info["hem"] = 0.03
    pcs = pair(r["P"])

    def pin(sw):
        y = sw.P[:, 1]
        p = np.maximum(sm(f.sh[1] - 0.10, f.sh[1] - 0.02, y), 0.99 * np.exp(-((y - belt) / 0.02) ** 4))
        return np.where(~of(sw, "sleeve"), np.maximum(p, np.where(y > belt, 0.55, 0.45)), 0.99 * rows_from_end(sw, "sleeve", 2))

    def rest(sw):
        q = sleeve_rest(f, sw, sw.P.copy(), 1.06, 0.03)
        tor = ~of(sw, "sleeve")
        k = 1 + 0.025 * skirt(sw.P[tor, 1])
        q[tor] = q[tor] * np.stack([k, np.ones_like(k), k], -1)
        return q
    shop.hang(who, pcs, list(under), pin, rest, over_only=over, body_gap=0.010, final_gap=0.0055, mass=0.3, stiff=30, bend=1.6, frames=60,
              keep=lambda s: np.where(of(s, "sleeve"), 0.2, 0.5), relax=lambda s: 0.85 * np.maximum(sm(f.sh[1] - 0.14, f.sh[1] - 0.03, s.P[:, 1]) * ~of(s, "sleeve"), by_armhole(s, 0.075)))
    P = {p.name: p for p in pcs}
    left = trunk_of(pcs)
    path = T.neck_path(P, r["kf"], r["kb"])
    a, b = T.shirt_collar(f, left, path, stand=0.030, leaf=0.062, point=0.088, spread=0.074, off=0.020 if man else 0.013, flare=0.014, front_drop=0.010)
    a.thick = b.thick = 0.003
    # Worn open at the throat: the stand stops where the leaves do, and never crosses the front.
    front = b.P[..., 2] > 0.04
    xf = np.abs(b.P[..., 0][front]).min()
    keep = ~((a.P[..., 2] > 0.04) & (np.abs(a.P[..., 0]) < xf + (0.012 if man else 0.022))).any(0)      # its end is out of sight behind the leaf
    a.P, a.s, a.ok = a.P[:, keep], a.s[keep] - a.s[keep][0], a.ok[:, keep[:-1] & keep[1:]]
    clear(shop, [a, b], [u for u in list(under) + list(over) if u not in ("trousers", "skirt")], gap=0.0045 if man else 0.0022)
    sg = -1 if man else 1                              # men button left over right, women right over left
    foot = P["body"].P[-1]                             # the front hem hangs where the drape left it
    foot = max(foot[(np.abs(foot[:, 0]) < 0.05) & (foot[:, 2] > 0), 1].max(), P["bodyR"].P[-1][np.abs(P["bodyR"].P[-1][:, 0]) < 0.05][:, 1].max()) + 0.002
    placket = strip(left, 0.026 * sg * -1, 0.030 * sg, np.linspace(path[0, 1] - 0.002, foot, 44), [0.0026, 0.0026, 0.0026, 0.0022, 0.0004], "placket", thick=0.0022,
                    stitch=[("l", 0.034), ("r", 0.005)])
    trims = [a, a.mirror("cs"), b, b.mirror("cl"), placket]
    s2 = trunk_of(pcs, placket)
    trims.append(T.button(s2, (0, path[0, 1] - 0.022, 0), r=0.0105, name="button0"))
    bt = belt_ring(s2, belt, 0.044, 0.02, stitch=[("t", 0.004), ("b", 0.004)])
    trims.append(bt)
    u = np.linspace(0.012, 0.125, 9) * -sg             # the free end, past the buckle
    end = np.stack([u, belt - 0.002 - np.abs(u) * 0.12, np.zeros(9)], -1)
    trims.append(T.ribbon(trunk_of(pcs, placket, bt), end, 0.042, "beltend", lift=0.0034, cols=4, stitch=[("t", 0.004), ("b", 0.004)]))
    z = T.Surface(D.Sewn([bt])).cast((0, belt, 0), (0, 0, 1))[0][2] + 0.0062
    k = np.linspace(0, 2 * np.pi, 25)
    box = lambda v, h: np.sign(v) * np.abs(v) ** 0.35 * h
    trims.append(FH.tube(np.stack([box(np.cos(k), 0.021), belt + box(np.sin(k), 0.029), z - 3.1 * (np.cos(k) * 0.021) ** 2], -1), 0.0032, "buckle", "buckle", 8))
    for sd in (1, -1):                                 # slanted hand pockets and cuff straps
        c = around(0.18, belt - 0.075, sd)
        trims.append(T.patch(left, [c(0.78), c(0.98, 0.006), c(1.22, -0.150), c(1.02, -0.158)], "welt%d" % (sd > 0), d=T.outward(), lift=0.0030, rows=9, cols=4,
                             stitch=[("l", 0.004), ("r", 0.004), ("t", 0.004), ("b", 0.004)]))
        sl = P["sleeve" + ("" if sd > 0 else "R")]
        st = cuff(sl, "cuffstrap%d" % (sd > 0), 4, out=0.0032, length=0.062, stitch=[("t", 0.004), ("b", 0.004)])
        g = st.P
        st.P = np.stack([g[0] + (g[-1] - g[0]) * v for v in np.linspace(0.05, 0.60, 4)])
        trims.append(st)
        q = sl.P[-3, int(sl.P.shape[1] * 0.70)]
        trims.append(T.button(T.Surface(D.Sewn([st])), q, d=q - sl.P[-3, :-1].mean(0), r=0.0085, name="cb%d" % (sd > 0)))
    return Garment(name, "jeans", who, pcs, trims, "tailored" if man else "ladies")


def raincoat_w(shop):
    return raincoat(shop, "raincoat_w", "f", ("dress",), 0.445, over=("blouse", "skirt"), flare=0.030, wide=0.026)


# ---------------------------------------------------------------- women

def dress(shop):
    """A sheath dress: jewel neck, short set-in sleeves, darted to the waist, hem at the knee."""
    f = shop.form("f")
    hem = f.kn[1] + 0.012
    r = C.top(f, dict(hem=hem, step=0.0150, ease=lambda y: 0.0075 + 0.004 * (1 - sm(f.kn[1], f.hip[1], y)), ease_top=0.0045, hang=0.42, arm_drop=0.108, shoulder=0.002,
                      neck_front=0.046, neck_back=0.010, neck_w=0.066, neck_pow=0.75,
                      sleeve=dict(end=-0.262, start=0.13, ease_top=0.009, ease_end=0.012, taper=1.0, min=0.006, step=0.013)))
    for n, p in r["P"].items():
        p.lining = {"body": 5, "sleeve": 4, "front": 1, "back": 1}[n]
    r["P"]["body"].info.update(waist_seam=f.waist - hem, darts=1)
    pcs = pair(r["P"])

    def pin(sw):
        y = sw.P[:, 1]
        return np.where(~of(sw, "sleeve"), np.maximum(sm(f.sh[1] - 0.06, f.sh[1], y), 0.35 + 0.45 * sm(f.hip[1] - 0.25, f.hip[1] - 0.03, y)), 0.7 * rows_from_end(sw, "sleeve", 1))

    def rest(sw):
        q = sw.P.copy()
        k = 1 + 0.025 * (1 - sm(f.waist, f.waist + 0.1, q[:, 1]))
        q[:, 0] *= k; q[:, 2] *= k
        q[:, 1] -= (f.sh[1] - np.minimum(q[:, 1], f.sh[1])) * 0.015
        return q
    shop.hang("f", pcs, [], pin, rest, gap=0.004, body_gap=0.0045, mass=0.25, stiff=22, bend=1.2, frames=45)
    b = belt_ring(trunk_of(pcs), f.waist, 0.022, 0.03, lift=0.0022, cols=3, stitch=[("t", 0.0025), ("b", 0.0025)])
    z = T.Surface(D.Sewn([b])).cast((0, f.waist, 0), (0, 0, 1))[0][2] + 0.0035
    k = np.linspace(0, 2 * np.pi, 21)
    return Garment("dress", "jeans", "f", pcs, [b, FH.tube(np.stack([np.cos(k) * 0.0145, f.waist + np.sin(k) * 0.0145, np.full(21, z)], -1), 0.0022, "buckle", "buckle", 8)], "ladies")


def blouse(shop):
    """A white blouse: small rounded collar, pearl buttons, long sleeves gathered into narrow cuffs."""
    f = shop.form("f")
    r = C.top(f, dict(hem=f.waist - 0.045, step=0.0135, ease=lambda y: 0.004 + 0.013 * sm(f.waist - 0.01, f.waist + 0.07, y), ease_top=0.0045, hang=0.75, arm_drop=0.108, shoulder=0.002,
                      neck_front=0.044, neck_back=0.006, neck_w=0.056, neck_pow=0.9,
                      sleeve=dict(end=0.004, ease_top=0.011, ease_end=0.016, taper=1.0, min=0.006)))
    r["P"]["front"].info["placket"] = r["P"]["body"].info["placket"] = 1
    pcs = pair(r["P"])
    y0 = f.waist - 0.015

    def pin(sw):
        y = sw.P[:, 1]
        p = np.where(~of(sw, "sleeve"), np.maximum(sm(f.sh[1] - 0.03, f.sh[1] + 0.03, y), 1 - sm(y0 - 0.02, y0, y)), 0)
        return np.maximum(p, rows_from_end(sw, "sleeve", 3))

    def rest(sw):
        q = sleeve_rest(f, sw, sw.P.copy(), 1.09, 0.12)
        tor = ~of(sw, "sleeve")
        q[tor] = q[tor] * [1.07, 1, 1.07]
        q[:, 1] -= np.where(tor, (f.sh[1] - np.minimum(sw.P[:, 1], f.sh[1])) * 0.06, 0)
        return q
    shop.hang("f", pcs, [], pin, rest, gap=0.004, mass=0.11, stiff=12, bend=0.10, frames=50)
    P = {p.name: p for p in pcs}
    surf = trunk_of(pcs)
    path = T.neck_path(P, r["kf"], r["kb"])
    a, b = T.shirt_collar(f, surf, path, stand=0.020, leaf=0.040, point=0.048, spread=0.040, rounded=0.012, front_drop=0.004)
    trims = [a, a.mirror("cs"), b, b.mirror("cl")]
    for n in ("sleeve", "sleeveR"):
        trims.append(cuff(P[n], "cuff" + n[6:], 5, length=0.042, stitch=[("t", 0.004), ("b", 0.004)], lining=1))
    for k in range(6):
        trims.append(T.button(surf, (0.0, path[0, 1] - 0.022 - 0.058 * k, 0), r=0.0052, h=0.0022, dome=0.3, paint="pearl", name="b%d" % k))
    return Garment("blouse", "tee", "f", pcs, trims, "ladies")


def pleated(shop):
    """A knee-length skirt, knife pleats pressed from a hip yoke."""
    f = shop.form("f")
    yw, hem = f.waist - 0.004, f.kn[1] - 0.004
    npl, per = 11, 5
    N = npl * per
    ph = (np.arange(N + 1) % per) / per
    saw = np.where(ph < 0.79, ph / 0.79, (1 - ph) / 0.21)

    def outline(y):
        c = f.trunk(y, 0.0085 + 0.006 * (1 - sm(yw - 0.04, yw, y)), 1.0)
        z = float(np.interp(y, f.ys, f.zc))
        o = c - [0, z]
        r = np.linalg.norm(o, axis=1, keepdims=True)
        o = o * (1 + 0.038 * (1 - sm(hem, yw - 0.10, y)) / np.maximum(r, 0.05))
        p = C.resample(o, n=N + 1)
        n = p / np.maximum(np.linalg.norm(p, axis=1, keepdims=True), 1e-9)
        d = (0.0010 + 0.0125 * (1 - sm(hem, yw - 0.085, y))) * saw * (1 - sm(yw - 0.12, yw - 0.06, y))
        p = p + n * d[:, None]
        p[0, 0] = p[-1, 0] = 0
        return p + [0, z]
    G = []
    for y in np.linspace(yw, hem, int(round((yw - hem) / 0.019)) + 1):
        q = outline(y)
        G.append(np.stack([q[:, 0], np.full(N + 1, y), q[:, 1]], -1))
    pcs = pair({"skirt": C.Piece("skirt", np.array(G), lining=5, thick=0.0014, pleats=per, hem=0.03)})
    shop.hang("f", pcs, [], lambda sw: np.maximum(sm(yw - 0.14, yw - 0.09, sw.P[:, 1]), 0.62), lambda s: s.P * [1.02, 1.0, 1.02], over_only=["blouse"], gap=0.004, body_gap=0.005,
              final_gap=0.0025, mass=0.2, stiff=20, bend=1.5, frames=35)
    b = belt_ring(T.Surface(D.Sewn(pcs)), yw - 0.013, 0.030, 0.03, "waistband", lift=0.0016, stitch=[("t", 0.003), ("b", 0.003)], lining=2)
    return Garment("skirt", "jeans", "f", pcs, [b], "ladies")


# ---------------------------------------------------------------- shoes and hats

def _both(ps):
    return [q for p in ps for q in (p, p.mirror(p.name + "R"))]


def shoes(shop):
    top = lambda t: 0.066 + 0.006 * (1 - sm(0.0, 0.10, t)) - 0.013 * np.exp(-((t - 0.20) / 0.08) ** 2) + 0.022 * sm(0.27, 0.42, t)
    return Garment("shoes", "trainers", "m", _both(FH.shoe(shop.form("m"), dict(kind="oxford", throat=0.445, topline=top, close=0.10))), [], "light")


def tabi(shop):
    """Split-toed canvas work boots."""
    return Garment("tabi", "trainers", "m", _both(FH.shoe(shop.form("m"), dict(kind="tabi", throat=0.36, topline=lambda t: 0.150, reach=0.20, ring=True, split=True, close=0.10, block=False, heel=0.0075, sole=0.006, toe=0.008,
                   point=2.8, taper=0.72, paint="canvas", hug=0.0045, box=0.030, rows=14, spring=0.003))), [], "light")


def pumps(shop):
    top = lambda t: 0.036 + 0.018 * (1 - sm(0.0, 0.16, t)) - 0.006 * np.exp(-((t - 0.45) / 0.15) ** 2)
    return Garment("pumps", "trainers", "f", _both(FH.shoe(shop.form("f"), dict(kind="pump", throat=0.735, topline=top, close=0.30, heel=0.024, heel_len=0.20, slim=0.70, sole=0.0035, under=0.0050, toe=0.018, point=1.9, u=2.0,
                   taper=0.60, ease=0.003, welt=0.0012, box=0.026, rake=0.006, spring=0.003))), [], "ladies")


def fedora(shop):
    return Garment("fedora", "hat", "m", FH.fedora(shop.form("m")), [], "light")


def cap(shop):
    return Garment("cap", "hat", "m", FH.police_cap(shop.form("m")), [], "light")


MORE = dict(waistcoat=waistcoat, barman=barman, student=student, raincoat=raincoat, workshirt=workshirt, worktrousers=worktrousers, shoes=shoes, tabi=tabi,
            fedora=fedora, cap=cap, blouse=blouse, skirt=pleated, dress=dress, raincoat_w=raincoat_w, pumps=pumps)
