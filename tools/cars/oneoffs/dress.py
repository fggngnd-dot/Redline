"""Detail raise (vvslov 12-25, "crazy detailed"): the parts a real engine bay, cabin and living space carry that a
model usually skips. Shared by every Collection car, chosen by layout and year so no two bays read the same.

  engine(): dressing that rides on the engine itself (and rocks with it on its mounts): dipstick, oil filler,
            wiring harness with a connector at every injector or coil, fuel rail and injectors, coil-on-plug packs
            and an intake plenum on the modern V8s, PCV and vacuum lines, A/C compressor and power-steering pump on
            their own belts, the alternator's charge lead, heat shields over the exhaust manifolds, oil filter,
            engine mounts and the maker's emission label.
  bay():    what is bolted to the body round it: ABS pump and its brake lines, a strut brace where the hood clears
            it, a quilted firewall pad, the main harness down the inner wing, the hood's prop rod, a horn, labels.
  cabin():  seat belts with tongues and buckles, sun visors, dome lamp, grab handles, a centre console with
            cup holders and switches, a hazard switch, door pockets and window switches, sill plates.
  house():  a lived-in motorhome body: floor, panelled walls and ceiling, dinette, galley, bathroom, lounge,
            fridge, wardrobe, rear bed, lockers, lamps, vents, curtains (spec key "house").

Every piece is placed from the car's own numbers and kept clear of the engine, the shut hood, the wheels and the
parts already there; a piece that can't be placed cleanly is left out rather than forced in.
"""
import os
import numpy as np
from parts import *
DBG = os.environ.get("DRESSDBG"); DBG_TAG = [""]

HARN = tone((.025, .025, .027)); CONN = tone((.20, .20, .21)); CONN2 = tone((.42, .40, .36)); CORR = tone((.035, .035, .037))
YEL = tone((.95, .74, .06)); LABEL = tone((.90, .89, .84)); INK = tone((.06, .06, .06)); BRAID = metal((.62, .62, .64), .30)


def _hose(p, pts, r, lk, m=5, n=8):
    tube(p, catmull([np.asarray(q, float) for q in pts], m), r, lk, n)


def _harness(p, pts, r=.0075, clips=4):
    """A loom in its ribbed sleeve: the tube, then rings every few cm (the corrugation shows as bands)."""
    P = catmull([np.asarray(q, float) for q in pts], 6); tube(p, P, r, CORR, 8)
    d = np.cumsum(np.r_[0, np.linalg.norm(np.diff(P, axis=0), axis=1)])
    for s in np.arange(.012, d[-1] - .01, .018):
        i = min(np.searchsorted(d, s), len(P) - 1); t = P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]
        if np.linalg.norm(t) > 1e-6: torus(p, P[i], t, r + .0005, .0012, HARN, 10, 4)
    return P


def _plug(p, at, normal, lk=CONN, size=(.011, .008, .013)):
    """A wiring connector: the body and its latch tab."""
    B = frame(np.asarray(normal, float)); box(p, at, size, lk, B, .002); box(p, at + B[:, 2] * size[2] * .2 + B[:, 1] * (size[1] + .002), (size[0] * .55, .0018, size[2] * .5), HARN, B, .0005)


