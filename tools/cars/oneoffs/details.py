"""Second refining round: the small things a real car has and a model usually forgets.

Run on the full-detail car only (lod 0), after everything else is on it:
  - a fuel filler: a shut line on the left rear quarter (or a chrome cap on the old cars),
  - side marker lamps (from 1968, when the law asked for them),
  - drip rails over the doors on closed cars built before the flush-glass years,
  - key locks in the front doors and the trunk lid.
Each one is placed by casting rays onto the car's own skin, so it sits on the paint whatever the shape.
"""
import numpy as np
from parts import *

LINE = tone((.012, .012, .013))   # the dark of a shut line


def _right(pr, z, y):
    return pr.hit((-3, y, z), (1, 0, 0))


def _outline(pr, z, y, hw, hh, r, right=False, n=40):
    """Points on the skin round a rounded rectangle (half sizes hw along the car, hh up) centred at (z, y)."""
    t = np.linspace(0, 2 * np.pi, n, endpoint=False); a = np.cos(t); b = np.sin(t)
    k = r / max(hw, hh); e = 2 / max(.2, k * 2) + 2
    zz = z + hw * np.sign(a) * np.abs(a) ** (2 / e); yy = y + hh * np.sign(b) * np.abs(b) ** (2 / e)
    P, N = [], []
    for z_, y_ in zip(zz, yy):
        q, m = (_right(pr, z_, y_) if right else pr.side(z_, y_))
        if q is None: return None, None
        P.append(q); N.append(m)
    return np.array(P), np.array(N)


def _arch_top(c, a):
    return a["y"] + a["h"]


def fuel(c, B):
    """The filler on the left (the driver's far side, as most American cars had it)."""
    S = c.S; ar = c.arches[1]; zr = ar["z"]
    if S.get("engine", {}).get("kind") == "ev": return False   # charged, not filled
    old = S["year"] < 1950 or S.get("beam")
    for z, y in ((zr + .02, _arch_top(c, ar) + .13), (zr - ar["r"] - .17, _arch_top(c, ar) - .02), (zr + ar["r"] + .20, _arch_top(c, ar) + .05)):
        try:
            belt = float(c.belt(z)) if c.gh else float(c.ys(z))
        except Exception:
            belt = float(c.ys(z))
        if y > belt - .07 or y < float(c.yb(z)) + .12: continue
        q, n = c.tprobe.side(z, y)
        if q is None or abs(n[0]) < .55: continue
        if old:
            lathe(B, [(.040, -.004), (.040, .004), (.036, .014), (.030, .020), (0, .022)], q, n, CHR, 36); torus(B, q + n * .022, n, .022, .0025, CHR, 28, 6)
            return True
        hw = .052 if S["year"] < 1980 else .060; P, N = _outline(c.tprobe, z, y, hw, .052, .012)
        if P is None: continue
        tube(B, P + N * .0002, .0011, LINE, 5, closed=True)
        # the little finger notch at the front edge and its pressed release
        q2, n2 = c.tprobe.side(z + hw - .006, y)
        if q2 is not None: ball(B, q2 - n2 * .002, (.011, .006, .006), LINE, 10, 6, B=frame(n2))
        return True
    return False


def markers(c, B):
    S = c.S
    if S["year"] < 1968 or S.get("beam"): return
    af, ar = c.arches
    for a, sgn, lk in ((af, 1, IND), (ar, -1, TAIL)):
        z = a["z"] + sgn * (a["r"] + .14); y = a["y"] + a["h"] * .55
        for right in (False, True):
            q, n = (_right(c.tprobe, z, y) if right else c.tprobe.side(z, y))
            if q is None or abs(n[0]) < .6: continue
            hw = .040 if S["year"] < 1985 else .030
            box(B, q + n * .0010, (hw + .004, .014, .0016), CHR if S["year"] < 1980 else BLK, _along(n), .0015)
            box(B, q + n * .0030, (hw, .010, .0018), lk, _along(n), .0015)


def _along(n):
    """A frame on the skin with its first axis running along the car."""
    w = unit(n); u = unit(np.cross(Yu, w)) if abs(w[1]) < .9 else np.array([1., 0, 0])
    v = np.cross(w, u); return np.stack([u, v, w], 1)


