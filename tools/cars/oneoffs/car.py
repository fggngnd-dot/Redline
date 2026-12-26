"""A whole car from its spec: the skins, the cuts, and everything set on them.

Specs give places as distances back from the front of the car (d, metres) and heights above the
ground, like the game's own CarDesign. Curves are lists of (d, value)."""
from parts import *
from wheels import wheel, brake
import copy

RES = {0: (.0165, .0150), 1: (.034, .032), 2: (.10, .10)}


def rr(x0, x1, y0, y1, r=.01): return lambda x, y: rrect([x - x0, x1 - x, y - y0, y1 - y], r)
def ov(cx, cy, rx, ry, p=2.): return lambda x, y: oval(x, y, cx, cy, rx, ry, p)
def poly(pts, r=.01, n=4): q = fillet(pts, r, n); return lambda x, y: -sd_poly(np.c_[np.ravel(x), np.ravel(y)], q)


class Car:
    def __init__(c, S, lod=0):
        c.S, c.lod, c.fine = S, lod, lod == 0; S.setdefault("susp", "leaf"); L = S["L"]; c.L2 = L / 2; c.z = lambda d: c.L2 - np.asarray(d, float)
        S["zf"], S["zr"] = L / 2 - S["foh"], L / 2 - S["foh"] - S["wb"]; b = S["body"]; W = S["W"] / 2; rt, rg = [q * max(1., (S['L'] / 4.4) ** 1.25) if lod == 0 else q for q in RES[lod]]
        cv = lambda pts, sm=False: (lambda f: lambda z: f(c.L2 - z))((smooth_spline if sm else pch)(*np.array(pts, float).T))
        c.cv = cv; d0, d1 = b["ends"]; rf, rrk = pch(*np.array(b.get("rakef", [(0, .02), (.3, 0), (1, .03)])).T), pch(*np.array(b.get("raker", [(0, .02), (.3, 0), (1, .03)])).T)
        c.W, c.ys, c.yc, c.yb = cv([(a, w * W) for a, w in b["plan"]]), cv(b["ys"]), cv(b["yc"]), cv(b["yb"]); tk = pch(*np.array(b.get("tuck", [(0, .93), (.25, .985), (.55, 1), (.8, .985), (1, .95)])).T); pt = b.get("pt", 3.); ptf = pt if callable(pt) else (lambda z: pt); bump = b.get("bump")
        def top(a, z):
            a = np.abs(a); y = c.yc(z) + (c.ys(z) - c.yc(z)) * a ** ptf(z); return y + bump(a * c.W(z), z, c) if bump else y
        c.topf = top; dp = b.get("disp"); c.arches = []
        for za, k in ((S["zf"], "af"), (S["zr"], "ar")):
            a = dict(r=S["R"] + .045, h=S["R"] + .050, p=2., y=S["R"], cut=True); a.update(S.get("arch", {})); a.update(S.get(k, {})); a["z"] = za; c.arches.append(a)
        def disp(P, A):
            o = np.zeros(len(P)); x, y, z = P.T; side = np.clip((A[:, 0] - .55) / .3, 0, 1) * np.clip((2.45 - A[:, 0]) / .3, 0, 1) * np.clip((1.10 - A[:, 1]) / .2, 0, 1)
            for a in c.arches:
                if a.get("flare"):
                    amp, wid = a["flare"]; q = (np.abs((z - a["z"]) / a["r"]) ** a["p"] + np.abs((y - a["y"]) / a["h"]) ** a["p"]) ** (1 / a["p"]) * a["r"]; o += side * amp * np.exp(-(np.clip(q - a["r"], 0, None) / wid) ** 2)
            return o + (dp(x, y, z, A, c) if dp else 0)
        c.tub = Wrap(lambda v: c.z(d0) - rf(v), lambda v: c.z(d1) + rrk(v), c.W, tk, c.yb, top, *b.get("corner", (.42, .40)), *b.get("sq", (2.8, 2.8)), b.get("soft", .03), disp, rt)
        c.tub.lim = (S['zf'] + c.arches[0]['r'] + .035, S['zr'] - c.arches[1]['r'] - .035)
        c.half = Part("half"); c.lone = Part("lone"); c.parts, c.glass = {}, Part("glass"); c.hinge = {}; c.signs = []; c.pivots = {}
        c.gh = None
        if "gh" in S: c.greenhouse(S["gh"], rg)
        c.probe = Probe(c.tub.skin, *([c.gh.skin] if c.gh and not S["gh"].get("open") else [])); c.gprobe = Probe(c.gh.skin) if c.gh else None; c.tprobe = Probe(c.tub.skin)
        c.b = c.tub.skin

    def greenhouse(c, g, res):
        z = c.z; f0, f1 = g["front"]; r0, r1 = g["rear"]; hb, ht = g["hw"]; W = c.cv([(d, w) for d, w in g.get("plan", [(f0, 1), (r0, 1)])]); hbk = g.get("crown", .05)
        belt = c.cv(g["belt"]) if "belt" in g else (lambda q: np.minimum(c.ys(q), c.yc(q)) - .012); c.belt = belt; roof = c.cv(g["roof"], False); bl = g.get("bulge", .015); c.roof = roof
        top = lambda a, q: roof(q) - hbk * np.abs(a) ** g.get("rp", 2.4)
        ev = lambda v, e: np.asarray(v) ** e
        c.gh = Wrap(lambda v: z(f0 + (f1 - f0) * ev(v, g.get("ef", 1.))), lambda v: z(r0 + (r1 - r0) * ev(v, g.get("er", 1.))), lambda q: hb * W(q), lambda v: 1 - (1 - ht / hb) * v + bl * 4 * v * (1 - v), belt, top, *g.get("corner", (.22, .30)), *g.get("sq", (3.2, 3.)), g.get("soft", .035), None, res)
        r = c.gh.G[:, 0]; c.gin = lambda P, inset=.045: np.where((P[:, 2] < r[0, 2] - inset) & (P[:, 2] > r[-1, 2] + inset), np.interp(P[:, 2], r[::-1, 2], r[::-1, 0]) - inset - np.abs(P[:, 0]), -.05)

    def sign(c, own, s, size, d, y, lk, deep=.0012):
        """Lettering on both sides of the car, the right way round on each."""
        z = float(c.z(d)); lf = lambda z_, y_: c.tprobe.side(z_, y_); rt = lambda z_, y_: c.tprobe.hit((-3, y_, z_), (1, 0, 0))
        script(c.parts.setdefault(own, Part(own)) if own else c.lone, c.tprobe, lf, (z, y), s, size, lk, deep=deep) if False else c.signs.append((own, s, size, z, y, lk, deep, lf, rt))

    def fender_name(c, s, size=.032, lk=CHR, y=None, at=.5):
        """The model's name in raised letters on each front wing, between the wheel arch and the door's front edge."""
        S = c.S; D = next((k for k in S["doors"] if k["name"].startswith("door")), None); y = float(S["R"] + .17 if y is None else y)
        d0 = S["foh"] + S["R"] + .07; d1 = float(np.interp(y, D["y"], D["f"])) - .06 if D else d0 + .5
        if d1 - d0 < .12: return
        size = min(size, (d1 - d0) * .82 / (.62 * len(s))); c.sign(None, s, size, d0 + (d1 - d0) * at, y, lk)

    # --- cutting ---
    def take(c, f, gap=0.):
        """Takes a piece out of the tub's skin."""
        a = c.b.cut(lambda P, A: f(P, A) - gap); c.b = c.b.cut(lambda P, A: -f(P, A) - gap); return a

    def face(c, fn, front=True, deep=1.35):
        """A 2D (x, y) shape on the nose or the tail."""
        return lambda P, A: np.minimum(fn(np.abs(P[:, 0]), P[:, 1]), (deep - A[:, 0]) if front else (A[:, 0] - 3 + deep))

    def side(c, fn): return lambda P, A: np.minimum(fn(P[:, 2], P[:, 1]), np.abs(P[:, 0]) - .5 * c.W(P[:, 2]))

    def lid_top(c, z, xi, xo):
        """The lowest point of the skin over a wheel well, between its inner and outer walls (the hood can dip between raised wings)."""
        hs = [c.tprobe.down(x, z)[0] for x in np.linspace(xi, xo, 7 if xo > xi else 1)]; hs = [float(h[1]) for h in hs if h is not None]
        return min(hs) if hs else float(min(c.ys(z), c.yc(z)))

    def arch_cut(c):
        for a in c.arches:
            if not a["cut"]: continue
            f = lambda P, A, a=a: np.maximum(((np.abs((P[:, 2] - a["z"]) / a["r"]) ** a["p"] + np.abs((P[:, 1] - a["y"]) / a["h"]) ** a["p"]) ** (1 / a["p"]) - 1) * a["r"], np.where(A[:, 1] < 1.02, .55 * c.W(P[:, 2]) - np.abs(P[:, 0]), 1.))
            fl = lambda P, A, a=a: np.maximum(f(P, A), np.where(P[:, 1] < a["y"], np.abs(P[:, 2] - a["z"]) - a["r"], -1)); c.b = c.b.cut(fl)
            w = lambda P, A, a=a: (np.hypot(P[:, 2] - a["z"], P[:, 1] - a["y"]) < max(a["r"], a["h"]) * 1.25) & (P[:, 1] > c.yb(P[:, 2]) + .012) & (P[:, 0] > .4)
            a["loops"] = c.b.loops(w); n = 40 if c.fine else 12
            t = np.linspace(0, np.pi, n); xo = float(c.W(a["z"])) - .03; fr_ = a["z"] > 0; xi = min(xo - .40, (c.S["trf"] / 2 - c.S["tw"] / 2 - c.S["R"] * .56 - .05) if fr_ else (c.S["trr"] / 2 - c.S.get("twr", c.S["tw"]) / 2 - .05)); Rk = max(c.S["R"], c.S.get("Rr", 0) if a["z"] < 0 else 0); lr, lh = max(a["r"], Rk + .035) + (.04 if fr_ else 0), max(a["y"] + a["h"] - Rk, Rk + .035) + (.03 if fr_ else 0); xt = (c.S["trf"] if fr_ else c.S["trr"]) / 2 - (c.S["tw"] if fr_ else c.S.get("twr", c.S["tw"])) / 2; tz = c.lid_top(a["z"], xt, xo - .05); cap = lambda x: (tz if x >= xt - .02 else min(tz, c.lid_top(a["z"], x, x))) - .035 - Rk   # each row of the liner stays under the skin above it
            pts = lambda x, k: np.c_[np.full(n, x), Rk + min(k * lh, cap(x)) * np.sin(t) ** (2 / a["p"]), a["z"] + k * lr * np.sign(np.cos(t)) * np.abs(np.cos(t)) ** (2 / a["p"])]
            # front wells are roomier than their openings: the tyre steers inside them
            G = np.stack([pts(xo, 1.02), pts((xo + xi) / 2, 1.05), pts(xi, 1.0)])
            for j_ in range(G.shape[1]):   # where the nose or tail tucks in under the arch, the liner's outer edge stays 12 mm inside the skin
                q_, _ = c.tprobe.side(float(G[0, j_, 2]), float(G[0, j_, 1]))
                if q_ is not None: G[:, j_, 0] = np.minimum(G[:, j_, 0], q_[0] - .012 - np.array([0., .01, .02]))
            s = Surf.grid(G); s = s if ((np.array([0, Rk, a["z"]]) - s.P)[:, 1:] * s.N[:, 1:]).sum(1).mean() > 0 else Surf(s.P, -s.N, s.T[:, ::-1])   # the liner faces its wheel, its back the bay
            s.put(c.half, DARK); ib = (PNT if c.S["year"] >= 1955 else tone((.34, .34, .35))) if fr_ else BLK; s.back(c.half, ib); prism(c.half, np.c_[pts(0, 1.0)[:, 2], pts(0, 1.0)[:, 1]], (xi, 0, 0), Zf, Yu, .003, ib)   # a front tub's bay side is the inner wing, in the body colour from the mid-50s (satin grey before), not liner

    def door_field(c, D, gh=False):
        zF = lambda y: c.z(np.interp(y, D["y"], D["f"])); zR = lambda y: c.z(np.interp(y, D["y"], D["r"])); r = D.get("rad", .05); fr = D.get("framed", True)
        def f(P, A):
            x, y, z = P.T; e = [zF(y) - z, z - zR(y), y - (c.yb(z) + D.get("sill", .07))]
            e.append((.955 - A[:, 1]) * .5 if gh else np.full(len(P), 1.)); return np.minimum(rrect(e, r), (np.abs(x) - .45 * c.W(z)))
        return f

    def panel(c, p, s, lk=PNT, back=BLK, depth=.018, thick=.014, put=True, roll=.0016):
        if len(s.T) == 0: return
        if lk is PNT and c.S.get("tint"):
            r_ = s
            for f, l2 in c.S["tint"]: a = r_.cut(lambda P, A, f=f: f(P, c)); (a.put(p, l2) if len(a.T) else None); r_ = r_.cut(lambda P, A, f=f: -f(P, c))   # each tint takes its share of what is left
            (r_.put(p, lk) if len(r_.T) else None)
        else: s.put(p, lk)
        s.hem(p, lk, depth, roll, lk_in=lk if depth < .02 else BLK, where=lambda P: P[:, 0] > 1e-4)
        if back: s.back(p, back, -thick)

    def glasshouse(c):
        """Cuts the windows, sets the glass and its trim, hands the door frames to the doors."""
        S, g = c.S, c.S["gh"]; s = c.gh.skin; gr = c.half; rf = g.get("rooflk", PNT); hl = tone(g.get("liner", (.55, .52, .45))); tr = g.get("trim", CHR); tw_ = g.get("tw", .0055); wins = []
        e = g.get("edge", (.045, .055)); D = S["doors"]
        if g.get("open"):
            w0 = g["ws"]; ws = s.cut(lambda P, A: np.minimum.reduce([(w0 - A[:, 0]) * .4, 1.0 - A[:, 1] - .001])); ws = ws.cut(lambda P, A: (A[:, 1] - .03)); ws.offset(-.002).put(c.glass, GLS); ws.offset(-.007).back(c.glass, GLS)
            for q, n, cl in ws.loops(lambda P, A: (A[:, 1] > .9) | (A[:, 0] > w0 - .06) | (A[:, 1] < .06)): tube(gr, q, g.get("frame", .011), tr, 12 if c.fine else 5, closed=cl)
            c.ws = ws; return
        LS = lambda P, A: A
        if g.get("ws"):
            w0, w1, v0, v1 = g["ws"]; f = lambda P, A: rrect([(np.interp(A[:, 1], [0, 1], [w0, w1]) - A[:, 0]) * .45, (A[:, 1] - v0) * .45, (v1 - A[:, 1]) * .45, np.where(A[:, 1] < 1.0, 1., -1)], g.get("wr", .05)); wins.append(("ws", f))
        for i, w in enumerate(g.get("win", [])):
            y0, y1 = 0., 1.; f = lambda P, A, w=w: np.minimum(rrect([c.z(w["f"][0] + (w["f"][1] - w["f"][0]) * A[:, 1]) - P[:, 2], P[:, 2] - c.z(w["r"][0] + (w["r"][1] - w["r"][0]) * A[:, 1]), (A[:, 1] - w.get("v0", e[0])) * w.get("vh", .42), (w.get("v1", 1 - e[1]) - A[:, 1]) * w.get("vh", .42)], w.get("rad", .03)), np.minimum(A[:, 0] - .3, 2.7 - A[:, 0])); wins.append((w.get("to", "body"), f))
        if g.get("back"):
            b0, b1, v0, v1 = g["back"]; f = lambda P, A: rrect([(A[:, 0] - np.interp(A[:, 1], [0, 1], [b0, b1])) * .45, (A[:, 1] - v0) * .45, (v1 - A[:, 1]) * .45], g.get("br", .06)); wins.append(("rear", f))
        done = []; pw = g.get("pillar", .040)
        for nm, f0 in wins:
            f = (lambda P, A, f0=f0, prev=tuple(done): np.minimum.reduce([f0(P, A)] + [-q(P, A) - pw for q in prev])); done.append(f)
            gl = s.cut(lambda P, A: f(P, A) + .004); s = s.cut(lambda P, A: -f(P, A)); to = c.parts.setdefault("glass_" + nm, Part("glass_" + nm)) if nm.startswith("door") else c.glass
            if nm == "ws": c.ws = gl
            gl.offset(-.0045).put(to, GLS); gl.offset(-.0085).back(to, GLS); gl.offset(-.0085).hem(to, GLS, .001, .0004, where=lambda P: P[:, 0] > 1e-4)   # not along the centre line, where the two halves meet
        for q, n, cl in s.loops(lambda P, A: (A[:, 1] > .015) & (P[:, 0] > 1e-3)):
            # each point of the loop rides on the door it lies over (a framed door's whole frame; on a frameless one only
            # the seal along its top edge), everything else stays on the body
            own = np.zeros(len(q), int)
            for di, k in enumerate(D):
                if not k["name"].startswith("door"): continue
                zf_ = c.z(np.interp(q[:, 1], k["y"], k["f"])); zr_ = c.z(np.interp(q[:, 1], k["y"], k["r"]))
                m = (zf_ > q[:, 2]) & (q[:, 2] > zr_) & (q[:, 0] > .30) & (own == 0)
                if not k.get("framed", True): m &= q[:, 1] < np.array([float(c.belt(z)) for z in q[:, 2]]) + .05
                own[m] = di + 1
            segs = []
            if (own == own[0]).all(): segs = [(c.parts.setdefault(D[own[0] - 1]["name"], Part(D[own[0] - 1]["name"])) if own[0] else gr, q, n, cl)]
            else:
                if cl: k0 = int(np.flatnonzero(np.diff(own) != 0)[0]) + 1; q, n, own = np.roll(q, -k0, 0), np.roll(n, -k0, 0), np.roll(own, -k0)
                cut = np.flatnonzero(np.diff(own) != 0) + 1
                for a_, b_ in zip(np.r_[0, cut], np.r_[cut, len(q)]):
                    if b_ - a_ > 1: segs.append((c.parts.setdefault(D[own[a_] - 1]["name"], Part(D[own[a_] - 1]["name"])) if own[a_] else gr, q[a_:b_], n[a_:b_], False))
            for to_, q_, n_, cl_ in segs:
                if tr and tw_: tube(to_, q_ + n_ * tw_ * .3, tw_, tr, 8 if c.fine else 4, closed=cl_)
                tube(to_, q_ - n_ * .006, .005, BLK, 6 if c.fine else 3, closed=cl_)
        for k in D:
            if not k.get("framed", True):   # a frameless door still owns the strip of skin under its glass, down to its own top edge: left on the body it lies across the open doorway
                if not k["name"].startswith("door"): continue
                f = c.door_field(k, True); v0 = min([w.get("v0", e[0]) for w in g.get("win", []) if w.get("to") == k["name"]] or [e[0]]); a, s = s.split(lambda P, A, f=f, v0=v0: np.minimum(f(P, A) - .008, (v0 + .004 - A[:, 1]) * .5))   # (8 mm in from the door's shut lines: its front corner clears the pillar trim as it swings)
                if len(a.T): c.panel(c.parts.setdefault(k["name"], Part(k["name"])), a, c.S.get("doorlk", PNT), BLK, .02, .014)
                continue
            f = c.door_field(k, True); a, s = s.split(f); p = c.parts.setdefault(k["name"], Part(k["name"])); c.panel(p, a, k.get("framelk", rf), tone(g.get("dcard", (.05, .05, .05))), .03, .022)
        c.panel(gr, s, rf, None, .02); lin = s.offset(-.024)
        for k in D:   # the liner stops 6 cm over the belt beside a door: the door's inner top corner swings forward through the pillar's foot
            zs_ = [float(c.z(v)) for v in list(k["f"]) + list(k["r"])]; z1_, z0_ = max(zs_) + .08, min(zs_) - .08
            lin = lin.cut(lambda P, A, z0_=z0_, z1_=z1_: np.maximum(P[:, 1] - np.array([float(c.belt(z)) for z in P[:, 2]]) - .06, np.minimum(P[:, 2] - z1_, z0_ - P[:, 2])))
        lin.back(gr, hl)
        q = c.gh.G[:, 1]; 
        if g.get("beltr", .005):   # the belt moulding: the length over a door rides on that door, or it hangs in the air when it opens
            q = q[2:-2:2 if c.fine else 4] + (.003, .004, 0); own = np.zeros(len(q), int)
            for di, k in enumerate(D):
                if not k["name"].startswith("door"): continue
                zf_ = c.z(np.interp(q[:, 1], k["y"], k["f"])); zr_ = c.z(np.interp(q[:, 1], k["y"], k["r"])); m = (zf_ - .004 > q[:, 2]) & (q[:, 2] > zr_ + .004) & (own == 0); own[m] = di + 1
            cut = np.flatnonzero(np.diff(own) != 0) + 1
            for a_, b_ in zip(np.r_[0, cut], np.r_[cut, len(q)]):
                if b_ - a_ > 1: tube(c.parts.setdefault(D[own[a_] - 1]["name"], Part(D[own[a_] - 1]["name"])) if own[a_] else gr, q[a_:b_], g.get("beltr", .005), g.get("beltlk", BLK), 8 if c.fine else 4)
        c.gs = s

    def doors(c):
        lea = tone(c.S["cab"].get("card", c.S["cab"].get("lea", (.4, .06, .05))))
        for D in c.S["doors"]:
            f = c.door_field(D); a = c.take(lambda P, A: np.minimum(f(P, A), .02 if False else np.full(len(P), 1.)), GAP); nm = D["name"]; p = c.parts.setdefault(nm, Part(nm)); p.name = nm; c.panel(p, a, c.S.get("doorlk", PNT), None, .050, .05)
            card = a.offset(-.052); card.back(p, lea); hz = float(c.z(np.interp(.6, D["y"], D["f"]))); rz = float(c.z(np.interp(.6, D["y"], D["r"]))); mid = (hz + rz) / 2; y1 = float(c.belt(mid)); sd = Probe(card) if len(card.T) else None
            if c.fine and sd:
                def at(z, y, o=.0):
                    q, n = sd.side(z, y); return (None, None) if q is None else (q - n * o, -n)
                ln = hz - rz; q, n = at(mid, y1 - .20, .035)
                if c.S["cab"].get("era"):
                    import eracab; C_ = c.S["cab"]; eracab.door_card(c, p, at, mid, ln, y1, eracab.in_(C_.get("lea", (.06, .06, .065)), C_.get("sheen", .25)), eracab.in_(C_.get("two", (.3, .3, .3)), .1), C_.get("thread", (.62, .60, .55)), c.S["year"]); q = None
                if q is not None: ball(p, q, (.030, .024, ln * .24), lea, 28, 12, .55); tube(p, [q + n * .030 + (0, 0, z_) for z_ in np.linspace(-ln * .22, ln * .22, 8)], .004, CHR, 8)
                if q is not None and c.S["year"] >= 1975:   # power-window switches in the armrest's top, the lock switch beside them
                    import dress; dress.door_switches(p, q, n, ln, c.S["year"])
                if not c.S["cab"].get("era"):
                    qp, np_ = at(mid + ln * .05, y1 - .42, .012)
                    if qp is not None and c.S["year"] >= 1960:   # a map pocket along the card's foot
                        import dress; dress.door_pocket(p, qp, np_, ln, lea)
                    for dz, dy, ang in ((.24, -.13, 200), (.12, -.34, 60)):
                        q, n = at(mid + ln * dz, y1 + dy)
                        if q is None: continue
                        lathe(p, [(.022, 0), (.020, .008), (.010, .012), (.009, .022), (0, .022)], q, n, CHR, 20); e = q + n * .022; d = np.array([0, np.sin(np.radians(ang)), np.cos(np.radians(ang))]); tube(p, [e, e + d * .05, e + d * .095 + n * .006], [.007, .006, .008], CHR, 10, flat=.6)
                        if dy < -.2: cyl(p, e + d * .095, e + d * .095 + n * .03, .010, CREAM, 14, bevel=.003)
                    for yy in (y1 - .40, y1 - .07):
                        P = [at(z_, yy, -.0)[0] for z_ in np.linspace(rz + .07, hz - .07, 24)]; P = np.array([k for k in P if k is not None]); 
                        if len(P) > 4: tube(p, P, .0045, CHR, 6)
                    for k in range(int(ln / .05)):  # pleats in the card
                        zz = rz + .10 + k * .05
                        if zz < hz - .10: P = [at(zz, y_, 0)[0] for y_ in np.linspace(y1 - .38, y1 - .26, 6)]; P = np.array([k_ for k_ in P if k_ is not None]); tube(p, P, .0028, lea, 5) if len(P) > 2 else None
                    q, n = at(mid - ln * .05, y1 - .50)
                    if q is not None and q[1] > c.yb(mid) + .15: torus(p, q, n, .055, .004, CHR, 40, 6); [torus(p, q + n * .001, n, r_, .002, BLK, 32, 5) for r_ in (.012, .022, .032, .042)]
            hd = D.get("hang", "front"); hy = float(c.yb(hz)) + .25; zq = hz if hd == "front" else rz; q, _ = c.tprobe.side(zq, .62 if y1 > .62 else y1 - .1); hp = [float(q[0]) - .02 if q is not None else .7, .6, zq]
            c.hinge[nm] = dict(pivot=hp, axis=[0, 1 if hd == "rear" else -1, 0] if D.get("kind") != "gull" else [0, 0, 1], openDegrees=D.get("open", 62))
            if hd == "slide": c.hinge[nm] = dict(pivot=hp, axis=[0, -1, 0], openDegrees=0, slide=[.13, 0, -round((hz - rz) * .92, 3)])   # out off its seal, then back along the side on its rails
            if D.get("handle") and c.lod < 2: h = D["handle"]; handle(p, c.probe, float(c.z(h[0])), h[1], h[2], h[3] if len(h) > 3 else CHR)

    def lids(c):
        S = c.S
        if "hood" in S:
            H = S["hood"]; hw = c.cv(H["hw"]); f = lambda P, A: rrect([hw(P[:, 2]) - np.abs(P[:, 0]), P[:, 2] - (c.z(H["d"][1]) - H.get("bow", .04) * (1 - (np.abs(P[:, 0]) / .7) ** 2)), (c.z(H["d"][0]) + H.get("fbow", 0) * (1 - (np.abs(P[:, 0]) / .7) ** 2)) - P[:, 2], (P[:, 1] - H["ymin"]) if "ymin" in H else (A[:, 1] - .72) * .3], H.get("rad", .04))
            a = c.take(f, GAP); p = Part("hood"); c.panel(p, a, H.get("lk", PNT), DARK, .024, .018, roll=.003); c.parts["hood"] = p; zz = c.z(H["d"][1] if H.get("hang", "rear") == "rear" else H["d"][0]); c.hinge["hood"] = dict(pivot=[0, float(c.yc(zz)) - .02, float(zz)], axis=[-1 if H.get("hang", "rear") == "rear" else 1, 0, 0], openDegrees=H.get("open", 52))
            if c.fine and len(a.T):  # inner bracing
                for xx in (0, .3):
                    q, n = c.tprobe.line(c.tprobe.down, [(xx, z_) for z_ in np.linspace(c.z(H["d"][1]) + .08, c.z(H["d"][0]) - .10, 16)], -.024)
                    if len(q) > 4: tube(p, q, .018, DARK, 8, flat=.4)
        if "trunk" in S:
            H = S["trunk"]; tw_ = c.cv(H["hw"]) if isinstance(H["hw"], list) else (lambda q: np.full(np.shape(q), H["hw"])); f = lambda P, A: np.minimum(rrect([tw_(P[:, 2]) - np.abs(P[:, 0]), (c.z(H["d"]) + H.get("bow", -.03) * (1 - (np.abs(P[:, 0]) / .7) ** 2)) - P[:, 2], P[:, 1] - H["y"]], H.get("rad", .05)), np.maximum((A[:, 1] - .98) * .5, A[:, 0] - 2.05 + .0))
            a = c.take(f, GAP); p = Part("trunk"); c.panel(p, a, H.get("lk", PNT), DARK, .024, .018, roll=.0025); c.parts["trunk"] = p; c.hinge["trunk"] = dict(pivot=[0, float(c.yc(c.z(H["d"]))) - .02, float(c.z(H["d"]))], axis=[1, 0, 0], openDegrees=H.get("open", 70))

    def lamp(c, fn, lk, front=True, **k):
        s = c.take(c.face(fn, front, k.pop("deep", 1.35)) if not k.pop("raw", False) else fn); skin_lamp(c.half, s, lk, fine=c.fine, **k); return s

    def opening(c, fn, front=True, depth=.05, lk_in=BLK, trim=CHR, tr=.006, deep=1.35):
        """Cuts a grille or intake through the skin, with walls and a bright edge."""
        s = c.take(c.face(fn, front, deep)); s.hem(c.half, BLK, depth); s.offset(-depth).put(c.half, lk_in) if lk_in is not None else None
        for q, n, cl in s.loops(lambda P, A: P[:, 0] > 1e-4):
            if trim: tube(c.half, q + n * tr * .4, tr, trim, 8 if c.fine else 4, closed=cl)
        return s

    def side_line(c, pts, w=.011, t=.006, lk=CHR, n=60, to=None):
        """A moulding along the side through (d, y), broken at the door gaps."""
        f = catmull(np.array(pts, float), 12) if len(pts) > 2 else np.array(pts, float); d0, d1 = f[0, 0], f[-1, 0]; cutz = []; owners = []
        for D in c.S["doors"]: cutz += [(D, np.interp(np.interp(.7, D["y"], D["f"]), f[:, 0], f[:, 1]))]
        arc = []
        for a in c.arches:
            ya = np.interp(c.L2 - a["z"], f[:, 0], f[:, 1]); k = np.clip((ya - a["y"]) / a["h"], 0, 1); wd = a["r"] * (1 - k ** a["p"]) ** (1 / a["p"]) + .012
            if a["cut"] and k < 1 and ya > a["y"] - .3: arc.append((c.L2 - a["z"] - wd, c.L2 - a["z"] + wd))
        edges = sorted([d0, d1] + [e for a in arc for e in a if d0 < e < d1] + [e for D, y in cutz for e in (np.interp(y, D["y"], D["f"]), np.interp(y, D["y"], D["r"])) if d0 + .01 < e < d1 - .01])
        for a, b in zip(edges, edges[1:]):
            if b - a < .02 or any(a_ < (a + b) / 2 < b_ for a_, b_ in arc): continue
            ds = np.linspace(a + .009, b - .009, max(3, int((b - a) / (.03 if c.fine else .12)))); ys_ = np.interp(ds, f[:, 0], f[:, 1]); own = [D["name"] for D, y in cutz if ((np.interp(ys_, D["y"], D["f"]) < ds) & (ds < np.interp(ys_, D["y"], D["r"]))).mean() > .5]   # the door it lies on, at its own height
            moulding(c.parts.setdefault(own[0], Part(own[0])) if own else (to or c.half), c.probe, c.z(ds), ys_, w, t, lk, c.fine)

    def finish(c):
        """Whatever skin is left is the body."""
        S = c.S; h = c.half; lin = S.get("lining", BLK)
        c.panel(h, c.b, PNT, lin, .022, .013)
        if S["gh"].get("open"):
            for q, n, cl in c.b.loops(lambda P, A: (c.gin(P, S["gh"].get("inset", .045)) > -.02) & (P[:, 0] > 1e-3) & (A[:, 1] > .5)): tube(h, q + n * .004, S["gh"].get("coam", .010), S["gh"].get("coamlk", CHR), 10 if c.fine else 4, closed=cl)

    def assemble(c):
        """The full car: {name: Part}."""
        S = c.S; c.arch_cut(); S["build"](c)
        if c.gh: c.b = c.b.cut(lambda P, A: np.where(A[:, 1] > .5, -c.gin(P, S["gh"].get("inset", .045)), 1.))  # the cabin's opening, before the doors
        c.doors(); c.glasshouse(); c.lids(); 
        if "after" in S: S["after"](c)
        c.finish(); B = Part("body"); c.half.both(); B.ext(c.half, c.lone); C = S["cab"]; zc = C["hip"][0]; w = C.get("w", float(c.W(zc)) - .10)
        Dd = next((k for k in S["doors"] if k["name"].startswith("door")), None)   # the front door's sill: where its scuff plate goes
        if Dd is not None:
            z0_, z1_ = sorted((float(c.z(Dd["f"][0])), float(c.z(Dd["r"][0])))); zm_ = (z0_ + z1_) / 2
            S["_sill"] = (z0_, z1_, float(c.yb(zm_)) + Dd.get("sill", .07), float(c.W(zm_)))
        zq = C["dash"] + .30; S["_cowl"] = float(min(c.yc(zq), c.ys(zq))) - .035; zt = S["zr"] - .62 if c.L2 + S["zr"] > .95 else S["zr"] + .5; S["_tank"] = float(c.yb(max(zt - .22, -c.L2 + .1))) + .075
        if c.lod < 2: B.ext(cabin(w, S, c.fine))
        if c.lod < 2: B.ext(running(S, c.fine))
        if c.lod < 1 and "engine" in S:
            e = S["engine"]; ze = float(c.z(e["d"])); ab = dict(v8=.52, v12=.52, ev=.36, flat=.32).get(e["kind"], .46); lo = S["clr"] + .02; roof_ = e.get("under", float(c.yc(ze)) - .055); k = min(1., (roof_ - lo) / (ab + .24)); q = engine(e["kind"], (0, 0, 0), c.fine, e.get("cov", RED), e.get("block"), flathead=e.get("flathead", e["kind"] in ("i6", "i8") and S["year"] < 1950), yr=S["year"], cover=e.get("cover_top"))
            R = rot(Yu, 180) if e.get("rear") else np.eye(3); t_ = (0, min(roof_ - ab * k, e["y"] + .10), ze); Eg = Part("engine"); Eg.ch += [(ch[0] @ R.T * k + t_, ch[1] @ R.T, *ch[2:]) for ch in q.ch]; Eg.ncore = getattr(q, "ncore", len(q.ch))
            c.pivots["engine"] = [0.0, float(t_[1] + .30 * ab * k), float(ze)]  # about the crank: the block rocks on its mounts
        if S.get("radiator") and c.lod < 1: r = S["radiator"]; radiator(B, r[0], r[1], min(r[2], float(c.yc(c.z(r[3] + .03))) - .085), float(c.z(r[3])), c.fine)
        M = {"body": B, "glass": c.glass.both()}
        if c.lod < 1 and "engine" in S: M["engine"] = Eg
        if c.lod < 2 and "_exhaust" in S:
            if c.lod < 1: M["exhaust"] = S.pop("_exhaust"); c.pivots["exhaust"] = S["_exhaust_pivot"]
            else: B.ext(S.pop("_exhaust"))
        for k, p in c.parts.items():
            if k == "hood" and abs(c.hinge.get("hood", {}).get("axis", [0, 0, 0])[2]) > .5: M[k] = p; B.ext(p.mirrored()); continue   # a centre-hinged bonnet: each side lifts on its own, the left one here
            if k in ("hood", "trunk"): M[k] = p.both(); continue
            M[k + "_left"] = p; M[k + "_right"] = p.mirrored()
        for own, s, size, z, y, lk, deep, lf, rt in c.signs: [script(M[own + sd] if own else B, c.tprobe, fn, (z, y), s, size, lk, deep=deep) for sd, fn in (("_left", lf), ("_right", rt))]
        if c.lod == 0:
            st = S.get("steer", {}); M["steering"], ax = steering(C["wheel"], **{**dict(mark=S["maker"][0]), **st}); c.hinge["steering"] = dict(pivot=[float(v) for v in C["wheel"]], axis=[float(v) for v in ax], openDegrees=170)
            if S.get("wipers", True) and c.gprobe:
                yb_ = float(c.belt(c.z(S["gh"]["front"][0]))); wl = S.get("wl", .40)
                for x0, a_ in S.get("wipe", ((.52, 176), (-.02, 176))): wiper(B, c.gprobe, x0, 0, yb_ + S.get("wy", .055), wl, a_)
        for own, t_ in getattr(c, 'holes', []): M[own + '_left'].ext(t_)   # one-sided damage that rides on a door
        if 'late' in S: S['late'](c, M)
        import details; details.apply(c, M)
        fit_hinges(c, M); S["_hinge"] = c.hinge
        for k, v in M.items(): v.name = k
        c.M = M; return M

    def wheels(c, fine=True):
        S = c.S; W = dict(S["wheel"]); st = W.pop("style"); W.setdefault("letters", sidewall(S, W.get("tread", "rib"), S["R"], S["rim"], S["tw"])); bk = S.get("brake", ("drum", IRON, RED)); o = {}
        f = wheel(st, S["R"], S["rim"], S["tw"], fine, **W); o["wheel_front"] = f; Wr = {**W, **S.get("wheelr", {})}; Wr.pop("style", None); R2, rim2, t2 = S.get("Rr", S["R"]), S.get("rimr", S["rim"]), S.get("twr", S["tw"])
        o["wheel_rear"] = wheel(S.get("wheelr", {}).get("style", st), R2, rim2, t2, fine, **Wr) if ("wheelr" in S or R2 != S["R"] or t2 != S["tw"]) else copy.copy(f)
        o["brake_front"] = brake(bk[0], S["rim"], S["tw"], fine, bk[1], bk[2]); kr = S.get("braker", bk); o["brake_rear"] = brake(kr[0], rim2, t2, fine, kr[1], kr[2]); return o