def engine(p, kind, c, hl, cyls, pt, yr, flathead, modern, cover=None):
    c = np.asarray(c, float); A = lambda *q: c + np.array(q, float); f = A(0, 0, hl + .012)
    if kind == "ev":
        _harness(p, [A(-.18, .25, -.10), A(-.05, .27, 0), A(.10, .26, .10), A(.22, .21, .14)], .009)   # high-voltage loom (its orange runs stay)
        for x in (-.12, .0, .12): _plug(p, A(x, .262, .14), Yu, tone((.90, .38, .04)))
        box(p, A(.0, .265, -.08), (.05, .002, .025), LABEL, None, 0); text(p, "HIGH VOLTAGE", .007, A(.0, .2675, -.08), Xl, -Zf, INK, .0003)
        return
    zc = [-hl + pt * (i + .5) + .02 for i in range(cyls)]
    v = kind[0] == "v"
    # dipstick with its yellow loop, between two exhaust ports on the side away from the intake
    if v: d0, d1 = A(-.14, .06, hl - .02), A(-.16, .40, hl + .01)
    elif kind == "flat": d0, d1 = A(-.06, .12, -hl - .02), A(-.07, .34, -hl - .04)
    else: zd_ = zc[0] + pt / 2 if cyls > 1 else 0; d0, d1 = A(-.112, -.05, zd_), A(-.13, .37, zd_)
    cyl(p, d0, d1, .0045, STEEL, 8); torus(p, d1 + (0, .018, 0), Xl, .016, .0035, YEL, 18, 6)
    # oil filler cap with its print
    if not v and kind != "flat":
        o = A(-.035, .369, -hl * .45); lathe(p, [(.022, 0), (.024, .004), (.024, .014), (.020, .018), (0, .018)], o, Yu, tone((.92, .76, .06)) if yr >= 1985 else BLK, 20); text(p, "OIL", .010, o + (0, .0185, 0), Xl, -Zf, INK, .0003)
    # the maker's emission label on the rocker cover (from 1968)
    if yr >= 1968 and not v and kind != "flat":
        o = A(.0, .3695, hl * .35); box(p, o, (.045, .0006, .020), LABEL, None, 0)
        text(p, "VEHICLE EMISSION CONTROL", .0042, o + (0, .0008, .008), Xl, -Zf, INK, .0002)
        [box(p, o + (-.035 + .012 * k, .0008, -.006), (.004, .0002, .004), INK) for k in range(6)]
    if v:
        banks = []
        for s in (-1, 1):
            B = np.stack([rot(Zf, -45 * s) @ Xl, rot(Zf, -45 * s) @ Yu, Zf], 1); h = c + B @ np.array([0, .27, 0]); banks.append((s, B, h))
            o = h + B[:, 1] * .104 + B[:, 2] * hl * (-.70 * s)   # an oil filler in each cover, front of one bank and back of the other
            lathe(p, [(.019, 0), (.021, .004), (.021, .013), (.017, .016), (0, .016)], o, B[:, 1], tone((.92, .76, .06)) if yr >= 1985 else BLK, 18)
        if modern:
            # intake plenum: a ribbed cast-plastic manifold over the valley, the throttle body at its nose
            PL = tone((.09, .09, .095)); box(p, A(0, .345, 0), (.115, .045, hl * .80), PL, None, .03)
            for z in np.linspace(-hl * .7, hl * .7, 9): box(p, A(0, .392, z), (.095, .004, .004), PL, None, .002)
            for s, B, h in banks:
                for z in zc: box(p, A(s * .095, .315, z), (.022, .028, .030), PL, None, .008)   # each runner down to its port
            tb0 = A(0, .35, hl * .80); cyl(p, tb0, tb0 + (0, 0, .06), .042, ALU, 24, bevel=.004); torus(p, tb0 + (0, 0, .055), Zf, .044, .004, STEEL, 24, 6)
            box(p, tb0 + (.05, 0, .03), (.012, .025, .02), BLK, None, .003); _plug(p, tb0 + (.064, .01, .03), Xl)   # throttle motor and its plug
            box(p, A(0, .396, -hl * .15), (.05, .0006, .025), metal((.10, .10, .11), .35), None, 0); text(p, "3.0" if cyls == 3 else "4.4", .018, A(.0, .397, -hl * .15), Xl, -Zf, tone((.70, .70, .72)), .0005)   # dark anodised size plate (a pale one read as a missing texture from above)
            if cover:   # the moulded engine cover over the plenum: textured black, the maker's name and the size raised on it, a coloured inlay, four bolts through grommets
                from eracab import pod
                CV = look(PLAIN, (.050, .050, .054), .40); col = cover.get("col", (.62, .06, .05))
                zs_ = np.linspace(-hl * .86, hl * .70, 9); pod(p, [A(0, .430, z) for z in zs_], np.linspace(.17, .19, 9), .030, Yu, CV, 5, 36, endr=.9, lean=np.c_[np.zeros(9), .010 * np.sin(np.linspace(0, np.pi, 9))])
                for sx in (-1, 1): pod(p, [A(sx * .135, .465, z) for z in np.linspace(-hl * .70, hl * .50, 6)], .010, .004, Yu, look(PLAIN, col, .5), 4, 16, endr=.9)   # the inlays down each side
                for k, z in enumerate(np.linspace(-hl * .52, hl * .20, 6)): box(p, A(0, .468, z), (.085, .0025, .006), CV, None, .002)   # cast ribs between them
                for sx in (-1, 1):
                    for z in (-hl * .74, hl * .58): q = A(sx * .150, .462, z); cyl(p, q, q + (0, .004, 0), .014, RUB, 16); bolt(p, q + (0, .004, 0), Yu, .0065, STEEL)
                # the lettering big and bold, bright cast silver, the size on a red-edged plate: it must read from the
                # fender with the hood up
                text(p, cover.get("name", "V8"), .046, A(0, .4705, hl * .40), Xl, -Zf, look(PLAIN, (.80, .80, .82), .7), .0022, bold=.05)
                sq = A(0, .4705, -hl * .66); box(p, sq, (.060, .0020, .022), look(PLAIN, col, .5), None, .004); box(p, sq + (0, .0012, 0), (.055, .0016, .018), CV, None, .003)
                text(p, cover.get("size", ""), .030, sq, Xl, -Zf, look(PLAIN, (.80, .80, .82), .7), .0035, bold=.05)
            # coil-on-plug: a coil on every plug well, its connector, and a harness down each cover
            for s, B, h in banks:
                pts = []
                for z in zc:
                    q = h + B[:, 1] * .124 + B[:, 0] * s * .012 + Zf * z; box(p, q, (.019, .020, .024), BLK, B, .004); _plug(p, q + B[:, 1] * .022 + B[:, 0] * s * .002, B[:, 1], CONN2)
                    bolt(p, q + B[:, 0] * s * .026 + B[:, 1] * -.012, B[:, 1], .0045, STEEL); pts.append(q + B[:, 1] * .030 - B[:, 0] * s * .030)
                P = _harness(p, [pts[0] + Zf * (pt * .6)] + pts + [pts[-1] - Zf * (pt * .7)], .0065)
            # fuel rails along the runners, an injector at each port
            for s, B, h in banks:
                tube(p, [A(s * .125, .300, zc[0] - .04), A(s * .125, .300, zc[-1] + .04)], .008, ALU, 10)
                for z in zc: cyl(p, A(s * .125, .292, z), A(s * .125, .262, z), .0065, tone((.10, .10, .55)), 10); _plug(p, A(s * .138, .300, z), Xl * s, CONN)
            _hose(p, [A(.125, .300, zc[0] - .04), A(.12, .30, -hl - .05), A(.10, .12, -hl - .10)], .0045, BRAID)
        else:
            for s, B, h in banks:   # the harness and the injector or plug-wire looms along the valley sides
                _harness(p, [A(s * .11, .33, -hl * .85), A(s * .115, .335, 0), A(s * .11, .33, hl * .85)], .006)
            if kind == "v12" and yr < 1990:   # a braided fuel log feeds every carburettor
                tube(p, [A(0, .40, -hl * .9), A(0, .40, hl * .9)], .006, BRAID, 8)
                for k in range(6): zc_ = -hl + hl * (k + .5) / 3; _hose(p, [A(0, .40, zc_), A(.035, .39, zc_), A(.05, .36, zc_)], .0035, BRAID, 4, 6)
                cyl(p, A(0, .40, hl * .92), A(0, .40, hl * .97), .012, ALU, 12)
    elif kind != "flat":
        # fuel rail and injectors on the intake runners (from 1982), a loom with a plug at each
        if yr >= 1982:
            tube(p, [A(.13, .255, zc[0] - .04), A(.13, .255, zc[-1] + .04)], .009, ALU, 10)
            for z in zc: cyl(p, A(.13, .250, z), A(.13, .222, z), .0065, tone((.10, .10, .55)), 10)
            _hose(p, [A(.13, .255, zc[0] - .04), A(.14, .25, -hl - .06), A(.15, .12, -hl - .08)], .005, BRAID)
        pts = [A(.085, .335, z) for z in zc]; _harness(p, [pts[0] + (0, 0, -.06)] + pts + [A(.10, .32, hl + .02), A(.16, .22, hl - .10)], .0065)
        for z in zc:
            if yr >= 1982: _plug(p, A(.13, .268, z), Yu); _hose(p, [A(.13, .275, z), A(.11, .31, z), A(.088, .332, z)], .0022, HARN, 3, 5)
        # PCV hose from the cover to the intake
        _hose(p, [A(.03, .372, -hl * .55), A(.06, .40, -hl * .62), A(.14, .30, -hl * .72), A(.16, .235, -hl * .75)], .0065, RUB2)
        lathe(p, [(.010, 0), (.010, .010), (.007, .012)], A(.03, .369, -hl * .55), Yu, RUB, 12)
    # vacuum lines: thin coloured hoses between the intake and the firewall side, as the routing label shows
    if yr >= 1970 and kind != "flat":
        for k, col in enumerate(((.10, .20, .65), (.85, .65, .10), (.05, .05, .05))):
            x0 = .16 if not v else .06 + .02 * k
            _hose(p, [A(x0, .24 if not v else .37, -hl * .2 - .05 * k), A(x0 + .03, .30 if not v else .40, -hl * .5 - .05 * k), A(.06 + .03 * k, .30, -hl - .06)], .0028, tone(col), 4, 5)
    # A/C compressor (from 1968) and the power-steering pump (from 1958), each on its own belt from the crank
    if yr >= 1958 and kind != "flat":
        pp = np.array([.16, -.045]); cyl(p, f + (pp[0], pp[1], -.01), f + (pp[0], pp[1], -.12), .040, metal((.40, .40, .42), .4), 18, bevel=.006)
        lathe(p, [(0, 0), (.032, 0), (.032, .006), (.026, .009), (.032, .012), (.032, .018), (0, .018)][::-1], f + (pp[0], pp[1], .0), Zf, STEEL, 18)
        r0 = f + (pp[0], pp[1] + .05, -.06); cyl(p, r0, r0 + (0, .03, 0), .022, tone((.86, .84, .76)), 16); cyl(p, r0 + (0, .03, 0), r0 + (0, .042, 0), .016, BLK, 14)   # its fluid reservoir and cap
        _hose(p, [r0 + (.01, .02, -.02), r0 + (.03, .00, -.08), A(.20, -.12, hl * .3)], .007, RUB2)
        an = [(0 + .080 * np.cos(a), -.08 + .080 * np.sin(a)) for a in np.linspace(np.pi * .55, np.pi * 1.6, 8)] + [(pp[0] + .032 * np.cos(a), pp[1] + .032 * np.sin(a)) for a in np.linspace(-np.pi * .45, np.pi * .55, 8)]
        tube(p, f + np.c_[np.array(an), np.full(len(an), .022)], .0045, RUB, 6, closed=True)
    if yr >= 1968 and kind != "flat":
        ac = np.array([-.175, -.10]); cyl(p, f + (ac[0], ac[1], -.0), f + (ac[0], ac[1], -.16), .050, ALU, 22, bevel=.008)
        for z in np.linspace(-.03, -.13, 6): torus(p, f + (ac[0], ac[1], z), Zf, .050, .002, metal((.62, .63, .65), .3), 22, 4)
        lathe(p, [(0, 0), (.046, 0), (.046, .007), (.040, .010), (.046, .013), (.046, .020), (0, .020)][::-1], f + (ac[0], ac[1], .002), Zf, STEEL, 22); cyl(p, f + (ac[0], ac[1], .022), f + (ac[0], ac[1], .028), .022, BLK, 16)   # the clutch face
        an = [(.080 * np.cos(a), -.08 + .080 * np.sin(a)) for a in np.linspace(-np.pi * .55, -np.pi * 1.45, 8)] + [(ac[0] + .046 * np.cos(a), ac[1] + .046 * np.sin(a)) for a in np.linspace(np.pi * .55, np.pi * 1.45, 8)]
        tube(p, f + np.c_[np.array(an), np.full(len(an), .034)], .0045, RUB, 6, closed=True)
        for k, r_ in ((0, .009), (1, .006)):   # suction and discharge lines up the side, aluminium with black hose sections
            a0 = f + (ac[0] - .02 + .04 * k, ac[1] + .05, -.09); _hose(p, [a0, a0 + (-.02, .08, -.02), A(-.23 + .03 * k, .16, hl * .2), A(-.22 + .03 * k, .25, -hl * .5)], r_, ALU if k else RUB2)
    # the alternator's charge lead in a red boot, and the engine's own loom off its back
    if kind != "flat":
        a0 = f + (.17, .15, -.17); lathe(p, [(.010, 0), (.012, .012), (.006, .018)], a0, -Zf, tone((.70, .06, .04)), 10)
        _hose(p, [a0 - (0, 0, .015), A(.15, .14 if not v else .25, hl - .30), A(.10, .30, -hl * .3)], .0042, tone((.70, .06, .04)))
    # heat shields over the exhaust manifolds (from 1975): pressed aluminium with stiffening ribs
    if yr >= 1975 and kind != "flat":
        if v:
            for s in (-1, 1):
                B = frame(np.array([s, -.25, 0.])); q = A(s * .325, -.02, 0); box(p, q, (.075, .004, hl * .85), ALU, B, .006)
                for z in np.linspace(-hl * .7, hl * .7, 7): box(p, q + B[:, 2] * .006 + Zf * z, (.07, .002, .004), BRUSH, B, .001)
        else:
            q = A(-.255, .08, 0); box(p, q, (.002, .10, hl * .88), ALU, None, .002)
            for z in np.linspace(-hl * .75, hl * .75, 9): box(p, q - (.003, 0, 0) + (0, 0, z), (.002, .085, .004), BRUSH, None, .001)
    # oil filter and engine mounts
    if kind != "flat":
        of = A(.11 if not v else .17, -.09, -hl * .25); cyl(p, of, of + (.085, -.02, 0), .042, tone((.82, .36, .06)) if yr % 2 else tone((.10, .22, .55)), 18, bevel=.008)
        for s in (-1, 1):
            m0 = A(s * (.13 if not v else .20), -.13, hl * .35); box(p, m0, (.025, .022, .030), RUB, None, .006); box(p, m0 + (s * .03, 0, 0), (.006, .045, .045), STEEL, None, .002); bolt(p, m0 + (s * .037, .02, .02), Xl * s, .006, STEEL)


# --- the bay round the engine -------------------------------------------------------------------------------------

