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
    fuel(c, B); markers(c, B); drip_rails(c, B); locks(c, M); c.points = points(c, M)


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