def drip_rails(c, B):
    S, g = c.S, c.S.get("gh")
    if not g or g.get("open") or S["year"] >= 1996 or not c.gprobe: return
    f0, f1 = g["front"]; r0, r1 = g["rear"]; za, zb = float(c.z(f1)), float(c.z(r1))
    if za < zb: za, zb = zb, za
    zs = np.linspace(za - .02, zb + .02, 70); lk = CHR if S["year"] < 1976 else (PNT if S["year"] < 1986 else BLK)
    for right in (False, True):
        P, N = [], []
        for z in zs:
            y = float(c.roof(z)) - .045
            q, m = (_right(c.gprobe, z, y) if right else c.gprobe.side(z, y))
            if q is not None and abs(m[0]) > .2 and abs(q[0]) > .3: P.append(q + m * .004); N.append(m)
        if len(P) > 10:
            P = np.array(P); d = np.r_[0, np.linalg.norm(np.diff(P, axis=0), axis=1)]
            if (d < .12).all(): sweep(B, P, np.array(N), [(0, -.005), (.006, -.004), (.008, .002), (.006, .006), (0, .004)], lk)


def locks(c, M):
    S = c.S
    for D in S["doors"]:
        if D["name"] != "door_front" or not D.get("handle"): continue
        h = D["handle"]; z = float(c.z(h[0])); y = h[1]; era = h[2] if len(h) > 2 else "lever"
        dz, dy = {"lever": (-.115, 0), "pull": (-.115, 0), "tee": (-.07, -.05), "flap": (-.10, 0), "flush": (0, -.04)}.get(era, (-.10, 0))
        if S["year"] >= 1996: continue
        q, n = c.probe.side(z + dz, y + dy)
        if q is None: continue
        k = Part("lock"); lathe(k, [(.0115, 0), (.0112, .0025), (.009, .0040), (0, .0042)], q, n, CHR, 22)
        box(k, q + n * .0044, (.0016, .0055, .0006), LINE, _along(n), 0)
        for side in ("door_front_left", "door_front_right"):
            if side in M: M[side].ext(k if side.endswith("left") else k.mirrored())
    if "trunk" in M and "trunk" in S and S["year"] < 1996:
        y = S["trunk"]["y"] + .045; q, n = c.tprobe.back(0, y)
        if q is not None:
            lathe(M["trunk"], [(.016, 0), (.016, .003), (.012, .006), (0, .0065)], q, n, CHR, 26); box(M["trunk"], q + n * .0068, (.0055, .0018, .0006), LINE, frame(n), 0)


def apply(c, M):
    if c.lod != 0 or c.S.get("details") is False: return
    B = M["body"]
    fuel(c, B); markers(c, B); drip_rails(c, B); locks(c, M); bay(c, M); c.points = points(c, M)


TOWS = {"stockyard-bull", "snowbird", "orifice-courier", "kessick-wayfarer", "kessick-voyager"}   # a receiver hitch at the back
WINCH = {"snowbird"}                                         # a winch behind the plough frame