class _Room:
    """The free space of a bay: under the shut hood (its own inner skin less 12 mm), inside the inner wings, above
    the splash shield, out of the front wheels' swept space and clear of the engine and of every part already in."""

    def __init__(s, c, M):
        from scipy.spatial import cKDTree
        s.c, s.S, s.K = c, c.S, c._bayk; S = c.S; s.R, s.zf, s.clr = S["R"], S["zf"], S["clr"]
        HP = np.concatenate([ch[0] for ch in M["hood"].ch]); HP = np.r_[HP, HP * (-1, 1, 1)]; s.low = {}
        for k, y in zip(s.g(HP), HP[:, 1]): s.low[k] = min(s.low.get(k, 9.), y)
        obs = [ch[0] for ch in M["body"].ch if id(ch[0]) in c._bay_ids] + ([ch[0] for ch in M["engine"].ch] if "engine" in M else [])
        s.obs = [np.concatenate(obs)] if obs else []; s.kd = cKDTree(s.obs[0]) if obs else None; s.cKDTree = cKDTree

    def g(s, P): return [tuple(t) for t in np.floor(P[:, [0, 2]] / .02).astype(int)]

    def ceil(s, P): return np.array([s.low.get(k, s.K["roof"](z) + .05) for k, z in zip(s.g(P), P[:, 2])]) - .012

    def ok(s, P, gap=.006, under=True, front=False):
        r = s.why(P, gap, under, front)
        if r and DBG: print("DRESS no:", DBG_TAG[0], r, flush=True)
        return not r

    def why(s, P, gap, under, front=False):
        K = s.K; x, y, z = P[:, 0], P[:, 1], P[:, 2]
        if under and np.any(y > s.ceil(P)): return "hood %.3f" % float((y - s.ceil(P)).max())
        if (np.any(z > K["zr"] + .02) and not front) or np.any(z < K["zfw"] - .004): return "z"
        if np.any(np.abs(x) > np.array([K["W"](q) for q in z]) + .005): return "wall"
        if np.any(y < s.clr + .10): return "low"
        dz = np.abs(z - s.zf); xin = s.S["trf"] / 2 - s.S["tw"] / 2   # the front tyre's swept space: its round profile, lifted by full bump, swung inward at the ends by full lock
        top = s.R + .075 + np.sqrt(np.clip((s.R + .035) ** 2 - dz ** 2, 0, None))
        wl = (dz < s.R + .035) & (y < top) & (np.abs(x) > xin - .03 - .24 * np.clip(dz / s.R, 0, 1))
        if wl.any(): i = np.argmax(wl); return "wheel at %s top %.3f xin %.3f R %.3f zf %.3f" % (np.round(P[i], 3), top[i], xin, s.R, s.zf)
        if s.kd is not None and s.kd.query(P)[0].min() < gap: d, j = s.kd.query(P); i = np.argmin(d); return "hits %.3f at %s obstacle %s" % (d[i], np.round(P[i], 3), np.round(np.concatenate(s.obs)[j[i]], 3))
        return ""

    def put(s, B, t, gap=.006, under=True, tag=None, front=False):
        if tag: DBG_TAG[0] = tag
        """Adds part t's chunks to B if every point of them is free room; True if it went in."""
        if not t.ch: return False
        P = np.concatenate([ch[0] for ch in t.ch])
        if not s.ok(P, gap, under, front): return False
        B.ch += t.ch; s.c._bay_ids |= {id(ch[0]) for ch in t.ch}; s.obs.append(P); s.kd = s.cKDTree(np.concatenate(s.obs)); return True


def bay(c, M):
    if c.lod != 0 or not hasattr(c, "_bayk") or "hood" not in M or not M["hood"].ch: return
    S = c.S; yr = S["year"]; B = M["body"]; K = c._bayk; roof, W, zr, zfw, xw = K["roof"], K["W"], K["zr"], K["zfw"], K["xw"]
    rm = _Room(c, M); R, zf = S["R"], S["zf"]; rad = S.get("radiator"); PLS = look(PLAIN, (.062, .062, .067), .35); SAT = PNT if yr >= 1955 else tone((.42, .42, .43))
    def T(): return Part("t")
    # the cowl: a black plastic panel across the back of the bay under the windscreen, slotted for the cabin's fresh air
    xc = min(W(zfw + .08) - .05, .72); yc = min(rm.ceil(np.array([[0, 0, zfw + .07]]))[0], roof(zfw + .07) + .04) - .02
    for depth in (.13, .10, .07):
        t = T(); cz = zfw + depth / 2 + .004; box(t, (0, yc - .012, cz), (xc, .010, depth / 2), PLS, None, .006)
        for k, x in enumerate(np.linspace(-xc + .06, xc - .06, 16)):
            if abs(x) > .10: box(t, (x, yc - .001, cz + .005), (.011, .0015, depth / 2 - .025), tone((.012, .012, .013)), None, .001)
        if rm.put(B, t, .004, tag="cowl"): break
    # quilted heat and sound pad on the firewall, round whatever is mounted on it
    if yr >= 1960 and "engine" in M:
        xf = min(W(zfw) - .05, .74); y0 = S["clr"] + .25; y1 = roof(zfw) - .07; Q = .085; PAD = tone((.075, .075, .078)); SEAM = tone((.035, .035, .037))
        def lay(xa, xb, yy):   # as wide a panel as fits round what is bolted to the firewall, halved where it can't; diamond quilting sewn on each
            t = T(); xm, hw = (xa + xb) / 2, (xb - xa) / 2; box(t, (xm, yy + Q / 2, zfw + .0025), (hw - .001, Q / 2 - .001, .0025), PAD, None, .002)
            for k in np.arange(xa - Q, xb, Q / 2):   # the quilting: two sets of diagonal seams, clipped to the panel
                for sgn in (1, -1):
                    a_ = np.array([k, yy]); b_ = a_ + (Q, sgn * Q); u0 = np.linspace(0, 1, 12); L_ = a_ + (b_ - a_) * u0[:, None]; L_[:, 1] = L_[:, 1] if sgn > 0 else L_[:, 1] + Q
                    m_ = (L_[:, 0] > xa + .004) & (L_[:, 0] < xb - .004) & (L_[:, 1] > yy + .004) & (L_[:, 1] < yy + Q - .004)
                    if m_.sum() > 1: tube(t, np.c_[L_[m_], np.full(m_.sum(), zfw + .0052)], .0009, SEAM, 3)
            if rm.put(B, t, .004, False, tag="quilt"): return
            if xb - xa > Q * 1.05: mid = (xa + xb) / 2; lay(xa, mid, yy); lay(mid, xb, yy)
            else: B.ch += t.ch   # the smallest panel goes on regardless: what it meets is bolted on through it, and a hole would show the paint behind
        for yy in np.arange(y0, y1 - Q, Q): lay(-xf, xf, yy)
    # shock towers and a strut brace between them, where the hood clears it
    towers = []
    if yr >= 1960 and S.get("susp", "coil") != "leaf":
        xt = S["trf"] / 2 - S["tw"] / 2 - .02
        for sg in (-1, 1):
            yt = min(roof(zf) - .03, 2 * R + .34); q = np.array([sg * xt, yt, zf])
            for dy in (0, -.03, -.06, -.09):
                t = T(); qq = q + (0, dy, 0)
                if qq[1] < 2 * R + .22: break
                lathe(t, [(0, .004), (.055, .004), (.075, -.004), (.090, -.040), (.095, -.11)], qq, Yu, SAT, 28)
                for a in (30, 150, 270): bolt(t, qq + (.055 * np.cos(np.radians(a)), .006, .055 * np.sin(np.radians(a))), Yu, .007, STEEL)
                cyl(t, qq + (0, .004, 0), qq + (0, .024, 0), .011, STEEL, 10); cyl(t, qq + (0, .024, 0), qq + (0, .03, 0), .016, RUB, 12)
                if rm.put(B, t, .003, True, tag="tower"): towers.append(qq); break
    if len(towers) == 2 and yr >= 1980:
        a, b_ = towers[0] + (0, .035, 0), towers[1] + (0, .035, 0)
        for lift in (0, .01, .02):
            t = T(); P = np.array([a + (0, lift, 0), (a + b_) / 2 + (0, lift + .01, 0), b_ + (0, lift, 0)])
            tube(t, catmull(P, 8), .014, tone((.05, .05, .055)), 14); [box(t, q + (0, lift - .006, 0), (.055, .006, .045), tone((.05, .05, .055)), None, .004) for q in (a, b_)]
            if rm.put(B, t, .004, tag="brace"): break
    # electric fans in their shroud behind the radiator (from 1985)
    if rad and yr >= 1985:
        rx, y0r, y1r = rad[0], rad[1] + .105, min(rad[2] - .085, roof(zr) - .03); zs = zr - .055   # between the hoses: the top hose leaves above the shroud, the bottom one below
        for k_, fr, x0_ in ((2, .92, 0), (1, .92, 0), (1, .46, .5), (1, .40, .55), (1, .62, 0), (1, .48, 0)):   # two fans, one big one, or one beside the top hose
            t = T(); ym = (y0r + y1r) / 2; hh = (y1r - y0r) / 2 * .92 * min(1, fr / .7) if not x0_ else (y1r - y0r) / 2 * .92; hw_ = rx * fr if k_ == 2 or x0_ else min(rx * fr, hh); xs_ = x0_ * rx; box(t, (xs_, ym, zs), (hw_, hh, .010), PLS, None, .01)
            rr_ = min(hh * .92, hw_ / k_ * .88)
            for i in range(k_):
                xc_ = xs_ if k_ == 1 else (i - .5) * hw_; o = np.array([xc_, ym, zs - .012]); torus(t, o, Zf, rr_, .006, PLS, 36, 6); cyl(t, o, o - (0, 0, .045), .042, tone((.10, .10, .11)), 18, bevel=.006)
                for j in range(7):
                    an = 2 * np.pi * j / 7; d = np.array([np.cos(an), np.sin(an), 0]); e = np.array([-np.sin(an), np.cos(an), 0])
                    loft(t, [np.array([o + d * r - e * w_ - Zf * .006, o + d * r + e * w_ + Zf * .006, o + d * r + e * w_ + Zf * .008, o + d * r - e * w_ - Zf * .004]) for r, w_ in ((.045, .02), (rr_ * .6, .04), (rr_ - .01, .035))], tone((.07, .07, .075)), cap0=True, cap1=True)
                [box(t, o + (0, 0, -.004) + d_ * rr_ * .5, (.004, rr_ * .5, .003) if d_[1] else (rr_ * .5, .004, .003), PLS, None, .001) for d_ in (np.array([0, 1., 0]), np.array([0, -1., 0]), np.array([1., 0, 0]), np.array([-1., 0, 0]))]
                _plug(t, o + (rr_ * .7, -rr_ * .6, -.02), -Zf)
            box(t, (xs_ + hw_ * .55, ym + hh * .78, zs - .011), (.035, .010, .0005), YEL, None, 0); text(t, "FAN MAY START", .0055, (xs_ + hw_ * .55, ym + hh * .78, zs - .0118), -Xl, Yu, INK, .0002)
            if rm.put(B, t, .004, True, tag="fans"): break
    # the main harness: along the top of each inner wing, clipped, out to the lamps; with a branch to the fuse box
    for sg in (1, -1):
        for drop in (.035, .06, .09, .12, .15):
            t = T(); zs_ = np.linspace(zfw + .04, zr - .02, 13); xin = S["trf"] / 2 - S["tw"] / 2; P = np.array([(sg * min(W(z_) - .065, xin - .075 - .26 * np.clip(abs(z_ - zf) / R, 0, 1) + (.34 if abs(z_ - zf) > R + .05 else 0)), roof(z_) - drop, z_) for z_ in zs_])
            _harness(t, P, .0075); [box(t, P[i] + (-sg * .006, 0, 0), (.006, .012, .010), PLS, None, .002) for i in (2, 4, 6)]
            _plug(t, P[-1] + (-sg * .02, -.01, -.005), -Xl * sg)
            if rm.put(B, t, .003, tag="harness"): break
    # brake lines from the master cylinder out to each wheel, and (from 1990) the ABS pump they pass through
    if yr >= 1990:
        h = np.array([.055, .05, .045]); o = K["spot"](h, [.20 + .06 * k for k in range(7)], np.linspace(zfw + .10, zfw + .45, 6))
        if o is not None:
            t = T(); box(t, o, h, ALU, None, .006); box(t, o + (0, -h[1] - .025, 0), (h[0] * .8, .025, h[2] * .8), tone((.10, .10, .11)), None, .006)
            _plug(t, o + (h[0] + .01, -.02, 0), Xl, tone((.10, .10, .11)), (.012, .022, .02))
            for k in range(6): q = o + (-h[0] * .5 + h[0] * .2 * k, h[1], .01); cyl(t, q, q + (0, .008, 0), .006, metal((.80, .65, .25), .2), 8)
            for k in range(4): q = o + (-h[0] * .5 + h[0] * .3 * k, h[1] + .008, .01); _hose(t, [q, q + (0, .03, .01 - .01 * k), q + (-.04 + .03 * k, .04, .05 + .02 * k), (np.sign(k - 1.5) * (xw - .05), q[1] - .02, q[2] + .10 + .03 * k)], .0024, metal((.62, .58, .48), .3), 4, 6)
            box(t, o + (0, h[1] + .0005, -.02), (.03, .0005, .012), LABEL, None, 0)
            rm.put(B, t, .003, tag="abs")
    # the backs of the headlamps where they show past the core support: housing, bulb caps, the plug and its lead
    from looks import LAMP
    if rad:
        hl_ = [ch[0] for ch in B.ch if len(ch[0]) and ch[3][0] == LAMP and abs(ch[4][0, 0]) < .5 and ch[0][:, 2].min() > zr - .05]
        if hl_:
            H = np.concatenate(hl_)
            for sg in (1, -1):
                Q = H[H[:, 0] * sg > .15]
                if len(Q) < 10: continue
                a0, a1 = Q.min(0), Q.max(0); zb = a0[2] - .004
                for d in (.09, .07, .05):
                    t = T(); cx, cy = (a0[0] + a1[0]) / 2, (a0[1] + a1[1]) / 2; hx_, hy_ = (a1[0] - a0[0]) / 2 * .85, (a1[1] - a0[1]) / 2 * .85
                    if hx_ < .03 or hy_ < .02: break
                    box(t, (cx, cy, zb - d / 2), (hx_, hy_, d / 2), PLS, None, .012)
                    for k, xk in enumerate(np.linspace(cx - hx_ * .5, cx + hx_ * .5, 2 if hx_ > .07 else 1)):
                        o = np.array([xk, cy, zb - d]); lathe(t, [(.026, 0), (.028, .006), (.024, .016), (0, .018)], o, -Zf, tone((.12, .12, .13)), 18); _plug(t, o - (0, 0, .024), -Zf, CONN2)
                    if rm.put(B, t, .003, True, tag="lampback", front=True): break
    # labels where a real bay carries them
    if rad:
        t = T(); box(t, (-.16, rad[2] + .012, zr + .03), (.05, .0006, .018), YEL, None, 0); text(t, "CAUTION", .007, (-.16, rad[2] + .013, zr + .036), Xl, -Zf, INK, .0003); text(t, "DO NOT OPEN WHEN HOT", .0035, (-.16, rad[2] + .013, zr + .022), Xl, -Zf, INK, .0002)
        rm.put(B, t, .0, True)
    bat = K.get("bat")
    if bat is not None:
        o, h = bat; t = T(); q = o + (-h[0] * .35, h[1] + .0065, 0); box(t, q, (h[0] * .45, .0005, h[2] * .45), LABEL, None, 0); text(t, "MAINTENANCE FREE", .0065, q + (0, .0008, .02), Xl, -Zf, INK, .0003)
        cyl(t, q + (0, 0, -.03), q + (0, .0012, -.03), .008, tone((.10, .55, .15)), 14); B.ch += t.ch
    # the last of it drops under the shut hood like the rest of the kit