def fit_hinges(c, M):
    """Puts each hinge where a real one goes and gives the panel the shut faces it needs to swing clear.
    Doors: the pivot sits on the skin line at the hinge edge, so the leading edge swings out, not into the wing;
    the far edge's inner layers are cut back on the arc they sweep (depth^2 / 2R), like a real door's angled shut face.
    Hood and trunk: the pivot sits just over and beyond the hinge edge, so the hinge lip lifts clear of the cowl."""
    from scipy.spatial import cKDTree
    snap = {k: [ch[0].copy() for ch in M[k].ch] for k in M if k.endswith("_left") and k[:-5] + "_right" in M}
    B = M["body"]
    for k in ("hood", "trunk"):   # anything mounted on a lid's outside (a plate, a mascot, a lamp) goes up with it
        if k not in M or not M[k].ch or abs(c.hinge.get(k, {}).get("axis", [1, 0, 0])[2]) > .5: continue
        L = np.concatenate([ch[0] for ch in M[k].ch]); LN = np.concatenate([ch[1] for ch in M[k].ch]); T = cKDTree(L)
        n_lid = len(M[k].ch)
        cells = lambda P: np.floor(P[:, 0] / .02).astype(np.int64) * 100000 + np.floor(P[:, 2] / .02).astype(np.int64); lc = np.unique(cells(L))
        for src in [M[n] for n in ("body", "lone") if n in M]:
            keep = []
            for ch in src.ch:
                Q = ch[0]
                if id(Q) in getattr(c, "_bay_ids", ()): keep.append(ch); continue   # the bay kit stays in the bay
                if len(Q) and np.linalg.norm(Q.max(0) - Q.min(0)) < 2.4:
                    d, i = T.query(Q); big = np.linalg.norm(Q.max(0) - Q.min(0)) >= .6
                    stand = big or not (d < .06).all()
                    if stand and not ((d[Q[:, 1] <= np.quantile(Q[:, 1], .2)] < .03).all() and np.isin(cells(Q), lc).mean() > .5 and (d < .8).all()): keep.append(ch); continue
                    if (stand or (d < .06).all()) and Q[:, 2].min() > L[:, 2].min() - .035 and Q[:, 2].max() < L[:, 2].max() + .035 and ((np.einsum("ij,ij->i", Q - L[i], LN[i]) > -.02).all() or (d < .03).all()): M[k].ch.append(ch); continue   # on it, or set into it (a lamp in a cut-out)
                keep.append(ch)
            src.ch = keep
        if len(M[k].ch) > n_lid:   # what hangs off a piece that just moved onto the lid (a pennant on its staff) goes too
            Tm = cKDTree(np.concatenate([ch[0] for ch in M[k].ch[n_lid:]]))
            for src in [M[n] for n in ("body", "lone") if n in M]:
                keep = []
                for ch in src.ch:
                    Q = ch[0]
                    if id(Q) not in getattr(c, "_bay_ids", ()) and len(Q) and np.linalg.norm(Q.max(0) - Q.min(0)) < .3 and Q[:, 1].min() > L[:, 1].max() - .02 and Tm.query(Q)[0].min() < .01: M[k].ch.append(ch); continue
                    keep.append(ch)
                src.ch = keep
    for nm, h in c.hinge.items():
        ax = np.array(h["axis"], float)
        if nm == "steering" or abs(ax[2]) > .5 or "slide" in h: continue
        ps = [M[k] for k in (nm + "_left", nm, "glass_" + nm + "_left") if k in M]
        if not ps: continue
        P = np.concatenate([ch[0] for p in ps for ch in p.ch])
        if abs(ax[1]) > .5:   # a door, swung about a vertical axis; the left (+X) one is the master
            P = P[P[:, 0] > 0]; hz = h["pivot"][2]; fr = abs(P[:, 2].max() - hz) < abs(P[:, 2].min() - hz); sg = 1. if fr else -1.
            yb = np.arange(P[:, 1].min(), P[:, 1].max() + .02, .02); bi = np.clip(np.searchsorted(yb, P[:, 1]) - 1, 0, len(yb) - 1)
            hi = np.full(len(yb), -9.); lo = np.full(len(yb), 9.); np.maximum.at(hi, bi, P[:, 2]); np.minimum.at(lo, bi, P[:, 2])
            near_, far_ = (hi, lo) if fr else (lo, hi); ok = hi > -9; low = ok & (yb < np.percentile(P[:, 1], 50))
            ez = float(np.median(near_[low])) if low.any() else hz; edge = P[(np.abs(P[:, 2] - near_[bi]) < .03) & low[bi]]; edge = edge[np.abs(edge[:, 2] - ez) < .06]   # the hinges sit low, below the belt
            xs = float(np.percentile(edge[:, 0], 95)) if len(edge) else h["pivot"][0] + .02
            # the hinge line leans with the door's tumblehome: real doors hang on two hinges, one low, one under the belt,
            # each at the skin; the axis runs through both
            def skin(y):
                k = int(np.clip(np.searchsorted(yb, y) - 1, 0, len(yb) - 1)); e_ = P[(bi == k) & (np.abs(P[:, 2] - near_[k]) < .03)]
                return float(e_[:, 0].max()) if len(e_) else None
            y0_ = float(P[:, 1].min()) + .12; y1_ = min(float(c.belt(hz)) - .06, float(P[:, 1].max()) - .1); x0_, x1_ = skin(y0_), skin(y1_)
            if x0_ is None or x1_ is None or y1_ - y0_ < .15: b_, a_ = 0., xs
            else: b_ = float(np.clip((x1_ - x0_) / (y1_ - y0_), -.25, .25)); a_ = x0_ - b_ * y0_
            y_ = h["pivot"][1]; e2 = P[(np.abs(P[:, 2] - near_[bi]) < .03) & (P[:, 1] < float(c.belt(hz)) + .02)]
            off = max(0., float((e2[:, 0] - (a_ + b_ * e2[:, 1])).max())) if len(e2) else 0.   # the skin's fullest point along the hinge edge stays inside the axis
            h["pivot"] = [float(a_ + b_ * y_ + off + .003), y_, ez + sg * .002]
            v = np.array([b_, 1., 0.]); v /= np.linalg.norm(v); h["axis"] = [float(t) for t in v * np.sign(h["axis"][1])]
            xs = lambda y: a_ + b_ * y + off   # the skin line at any height
            fram = next((D.get("trim_top", False) for D in c.S["doors"] if D["name"] == nm), False)   # trim the frame above the belt only where a door needs it to swing clear
            env = {}   # the door's outer envelope: its outermost point in each 2 cm cell of height and length
            for y_, z_, x_ in zip(np.floor(P[:, 1] / .02).astype(int), np.floor(P[:, 2] / .02).astype(int), P[:, 0]): env[(y_, z_)] = max(env.get((y_, z_), -9.), x_)
            for p in ps:
                for ch in p.ch:
                    Q = ch[0]; b = np.clip(np.searchsorted(yb, Q[:, 1]) - 1, 0, len(yb) - 1); far = far_[b]; R = np.maximum(np.abs(ez - far), .3)
                    d = np.clip(xs(Q[:, 1]) - Q[:, 0], 0, None); lim = far + sg * (d * d / (2 * R) + np.where(d > .008, .006, 0))
                    gy_, gz_ = np.floor(Q[:, 1] / .02).astype(int), np.floor(Q[:, 2] / .02).astype(int); outer = np.array([Q[k_, 0] > env.get((gy_[k_], gz_[k_]), 9.) - .006 for k_ in range(len(Q))], bool) if len(Q) else np.zeros(0, bool)
                    m = (Q[:, 0] > 0) & ((Q[:, 2] < lim) if fr else (Q[:, 2] > lim)) & (np.abs(far) < 9) & ~outer   # the paint skin keeps its shape; only what lies behind it is cut back
                    if True:
                        w_ = 1. if fram else np.clip((np.asarray(c.belt(Q[:, 2])) - .02 - Q[:, 1]) / .08, 0, 1)   # a frameless door's trim fades out at the top, where the shoulder curls in and nothing hides the cut
                        Q[m, 2] = (Q[:, 2] + (lim - Q[:, 2]) * w_)[m]
            # nor do its inner layers reach above or below its own skin's top and bottom edges (where a shoulder
            # overhangs the door, the shell and card tuck under it, they don't run up behind it)
            S_ = P[P[:, 0] > xs(P[:, 1]) - .015]
            if len(S_):
                zb = np.arange(P[:, 2].min(), P[:, 2].max() + .02, .02); sb = np.clip(np.searchsorted(zb, S_[:, 2]) - 1, 0, len(zb) - 1)
                top = np.full(len(zb), -9.); bot = np.full(len(zb), 9.); np.maximum.at(top, sb, S_[:, 1]); np.minimum.at(bot, sb, S_[:, 1])
                for p in ps:
                    if p.name.startswith("glass"): continue   # the window rises above the skin by design
                    for ch in p.ch:
                        Q = ch[0]; b = np.clip(np.searchsorted(zb, Q[:, 2]) - 1, 0, len(zb) - 1); inner = (Q[:, 0] > 0) & (Q[:, 0] < xs(Q[:, 1]) - .015) & (top[b] > -9) & (Q[:, 1] < np.asarray(c.belt(Q[:, 2])) + .02)   # the frame above the belt is not lining
                        gy_, gz_ = np.floor(Q[:, 1] / .02).astype(int), np.floor(Q[:, 2] / .02).astype(int); inner &= ~np.array([Q[k_, 0] > env.get((gy_[k_], gz_[k_]), 9.) - .006 for k_ in range(len(Q))], bool)   # the paint skin, however far its shoulder curls in, is not lining
                        y2 = np.minimum(Q[:, 1], top[b] - .004); arch = np.zeros(len(Q), bool)
                        for zw, Rw, xw, tw_ in ((c.S['zf'], c.S['R'], c.S['trf'] / 2, c.S['tw']), (c.S['zr'], c.S.get('Rr', c.S['R']), c.S['trr'] / 2, c.S.get('twr', c.S['tw']))): arch |= (np.hypot(Q[:, 2] - zw, y2 - Rw) < Rw + .13) & (np.abs(Q[:, 0] - xw) < tw_ / 2 + .05)   # never pulled down into a tyre's path
                        Q[:, 1] = np.where(inner & ~arch & (np.abs(y2 - Q[:, 1]) < .06), y2, Q[:, 1])
        else:   # hood or trunk about a cross axis
            pz = h["pivot"][2]; s_ = 1. if P[:, 2].mean() > pz else -1.
            ez = P[:, 2].min() if s_ > 0 else P[:, 2].max(); edge = P[np.abs(P[:, 2] - ez) < .06]
            h["pivot"] = [0., float(edge[:, 1].max()) + .004, float(ez - s_ * .010)]   # just over and behind the hinge edge: the lip lifts clear instead of dipping into the cowl
    for k, old in snap.items():   # the right side gets every change the left one got, mirrored
        R_ = M[k[:-5] + "_right"]
        for i_, ch in enumerate(M[k].ch[:len(old)]):
            if i_ < len(R_.ch) and R_.ch[i_][0].shape == ch[0].shape and not np.array_equal(ch[0], old[i_]) and np.allclose(R_.ch[i_][0], old[i_] * (-1, 1, 1), atol=1e-5):
                R_.ch[i_][0][:] = ch[0] * (-1, 1, 1)
    tune_hinges(c, M)