def points(c, M):
    """Where the game hooks things on: tow eyes, jack points, a hitch ball, a winch fairlead (game frame)."""
    S = c.S; L2 = c.L2; out = []; clr = S["clr"]
    def ends(front):
        z = L2 - .02 if front else -L2 + .02; y = clr + .12
        for k in range(30):
            q, n = (c.tprobe.front if front else c.tprobe.back)(.30, y)
            if q is not None: return [.30, float(y), float(q[2])]
            y += .01
        return [.30, float(y), float(z)]
    out.append(dict(name="tow_front", at=ends(True))); out.append(dict(name="tow_rear", at=[-.30] + ends(False)[1:]))
    xj = float(S["W"]) / 2 - .14
    for z in (S["zf"] - S["R"] - .22, S["zr"] + S.get("Rr", S["R"]) + .22):
        for x in (xj, -xj): out.append(dict(name="jack_points", at=[x, float(clr + .02), float(z)]))
    B = M["body"]
    if S["id"] in TOWS:
        y = max(.42, clr + .22); z = -L2 - .02
        box(B, (0, y, z + .10), (.036, .036, .14), IRON, None, .004)                # the receiver tube under the bumper
        box(B, (0, y, z - .07), (.030, .030, .07), STEEL, None, .003)               # the drawbar
        cyl(B, (0, y + .03, z - .11), (0, y + .06, z - .11), .014, CHR, 16)          # shank
        ball(B, (0, y + .085, z - .11), .025, CHR, 20, 12)                          # 2-inch ball
        cyl(B, (.04, y, z + .02), (-.04, y, z + .02), .006, CHR, 10)                 # hitch pin
        for s in (-1, 1): torus(B, (s * .10, y - .02, z + .03), Xl, .022, .005, IRON, 18, 6)   # safety-chain loops
        out.append(dict(name="hitch", at=[0.0, float(y + .085), float(z - .11)]))
    if S["id"] in WINCH:
        y = max(.52, clr + .30); z = L2 - .06
        cyl(B, (.20, y, z - .12), (-.20, y, z - .12), .07, STEEL, 24)                 # the drum, wound with cable
        for i in range(14): torus(B, (-.17 + i * .026, y, z - .12), Xl, .072, .007, metal((.55, .55, .56), .35), 20, 5)
        box(B, (0, y, z - .02), (.13, .045, .012), IRON, None, .004); [cyl(B, (s * .045, y - .03, z - .01), (s * .045, y + .03, z - .01), .015, STEEL, 14) for s in (-1, 1)]   # roller fairlead
        tube(B, [(0, y, z - .05), (0, y, z + .03), (0, y - .06, z + .05)], .0045, metal((.55, .55, .56), .35), 8); ball(B, (0, y - .09, z + .05), (.02, .035, .012), RED, 14, 8)   # cable and hook
        out.append(dict(name="winch", at=[0.0, float(y), float(z + .03)]))
    out += getattr(c, "extra_points", [])   # points a spec adds itself (a wrecker's boom hook)
    return out


# --- the engine bay: what you see with the hood up ---

def bay(c, M):
    """The bay kit (below), then every piece of it is dropped clear of the closed hood: the hood's own inner skin,
    found cell by cell over the bay, less 12 mm, is the ceiling nothing may reach."""
    B = M["body"]; n0 = len(B.ch); _bay(c, M); caps = set(getattr(B, "under_lid", ()))
    new = B.ch[n0:] + [ch for ch in B.ch[:n0] if id(ch[0]) in caps]; c._bay_ids = {id(ch[0]) for ch in new}
    if "hood" not in M or not M["hood"].ch: return
    HP = np.concatenate([ch[0] for ch in M["hood"].ch]); HP = np.r_[HP, HP * (-1, 1, 1)]; g = lambda P: [tuple(t) for t in np.floor(P[:, [0, 2]] / .02).astype(int)]
    low = {}
    for k, y in zip(g(HP), HP[:, 1]): low[k] = min(low.get(k, 9.), y)
    for ch in new:
        Q = ch[0]; lim = np.array([low.get(k, 9.) for k in g(Q)]) - .012; ex = float((Q[:, 1] - lim).max())
        if ex > 0: Q[:, 1] -= ex
    if "engine" in M and M["engine"].ch:   # the engine (or motor) itself sits a little lower on its mounts if its top would touch the hood
        E = np.concatenate([ch[0] for ch in M["engine"].ch]); ex = float((E[:, 1] - (np.array([low.get(k, 9.) for k in g(E)]) - .012)).max())
        if 0 < ex < .06:
            for ch in M["engine"].ch: ch[0][:, 1] -= ex
            if "engine" in getattr(c, "pivots", {}): c.pivots["engine"][1] -= ex