def _strip(p, a, b, w, lk, out, t=.0018):
    """A flat strap (seat-belt webbing) from a to b, its face toward out."""
    a, b = np.asarray(a, float), np.asarray(b, float); u = unit(b - a); n = unit(np.asarray(out, float) - u * (np.asarray(out, float) @ u)); e = np.cross(u, n)
    box(p, (a + b) / 2, (t, np.linalg.norm(b - a) / 2, w), lk, np.stack([n, u, e], 1), .0008)


def cabin(c, M):
    """Belts, visors, dome lamp, console, grab handles: the cabin's last layer, set against its own trim."""
    if c.lod != 0 or c.S.get("details") is False or "cab" not in c.S: return
    from scipy.spatial import cKDTree
    S = c.S; C = S["cab"]; yr = S["year"]; B = M["body"]; hz, hy = C["hip"]; hx = abs(C.get("hx", .37)); fy = C["floor"]; sw = C.get("sw", .245)
    w = C.get("w", float(c.W(hz)) - .10); tun = C.get("tunnel", .12)
    trim = look(PLAIN, C.get("lea", (.45, .06, .05)), C.get("sheen", 0.)); HL = tone(S.get("gh", {}).get("liner", (.55, .52, .45)))
    belt = tone((.035, .035, .038)) if not C.get("belt") else tone(C["belt"])
    src = [B] + [M[k] for k in M if k.startswith("door") and "glass" not in k]
    PA = np.concatenate([ch[0] for p_ in src for ch in p_.ch]); PA = PA[(np.abs(PA[:, 2] - hz) < 1.4) & (PA[:, 1] > fy - .05)]
    kd = cKDTree(PA)
    P = np.concatenate([ch[0] for ch in B.ch]); P = P[(np.abs(P[:, 2] - hz) < 1.4) & (P[:, 1] > fy - .05)]   # trim to fix things to: the body's own (a door swings away)
    def wall(sg, y, z, x0):
        """The first trim surface outboard of x0 at height y, station z (None if open)."""
        Q = P[(np.abs(P[:, 1] - y) < .03) & (np.abs(P[:, 2] - z) < .03) & (P[:, 0] * sg > x0)]
        return None if len(Q) == 0 else float(np.abs(Q[:, 0]).min())
    def roof(x, z):
        Q = P[(np.abs(P[:, 0] - x) < .04) & (np.abs(P[:, 2] - z) < .04) & (P[:, 1] > hy + .45)]
        return None if len(Q) == 0 else float(Q[:, 1].min())
    free = lambda Q, g=.004: kd.query(np.atleast_2d(Q))[0].min() > g
    p = Part("t")
    # seat belts (from 1965): webbing down the B-pillar trim from its turning loop to the sill anchor, the tongue on it,
    # and the buckle on its stalk inboard of the seat
    if yr >= 1965:
        for sg in (1, -1):
            xb_ = wall(sg, fy + .12, hz - .16, hx + sw + .03); xw_ = None
            for yt in (hy + .58, hy + .52, hy + .46, hy + .40):   # the turning loop: as high on the pillar trim as there is trim (not glass) behind the seat
                for zt in (hz - .24, hz - .32, hz - .40, hz - .48, hz - .56):
                    xw_ = wall(sg, yt, zt, hx + sw + .03)
                    if xw_ is not None and xw_ - hx < .45: break
                if xw_ is not None and xw_ - hx < .45: break
            if DBG: print('DRESS belt', sg, xw_, xb_, hx, sw, hy, hz, flush=True)
            if xw_ is None or xb_ is None or xw_ - hx > .45: continue
            a = np.array([sg * (xw_ - .010), yt, zt]); b_ = np.array([sg * (xb_ - .012), fy + .12, zt + .06])
            q = Part("q"); _strip(q, a, b_, .024, belt, (-sg, 0, 0)); torus(q, a + (0, .02, 0), Xl, .026, .005, tone((.10, .10, .11)), 20, 6); bolt(q, a + (0, .02, 0) - (sg * .006, 0, 0), -Xl * sg, .007, STEEL)
            tg = a + (b_ - a) * .62 - (sg * .006, 0, 0); box(q, tg, (.003, .028, .020), CHR, None, .002); box(q, tg + (0, .025, 0), (.004, .012, .024), BLK, None, .003)
            box(q, b_ + (0, -.02, 0), (.008, .030, .018), STEEL, None, .002)
            QP = np.concatenate([ch[0] for ch in q.ch])
            if np.all(np.abs(QP[:, 0]) <= np.maximum(np.abs(a[0]), np.abs(b_[0])) + .02): p.ch += q.ch
            elif DBG: print('DRESS belt out', flush=True)
            st = np.array([sg * (hx - sw - .028), hy + .02, hz - .02])
            if not C.get("bench") or True:
                q = Part("q"); _strip(q, st + (0, -.10, .04), st, .016, tone((.05, .05, .055)), (sg, 0, 0), .008); box(q, st + (0, .035, -.005), (.012, .035, .022), BLK, None, .006); box(q, st + (0, .07, -.005), (.010, .004, .014), tone((.70, .06, .04)), None, .002)
                if free(np.concatenate([ch[0] for ch in q.ch]), .002): p.ch += q.ch
                elif DBG: print('DRESS buckle hit', flush=True)
    # sun visors and the dome lamp under the headliner
    if "miry" in C:
        zv = C["mirz"] - .04
        for sg in (1, -1):
            xv = sg * max(hx, .30); yv = roof(xv, zv - .07)
            if DBG: print('DRESS visor', sg, yv, C['miry'], zv, flush=True)
            if yv is None or yv - C["miry"] > .12: continue
            q = Part("q"); B_ = frame(np.array([0, -1., -.25])); box(q, (xv, yv - .014, zv - .075), (.165, .075, .010), HL, B_, .008)
            if sg < 0: box(q, (xv, yv - .026, zv - .07), (.065, .028, .001), MIR, B_, .002); box(q, (xv, yv - .0255, zv - .07), (.072, .034, .0008), tone((.15, .15, .15)), B_, .001)
            cyl(q, (xv - sg * .175, yv - .008, zv - .02), (xv - sg * .175, yv - .002, zv - .02), .010, HL, 10)
            if free(np.concatenate([ch[0] for ch in q.ch]) + (0, -.002, 0), .001): p.ch += q.ch
        zd_ = hz - .10; yd = roof(0, zd_)
        if yd is not None and yd < hy + 1.2:
            q = Part("q"); box(q, (0, yd - .006, zd_), (.075, .006, .045), HL, None, .005); box(q, (0, yd - .0125, zd_), (.055, .001, .030), tone((.92, .90, .80)), None, .002)
            [box(q, (sx_, yd - .0125, zd_ + .036), (.008, .002, .004), BLK, None, .001) for sx_ in (-.03, .03)]; p.ch += q.ch
    # grab handles over the passenger door (and the rear doors)
    for sg in (-1,) if hx > 0 else (1,):
        z_ = hz - .05; yh = roof(sg * (w - .05), z_)
        if yh is None: continue
        xw_ = wall(sg, yh - .08, z_, hx)
        if xw_ is None: continue
        o = np.array([sg * (xw_ - .02), yh - .07, z_]); q = Part("q"); tube(q, catmull([o + (sg * .015, .02, -.09), o + (0, -.01, -.07), o + (0, -.02, 0), o + (0, -.01, .07), o + (sg * .015, .02, .09)], 5), .010, HL, 10)
        if free(np.concatenate([ch[0] for ch in q.ch]), .002): p.ch += q.ch
    # a centre console between bucket seats (from 1975): armrest lid, cup holders, switches
    if yr >= 1975 and not C.get("bench") and C.get("shift", "floor") == "floor" and not C.get("era"):
        y0, y1 = fy + tun, hy + .10; z0, z1 = hz - .32, hz + .29; xc = min(.070, hx - sw - .045)
        if xc > .045 and y1 - y0 > .12:
            q = Part("q"); box(q, (0, (y0 + y1) / 2 - .02, (z0 + z1) / 2), (xc, (y1 - y0) / 2 - .02, (z1 - z0) / 2), tone(C.get("dtop", (.05, .05, .055))), None, .012)
            box(q, (0, y1 - .02, z0 + .17), (xc + .008, .022, .17), trim, None, .02)   # the armrest lid
            for zz in (z0 + .05, z0 + .29): box(q, (0, y1 + .002, zz), (xc + .004, .0012, .0015), tone((.65, .63, .58)), None, 0)   # its stitching
            for k, zz in enumerate((z1 - .07, z1 - .16)): torus(q, (0, y1 - .04, zz), Yu, .036, .004, CHR if yr < 1995 else tone((.12, .12, .13)), 28, 6); cyl(q, (0, y1 - .041, zz), (0, y1 - .09, zz), .033, BLK, 22)
            for k in range(3): box(q, (-.035 + .035 * k, y1 - .036, z1 - .235), (.010, .004, .014), BLK, None, .002)
            QP = np.concatenate([ch[0] for ch in q.ch]); kq = cKDTree(QP)
            if kd.query(QP)[0].min() > .003: p.ch += q.ch
            elif DBG: print('DRESS console hit', kd.query(QP)[0].min(), flush=True)
    B.ch += p.ch