def tune_hinges(c, M):
    """Swings each panel against the body, glass and engine (check_swing's own test) and, among a few real-world
    hinge placements near the first guess, keeps the one that clips least; then, like a door check strap, stops the
    opening at the last angle that is still clear if the full swing is not (never below 45 degrees for a door, 40 for a lid)."""
    import check_swing as cs
    from scipy.spatial import cKDTree
    for nm, h in c.hinge.items():
        ax0 = np.array(h["axis"], float)
        if nm == "steering" or "slide" in h: continue
        bon = abs(ax0[2]) > .5   # a centre-hinged bonnet side: only how far it lifts is ours to choose
        own = [k for k in (nm + "_left", nm, "glass_" + nm + "_left") if k in M]; ps = [M[k] for k in own]
        if not ps: continue
        rest = [M[k] for k in M if k not in own and not k.startswith(("wheel", "brake", "steering")) and not k.endswith("_right")]   # as check_swing sees it
        Q = np.concatenate([ch[0] for p in rest for ch in p.ch]); NQ = np.concatenate([ch[1] for p in rest for ch in p.ch])
        P = np.concatenate([ch[0] for p in ps for ch in p.ch]); P = P if abs(h["axis"][1]) > .5 and len(P) < 120000 else P[::3]   # a door's corners are small: every point of it is swept
        door = abs(ax0[1]) > .5; pv0 = np.array(h["pivot"], float); deg = h["openDegrees"]
        if bon: cands = [(pv0, ax0)]
        elif door:
            cands = [(pv0 + (dx, 0, dz), ax0) for dx in (0., -.008, .010, .020) for dz in (0., -.008 * np.sign(ax0[1]) * -1, .008)]
            cands += [(pv0 + (dx, 0, 0), np.array([0., np.sign(ax0[1]), 0.])) for dx in (0., .010)]
            cands += [(pv0, unit(np.array([b, 1., cz])) * np.sign(ax0[1])) for b in (-.15, -.30, -.45, .08, .15) for cz in (0., -.20, -.40, .20, .40)]   # leaning in at the top, and back with the pillar, for doors cut into the roof
        else:
            s_ = 1. if P[:, 2].mean() > pv0[2] else -1.
            cands = [(pv0 + (0, dy, -s_ * dz), ax0) for dz in (0., .05, .10, .18, .28) for dy in (0., -.04, -.09, -.15, -.25, -.35)]   # down to a deep gooseneck
        def sweep(pv, ax):
            off = Q - pv; far = np.linalg.norm(off - np.outer(off @ ax, ax), axis=1) >= .06; T = cKDTree(Q[far]); NN = NQ[far]
            oP = P - pv; Pm = P[np.linalg.norm(oP - np.outer(oP @ ax, ax), axis=1) >= .06]
            if not len(Pm): return [0.] * cs.STEPS
            base = cs.depth(T, NN, Pm) * 1000 > cs.CLIP_MM * .5; out = []
            for k in range(1, cs.STEPS + 1):
                Pk = (Pm - pv) @ cs.rot(ax, deg * k / cs.STEPS).T + pv; dd = cs.depth(T, NN, Pk)[~base] * 1000; out.append(float(dd.max()) if len(dd) else 0.)
            return out
        best = None
        for pv, ax in cands:
            w = sweep(pv, ax); k = len(w); kmin = int(np.ceil((30 if bon else 40 if door else 28) / deg * len(w)))
            while k > kmin and w[k - 1] > cs.CLIP_MM: k -= 1
            sc = max(w[:k]) + .8 * (len(w) - k)   # what clips within the swing it keeps, and a little for every step it gives up
            if best is None or sc < best[0] - .5: best = (sc, pv, ax, w)
            if sc <= 2: break
        if __import__('os').environ.get('HDBG'): print('HDBG', nm, [round(x) for x in best[3]], best[0])
        sc, pv, ax, w = best; h["pivot"] = [float(t) for t in pv]; h["axis"] = [float(t) for t in ax]
        if bon and max(w) > cs.CLIP_MM:   # a bonnet side props up only as far as it clears the wings and lamps
            k = next((i for i, v in enumerate(w) if v > cs.CLIP_MM), len(w)); h["openDegrees"] = round(max(20., deg * k / cs.STEPS), 1); continue
        if max(w) > cs.CLIP_MM:
            lo = 30 if bon else 40 if door else 28; k = len(w)
            while k > 0 and w[k - 1] > cs.CLIP_MM: k -= 1   # the run of clipping steps at the end of the swing
            a_ = deg * k / cs.STEPS
            if a_ >= lo: h["openDegrees"] = round(a_, 1)