def _bay(c, M):
    """Fills the engine bay the way a real one is filled: battery on its tray with a hold-down, coolant and washer
    bottles, brake booster and master cylinder on the firewall, a fuse box, radiator and heater hoses, the wiring
    loom along the firewall, shock-tower caps, the hood latch and its striker, and an air box and intake duct on the
    fuel-injected cars. Electric cars get a frunk tub instead. Every piece is placed only where it clears the engine,
    the radiator, the front wheels at full lock and bump, the body sides and the shut hood."""
    S = c.S; e = S.get("engine"); H = S.get("hood")
    if not H or "hood" not in M or e is None or e.get("rear"): return
    B = M["body"]; yr = S["year"]; zf, R = S["zf"], S["R"]; xw = S["trf"] / 2 - S["tw"] / 2 - .10
    zh0, zh1 = float(c.z(H["d"][0])), float(c.z(H["d"][1])); zfw = zh1 + .03
    rad = S.get("radiator"); zr = float(c.z(rad[3])) - .05 if rad else zh0 - .10
    roof = lambda z: float(min(c.yc(z), c.ys(z))) - .05
    if "engine" in M:
        E = M["engine"].arrays()[0]; E0, E1 = E.min(0) - .025, E.max(0) + .025
    else: E0 = E1 = None
    W = lambda z: float(c.W(z)) - .07
    def fits(o, h):
        o, h = np.asarray(o, float), np.asarray(h, float)
        if o[2] + h[2] > zr or o[2] - h[2] < zfw: return False
        if o[1] + h[1] > min(roof(o[2] + h[2]), roof(o[2] - h[2])) or o[1] - h[1] < S["clr"] + .12: return False
        if abs(o[0]) + h[0] > min(W(o[2] + h[2]), W(o[2] - h[2])): return False
        if abs(o[2] - zf) < R + .16 + h[2] and abs(o[0]) + h[0] > xw and o[1] - h[1] < 2 * R + .20: return False
        if E0 is not None and np.all(o + h > E0) and np.all(o - h < E1): return False
        return True
    def spot(h, xs, zs, top=True):
        """The first place on the grid that fits, sat as high as the hood allows."""
        for z in zs:
            for x in xs:
                y = min(roof(z + h[2]), roof(z - h[2])) - h[1] - .015
                for yy in ((y, y - .06, y - .12) if top else (y,)):
                    if fits((x, yy, z), h): return np.array([x, yy, z])
        return None
    zs_f = np.linspace(zr - .14, zfw + .25, 9); zs_r = zs_f[::-1]
    HDPE = tone((.86, .84, .76)); PLS = tone((.05, .05, .055))
    if e["kind"] == "ev":   # a frunk: a moulded tub between the wheel arches, a 12 V battery and the coolant bottles
        xi = min(xw - .02, W((zh0 + zh1) / 2) - .02); z0, z1 = zfw + .06, zr - .02; y1 = roof((z0 + z1) / 2) - .03; y0 = max(y1 - .28, S["clr"] + .18)
        if z1 - z0 > .25 and xi > .25 and y1 - y0 > .12:
            ym, zm, hz_ = (y0 + y1) / 2, (z0 + z1) / 2, (z1 - z0) / 2
            box(B, (0, y0, zm), (xi, .006, hz_), PLS, None, .01)
            for s in (-1, 1): box(B, (s * xi, ym, zm), (.006, (y1 - y0) / 2, hz_), PLS, None, .004)
            for s in (-1, 1): box(B, (0, ym, zm + s * hz_), (xi, (y1 - y0) / 2, .006), PLS, None, .004)
            for k in np.linspace(-xi + .06, xi - .06, 7): box(B, (k, y0 + .008, zm), (.006, .004, hz_ - .03), tone((.08, .08, .085)), None, .002)   # ribs in the floor
            box(B, (0, y1 + .004, zm), (xi + .02, .006, hz_ + .02), RUB, None, .004)   # the seal round its lip
        return
    # the battery: tray, case, red and black posts, the hold-down bar
    bat = None
    h = np.array([.09, .085, .13]); o = spot(h, [xw - .02 - .09 * k for k in range(6)], zs_f)
    if o is not None:
        box(B, o - (0, h[1] + .006, 0), (h[0] + .015, .006, h[2] + .015), PLS, None, .003)
        box(B, o, h, tone((.06, .06, .07) if yr >= 1970 else (.10, .09, .08)), None, .008); box(B, o + (0, h[1] - .004, 0), (h[0] - .004, .006, h[2] - .004), tone((.12, .12, .13)), None, .004)
        for dz, col in ((h[2] * .62, (.75, .08, .05)), (-h[2] * .62, (.04, .04, .04))):
            q = o + (h[0] * .45, h[1] + .002, dz); cyl(B, q, q + (0, .022, 0), .010, metal((.62, .60, .55), .4), 14); box(B, q + (0, .024, 0), (.018, .007, .022), tone(col), None, .004)
        box(B, o + (0, h[1] + .006, 0), (h[0] + .01, .005, .012), STEEL, None, .002)
        for s in (-1, 1): cyl(B, o + (s * (h[0] + .010), h[1] + .006, 0), o + (s * (h[0] + .010), -h[1] - .01, 0), .003, STEEL, 6)
        bat = (o, h)   # its cables are run once the engine's place is known (below)
    # coolant overflow and washer bottles on the other side
    for h, cap, nm in ((np.array([.055, .085, .065]), (.95, .75, .05), "coolant"), (np.array([.07, .10, .075]), (.10, .30, .85), "washer")):
        o = spot(h, [-(xw - .02 - .07 * k) for k in range(6)], zs_f)
        if o is None: continue
        box(B, o, h, HDPE, None, .02); box(B, o + (h[0] + .001, -h[1] * .1, 0), (.0015, h[1] * .55, .003), tone((.2, .2, .2)), None, 0)   # the level marks
        if nm == "washer": box(B, o - (0, h[1] * .25, 0), h * (.98, .7, .98), tone((.35, .55, .85)), None, .02)
        q = o + (0, h[1], h[2] * .4); cyl(B, q, q + (0, .02, 0), .020, tone(cap), 18, bevel=.003)
        if nm == "coolant" and rad: tube(B, catmull([q + (0, .01, .02), q + (np.sign(-o[0]) * .05, .03, .10), (np.sign(o[0]) * rad[0] * .7, rad[2] - .02, zr + .02)], 5), .004, tone((.25, .25, .25)), 6)
    # brake booster and master cylinder on the firewall, driver's side
    if yr >= 1955:
        xd = float(S["cab"]["hip"][0] if False else .38) * np.sign(1)
        rb = .11 if yr >= 1965 else .085; ob = np.array([xd, 0, zfw + .05]); ob[1] = roof(ob[2]) - rb - .03
        if fits(ob + (0, 0, .02), (rb, rb, .05)):
            lathe(B, [(0, 0), (rb * .7, .004), (rb, .03), (rb, .07), (rb * .7, .095), (0, .10)], ob - (0, 0, .0), Zf, tone((.10, .10, .11)), 32)
            m0 = ob + (0, 0, .10); m1 = m0 + (0, 0, .15)
            if fits((m0 + m1) / 2, (.03, .06, .08)):
                cyl(B, m0, m1, .026, metal((.55, .55, .56), .45), 16); box(B, (m0 + m1) / 2 + (0, .055, 0), (.035, .03, .055), HDPE, None, .008); cyl(B, (m0 + m1) / 2 + (0, .085, 0), (m0 + m1) / 2 + (0, .10, 0), .018, tone((.85, .75, .1)), 14)
                for s in (-1, 1): tube(B, catmull([m1 - (0, .01, .02) + (s * .01, 0, 0), m1 + (s * .08, -.04, -.04), m1 + (s * .14, -.12, -.10)], 5), .003, metal((.6, .55, .45), .3), 6)
    # the fuse and relay box
    if yr >= 1975:
        h = np.array([.07, .045, .10]); o = spot(h, [-(xw - .02 - .07 * k) for k in range(6)], zs_r)
        if o is not None: box(B, o, h, PLS, None, .01); box(B, o + (0, h[1], 0), (h[0] - .005, .006, h[2] - .005), tone((.09, .09, .095)), None, .004); [box(B, o + (0, h[1] + .006, d), (h[0] - .015, .002, .002), PLS, None, 0) for d in (-.05, 0, .05)]
    # the wiring loom along the firewall, clipped every so often
    yl = roof(zfw) - .12; xl = min(W(zfw), .62)
    if E0 is None or yl > E1[1] or zfw + .02 < E0[2]:
        P = np.array([(x, yl + .015 * np.sin(x * 9), zfw + .012) for x in np.linspace(-xl, xl, 20)]); tube(B, P, .010, tone((.03, .03, .03)), 8)
        for x in np.linspace(-xl + .1, xl - .1, 5): box(B, (x, yl, zfw + .012), (.006, .016, .014), PLS, None, .002)
    if E0 is not None:
        ez1, ez0 = E1[2] - .025, E0[2] + .025; ey1 = E1[1] - .025; ey0 = E0[1] + .025
        if rad:   # upper and lower radiator hoses, with their clamps
            for p0, p1, r_ in (((-rad[0] * .55, rad[2] - .05, zr + .02), (-.06, ey1 - .08, ez1 - .02), .021), ((rad[0] * .55, rad[1] + .07, zr + .02), (.07, ey0 + .14, ez1 - .03), .023)):
                p0, p1 = np.array(p0), np.array(p1)
                if p0[2] - p1[2] > .04:
                    P = catmull([p0, p0 + (0, 0, -.06), (p0 + p1) / 2 + (0, -.03, 0), p1 + (0, 0, .05), p1], 6); tube(B, P, r_, tone((.03, .03, .03)), 12)
                    for q, q2 in ((P[1], P[0]), (P[-2], P[-1])): torus(B, q, q2 - q, r_ + .002, .003, STEEL, 20, 6)
        for dx in (.10, .17):   # heater hoses from the back of the engine through the firewall
            p0 = np.array([dx, ey1 - .12, ez0 + .02]); p1 = np.array([dx + .10, roof(zfw) - .18, zfw + .01])
            if p0[2] - p1[2] > .03: tube(B, catmull([p0, p0 + (0, .04, -.04), p1 + (0, 0, .05), p1], 6), .011, tone((.03, .03, .03)), 10)
        if yr >= 1982:   # the air box and its duct to the throttle body
            h = np.array([.10, .07, .12]); o = spot(h, [-(xw - .02 - .07 * k) for k in range(7)], zs_f)
            if o is not None:
                box(B, o, h, PLS, None, .025); box(B, o + (0, h[1] * .1, 0), (h[0] + .004, .006, h[2] + .004), tone((.08, .08, .085)), None, .003)
                for d in (-1, 1): box(B, o + (d * (h[0] + .006), h[1] * .1, 0), (.004, .012, .012), STEEL, None, .002)
                q_ = catmull([o + (h[0] * np.sign(-o[0]), 0, 0), o + (h[0] * np.sign(-o[0]) + np.sign(-o[0]) * .08, .02, -.02), (0, ey1 - .04, ez1 - .06)], 6); q_[:, 1] = np.minimum(q_[:, 1], [roof(z_) - .05 for z_ in q_[:, 2]]); tube(B, q_, .040, PLS, 16)   # the duct stays under the shut bonnet
    # shock-tower caps on cars with coil fronts, where the tower top clears the tyre
    if yr >= 1960 and S.get("susp", "coil") != "leaf":
        xt = S["trf"] / 2 - S["tw"] / 2 - .02; yt = min(roof(zf), 2 * R + .30)
        if yt > 2 * R + .19 and xt < W(zf) - .04:
            for s in (-1, 1):
                q = np.array([s * xt, yt, zf]); lathe(B, [(0, .012), (.05, .010), (.075, .0), (.085, -.03)], q, Yu, PNT, 28)
                for a in (0, 120, 240): b_ = q + (.05 * np.cos(np.radians(a)), .014, .05 * np.sin(np.radians(a))); cyl(B, b_ - (0, .006, 0), b_ + (0, .006, 0), .008, STEEL, 6)
                cyl(B, q + (0, .01, 0), q + (0, .03, 0), .010, STEEL, 8)
    # the hood latch on the core support and the striker on the hood
    if rad and H.get("hang", "rear") == "rear":
        q = np.array([0, rad[2] + .01, zr + .03])
        if q[1] < roof(q[2]) - .03:
            box(B, q, (.04, .025, .02), STEEL, None, .004); box(B, q + (0, .02, -.005), (.012, .012, .025), tone((.85, .75, .1)), None, .003)
            torus(M["hood"], q + (0, .055, 0), Zf, .016, .004, STEEL, 16, 6)
    bay_shell(c, M, B, roof, W, xw, zr, zfw, E0, E1, bat)