def _doors(p, x, y0, y1, z0, z1, lk, n, face, knob=CHR, louvre=False):
    """A row of n cabinet doors on the plane x (face: +1/-1, the side they face), each with a raised panel and a knob."""
    zs = np.linspace(z0, z1, n + 1)
    for a_, b_ in zip(zs[:-1], zs[1:]):
        zm, hz = (a_ + b_) / 2, abs(b_ - a_) / 2 - .004; ym, hy = (y0 + y1) / 2, (y1 - y0) / 2 - .004
        box(p, (x + face * .006, ym, zm), (.006, hy, hz), lk, None, .003)
        if louvre:
            for yy in np.arange(y0 + .05, y1 - .04, .035): box(p, (x + face * .013, yy, zm), (.002, .006, hz - .03), lk, None, .001)
        else: box(p, (x + face * .0125, ym, zm), (.0015, hy - .035, hz - .035), lk, None, .002)
        cyl(p, (x + face * .012, y1 - .06 if y0 > 1.8 else ym + hy * .6, zm - .6 * hz * np.sign(z1 - z0)), (x + face * .030, y1 - .06 if y0 > 1.8 else ym + hy * .6, zm - .6 * hz * np.sign(z1 - z0)), .009, knob, 12, bevel=.003)


def _curtain(p, x, face, y0, y1, z0, z1, lk, val, see_through=False):
    """A window's inside: frame, dark glass (unless the body has real glass there), a valance box over it and pleated drapes drawn back to each side."""
    zm, hz = (z0 + z1) / 2, (z1 - z0) / 2
    if not see_through: box(p, (x + face * .004, (y0 + y1) / 2, zm), (.004, (y1 - y0) / 2, hz), tone((.04, .05, .07)), None, .002)
    for yy in (y0, y1): box(p, (x + face * .012, yy, zm), (.012, .012, hz + .012), ALU, None, .003)
    for zz in (z0, z1): box(p, (x + face * .012, (y0 + y1) / 2, zz), (.012, (y1 - y0) / 2 + .012, .012), ALU, None, .003)
    box(p, (x + face * .05, y1 + .07, zm), (.05, .06, hz + .14), val, None, .008)
    for side in (-1, 1):
        zc = zm + side * (hz + .02); n = 6
        for k in range(n):
            zz = zc - side * .022 * k; cyl(p, (x + face * (.035 + .012 * (k % 2)), y0 - .12, zz), (x + face * (.035 + .012 * (k % 2)), y1 + .02, zz), .016, lk, 10)


