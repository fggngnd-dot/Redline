"""A real mid-engine bay (detail raise, round 2): everything behind the cabin of a modern twin-turbo supercar that a
stand-in engine block leaves out, built from the car's own numbers and checked against its body.

  chassis:     the two floor rails (riveted aluminium extrusions), their gusset plates at the firewall, the rear
               crash beam, the cast suspension towers bolted on each rail.
  suspension:  double wishbones (forged, satin black) on rubber-bushed pickups, the upright, a toe link, an inclined
               coil-over (anodised body, painted spring, machined collars), an anti-roll bar on clamps with drop links.
  driveline:   a cast transaxle (ribbed case, bell housing, diff housing with bolted side covers, rear cover, shift
               actuator with its lines and plug, breather, drain plug, mounts) and two drive shafts with CV boots.
  air:         turbos on short collectors, compressor intakes from cone filters in shielded boxes by the side
               intakes, charge pipes to air-to-air intercoolers in the haunches (on brackets), and back to a Y-pipe at
               the throttle with silicone joiners and clamps.
  exhaust:     heat-tinted downpipes with O2 sensors and leads, catalysts in foil shields, a transverse silencer in
               a foil wrap, tail pipes toward the tips.
  heat:        gold foil on the firewall, over each turbo, on the inner wings and on the floor under the exhaust.
  fluids, power, wiring: dry-sump tank and coolant header on strap brackets with their lines to the engine, an ECU
               and a fuse box on isolators at the firewall, a lithium battery with its cables, and the main harness
               along the rails in P-clips with branches to sensors, actuator and uprights.

midbay(...) returns a Part; each item goes in only if it clears the body by 4 mm, stays in the bay box and does not
run into the items already placed (except the ones it is meant to touch).
"""
import os
import numpy as np
from parts import *
import dress
from dress import _hose, _harness, _plug, _spring, HARN, CONN, CONN2, LABEL, INK, YEL, BRAID
DBG = os.environ.get("DRESSDBG")

CAST = metal((.56, .56, .54), .62); MACH = metal((.78, .78, .79), .22); FORGE = metal((.10, .10, .11), .50)
ANOD = metal((.80, .58, .20), .30); RAIL = metal((.60, .61, .63), .40); FOIL = metal((.93, .72, .32), .16); SHIELD = metal((.62, .60, .56), .34)
SIL = tone((.08, .09, .30)); RUBB = tone((.035, .035, .037)); TURB = metal((.30, .28, .27), .55); COMP = metal((.70, .71, .72), .30)
PAINTSPR = look(PLAIN, (.70, .07, .04), .35); CATS = metal((.50, .48, .45), .45); WRAP = tone((.55, .50, .40))


def _bar(p, a, b, hw, hh, lk, up=Yu, bevel=.004):
    """A rectangular section from a to b (half width hw across, half height hh along up)."""
    a, b = np.asarray(a, float), np.asarray(b, float); u = unit(b - a); n = unit(np.asarray(up, float) - u * (np.asarray(up, float) @ u)); e = np.cross(n, u)
    box(p, (a + b) / 2, (hw, hh, np.linalg.norm(b - a) / 2), lk, np.stack([e, n, u], 1), bevel)


def _bolts(p, c, axis, R, n, r=.004, lk=STEEL, a0=0):
    B = basis(axis)
    for k in range(n):
        a = a0 + 2 * np.pi * k / n; bolt(p, np.asarray(c, float) + R * (np.cos(a) * B[:, 0] + np.sin(a) * B[:, 1]), axis, r, lk)


def _boot(p, a, b, r0, r1, folds, lk=RUBB):
    """A CV boot: bellows from radius r0 at a to r1 at b."""
    a, b = np.asarray(a, float), np.asarray(b, float); L = np.linalg.norm(b - a); prof = []
    for k in range(folds * 2 + 1):
        t = k / (folds * 2); r = r0 + (r1 - r0) * t; prof.append((r * (1.0 if k % 2 else .78), L * t))
    lathe(p, prof, a, b - a, lk, 18)


def _pclip(p, at, d, r):
    """A P-clip round a loom, its tab to the surface below."""
    torus(p, at, d, r + .002, .0015, STEEL, 12, 4); box(p, at - Yu * (r + .004), (.006, .001, .008), STEEL, None, 0)


def _foil(p, c, half, B, seed, crinkle=.0025, lk=FOIL):
    """A sheet of crinkled heat-reflective foil: one grid, its points pushed in and out along the normal (two-sided,
    a thin back face behind it), with soft creases so the light breaks up like real dimpled foil."""
    rs = np.random.RandomState(seed); c = np.asarray(c, float)
    nu, nv = max(4, int(half[0] / .012)), max(4, int(half[1] / .012))
    u, v = np.meshgrid(np.linspace(-half[0], half[0], nu + 1), np.linspace(-half[1], half[1], nv + 1), indexing="ij")
    h = rs.uniform(-1, 1, u.shape); h = (h + np.roll(h, 1, 0) + np.roll(h, 1, 1)) / 3 * crinkle
    edge = np.minimum(np.minimum(u + half[0], half[0] - u), np.minimum(v + half[1], half[1] - v)); h *= np.clip(edge / .01, 0, 1)
    P = c + u[..., None] * B[:, 0] + v[..., None] * B[:, 1] + (h + half[2])[..., None] * B[:, 2]; P = P.reshape(-1, 3)
    k = np.arange((nu + 1) * (nv + 1)).reshape(nu + 1, nv + 1); a, b, d, e = k[:-1, :-1].ravel(), k[1:, :-1].ravel(), k[1:, 1:].ravel(), k[:-1, 1:].ravel()
    T = np.r_[np.stack([a, b, d], 1), np.stack([a, d, e], 1)]
    p.add(P, T, lk, 70.0); p.add(P - B[:, 2] * (2 * half[2] + .0006), T[:, ::-1], tone((.30, .28, .25)), 70.0)