def sidewall(S, tread, R, rim, tw):
    """Raised lettering on a tyre that has none: a made-up tyre maker and a size code true to the car's year."""
    if tread == "slick": return None
    mk = {"mud": "MUDSLINGER", "block": "HAULWELL" if S["W"] > 1.95 else "MUDSLINGER", "modern": "GRIPLOCK"}.get(tread, "ROADWEARY")
    inch = round(rim * 2 / .0254)
    if S["year"] < 1966: size = "%.2f-%d" % (tw / .0254 * 1.03, inch)
    else: size = "%d/%d R%d" % (round(tw * 1000 / 5) * 5, max(25, min(85, round((R - rim) / tw * 20) * 5)), inch)
    return ([mk, size], (.09, .09, .095), .022 if R < .36 else .026)


# --- common pieces ---

def GLOSS(c): return look(PLAIN, c, .9)


def fender(p, path, xi, xo, crown, skirt, lk=PNT, fine=True, bead=PNT, pw=.62):
    """A separate wing: a crowned section carried along (z, y) points. xi, xo, crown, skirt: numbers or lists along it."""
    n = 60 if fine else 14; q = catmull(np.array(path, float), 12); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]; t = np.linspace(0, d[-1], n); u = t / d[-1]; q = np.stack([np.interp(t, d, q[:, k]) for k in (0, 1)], 1)
    g = lambda v: np.interp(u, np.linspace(0, 1, len(v)), v) if np.ndim(v) else np.full(n, float(v)); a, b, h, k = g(xi), g(xo), g(crown), g(skirt); tg = unit(np.gradient(q, axis=0)); nm = np.stack([-tg[:, 1], tg[:, 0]], 1); nm *= np.sign(nm[n // 2, 1]) or 1
    m = 26 if fine else 8; th = np.linspace(np.pi, 0, m); R = []
    for i in range(n):
        xc, hw = (a[i] + b[i]) / 2, (b[i] - a[i]) / 2; x = np.r_[xc + hw * np.sign(np.cos(th)) * np.abs(np.cos(th)) ** .8, b[i] - np.linspace(.1, 1, 6) * .004]; o = np.r_[h[i] * np.sin(th) ** pw, -np.linspace(.12, 1, 6) * k[i]]; R.append(np.c_[x, q[i, 1] + nm[i, 1] * o, q[i, 0] + nm[i, 0] * o])
    s = Surf.grid(np.array(R)); s = s if s.N[len(s.N) // 2, 1] > 0 else Surf(s.P, -s.N, s.T[:, ::-1]); s.put(p, lk); s.back(p, BLK, -.004); R = np.array(R); tube(p, R[:, -1], .006, bead, 8 if fine else 4); tube(p, np.r_[R[0, ::2], R[0, -1:]], .006, bead, 6); tube(p, np.r_[R[-1, ::2], R[-1, -1:]], .006, bead, 6)
    return R


def lamps(c, L, front=True, lk=HEAD, bezel=CHR, deep=.09, n=None, push=-.018, bz=.014, dome=.35):
    for x, y, r in L:
        P, m = (c.tprobe.front if front else c.tprobe.back)(x, y)
        if P is not None: round_lamp(c.half, P + (Zf if front else -Zf) * (push if lk is HEAD else 0), r, n if n is not None else (unit(m * (.25, .1, 1)) if lk is HEAD else m), lk, bezel, fine=c.fine, deep=deep, bz=bz, dome=dome)


def grl(c, fn, box_, kind, lk=CHR, pitch=.034, thick=.004, back=.03, depth=.03, tr=.007, trim=CHR, od=.09, cl=.006):
    c.opening(fn, depth=od, tr=tr, trim=trim); grille(c.lone, c.tprobe, lambda x, y: fn(np.abs(x), y) - cl, box_, kind, lk, back, depth, pitch, thick, c.fine)


def flag(p, o, s=1, col=(.62, .04, .05)):
    o = np.array(o, float); cyl(p, o, o + (0, .34, 0), .0035, CHR, 8); ball(p, o + (0, .345, 0), .008, GOLD, 12, 8); z = np.linspace(0, .24, 22); y = np.linspace(0, .15, 9); Z, Y = np.meshgrid(z, y); G = np.stack([.014 * np.sin(Z * 34 + Y * 9) * (Z / .24) ** .6, .19 + Y - .03 * (Z / .24) ** 2, -Z], -1) + o; g = Surf.grid(G); col_ = np.where((np.abs(g.P[:, 1] - o[1] - .265 + .03 * ((o[2] - g.P[:, 2]) / .24) ** 2) < .026)[:, None], (.88, .86, .8), col); g.put(p, tone(col), col_); g.back(p, tone(col))


def boot(p, x, y, z0, z1, h, lk):
    """A folded soft top under its cover."""
    R = []
    for z, k in zip(np.linspace(z0, z1, 16), np.sin(np.linspace(.15, np.pi - .15, 16)) ** .5): a = np.linspace(0, np.pi, 33); R.append(np.c_[x * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** .5, y + h * k * np.sin(a) ** .5 * (1 + .03 * np.cos(a * 9)), np.full(33, z) - .10 * (np.cos(a)) ** 4 * -1])
    loft(p, R, lk, closed=False, flip=False, cap0=True, cap1=True); loft(p, [r - (0, .003, 0) for r in R], lk, closed=False, flip=True)
    for xx in np.linspace(-x * .9, x * .9, 9): lathe(p, [(.009, 0), (.008, .005), (0, .006)], (xx, y + h * .55, max(z0, z1) + .012), Zf, CHR, 14)


def fin_tail(amp, d0, wide=.06):
    """A tail fin: the skin's edge drawn up toward the back."""
    return lambda x, z, c: amp * sstep(c.z(d0), c.z(c.S["L"] - .10), z) * np.exp(-(np.clip(c.W(z) * .93 - x, 0, None) / wide) ** 2)


def four(c0, c1, mid, end, belt, roof, hd, era="lever", hang="front", sill=.09, framed=True, tops=(.42, .0)):
    """Two doors a side. c0: front edge at belt, mid: the centre line, end: (at the sill, at the belt)."""
    return [dict(name="door_front", y=(.2, belt, roof), f=(c0, c0, c0 + tops[0]), r=(mid, mid, mid + tops[1]), handle=(mid - .14, hd, era), sill=sill, framed=framed), dict(name="door_rear", y=(.30, .62, belt, roof), f=(mid, mid, mid, mid + tops[1]), r=(end[0], end[1], end[1], end[1] - tops[0] * .8), handle=((end[1] - .12) if hang == "front" else mid + .14, hd, era), sill=sill, hang=hang, framed=framed)]