def house(c, M):
    """The living space of a motorhome body (spec key "house"): see the module text. Laid out from the floor,
    walls and roof the spec gives, round the wheel tubs and the doors."""
    H = c.S.get("house")
    if c.lod != 0 or not H: return
    B = M["body"]; p = Part("house"); x1 = H["wall"]; fy = H["floor"]; yc = H["ceil"]; zf_, zb = H["front"], H["back"]; tub = H["tub"]   # tub: (x0, z0, z1, top)
    CARP = tone((.36, .20, .08)); LINO = tone((.70, .64, .48)); LINO2 = tone((.45, .30, .14)); VEN = tone((.46, .29, .13)); VEN2 = tone((.36, .21, .09)); CEIL = tone((.86, .83, .74)); VINYL_ = tone((.80, .74, .60))
    CAB = tone((.55, .36, .17)); TOP = tone((.88, .82, .62)); UPH = look(PLAIN, (.72, .42, .14), .05); UPH2 = look(PLAIN, (.45, .22, .08), .05); CUR = tone((.78, .52, .20)); VAL = tone((.42, .24, .10))
    # floor: shag carpet, a check of linoleum through the galley and the entry, kept off the rear tyres' tubs
    for z0, z1, xa in ((zf_, tub[1], x1), (tub[1], tub[2], tub[0] - .01), (tub[2], zb, x1)):
        box(p, (0, fy + .006, (z0 + z1) / 2), (xa, .006, abs(z1 - z0) / 2), CARP, None, .002)
    for i, zz in enumerate(np.arange(zf_ - .15, -.45, -.15)):
        for j, xx in enumerate(np.arange(-x1 + .075, -.45, .15)): box(p, (xx, fy + .0125, zz), (.074, .0006, .074), LINO if (i + j) % 2 else LINO2, None, 0)
    # walls: dark veneer with V-grooves below the window line, pale vinyl above; the ceiling with its battens
    for sg in (-1, 1):
        box(p, (sg * (x1 + .003), (fy + 1.75) / 2, (zf_ + zb) / 2), (.003, (1.75 - fy) / 2, abs(zf_ - zb) / 2), VEN, None, 0)
        for zz in np.arange(zb + .1, zf_, .20): box(p, (sg * (x1 - .0005), (fy + 1.75) / 2, zz), (.001, (1.75 - fy) / 2, .003), VEN2, None, 0)
        box(p, (sg * (x1 + .003), (1.75 + yc) / 2, (zf_ + zb) / 2), (.003, (yc - 1.75) / 2, abs(zf_ - zb) / 2), VINYL_, None, 0)
        box(p, (sg * (x1 - .006), 1.75, (zf_ + zb) / 2), (.008, .012, abs(zf_ - zb) / 2), OAK, None, .003)   # the chair rail
    box(p, (0, (fy + yc) / 2, zb - .003), (x1, (yc - fy) / 2, .003), VEN, None, 0)
    box(p, (0, yc + .003, (zf_ + zb) / 2), (x1, .003, abs(zf_ - zb) / 2), CEIL, None, 0)
    for zz in np.arange(zb + .3, zf_, .6): box(p, (0, yc - .004, zz), (x1, .004, .018), OAK, None, .002)
    # windows from inside: frames, curtains (spec: (side, z middle, half length, y0, y1))
    for sg, zm, hz, y0, y1 in H.get("windows", ()): _curtain(p, sg * x1, -sg, y0, y1, zm - hz, zm + hz, CUR, VAL)
    for zm, hw, y0, y1 in H.get("rear_windows", ()):
        box(p, (0, (y0 + y1) / 2, zb + .006), (hw, (y1 - y0) / 2, .004), tone((.04, .05, .07)), None, .002); box(p, (0, y1 + .07, zb + .05), (hw + .12, .06, .05), VAL, None, .008)
    # the entry door's inside and its grab handle
    if "entry" in H:
        sg, z0, z1, y0, y1 = H["entry"]; zm = (z0 + z1) / 2
        box(p, (sg * (x1 - .004), (y0 + y1) / 2, zm), (.006, (y1 - y0) / 2, (z1 - z0) / 2), VINYL_, None, .004); box(p, (sg * (x1 - .012), (y0 + y1) / 2 - .1, zm), (.003, (y1 - y0) / 2 - .25, (z1 - z0) / 2 - .06), VEN, None, .003)
        box(p, (sg * (x1 - .012), y0 + .85, zm - .02), (.012, .22, .16), tone((.04, .05, .07)), None, .003)
        cyl(p, (sg * (x1 - .015), y0 + .55, z0 + .08), (sg * (x1 - .05), y0 + .55, z0 + .08), .012, CHR, 12); tube(p, [(sg * (x1 - .004), y0 + .40, z0 - .06), (sg * (x1 - .06), y0 + .45, z0 - .06), (sg * (x1 - .06), y0 + 1.05, z0 - .06), (sg * (x1 - .004), y0 + 1.10, z0 - .06)], .013, CHR, 10)
    if "doghouse" in H:   # the carpeted cover over the engine between the cab seats, its lid's latch and a cup tray
        hx_, z0, z1, top = H["doghouse"]; zm = (z0 + z1) / 2; hz_ = abs(z0 - z1) / 2; box(p, (0, (fy - .02 + top) / 2, zm), (hx_, (top - fy + .02) / 2, hz_), CARP, None, .03)
        box(p, (0, top + .006, zm), (hx_ - .04, .006, hz_ - .04), tone((.18, .11, .05)), None, .01); [cyl(p, (sx, top + .004, z1 + .05), (sx, top + .02, z1 + .05), .011, CHR, 12) for sx in (-hx_ + .06, hx_ - .06)]
        for k in range(2): torus(p, (-.12 + .24 * k, top + .013, zm + .05), Yu, .035, .005, BLK, 24, 6)
    L = H["layout"]
    # dinette: two benches facing over a table, the table on its pedestal
    if "dinette" in L:
        sg, z0, z1, xi = L["dinette"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2
        for zb_, zs, dir_ in ((z0, z0 - .42, -1), (z1, z1 + .42, 1)):
            box(p, (xa, (fy + 1.02) / 2, (zb_ + zs) / 2), (hx, (1.02 - fy) / 2, .21), CAB, None, .01)
            box(p, (xa, 1.08, (zb_ + zs) / 2 + dir_ * .01), (hx - .01, .06, .20), UPH, None, .03)
            box(p, (xa, 1.42, zb_ + dir_ * .07), (hx - .01, .30, .07), UPH, None, .035)
            for k in range(3): box(p, (xa - sg * hx + sg * (k + .5) * hx * 2 / 3, 1.42, zb_ + dir_ * .142), (.002, .26, .002), UPH2, None, 0)
        zt = (z0 + z1) / 2; box(p, (xa + sg * .02, 1.36, zt), (hx - .02, .018, (abs(z0 - z1) - .86) / 2 - .02), TOP, None, .01); box(p, (xa + sg * .02, 1.3405, zt), (hx - .01, .004, (abs(z0 - z1) - .86) / 2 - .01), CHR, None, .002)
        cyl(p, (xa, fy + .01, zt), (xa, 1.34, zt), .03, CHR, 16); cyl(p, (xa, fy + .01, zt), (xa, fy + .03, zt), .20, CHR, 24)
    # galley: base cabinets with drawers and doors, a counter with a twin sink and its tap, a three-burner hob, the hood over it
    if "galley" in L:
        sg, z0, z1, xi = L["galley"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; face = -sg; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2; xf = sg * xi
        box(p, (xa, (fy + 1.50) / 2, zm), (hx, (1.50 - fy) / 2, hz), CAB, None, .006); box(p, (xa, fy + .05, zm), (hx - .04, .05, hz), BLK, None, .003)
        _doors(p, xf, fy + .12, 1.24, z0, z1, CAB, 4, face); _doors(p, xf, 1.27, 1.47, z0, z1, CAB, 4, face)
        box(p, (xa + face * .02, 1.525, zm), (hx + .02, .022, hz + .01), TOP, None, .006); box(p, (sg * (x1 - .01), 1.62, zm), (.01, .08, hz), TOP, None, .003)
        zs_ = z0 - .30 * np.sign(z0 - z1) - .20 * np.sign(z1 - z0)
        for dz in (-.13, .13):   # the twin sink: two stainless bowls let into the top, a drain in each
            o = np.array([xa, 1.548, L.get("sink", zm + .3) + dz]); box(p, o - (0, .002, 0), (.18, .002, .115), BRUSH, None, .01); box(p, o - (0, .09, 0), (.16, .085, .10), BRUSH, None, .02); cyl(p, o - (0, .175, 0), o - (0, .172, 0), .022, STEEL, 16)
        t0 = np.array([sg * (x1 - .06), 1.55, L.get("sink", zm + .3)]); cyl(p, t0, t0 + (0, .03, 0), .025, CHR, 16); tube(p, catmull([t0 + (0, .03, 0), t0 + (0, .20, 0), t0 + (face * .10, .24, 0), t0 + (face * .18, .18, 0)], 6), .011, CHR, 12)
        for dz in (-.05, .05): cyl(p, t0 + (0, .03, dz), t0 + (face * .04, .06, dz), .007, CHR, 10)
        hb = np.array([xa, 1.55, L.get("hob", zm - .35)]); box(p, hb + (0, .005, 0), (.24, .005, .27), tone((.12, .12, .13)), None, .006)
        for (dx, dz, r) in ((-.08, -.13, .055), (-.08, .13, .055), (.09, 0, .07)):
            o = hb + (dx * -sg, .012, dz); torus(p, o, Yu, r * .55, .006, IRON, 20, 5); cyl(p, o, o + (0, .006, 0), r * .35, IRON, 16)
            for a in range(4): an = np.pi / 2 * a + np.pi / 4; box(p, o + (np.cos(an) * r * .75, .018, np.sin(an) * r * .75), (.004, .004, r * .45) if a % 2 else (r * .45, .004, .004), IRON, None, .001)
        for k in range(3): cyl(p, (xf + face * .006, 1.40, hb[2] - .1 + .1 * k), (xf + face * .03, 1.40, hb[2] - .1 + .1 * k), .016, BLK, 14, bevel=.004)
        box(p, (sg * (x1 - .17), 2.18, hb[2]), (.17, .05, .28), CAB, None, .01); box(p, (sg * (x1 - .17), 2.128, hb[2]), (.14, .002, .25), BRUSH, None, .004)
    # lounge: a sofa along the wall under its window
    if "sofa" in L:
        sg, z0, z1, xi = L["sofa"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2
        box(p, (xa, (fy + 1.02) / 2, zm), (hx, (1.02 - fy) / 2, hz), CAB, None, .01)
        for k in range(2): box(p, (xa, 1.08, zm - hz / 2 + k * hz), (hx - .01, .06, hz / 2 - .01), UPH, None, .03)
        for k in range(2): box(p, (sg * (x1 - .08), 1.42, zm - hz / 2 + k * hz), (.07, .28, hz / 2 - .02), UPH, None, .04)
        for e in (-1, 1): box(p, (xa, 1.20, zm + e * hz), (hx, .18, .035), CAB, None, .02)
        box(p, (sg * (x1 - .16), 1.20, zm - hz * .4), (.10, .09, .03), UPH2, frame(np.array([-sg * .3, .3, 1.])), .04)   # a cushion thrown on it
    # fridge: a tall gas/electric fridge, freezer door over the fridge door, the grille for its burner flue
    if "fridge" in L:
        sg, z0, z1, xi = L["fridge"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2; xf = sg * xi; face = -sg
        box(p, (xa, (fy + 2.32) / 2, zm), (hx, (2.32 - fy) / 2, hz), CAB, None, .006)
        box(p, (xf + face * .004, 1.06 + .60, zm), (.006, .58, hz - .03), WHT, None, .02); box(p, (xf + face * .004, 1.06 + .60 + .65, zm), (.006, .06, hz - .03), WHT, None, .02)
        for yy in (1.66, 2.31): box(p, (xf + face * .02, yy, zm - hz + .08), (.015, .10 if yy < 2 else .035, .015), CHR, None, .004)
        _doors(p, xf, fy + .10, 1.02, z0, z1, CAB, 2, face, louvre=True)
    # wardrobe: tall louvred doors
    if "wardrobe" in L:
        sg, z0, z1, xi = L["wardrobe"]; xa = sg * (x1 + xi) / 2; hx = (x1 - xi) / 2; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2
        box(p, (xa, (fy + 2.32) / 2, zm), (hx, (2.32 - fy) / 2, hz), CAB, None, .006); _doors(p, sg * xi, fy + .06, 2.28, z0, z1, CAB, 2, -sg, louvre=True)
    # bathroom: partition walls with a folding door, the toilet, a vanity with its basin and mirror, a shower on the wheel tub
    if "bath" in L:
        sg, z0, z1, xi = L["bath"]; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2; WALL = tone((.86, .82, .70))
        box(p, (sg * xi, (fy + 2.32) / 2, zm), (.012, (2.32 - fy) / 2, hz), WALL, None, .004)
        for zz in (z0, z1): box(p, (sg * (x1 + xi) / 2, (fy + 2.32) / 2, zz), ((x1 - xi) / 2, (2.32 - fy) / 2, .012), WALL, None, .004)
        dz0 = zm + .05; [box(p, (sg * (xi - .02 - .015 * (k % 2)), (fy + 2.0) / 2 + .03, dz0 + (k - 2.5) * .085), (.045, (2.0 - fy) / 2, .006), VEN, frame(np.array([1., 0, .25 * (-1) ** k])), .002) for k in range(6)]   # the folding door, pleated, half shut
        box(p, (sg * (xi - .012), 2.12, zm), (.006, .20, hz), WALL, None, .002)
        sh = L["shower"]; box(p, (sg * (x1 + sh[0]) / 2, (fy + sh[3]) / 2, (sh[1] + sh[2]) / 2), ((x1 - sh[0]) / 2, (sh[3] - fy) / 2, abs(sh[1] - sh[2]) / 2), WHT, None, .02)
        box(p, (sg * (x1 + sh[0]) / 2, sh[3] + .005, (sh[1] + sh[2]) / 2), ((x1 - sh[0]) / 2 - .04, .005, abs(sh[1] - sh[2]) / 2 - .04), tone((.92, .92, .90)), None, .01); cyl(p, (sg * (x1 + sh[0]) / 2, sh[3] + .006, (sh[1] + sh[2]) / 2), (sg * (x1 + sh[0]) / 2, sh[3] + .011, (sh[1] + sh[2]) / 2), .025, CHR, 16)
        tube(p, [(sg * sh[0], 2.25, sh[1]), (sg * sh[0], 2.25, sh[2])], .008, CHR, 8)
        for k, zz in enumerate(np.linspace(sh[1] + .03, sh[1] + (sh[2] - sh[1]) * .35, 7)): cyl(p, (sg * (sh[0] + .015 * (k % 2)), sh[3] + .10, zz), (sg * (sh[0] + .015 * (k % 2)), 2.24, zz), .014, tone((.70, .82, .86)), 8)
        o = np.array([sg * (x1 - .05), 2.0, (sh[1] + sh[2]) / 2]); cyl(p, o, o + (-sg * .06, .02, 0), .010, CHR, 10); lathe(p, [(.0, 0), (.04, 0), (.045, .02), (.0, .025)], o + (-sg * .06, .02, 0), -Yu, CHR, 18)
        t = L["toilet"]; o = np.array([sg * t[0], fy, t[1]]); lathe(p, [(.11, 0), (.12, .02), (.13, .30), (.17, .40), (.17, .42), (0, .42)], o, Yu, WHT, 32); box(p, o + (sg * .18, .40, 0), (.05, .12, .18), WHT, None, .02)
        ball(p, o + (0, .44, 0), (.18, .02, .17), WHT, 24, 8, .5); box(p, o + (sg * .135, .57, 0), (.004, .04, .02), CHR, None, .003)
        v = L["vanity"]; vz0, vz1 = v[1], v[2]; vm = (vz0 + vz1) / 2; vh = abs(vz0 - vz1) / 2
        box(p, (sg * (x1 + v[0]) / 2, (fy + 1.40) / 2, vm), ((x1 - v[0]) / 2, (1.40 - fy) / 2, vh), CAB, None, .006); _doors(p, sg * v[0], fy + .1, 1.36, vz0, vz1, CAB, 1, -sg)
        box(p, (sg * (x1 + v[0]) / 2, 1.42, vm), ((x1 - v[0]) / 2 + .01, .02, vh + .01), TOP, None, .006); o = np.array([sg * (x1 + v[0]) / 2, 1.44, vm])
        lathe(p, [(.0, -.09), (.12, -.08), (.15, -.01), (.16, 0)], o, Yu, WHT, 28); cyl(p, (sg * (x1 - .04), 1.44, vm), (sg * (x1 - .04), 1.52, vm), .012, CHR, 12); tube(p, [(sg * (x1 - .04), 1.52, vm), (sg * (x1 - .12), 1.53, vm)], .007, CHR, 8)
        box(p, (sg * (x1 - .006), 1.80, vm), (.004, .22, vh - .02), MIR, None, .004); box(p, (sg * (x1 - .002), 1.80, vm), (.005, .235, vh), OAK, None, .004)
        box(p, (sg * (x1 - .006), 1.95, t[1]), (.03, .006, .12), CHR, None, .003)   # a towel rail by the toilet
        tube(p, [(sg * (x1 - .03), 1.95, t[1] - .11), (sg * (x1 - .03), 1.95, t[1] + .11)], .006, CHR, 8); box(p, (sg * (x1 - .03), 1.80, t[1]), (.012, .16, .10), tone((.30, .55, .62)), None, .02)
    # the bed across the back: its base with drawers, the mattress, a blanket, pillows, a headboard and bedside shelf
    if "bed" in L:
        z0, z1 = L["bed"]; zm = (z0 + z1) / 2; hz = abs(z0 - z1) / 2
        box(p, (0, (fy + 1.06) / 2, zm), (x1 - .01, (1.06 - fy) / 2, hz), CAB, None, .008); _doors(p, 0, fy + .10, 1.0, -x1 + .05, x1 - .05, CAB, 3, 1) if False else None
        for k in range(3): xx = -x1 + (k + .5) * 2 * x1 / 3; box(p, (xx, .86, z0 + .006), (x1 / 3 - .02, .14, .006), CAB, None, .004); cyl(p, (xx, .92, z0 + .01), (xx, .92, z0 + .03), .010, CHR, 12)
        box(p, (0, 1.15, zm), (x1 - .03, .09, hz - .02), tone((.90, .87, .78)), None, .05)
        box(p, (0, 1.245, zm + hz * .25), (x1 - .02, .012, hz * .75), tone((.55, .30, .10)), None, .03); box(p, (0, 1.258, zm + hz * .25 + hz * .74), (x1 - .01, .015, .05), tone((.86, .70, .40)), None, .02)
        for sx in (-.45, .45): box(p, (sx, 1.30, zb + .25), (.30, .06, .16), tone((.92, .90, .84)), None, .06)
        box(p, (0, 1.60, zb + .03), (x1 - .02, .26, .03), VEN2, None, .02); box(p, (0, 1.92, zb + .14), (x1 - .02, .02, .14), CAB, None, .006)
    # overhead lockers (spec: (side, z0, z1)): boxes under the ceiling with their doors and latches
    for sg, z0, z1 in H.get("lockers", ()):
        xa = sg * (x1 - .19); box(p, (xa, (2.38 + yc) / 2, (z0 + z1) / 2), (.19, (yc - 2.38) / 2, abs(z0 - z1) / 2), CAB, None, .006)
        _doors(p, sg * (x1 - .38), 2.40, yc - .03, z0, z1, CAB, max(1, int(abs(z0 - z1) / .45)), -sg)
    # ceiling: the roof air conditioner's diffuser, the skylight, dome lamps, a powered vent
    for kind, x, z in H.get("ceiling", ()):
        if kind == "ac": box(p, (x, yc - .03, z), (.30, .03, .30), WHT, None, .02); [box(p, (x, yc - .062, z + d), (.26, .002, .012), tone((.62, .62, .62)), None, .001) for d in np.linspace(-.22, .22, 9)]
        elif kind == "sky": box(p, (x, yc - .02, z), (.24, .02, .24), WHT, None, .01); box(p, (x, yc - .041, z), (.21, .001, .21), tone((.82, .80, .68)), None, .006)
        elif kind == "vent": box(p, (x, yc - .015, z), (.20, .015, .20), WHT, None, .01); [box(p, (x, yc - .031, z + d), (.18, .001, .006), tone((.30, .30, .30)), None, 0) for d in np.linspace(-.15, .15, 8)]
        elif kind == "lamp": cyl(p, (x, yc, z), (x, yc - .025, z), .09, CHR, 24, bevel=.004); ball(p, (x, yc - .025, z), (.08, .03, .08), tone((.95, .93, .82)), 20, 8, .5)
    B.ch += p.ch


def door_switches(p, q, n, ln, yr):
    """On the armrest (q: its middle, n: out of the card into the cabin): a bezel with a window switch per door."""
    top = q + (0, .025, 0); B = np.stack([np.array([0, 0, 1.]), np.array([0, 1., 0]), unit(np.cross(np.array([0, 0, 1.]), np.array([0, 1., 0])))], 1)
    box(p, top + n * .012, (.010, .004, .045), tone((.07, .07, .075)), None, .003)
    for k in range(2 if yr < 1995 else 4): box(p, top + n * .012 + (0, .005, -.030 + .020 * k), (.006, .003, .007), tone((.11, .11, .12)), None, .0015)
    box(p, top + n * .012 + (0, .005, .036), (.005, .003, .005), CHR if yr < 1995 else tone((.11, .11, .12)), None, .001)


def door_pocket(p, q, n, ln, lk):
    """A map pocket moulded along the card's foot: a lip standing off the card, its floor and ends."""
    L = ln * .30; box(p, q + n * .028, (.004, .055, L), lk, None, .004); box(p, q + n * .014 - (0, .052, 0), (.016, .004, L), tone((.05, .05, .055)), None, .002)
    for s in (-1, 1): box(p, q + n * .014 + (0, 0, s * L), (.016, .054, .004), lk, None, .002)


# --- a mid-engine bay for a handed-over model (its stand-in lifted out first) -------------------------------------

def _spring(p, a, b, r, wire, turns, lk):
    a, b = np.asarray(a, float), np.asarray(b, float); u = unit(b - a); e1 = unit(np.cross(u, [0, 1, 0]) if abs(u[1]) < .9 else np.cross(u, [1, 0, 0])); e2 = np.cross(u, e1)
    t = np.linspace(0, 1, int(turns * 14)); P = a[None] + (b - a)[None] * t[:, None] + r * (np.cos(2 * np.pi * turns * t)[:, None] * e1 + np.sin(2 * np.pi * turns * t)[:, None] * e2); tube(p, P, wire, lk, 6)


def midbay(c0, hl, yr, obstacles, bay0, bay1, axle_z, exhaust_z):
    """Around an engine whose crank middle is c0 (its belts toward +Z, the firewall): twin turbos on the exhaust
    manifolds, heat-wrapped downpipes, charge pipes to the throttle, intercoolers by the side intakes, a dry-sump oil
    tank, the coolant header, the ECU, the harness, a ribbed transaxle case, and the pushrod coil-overs across the
    rear subframe. Each item goes in only if it clears the body (obstacles) by 4 mm and stays inside the bay box."""
    from scipy.spatial import cKDTree
    c0 = np.asarray(c0, float); kd = cKDTree(obstacles); out = Part("midbay"); A = lambda *q: c0 + np.array(q, float); placed = []
    WRAP = tone((.55, .50, .40)); TURB = metal((.30, .28, .27), .55); COMP = metal((.70, .71, .72), .30); RED_ = look(PLAIN, (.75, .06, .04), .35)
    def put(t, tag):
        if not t.ch: return False
        P = np.concatenate([ch[0] for ch in t.ch])
        if np.any(P < bay0) or np.any(P > bay1): DBG and print("DRESS mid no", tag, "box"); return False
        d_, j_ = kd.query(P)
        if d_.min() < .004: i_ = np.argmin(d_); DBG and print("DRESS mid no", tag, "hits %.3f at" % d_[i_], P[i_].round(3), obstacles[j_[i_]].round(3)); return False
        oth = [q for tg, q in placed if not (tag == "turbo" and tg == "ypipe")]   # a charge pipe meets the Y-pipe: that joint is meant
        if oth and cKDTree(np.concatenate(oth)).query(P)[0].min() < .003: DBG and print("DRESS mid no", tag, "self"); return False
        out.ch += t.ch; placed.append((tag, P)); return True
    t = Part("t"); y_ = A(0, .37, hl * .80 + .13); cyl(t, y_ - Xl * .085, y_ + Xl * .085, .036, ALU, 18, bevel=.006); _hose(t, [y_ - (0, 0, .03), y_ - (0, .01, .045)], .034, BLK, 2, 14)   # the Y-pipe that joins both charge pipes at the throttle
    put(t, "ypipe")
    for stage in ("turbo", "intercooler", "coilover"):
      for s in (-1, 1):
        if stage == "turbo":
          # turbo: the turbine's snail on the manifold's collector, the compressor beside it, the wastegate, its oil lines
          for dy in (0, .04, .08):
              t = Part("t"); tc = A(s * .27, -.08 + dy, -hl - .10); torus(t, tc, Xl, .055, .036, TURB, 24, 12); cyl(t, tc - Xl * s * .02, tc + Xl * s * .05, .030, TURB, 16)
              cc = tc + Xl * s * .09; torus(t, cc, Xl, .050, .030, COMP, 24, 12); cyl(t, cc, cc + Xl * s * .05, .040, COMP, 20); torus(t, cc + Xl * s * .05, Xl, .040, .006, CHR, 20, 6)
              cyl(t, tc + (0, .07, -.03), tc + (0, .11, -.03), .018, TURB, 12); _hose(t, [tc + (0, .03, .04), tc + (0, .10, .08), A(s * .20, .10, -hl + .05)], .004, BRAID)
              # the downpipe, wrapped, back toward the silencer
              P_ = catmull([tc + (0, -.04, -.02), tc + (0, -.10, -.10), np.array([s * .18, c0[1] - .14, exhaust_z + .13])], 8); tube(t, P_, .034, WRAP, 12)
              d = np.cumsum(np.r_[0, np.linalg.norm(np.diff(P_, axis=0), axis=1)])
              for q in np.arange(.02, d[-1], .035): i = min(np.searchsorted(d, q), len(P_) - 1); torus(t, P_[i], P_[min(i + 1, len(P_) - 1)] - P_[max(i - 1, 0)], .0345, .0025, tone((.45, .40, .32)), 14, 4)
              # the charge pipe from the compressor, forward over the bank to the throttle
              P2 = catmull([cc + Xl * s * .06 + (0, .04, 0), cc + Xl * s * .05 + (0, .20, .06), A(s * .33, .37, -hl * .3), A(s * .31, .40, hl * .5), A(s * .14, .39, hl * .80 + .12), A(s * .075, .37, hl * .80 + .13)], 8); tube(t, P2, .030, ALU, 14)
              for q in (P2[3], P2[-3]): torus(t, q, P2[min(4, len(P2) - 1)] - P2[2], .033, .006, BLK, 18, 6)
              if put(t, "turbo"): break
        if stage == "intercooler":
          # intercooler by the side intake
          for dz in (0, -.10, .10):
              t = Part("t"); ic = A(s * .44, .22, -.10 + dz); box(t, ic, (.035, .10, .20), ALU, None, .006)
              for k in range(14): box(t, ic + (s * -.036, -.09 + .0135 * k, 0), (.002, .004, .19), BRUSH, None, 0)
              if put(t, "intercooler"): break
        if stage == "coilover":
          # the coil-over on its rocker, lying across the subframe
          for dy in (0, .03, -.03, .06):
              t = Part("t"); a_ = np.array([s * .10, c0[1] + .30 + dy, axle_z]); b_ = np.array([s * .44, c0[1] + .20 + dy, axle_z]); u = unit(b_ - a_)
              cyl(t, a_ + u * .03, a_ + u * .20, .022, metal((.15, .15, .16), .4), 16); cyl(t, a_ + u * .20, b_ - u * .03, .011, CHR, 12); _spring(t, a_ + u * .10, b_ - u * .05, .036, .006, 7, RED_)
              for q in (a_ + u * .10, b_ - u * .05): cyl(t, q - u * .006, q + u * .006, .046, metal((.70, .71, .72), .3), 18)
              for q in (a_, b_): torus(t, q, Zf, .022, .008, STEEL, 16, 6)
              box(t, a_ - (s * .03, 0, 0), (.035, .03, .02), metal((.55, .56, .58), .3), None, .006)   # the rocker
              if put(t, "coilover"): break
    # dry-sump tank, coolant header, ECU near the firewall
    for nm, o, f in (("oil", A(.34, .20, hl + .02), lambda t, o: (cyl(t, o, o + (0, .26, 0), .065, ALU, 24, bevel=.01), cyl(t, o + (0, .26, 0), o + (0, .285, 0), .030, tone((.85, .1, .06)), 16), [torus(t, o + (0, .05 * k, 0), Yu, .066, .003, BRUSH, 24, 4) for k in range(1, 5)], _hose(t, [o + (0, .05, .06), o + (-.06, -.02, .02), A(.15, -.15, hl - .1)], .010, BRAID))),
                     ("coolant", A(-.34, .28, hl + .02), lambda t, o: (box(t, o + (0, .08, 0), (.06, .08, .05), tone((.86, .84, .76)), None, .02), cyl(t, o + (0, .16, 0), o + (0, .18, 0), .022, tone((.95, .75, .05)), 16), _hose(t, [o + (.05, 0, 0), A(-.15, .25, hl + .02)], .009, RUB2))),
                     ("ecu", A(.0, .52, hl + .06), lambda t, o: (box(t, o, (.10, .015, .07), ALU, None, .004), [box(t, o + (0, .016, -.06 + .012 * k), (.09, .002, .003), BRUSH, None, 0) for k in range(11)], _plug(t, o + (.11, 0, 0), Xl, BLK, (.012, .012, .03)), _plug(t, o + (.11, 0, .04), Xl, BLK, (.012, .012, .02))))):
        for dy in (0, .04, -.04, .08):
            t = Part("t"); f(t, o + (0, dy, 0))
            if put(t, nm): break
    # the transaxle: ribs round its case, the axle flanges and their drive shafts' inboard joints
    gz = c0[2] - hl - .02
    for s in (-1, 1):
        t = Part("t"); o = np.array([s * .14, c0[1] - .05, axle_z]); cyl(t, o, o + (s * .06, 0, 0), .07, metal((.55, .56, .58), .35), 20); lathe(t, [(.07, 0), (.075, .02), (.06, .06), (.03, .09)], o + (s * .06, 0, 0), Xl * s, tone((.03, .03, .03)), 20)
        put(t, "flange")
    return out