def _tint(t, n0, fn):
    """Recolours the chunks added to t since chunk n0: fn(P) -> per-vertex colour multipliers (n, 3)."""
    for i in range(n0, len(t.ch)):
        P, N, C, M, U, T = t.ch[i]; C = np.asarray(C, float).copy()
        if C.ndim == 1: C = np.repeat(C[None], len(P), 0)
        t.ch[i] = (P, N, np.clip(C * fn(P), 0, 1), M, U, T)


def midbay(c0, hl, yr, obstacles, bay0, bay1, axle_z, wheel, tips, floor_y, engine_pts, hybrid=False, turbo=True, electric=False, lamps=None):
    from scipy.spatial import cKDTree
    c0 = np.asarray(c0, float); kd = cKDTree(obstacles); out = Part("midbay"); placed = [("engine", engine_pts)]
    boosted = bool(turbo) and not electric   # (the turbo maker below takes the name)
    wx, wy, wr, ww = wheel; fz = c0[2] + hl + .10   # firewall side of the engine
    bz0, bz1 = bay0.copy(), bay1.copy()

    def put(t, tag, mates=(), box_=None, body=.004):
        if not t.ch: return False
        P = np.concatenate([ch[0] for ch in t.ch]); lo, hi = box_ if box_ is not None else (bz0, bz1)
        if np.any(P < lo) or np.any(P > hi):
            if DBG: i = np.argmax(np.maximum(lo - P, P - hi).max(1)); print("MID no", tag, "box at", P[i].round(3))
            return False
        d_, j_ = kd.query(P)
        if d_.min() < body:
            if DBG: i = np.argmin(d_); print("MID no", tag, "body %.3f at" % d_[i], P[i].round(3))
            return False
        if lamps is not None and len(lamps):
            # the car's own light strips down the bay walls stay in view: nothing stands up in front of them
            S = P[:: max(1, len(P) // 300)]
            near = (np.abs(S[:, None, 2] - lamps[None, :, 2]) < .04) & (np.sign(S[:, None, 0]) == np.sign(lamps[None, :, 0]))
            gap = np.abs(lamps[None, :, 0]) - np.abs(S[:, None, 0])
            if np.any(near & (gap > 0) & (gap < .22) & (S[:, None, 1] > lamps[None, :, 1] + .02)):
                if DBG: print("MID no", tag, "hides a light strip")
                return False
        for tg, Q in placed:
            if tg in mates or tg == tag: continue
            dd = cKDTree(Q).query(P)[0]
            if dd.min() < .003:
                if DBG: print("MID no", tag, "hits", tg, "at", P[np.argmin(dd)].round(3))
                return False
        out.ch += t.ch; placed.append((tag, P)); return True

    def first(tag, makers, mates=(), **kw):
        for mk in makers:
            t = Part("t"); mk(t)
            if put(t, tag, mates, **kw): return True
        return False

    fl = lambda z: float(np.interp(-z, [-q for q in floor_y[0]], floor_y[1]))   # floor height at z (from the body)
    zf0, zr0 = bay1[2] - .06, bay0[2] + .08   # firewall and rear ends of the rails

    # --- chassis rails, gussets, crash beam ---
    rx = .40
    for s in (-1, 1):
        def mk(t, s=s, rx=rx):
            zs = np.linspace(zf0, zr0, 9); pts = [np.array([s * rx, fl(z) + .045, z]) for z in zs]
            for a, b in zip(pts[:-1], pts[1:]): _bar(t, a, b, .028, .034, RAIL)
            for a in pts[1:-1]: box(t, a + (0, .035, 0), (.029, .002, .012), metal((.50, .51, .53), .45), None, .001)   # extrusion joints
            for k, a in enumerate(pts):
                for dz in (-.04, .04): bolt(t, a + (s * .029, 0, dz), Xl * s, .0035, STEEL)   # riveted / bolted joints down the outer face
            g = pts[0]; prism(t, [(0, 0), (.0, .16), (.10, .0)], g + (s * .030, -.034, 0), -Zf, Yu, .004, metal((.48, .49, .51), .45))
        for dx in (0, -.02, .02, -.04):
            t = Part("t"); mk(t, s, rx + dx)
            if put(t, "rail", ("engine",)): rx = rx + dx; break
    first("crash", [lambda t, y=y: _bar(t, (-rx, y, zr0 + .01), (rx, y, zr0 + .01), .03, .035, RAIL) for y in (fl(zr0) + .06, fl(zr0) + .09, fl(zr0) + .12)], ("rail",))

    # --- the transaxle ---
    gz0 = c0[2] - hl - .01 - (.075 if hybrid else 0); dz_ = min(axle_z, gz0 - .05); gy = c0[1] - .05
    HV = look(PLAIN, (.80, .25, .02), .3); HVR = look(PLAIN, (.62, .18, .015), .3)
    def hvcable(t, pts, r=.010):
        """A high-voltage cable in its orange corrugated conduit: ribs every 7 mm, so each reads as its own."""
        P = catmull([np.asarray(q, float) for q in pts], 6); tube(t, P, r, HV, 12)
        d = np.cumsum(np.r_[0, np.linalg.norm(np.diff(P, axis=0), axis=1)])
        for s_ in np.arange(.006, d[-1] - .004, .007):
            i = min(np.searchsorted(d, s_), len(P) - 1); tt = P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]
            if np.linalg.norm(tt) > 1e-6: torus(t, P[i], tt, r + .0006, .0014, HVR, 12, 4)
    if hybrid:
        # the hybrid's axial-flux motor in its own housing between the engine and the gearbox, its orange
        # high-voltage cables to an inverter on the rail
        def emotor(t):
            o = np.array([0, c0[1], c0[2] - hl - .01]); cyl(t, o, o - Zf * .075, .175, metal((.36, .37, .39), .35), 32, bevel=.008)
            for k in range(10): torus(t, o - Zf * (.008 + .0065 * k), Zf, .176, .0025, metal((.30, .31, .33), .4), 32, 4)
            _bolts(t, o - Zf * .002, -Zf, .165, 14, .004); _bolts(t, o - Zf * .073, -Zf, .165, 14, .004)
            box(t, o + (0, .17, -.04), (.06, .02, .03), metal((.25, .25, .27), .4), None, .006)
            for k, x in enumerate((-.04, 0, .04)):
                q = o + (x, .19, -.04); cyl(t, q, q + Yu * .02, .014, metal((.25, .25, .27), .4), 12); cyl(t, q + Yu * .02, q + Yu * .03, .0125, HVR, 12)
                # down the motor's side, under the charge pipe, into the inverter's plugs on the rail
                iv = np.array([rx + .07, fl(c0[2] - hl) + .20, c0[2] - hl - .02]) + (-.07, .03, -.04 + .03 * k)
                hvcable(t, [q + Yu * .03, q + (x * 1.2 + .03, .07, -.05), np.array([.20 + .015 * k, c0[1] + .10, o[2] - .09 + .03 * k]), iv + (-.06, .0, 0), iv])
            box(t, o + (0, .171, -.04) + Zf * .031, (.04, .012, .0006), YEL, None, 0)
        first("emotor", [emotor], ("engine",))
        def inverter(t):
            o = np.array([rx + .07, fl(c0[2] - hl) + .20, c0[2] - hl - .02]); box(t, o, (.05, .07, .11), ALU, None, .01)
            for k in range(8): box(t, o + (-.051, -.05 + .014 * k, 0), (.002, .004, .10), BRUSH, None, 0)
            box(t, o + (-.052, .05, 0), (.0006, .012, .05), YEL, None, 0)
            for zz in (-.08, .08): _bar(t, o + (0, -.07, zz), np.array([rx, fl(o[2] + zz) + .08, o[2] + zz]), .01, .003, STEEL, Xl)
            for k in range(3): cyl(t, o + (-.05, .03, -.04 + .03 * k), o + (-.07, .03, -.04 + .03 * k), .013, HVR, 12)
        first("inverter", [inverter], ("rail", "emotor", "tower"))
    def gbox(t):
        lathe(t, [(.17, 0), (.175, .01), (.16, .05), (.13, .08)], (0, c0[1], gz0 + .005), -Zf, CAST, 28)   # the bell housing
        _bolts(t, (0, c0[1], gz0 - .002), -Zf, .172, 12, .0045)
        box(t, (0, gy + .02, dz_ - .17), (.12, .13, .14), CAST, None, .035)
        for k in range(5):   # cast ribs down each side
            for s in (-1, 1): box(t, (s * .121, gy + .02, dz_ - .07 - .05 * k), (.006, .11, .004), CAST, None, .002)
        for k in range(3): box(t, (0, gy + .151, dz_ - .10 - .06 * k), (.10, .004, .005), CAST, None, .002)
        cyl(t, (-.15, gy, dz_), (.15, gy, dz_), .10, CAST, 28, bevel=.01)   # diff housing
        for s in (-1, 1):
            o = np.array([s * .15, gy, dz_]); cyl(t, o, o + Xl * s * .015, .085, MACH, 28, bevel=.003); _bolts(t, o + Xl * s * .015, Xl * s, .072, 8, .004)
            cyl(t, o + Xl * s * .015, o + Xl * s * .04, .045, MACH, 20, bevel=.004)   # output flange
        ze = dz_ - .315; box(t, (0, gy + .02, ze), (.10, .10, .008), MACH, None, .02); [bolt(t, (x, gy + .02 + y, ze - .008), -Zf, .004, STEEL) for x in (-.085, 0, .085) for y in (-.085, .085)]
        a = np.array([.0, gy + .16, dz_ - .20]); box(t, a, (.05, .025, .06), metal((.18, .18, .19), .4), None, .008)   # shift actuator block
        _plug(t, a + (.055, .01, 0), Xl, CONN2, (.010, .012, .016)); [cyl(t, a + (x, .025, .03), a + (x, .045, .03), .005, MACH, 8) for x in (-.03, -.01, .01)]
        _hose(t, [a + (-.03, .045, .03), a + (-.05, .09, .10), (-.10, gy + .25, dz_ + .02)], .0045, BRAID)
        cyl(t, (.06, gy + .15, dz_ - .08), (.06, gy + .22, dz_ - .06), .005, RUBB, 8)   # breather
        bolt(t, (0, gy - .11, dz_ - .17), -Yu, .008, MACH)   # drain plug
        for s in (-1, 1):   # mounts out to the rails
            m = np.array([s * .12, gy + .06, dz_ - .26]); r_ = np.array([s * (rx - .03), gy + .06, dz_ - .26])
            cyl(t, m, m + Xl * s * .04, .03, RUBB, 16); _bar(t, m + Xl * s * .04, r_, .015, .02, FORGE)
        text(t, "TX-7", .018, (0, gy + .155, dz_ - .29), Xl, -Zf, CAST, .0008)
    gb_ok = first("gearbox", [gbox], ("engine", "rail", "emotor"))

    # --- rear suspension, per side ---
    hub = lambda s: np.array([s * wx, wy, axle_z])
    for s in (-1, 1):
        ux = s * (wx - ww / 2 - .045)
        def upright(t, s=s, ux=ux):
            box(t, (ux, wy, axle_z), (.022, .13, .05), FORGE, None, .012); cyl(t, (ux, wy, axle_z), (ux + s * .03, wy, axle_z), .06, MACH, 24, bevel=.004)
            _bolts(t, (ux + s * .03, wy, axle_z), Xl * s, .045, 5, .005, CHR)
        first("upright", [upright], ("rail",), box_=(bz0 - (1, 0, 0), bz1 + (1, 0, 0)))
        lo = np.array([ux - s * .01, wy - .11, axle_z]); up_ = np.array([ux - s * .01, wy + .12, axle_z - .01])
        pk_lo = [np.array([s * (rx + .03), fl(axle_z + .2) + .05, axle_z + .20]), np.array([s * (rx + .03), fl(axle_z - .2) + .05, axle_z - .20])]
        pk_up = [np.array([s * (rx + .045), wy + .14, axle_z + .15]), np.array([s * (rx + .045), wy + .14, axle_z - .16])]
        def arms(t, s=s):
            for a, pk in ((lo, pk_lo), (up_, pk_up)):
                for q in pk: tube(t, [a, q], .013, FORGE, 12); cyl(t, q - Zf * .022, q + Zf * .022, .02, MACH, 16, bevel=.003); cyl(t, q - Zf * .023, q + Zf * .023, .011, RUBB, 12)
                ball(t, a, .022, MACH, 14, 8)
            # the toe link and its rod ends
            ta = np.array([s * (abs(lo[0]) - .005), wy - .02, axle_z - .07]); tb = np.array([s * (rx + .035), wy - .03, axle_z - .30]); tube(t, [ta, tb], .008, MACH, 10)
            for q in (ta, tb): torus(t, q, Yu, .012, .004, STEEL, 12, 5)
        first("arms", [arms], ("upright", "rail", "tower"), box_=(bz0 - (1, 0, 0), bz1 + (1, 0, 0)))
        def tower(t, s=s):
            # a cast node on the rail that carries the upper pickups and the coil-over's top mount
            x0 = s * (rx + .045)
            prism(t, [(-.20, 0), (.20, 0), (.12, wy + .20 - fl(axle_z) - .05), (-.14, wy + .20 - fl(axle_z) - .05)], (x0, fl(axle_z) + .08, axle_z), Zf, Yu, .012, CAST, .004)
            for zz in np.linspace(-.12, .10, 4): bolt(t, (x0 + s * .007, fl(axle_z) + .10, axle_z + zz), Xl * s, .005, STEEL)
            [box(t, (x0 + s * .006, fl(axle_z) + .14 + .06 * k, axle_z), (.004, .004, .16 - .03 * k), CAST, None, .002) for k in range(3)]
        first("tower", [tower], ("rail", "arms"))
        def coil(t, s=s, f=.45, k=0):
            a = lo * (1 - f) + pk_lo[k] * f + Yu * .028; b = np.array([s * (rx + .05), wy + .26, a[2] + .02]); u = unit(b - a)
            cyl(t, a, a + u * .17, .022, ANOD, 18, bevel=.003); cyl(t, a + u * .17, b, .010, CHR, 12)
            _spring(t, a + u * .07, b - u * .05, .036, .0055, 7, PAINTSPR)
            for q in (a + u * .07, b - u * .05): cyl(t, q - u * .006, q + u * .006, .048, MACH, 20)
            for q in (a, b): torus(t, q, Zf, .016, .007, STEEL, 14, 6)
            cyl(t, a + u * .15, a + u * .15 + Xl * s * .03, .008, ANOD, 10); _hose(t, [a + u * .15 + Xl * s * .03, a + u * .15 + Xl * s * .06 + Yu * .05, b + Xl * s * .02], .004, BRAID)   # remote reservoir line
        first("coil", [lambda t, f=f, k=k: coil(t, s, f, k) for f, k in ((.45, 0), (.6, 1), (.7, 1), (.3, 0))], ("arms", "tower", "upright"))
        # brake line and wheel-speed lead out to the upright
        def lines(t, s=s):
            r0 = np.array([s * rx, fl(axle_z - .25) + .085, axle_z - .25])
            _hose(t, [r0, r0 + (s * .06, .03, .12), np.array([ux - s * .02, wy - .04, axle_z - .05])], .004, BRAID)
            _harness(t, [r0 + (0, 0, -.04), r0 + (s * .05, .01, .08), np.array([ux - s * .025, wy - .07, axle_z - .04])], .0035)
        first("lines", [lines], ("rail", "upright", "arms", "tower"))
        # the drive shaft and its boots
        def shaft(t, s=s):
            a = np.array([s * .19, gy, dz_]); b = np.array([ux - s * .005, wy, axle_z]); u = unit(b - a); L = np.linalg.norm(b - a)
            _boot(t, a, a + u * .09, .048, .022, 4); cyl(t, a + u * .08, b - u * .08, .016, metal((.20, .20, .21), .45), 14); _boot(t, b - u * .09, b, .022, .05, 4)
        first("shaft", [shaft], ("gearbox", "upright", "arms"), box_=(bz0 - (1, 0, 0), bz1 + (1, 0, 0)))
    # the anti-roll bar across behind the gearbox, its arms forward to drop links
    def arb(t):
        zb = dz_ - .37; y = fl(zb) + .10
        P = [np.array([-(rx - .06), y + .04, axle_z - .22]), np.array([-(rx - .03), y, zb + .02]), np.array([-(rx - .08), y, zb]), np.array([rx - .08, y, zb]), np.array([rx - .03, y, zb + .02]), np.array([rx - .06, y + .04, axle_z - .22])]
        tube(t, catmull(P, 6), .011, FORGE, 12)
        for s in (-1, 1):
            c = np.array([s * (rx - .14), y, zb]); box(t, c, (.02, .018, .014), RUBB, None, .004); _bar(t, c + (0, .02, 0), c + (0, .02, 0) + (0, 0, .001), .022, .003, STEEL)
            q = P[0] * (1 if s < 0 else 1) if s < 0 else P[-1]; cyl(t, q, q + Yu * .07, .006, MACH, 10); [ball(t, q + Yu * h, .01, MACH, 10, 6) for h in (0, .07)]
    first("arb", [arb], ("rail", "gearbox", "arms", "tower"))

    # --- turbos, collectors, downpipes, cats, silencer, tail pipes ---
    if not electric:   # (an electric car: no exhaust, no intake)
        ty = gy + .19
        sil = np.array([0, max(fl(dz_ - .45 + q) for q in np.linspace(-.09, .09, 7)) + .085, dz_ - .45])
        for s in (-1, 1):
            def turbo(t, s=s, dy=0, dz=0):
                tc = np.array([s * .25, ty + dy, dz_ - .02 + dz]); n0 = len(t.ch)
                _hose(t, [np.array([s * .25, c0[1] - .05, c0[2] - hl + .04]), np.array([s * .25, ty + dy - .07, tc[2] + .06]), tc - Yu * .05], .030, TURB, 4, 14)   # collector up to the turbine
                torus(t, tc, Xl, .055, .036, TURB, 24, 12); cyl(t, tc - Xl * s * .04, tc + Xl * s * .05, .030, TURB, 16)
                cc = tc + Xl * s * .09; torus(t, cc, Xl, .050, .030, COMP, 24, 12); cyl(t, cc, cc + Xl * s * .05, .040, COMP, 20); torus(t, cc + Xl * s * .05, Xl, .040, .006, CHR, 20, 6)
                cyl(t, tc + (0, .06, .03), tc + (0, .10, .03), .016, TURB, 12); _hose(t, [tc + (0, .03, .04), tc + (0, .09, .08), c0 + (s * .18, .14, -hl + .06)], .004, BRAID)   # wastegate actuator, oil feed
                _hose(t, [tc - Yu * .04 + Zf * .02, tc - Yu * .10 + Zf * .05, c0 + (s * .20, -.12, -hl + .05)], .006, BRAID)   # oil drain
                _tint(t, n0, lambda P: 1 - .25 * np.clip((P[:, 1] - (ty - .1)) / .2, 0, 1)[:, None] * np.array([[0, .3, .7]]))   # straw-blue heat tint
            def collector(t, s=s, dy=0, dz=0):
                # naturally aspirated (turbo=False): the headers' collector runs straight back to the downpipe, no turbine
                tc = np.array([s * .25, ty + dy, dz_ - .02 + dz]); n0 = len(t.ch)
                _hose(t, [np.array([s * .25, c0[1] - .05, c0[2] - hl + .04]), np.array([s * .25, ty + dy - .05, tc[2] + .06]), tc], .030, metal((.45, .40, .36), .55), 4, 14)
                _tint(t, n0, lambda P: 1 - .25 * np.clip((P[:, 1] - (ty - .1)) / .2, 0, 1)[:, None] * np.array([[0, .3, .7]]))
            first("turbo", [lambda t, a=a, b=b: (turbo if boosted else collector)(t, s, a, b) for a, b in ((0, 0), (.03, 0), (.03, -.03), (.05, -.04), (-.02, .02))], ("engine", "gearbox", "emotor"))
            def dpipe(t, s=s):
                tc = np.array([s * .25, ty, dz_ - .02]); n0 = len(t.ch)
                P_ = catmull([tc - Zf * .05 + Yu * .00, tc - Zf * .12 - Yu * .06, np.array([s * .22, sil[1] + .03, sil[2] + .16])], 8); tube(t, P_, .032, metal((.45, .40, .36), .55), 14)
                _tint(t, n0, lambda P: np.c_[np.ones(len(P)) * 1.05, np.ones(len(P)) * .92, 1.0 + .25 * np.clip((P[:, 2] - (sil[2] + .2)) / .25, 0, 1)])
                o2 = P_[3]; cyl(t, o2, o2 + Yu * .035 + Xl * s * .01, .007, MACH, 6); cyl(t, o2 + Yu * .035, o2 + Yu * .06, .004, CONN2, 8); _harness(t, [o2 + Yu * .06, o2 + Yu * .12 + Xl * s * .05, np.array([s * rx, fl(o2[2]) + .085, o2[2] + .05])], .003)
                cz_ = P_[-1]; cyl(t, cz_ + Zf * .02, cz_ - Zf * .02, .036, CATS, 16)
            first("downpipe", [dpipe], ("turbo", "gearbox", "rail"))
        def silencer(t, zo=0, yo=0, sil0=sil):
            sil = sil0 + (0, yo, zo); n0 = len(t.ch); box(t, sil, (.30, .07, .07), CATS, None, .045)
            # its stamped heat shield: a pressed cover with rolled edges, raised beads across it, three bolted tabs
            sh = sil + Yu * .078; box(t, sh, (.31, .003, .078), SHIELD, None, .003)
            for e in (-1, 1): cyl(t, sh + (-.31, -.002, e * .078), sh + (.31, -.002, e * .078), .0045, SHIELD, 10)
            for e in (-1, 1): cyl(t, sh + (e * .31, -.002, -.078), sh + (e * .31, -.002, .078), .0045, SHIELD, 10)
            for k in range(9):
                x = -.26 + .065 * k; cyl(t, sh + (x, .002, -.065), sh + (x, .002, .065), .0055, SHIELD, 10, caps=False)
            for x in (-.24, 0, .24):
                box(t, sh + (x, -.006, .088), (.016, .0015, .012), SHIELD, None, .002); bolt(t, sh + (x, -.004, .092), Yu, .005, STEEL)
            for s in (-1, 1): cyl(t, sil + (s * .22, .02, .14), sil + (s * .22, .02, .08), .036, CATS, 16)
            for x, y, z in tips:
                a = sil + (x, .0, -.08); b = np.array([x, y, max(z, bz0[2] + .18)]); tube(t, catmull([a, a - Zf * .05, b + Zf * .05, b], 4), .030, metal((.50, .48, .46), .4), 14)
            _tint(t, n0, lambda P: np.c_[np.ones(len(P)) * .9, np.ones(len(P)) * .86, np.ones(len(P)) * .82])
        first("silencer", [lambda t, zo=zo, yo=yo: silencer(t, zo, yo) for zo in (0, .03, .06) for yo in (0, .03, -.02)], ("downpipe",), box_=(bz0 - (0, 0, .3), bz1))

        # --- intake: filters in shielded boxes, charge pipes to the intercoolers and on to the throttle ---
        # (naturally aspirated: the engine carries its own intake, nothing here)
        thr = c0 + np.array([0, .35, hl * .80 + .07])
        yp = thr + Zf * .03
        boosted and first("ypipe", [lambda t: (cyl(t, yp - Xl * .09, yp + Xl * .09, .036, MACH, 18, bevel=.006), _hose(t, [yp - Zf * .0, yp - Zf * .0 + Zf * .03], .038, SIL, 2, 14))], ("engine",))
        for s in ((-1, 1) if boosted else ()):
            ICO = [None]
            def ic(t, s=s, dz=0):
                o = ICO[0] = np.array([s * (rx + .07), fl(c0[2]) + .40, c0[2] + .05 + dz])
                box(t, o, (.035, .11, .19), ALU, None, .006)
                for k in range(16): box(t, o + (-s * .036, -.095 + .0127 * k, 0), (.002, .0035, .18), metal((.55, .56, .58), .4), None, 0)
                for zz in (-.19, .19): box(t, o + (0, 0, zz), (.04, .115, .012), MACH, None, .004)   # end tanks
                for zz in (-.06, .14): _bar(t, o + (0, -.11, zz), np.array([s * rx, fl(o[2] + zz) + .08, o[2] + zz]), .01, .003, STEEL, Xl)   # brackets to the rail
                [bolt(t, np.array([s * rx, fl(o[2] + zz) + .08, o[2] + zz]) + Yu * .003, Yu, .005, STEEL) for zz in (-.06, .14)]
            if not first("ic", [lambda t, dz=dz: ic(t, s, dz) for dz in (0, .04, -.04, .08, .10, -.08)], ("rail", "tower")): continue
            ico = ICO[0]
            if DBG: print("MID ic", s, np.round(ico, 3), "rx", round(rx, 3), "ty", round(ty, 3), "dz", round(dz_, 3))
            def charge(t, s=s, lift=0.0, out_=0.0):
                cc = np.array([s * .25, ty, dz_ - .02]) + Xl * s * .09
                P1 = catmull([cc + Yu * .045, cc + Yu * .10 + Zf * .03, np.array([s * (rx - .03 + out_), ty + .16 + lift, dz_ + .12]), np.array([s * (rx - .06 + out_), ico[1] + .10 + lift, ico[2] - .26]), ico + (-s * .01, .0, -.21)], 8); tube(t, P1, .028, MACH, 14)
                P2 = catmull([ico + (0, .0, .21), ico + (-s * .06, .12 + lift, .25), np.array([s * .16, yp[1] + .01 + lift * .5, yp[2] - .03]), yp + Xl * s * .095], 8); tube(t, P2, .030, MACH, 14)
                for P in (P1, P2):
                    for q in (P[1], P[-2]): cyl(t, q - unit(P[2] - P[0]) * .02, q + unit(P[2] - P[0]) * .02, .033, SIL, 14); torus(t, q, P[2] - P[0], .034, .003, STEEL, 16, 4)
                    # where it passes into the side pod: a bolted bulkhead flange with a silicone boot
                    ax = np.abs(P[:, 0]); k = np.where((ax[:-1] < .44) != (ax[1:] < .44))[0]
                    if len(k):
                        i = k[0]; d = unit(P[i + 1] - P[i]); q = P[i] + d * 0
                        torus(t, q, d, .046, .006, metal((.22, .22, .23), .45), 24, 6); _bolts(t, q, d, .046, 6, .0035)
                        _boot(t, q - d * .03, q + d * .005, .036, .041, 4, SIL)
            first("charge", [lambda t, a=a, b=b: charge(t, s, a, b) for a in (0, .04, .08, .12, .16) for b in (0, .03, .05)], ("turbo", "ic", "ypipe", "engine"))
            def filt(t, s=s):
                cc = np.array([s * .25, ty, dz_ - .02]) + Xl * s * .14; f = np.array([s * (rx - .01), ty - .02, dz_ - .32])
                tube(t, catmull([cc, cc + Xl * s * .03 - Zf * .06, f + Zf * .08], 6), .036, SIL, 14)
                lathe(t, [(.0, 0), (.065, 0), (.065, .01), (.052, .14), (.0, .14)], f + Zf * .08, -Zf, tone((.12, .12, .13)), 24)
                for k in range(10): lathe(t, [(.067 - .0009 * k * 1.3, .015 + k * .012), (.066 - .0009 * k * 1.3, .021 + k * .012)], f + Zf * .08, -Zf, tone((.30, .05, .04)), 24)
            first("filter", [filt], ("turbo", "rail", "tower", "coil", "charge"))

    # --- heat foil: firewall, inner wings, floor under the exhaust, over the turbos ---
    first("foil_fw", [lambda t: _foil(t, (0, (c0[1] + .05), zf0 - .006), (.36, .26, .002), np.stack([-Xl, Yu, -Zf], 1), 1)], ("rail", "engine"))
    if not electric:
        for s in (-1, 1):
            first("foil_w", [lambda t, s=s, x=x, dzf=dzf: _foil(t, (s * x, fl(dz_) + .25, dz_ - .20 + dzf), (.18, .13, .002), np.stack([Zf * s, Yu, -Xl * s], 1), 2 + s) for x in (.58, .56, .54) for dzf in (0, .06, .12)], ("rail", "tower", "arms", "coil", "filter"))
            def tshield(t, s=s, a0=10, a1=170, hint=Zf):
                # a stamped heat shield over the turbine housing: a ribbed half-shell (only the arc that sits on top)
                tc = np.array([s * .25, ty, dz_ - .02]); o = tc - Xl * .04; prof = [(.082 + .002 * np.sin(k * 1.7), .08 * k / 8) for k in range(9)]
                q = Part("q"); lathe(q, prof, o, Xl, SHIELD, 20, a0=a0, a1=a1, hint=hint)
                for k in range(1, 8): lathe(q, [(.084, .01 * k), (.084, .01 * k + .002)], o, Xl, metal((.6, .58, .55), .4), 20, a0=a0, a1=a1, hint=hint)
                if np.concatenate([ch[0] for ch in q.ch])[:, 1].mean() > tc[1] + .03: t.ch += q.ch
            boosted and first("foil_t", [lambda t, a0=a0, a1=a1, h=h: tshield(t, s, a0, a1, h) for a0, a1 in ((20, 160), (200, 340), (110, 250), (-70, 70)) for h in (Zf, Yu)], ("turbo", "downpipe", "charge"))
        first("foil_f", [lambda t, z=z, w=w: _foil(t, (0, max(fl(z + q) for q in np.linspace(-.12, .12, 9)) + .012, z), (w, .10, .002), np.stack([Xl, -Zf, Yu], 1), 9)
                         for z in (dz_ - .25, dz_ - .30, dz_ - .35, dz_ - .40) for w in (.30, .24, .18)], ("rail", "silencer"))

    # --- electric: the high-voltage junction box on the firewall, the orange cables to the motor's inverter,
    #     and the inverter's coolant lines (no fuel, no oil, no exhaust) ---
    if electric:
        HV = tone((.92, .40, .05))
        def hvbox(t, dx=0.0):
            o = np.array([dx, c0[1] + .16, zf0 - .07]); box(t, o, (.16, .07, .05), ALU, None, .008)
            [box(t, o + (-.12 + .04 * k, .071, 0), (.012, .001, .04), BRUSH, None, 0) for k in range(7)]   # cooling ribs
            box(t, o + Zf * .051, (.06, .025, .0005), tone((.95, .80, .05)), None, 0)   # the yellow high-voltage warning label
            box(t, o + Zf * .0515 + Yu * .005, (.012, .012, .0004), INK, None, 0)
            for k, x in enumerate((-.06, .06)):
                q = o + (x, -.071, 0); cyl(t, q, q - Yu * .025, .016, HV, 16)
                _hose(t, [q - Yu * .025, q - Yu * .08 + Zf * .02, c0 + (x * 1.5, .22, hl * .6)], .011, HV, 4, 14)
            for y in (.02, -.02):
                _hose(t, [o + (.16, y, 0), o + (.22, y - .05, -.04), c0 + (.22, .10 + y, .10)], .008, RUBB)
        first("hvbox", [lambda t, dx=dx: hvbox(t, dx) for dx in (0.0, .05, -.05, .10)], ("engine", "foil_fw", "rail"))

    # --- fluids, power, electronics on the firewall side ---
    zt = zf0 - .10
    def oil(t):
        o = np.array([rx - .10, fl(zt) + .12, zt]); cyl(t, o, o + Yu * .30, .062, ALU, 24, bevel=.01); cyl(t, o + Yu * .30, o + Yu * .325, .030, tone((.85, .1, .06)), 16)
        [torus(t, o + Yu * (.06 * k), Yu, .063, .003, BRUSH, 24, 4) for k in range(1, 5)]
        for h in (.08, .24): torus(t, o + Yu * h, Yu, .066, .005, STEEL, 24, 6); _bar(t, o + Yu * h + Xl * .06, np.array([rx - .01, o[1] + h, zt]), .012, .003, STEEL, Zf)   # strap clamps to the rail tower
        box(t, o + Yu * .18 - Zf * .063, (.03, .02, .0006), LABEL, None, 0)
        for k, y in enumerate((.03, .10)): _hose(t, [o + Yu * y - Xl * .062, o + Yu * y - Xl * .12 - Zf * .04, c0 + (.10, -.20 + .02 * k, hl - .05 - .06 * k)], .007, BRAID)
    electric or first("oil", [oil], ("rail", "engine"))
    def cool(t, zt=zt, yo=.40):
        o = np.array([-(rx - .10), fl(zt) + yo, zt]); box(t, o, (.065, .055, .05), tone((.86, .84, .76)), None, .02)
        cyl(t, o + Yu * .055, o + Yu * .075, .022, tone((.95, .75, .05)), 16); box(t, o + Zf * .051, (.05, .0004, .03), LABEL, None, 0)
        box(t, o - Yu * .02 + Zf * .051, (.06, .001, .002), tone((.4, .4, .4)), None, 0)   # MIN/MAX line
        _bar(t, o - Yu * .055, np.array([-(rx - .02), fl(zt) + .08, zt]), .02, .003, STEEL, Zf)
        _hose(t, [o + Xl * .065, c0 + (-.12, .20, hl + .04)], .009, RUBB); _hose(t, [o - Yu * .05, c0 + (-.15, -.05, hl + .02)], .007, RUBB)
    first("coolant", [lambda t, z=z, y=y: cool(t, z, y) for z in (zt, zt - .05, zt + .03) for y in (.40, .46, .34)], ("rail", "engine"))
    def ecu(t):
        o = np.array([.0, c0[1] + .30, zf0 - .03]); box(t, o, (.12, .085, .015), ALU, None, .005)
        [box(t, o + (-.10 + .02 * k, 0, -.016), (.004, .075, .002), BRUSH, None, 0) for k in range(11)]
        for x in (-.10, .10):
            for y in (-.07, .07): cyl(t, o + (x, y, .015), o + (x, y, .03), .008, RUBB, 10)
        for k, x in enumerate((-.06, .0, .06)): _plug(t, o + (x, -.09, 0), -Yu, BLK, (.022, .012, .012)); _harness(t, [o + (x, -.105, 0), o + (x * .5, -.16, -.03), c0 + (x * .4, .32, hl + .02)], .006)
        o2 = o + (-.22, 0, 0); box(t, o2, (.06, .05, .02), BLK, None, .006); box(t, o2 - Zf * .021, (.05, .04, .0005), LABEL, None, 0)   # fuse/relay box and its lid label
        [box(t, o2 - Zf * .022 + (-.04 + .02 * k, .03, 0), (.006, .004, .001), INK, None, 0) for k in range(5)]
    first("ecu", [ecu], ("engine", "foil_fw"))
    def batt(t):
        o = np.array([-(rx - .10), fl(zt - .03) + .12, zt - .03]); box(t, o, (.05, .045, .07), tone((.08, .08, .09)), None, .006); box(t, o + Yu * .046, (.045, .0008, .06), LABEL, None, 0)
        for s, col in ((1, tone((.75, .05, .04))), (-1, BLK)):
            q = o + (s * .03, .05, .05); cyl(t, q, q + Yu * .012, .008, col, 12); _hose(t, [q + Yu * .012, q + (s * .02, .05, -.04), (-rx + s * .03, fl(zt) + .09, zt - .14)], .006, col)
    first("battery", [batt], ("rail", "coolant"))
    # main harness along each rail in P-clips
    for s in (-1, 1):
        def harn(t, s=s):
            pts = [np.array([s * (rx - .02), fl(z) + .09, z]) for z in np.linspace(zf0 - .03, dz_ - .20, 6)]; _harness(t, pts, .0065)
            for q in pts[1:-1]: _pclip(t, q, pts[-1] - pts[0], .0065)
        first("harness", [harn], ("rail", "tower", "lines", "oil", "coolant", "battery"))
    if DBG: print("MID placed", [tg for tg, _ in placed])
    return out


def bay_liners(P, T, bay0, bay1, avoid, floor_y, step=.035):
    """Liners on the bay's side walls: moulded felt-backed composite panels following the wall a few mm in,
    split at seams with push-in fir-tree clips along them, and a pair of hard lines (fuel, brake) run along each
    wall in P-clips. Cells that would come near anything already in the bay are left out."""
    from scipy.spatial import cKDTree
    import trim as TR
    out = Part("liners"); kd = cKDTree(avoid)
    cen = P[T].mean(1); s_ = np.all(cen > bay0 - .1, 1) & np.all(cen < bay1 + .1, 1); TT = T[s_]
    A, B, C = P[TT[:, 0]], P[TT[:, 1]], P[TT[:, 2]]; e1, e2 = B - A, C - A
    def ray(o, d):
        p = np.cross(d, e2); det = (e1 * p).sum(1); ok = np.abs(det) > 1e-12; inv = np.where(ok, 1 / np.where(ok, det, 1), 0)
        q0 = o - A; u = (q0 * p).sum(1) * inv; q = np.cross(q0, e1); v = (q * d).sum(1) * inv; t = (e2 * q).sum(1) * inv
        hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > .05) & (t < 1.2)
        return None if not hit.any() else o + d * t[hit].min()
    fl = lambda z: float(np.interp(-z, [-q for q in floor_y[0]], floor_y[1]))  # noqa: E731
    zs = np.arange(bay0[2] + .12, bay1[2] - .05, step)
    FELT = TR.suede((.085, .083, .080)); CLIP = tone((.03, .03, .032)); LINE = metal((.55, .56, .58), .3)
    for s in (-1, 1):
        ys = np.arange(.30, bay1[1] - .07, step)
        H = np.full((len(ys), len(zs), 3), np.nan)
        for i, y in enumerate(ys):
            for j, z in enumerate(zs):
                if y < fl(z) + .10: continue
                h = ray(np.array([0, y, z]), np.array([s * 1.0, 0, 0]))
                if h is not None and abs(h[0]) > .40: H[i, j] = h - np.array([s * .005, 0, 0])
        ok = ~np.isnan(H[:, :, 0])
        good = np.zeros((len(ys) - 1, len(zs) - 1), bool)
        for i in range(len(ys) - 1):
            for j in range(len(zs) - 1):
                q = H[i:i + 2, j:j + 2].reshape(-1, 3)
                if not ok[i:i + 2, j:j + 2].all() or np.ptp(q[:, 0]) > .03: continue
                if kd.query(q.mean(0))[0] < .03 or kd.query(q)[0].min() < .012: continue
                good[i, j] = True
        V, CC, F = [], [], []
        for i, j in zip(*np.where(good)):
            if j % 7 == 6: continue           # a seam between panels every 7 cells
            q = [H[i, j], H[i, j + 1], H[i + 1, j + 1], H[i + 1, j]]; n0 = len(V); V += q
            F += [(n0, n0 + 1, n0 + 2), (n0, n0 + 2, n0 + 3)] if s < 0 else [(n0, n0 + 2, n0 + 1), (n0, n0 + 3, n0 + 2)]
        if V:
            V = np.array(V); N = np.tile([-s * 1.0, 0, 0], (len(V), 1))
            out.raw(V, N, np.array(F), FELT[0], col=np.clip(FELT[1](V, N), 0, 1), uv=np.tile((0.0, -1.0), (len(V), 1)))
        # clips along the seams, a line pair along the wall
        for i, j in zip(*np.where(good)):
            if j % 7 == 5 and i % 3 == 1:
                c = H[i, j + 1]; lathe(out, [(0, 0), (.0065, 0), (.006, .002), (.003, .0035), (0, .004)], c, np.array([-s * 1.0, 0, 0]), CLIP, 12)
        row = [H[i, j] for i, j in zip(*np.where(good)) if abs(ys[i] - (bay1[1] - .25)) < step / 2]
        if len(row) > 4:
            row = sorted(row, key=lambda p: p[2])
            for k, dy in enumerate((0, .014)):
                pts = [p + np.array([-s * .010, dy, 0]) for p in row]
                tube(out, np.array(pts), .0028 if k else .0035, LINE, 8)
            for p in row[1::3]:
                c = p + np.array([-s * .010, .007, 0]); box(out, c + np.array([s * .006, 0, 0]), (.002, .016, .006), CLIP, None, .001)
                for dy in (-.007, .007): torus(out, c + (0, dy, 0), Zf, .0045, .0012, CLIP, 10, 4)
    return out