def bay_shell(c, M, B, roof, W, xw, zr, zfw, E0, E1, bat):
    """What closes a real bay round the parts in it: the firewall and the upper inner-wing aprons in body colour,
    the frame rails and the front crossmember of the subframe, the lower core support under the radiator and a
    plastic splash shield under the engine, so the road isn't seen through the bay. Then the battery's cables: the
    red one down to the starter on the engine's flank, the black ground strap to the inner wing."""
    S = c.S; R = S["R"]; zf = S["zf"]; clr = S["clr"]; SAT = tone((.42, .42, .43)); FR = tone((.035, .035, .037)); PLS = tone((.05, .05, .055))   # SAT: satin dark grey, light enough to show the seams and brackets
    zm = (zr + zfw) / 2; hz = (zr - zfw) / 2
    if hz < .12: return
    yf = clr + .05   # the lowest a part may hang (the splash shield)
    eb = E0[1] if E0 is not None else 2 * R
    # firewall: a body-colour panel across the back of the bay, from the shield up to the cowl
    yt = roof(zfw) - .04; xf = min(W(zfw) - .03, .78)
    if yt - yf > .2: box(B, (0, (yt + yf) / 2, zfw - .006), (xf, (yt - yf) / 2, .006), SAT, None, .004)
    # upper aprons: body-colour strips along each side above the tyre's travel, from firewall to core support
    ya = 2 * R + .14
    for sg in (-1, 1):
        zs = np.linspace(zfw + .02, zr - .02, 8); xa = [W(z) - .035 for z in zs]; ytop = [roof(z) - .035 for z in zs]
        if min(ytop) - ya <= .05: ya = 2 * R + .085   # a low hood: the apron starts just over the tub's crown instead (still above full bump)
        if min(ytop) - ya > .05:
            for z0, z1, x0, x1, t0, t1 in zip(zs[:-1], zs[1:], xa[:-1], xa[1:], ytop[:-1], ytop[1:]):
                box(B, (sg * (x0 + x1) / 2, (ya + min(t0, t1)) / 2, (z0 + z1) / 2), (.005, (min(t0, t1) - ya) / 2, (z1 - z0) / 2 + .002), SAT, None, .002)
            box(B, (sg * (min(xa) - .02), ya + .01, zm), (.025, .008, hz - .03), SAT, None, .003)   # the apron's inturned flange over the wheel tub
    # frame rails, front crossmember (just behind the axle line, under the engine) and the lower core support
    yr_ = max(yf + .05, min(eb - .05, 2 * R * .55))
    for sg in (-1, 1): box(B, (sg * (xw - .03), yr_, zm), (.035, .045, hz), FR, None, .006)
    if eb - .03 > yr_: box(B, (0, yr_, min(zf - .10, zr - .08)), (xw - .06, .035, .045), FR, None, .006)
    rad = S.get("radiator")
    if rad: box(B, (0, max(yf + .04, rad[1] - .03), zr + .015), (xw - .02, .035, .03), FR, None, .006)
    if rad and zr + .02 - .02 > zf + R + .12:   # the core support's sides: sheet panels from the radiator out to the wings, round the lamp buckets
        for sg in (-1, 1):
            x0, x1 = rad[0] + .01, W(zr + .02) - .04; y0_, y1_ = max(yf + .03, rad[1] - .02), roof(zr + .02) - .02
            if x1 - x0 > .03 and y1_ - y0_ > .1: box(B, (sg * (x0 + x1) / 2, (y0_ + y1_) / 2, zr + .03), ((x1 - x0) / 2, (y1_ - y0_) / 2, .006), FR, None, .003)
    ys = max(yf, min(eb - .04, yr_ - .045))
    box(B, (0, ys, zm), (xw - .07, .004, hz - .02), PLS, None, .004)   # the splash shield
    for k in np.linspace(-xw + .15, xw - .15, 5): box(B, (k, ys + .006, zm), (.004, .003, hz - .06), tone((.07, .07, .075)), None, .001)   # its ribs
    # battery cables
    if bat is not None and E0 is not None:
        o, h = bat; sx = np.sign(o[0]) or 1.; ex = E1[0] if sx > 0 else E0[0]
        top = lambda P: np.c_[P[:, 0], np.minimum(P[:, 1], [roof(z_) - .04 for z_ in P[:, 2]]), P[:, 2]]
        st = np.array([ex + sx * .01, E0[1] + .10, E0[2] + .08])   # the starter, low on the block's flank at the bellhousing
        P = catmull([o + (h[0] * .45, h[1] + .03, h[2] * .62), o + (h[0] * .45, h[1] + .05, h[2] * .62 - .06), o + (-sx * (h[0] + .03), h[1] - .02, -h[2] * .3), st + (sx * .05, .10, .04), st], 6)
        tube(B, top(P), .008, tone((.6, .05, .04)), 8); lathe(B, [(.014, 0), (.014, .02), (0, .02)], st, unit(st - P[-2]), tone((.6, .05, .04)), 10)
        g0 = o + (h[0] * .45, h[1] + .03, -h[2] * .62); g1 = np.array([sx * (W(o[2]) - .03), max(o[1] - .02, ya + .03), o[2] - h[2] - .03])
        P = catmull([g0, g0 + (0, .02, -.05), g1 + (-sx * .06, .02, 0), g1], 5); tube(B, top(P), .007, tone((.03, .03, .03)), 8); cyl(B, g1, g1 + (sx * .01, 0, 0), .012, STEEL, 8)
