"""Gives a handed-over supercar an engine bay that fits it.

About twenty of vvslov's supercars came over with one shared stand-in engine in the bay: a dark block with two red
coil-overs lying across its top and a white slab behind. This takes that stand-in out and builds the car's own engine
(the kind its catalogue entry gives) with the mid-engine bay kit around it (oneoffs/midbay.py: rails, transaxle,
intercoolers, turbos, wiring, heat shields, liners), then bakes the bay's ambient occlusion against the body.
Everything else (vvslov's body, colours, cabin) is left as it is: run recab.py first for the cabin.

rebay.py SLUG PACK_IN PACK_OUT [--parts FILE] [--noao]

The bay is found from the stand-in itself: its two red coils sit side by side across the middle of the bay, so the
box the stand-in fills is placed from them, and the wheel, axle and exhaust tips come from the car's .parts file.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "oneoffs"))
sys.path.insert(0, HERE)
import numpy as np  # noqa: E402
import pack  # noqa: E402
from kit import Part  # noqa: E402
from parts import engine  # noqa: E402
from looks import ALU, BLK, CARB, DARK, STEEL, WHT, metal, tone  # noqa: E402
from kit import box, catmull, cyl, lathe, text, tube, torus  # noqa: E402
from recab import _comps, read_parts  # noqa: E402,F401

# kind: parts.engine's kind (flat6: our own, below); turbo: False for a naturally aspirated bay; hybrid: the axial-flux motor and orange cabling between engine and gearbox;
# block / cover colours; yr decides coil-on-plug and plenum (>= 1990)
SPECS = {
    "falke-one": dict(kind="v6", hybrid=True, yr=2023, cover=CARB, block=(.20, .20, .21)),
    "falke-h8-spyder": dict(kind="v8", hybrid=True, yr=2014, cover=CARB, block=(.22, .22, .23)),
    "lancet-r": dict(kind="v8", hybrid=False, yr=2019, cover=CARB, block=(.24, .24, .25)),
    "vargr-v8": dict(kind="v8", hybrid=False, yr=2021, cover=CARB, block=(.20, .20, .21)),
    "halcyon-seraph": dict(kind="v12", hybrid=True, turbo=False, yr=2022, cover=CARB, block=(.26, .26, .27)),
    "serafino-lama": dict(kind="v12", hybrid=True, turbo=False, yr=2022, cover=CARB, block=(.24, .24, .25)),
    "valdoro-umbra-v12": dict(kind="v12", hybrid=True, turbo=False, yr=2024, cover=CARB, block=(.22, .22, .23)),
    "redfield-stormhawk-gtx": dict(kind="v6", hybrid=False, yr=2017, cover=CARB, block=(.24, .24, .25)),
    "redfield-stormhawk-05": dict(kind="v8", hybrid=False, turbo=False, yr=2005, cover=None, block=(.30, .31, .32)),
    # (the catalogue gives no turbo: an air-cooled 1986 flat-six breathes on its own)
    "falke-c86": dict(kind="flat6", hybrid=False, turbo=False, yr=1986, cover=None, block=(.30, .31, .32)),
    # (the 1970 long-tail racer: an air-cooled flat-twelve, no turbo, no hybrid)
    "falke-k12": dict(kind="flat12", hybrid=False, turbo=False, yr=1970, cover=None, block=(.30, .31, .32)),
    # group 4 (engines from the catalogue: sound + cylinders; turbo and hybrid by era and kind)
    "lancet-lt": dict(kind="v12", hybrid=False, turbo=False, yr=1997, cover=None, block=(.30, .31, .32)),
    "valdoro-kestrel-terra": dict(kind="v10", hybrid=False, turbo=False, yr=2023, cover=CARB, block=(.24, .24, .25)),
    "serafino-aperta": dict(kind="v8", hybrid=True, yr=2021, cover=CARB, block=(.24, .24, .25)),
    "vargr-longtail": dict(kind="v8", hybrid=False, yr=2023, cover=CARB, block=(.24, .24, .25)),
    "serafino-67-p": dict(kind="v8", hybrid=False, yr=2020, cover=CARB, block=(.24, .24, .25)),
    "minato-hayate-n6": dict(kind="v6", hybrid=False, turbo=False, yr=1991, cover=None, block=(.30, .31, .32)),
    "halcyon-grace": dict(kind="v6", hybrid=False, yr=1992, cover=None, block=(.30, .31, .32)),
    "sovrano-w16": dict(kind="w16", hybrid=False, yr=2006, cover=CARB, block=(.24, .24, .25)),
    "lancet-s1": dict(kind="i4", hybrid=False, turbo=False, yr=1977, cover=None, block=(.30, .31, .32)),
    "minato-hayate-r4": dict(kind="i4", hybrid=False, yr=1992, cover=None, block=(.30, .31, .32)),
    # (the catalogue's electric one: a motor with its inverter on the rear axle, no exhaust at all)
    "halcyon-turbine": dict(kind="ev", hybrid=False, turbo=False, yr=2011, cover=None, block=(.30, .31, .32)),
}


STANDIN_ACCENT = {}   # slug -> the colour vvslov painted the stand-in's cam covers on this car (rebay finds it)


def accent_of(slug):
    """The colour vvslov gave this car's stand-in cam covers (the Umbra's orange, the Lama's red), else the car's own
    accent (its floor-mat edge in recab's spec), else vvslov's coil-over red on grey cars."""
    if slug in STANDIN_ACCENT:
        return STANDIN_ACCENT[slug]
    from recab import SPECS as CAB
    a = np.array(CAB.get(slug, {}).get("mat_edge", (.14, .14, .145)), float)
    if a.max() - a.min() <= .08:
        return (.70, .07, .04)
    return tuple(a * min(3.0, .80 / a.max()))      # anodised parts are bright: a dark mat edge lifted to full colour


def dress_engine(E, slug, spec, c, shut, top):
    """What makes a bay read as rich at a glance, on top of the engine itself: a carbon cover with the maker's
    plaque, cap screws and an accent pinstripe, polished runners down to the heads beside it, a fuel rail with
    anodised fittings and coil packs in the accent colour (modern V engines); or open throttle-body trumpets in
    two rows down the valley on a carbon tray (naturally aspirated modern V10s and V12s, as vvslov's stand-in
    showed its intakes). Each piece goes in only if it clears the body by 4 mm and stays under the lid."""
    kind, yr = spec["kind"], spec["yr"]
    if kind not in ("v6", "v8", "v10", "v12", "w16") or yr < 1990:
        return
    c = np.asarray(c, float)
    acc = tone(STANDIN_ACCENT[slug]) if slug in STANDIN_ACCENT else metal(accent_of(slug), .30)
    MACH = metal((.80, .80, .81), .18)
    POL = metal((.88, .88, .90), .08)
    n = {"v6": 3, "v8": 4, "v10": 5, "v12": 6, "w16": 8}[kind]
    pt = .085 if kind == "w16" else .108
    hl = pt * n / 2 + .02
    zs = [-hl + pt * (i + .5) + .02 for i in range(n)]
    make = slug.split("-")[0].upper()
    itb = not spec.get("turbo", True) and kind in ("v10", "v12")
    TRUMP = metal((.72, .72, .74), .26)
    LIP = metal((.60, .60, .62), .34)
    BORE = metal((.20, .20, .21), .45)
    THROAT = tone((.025, .025, .027))

    def fits(q):
        if not q.ch:
            return False
        P = np.concatenate([ch[0] for ch in q.ch])
        return P[:, 1].max() < top - .01 and shut.clear(P) and shut.covered(P)

    def add(q):
        if fits(q):
            E.ch += q.ch
            return True
        return False

    # coil packs along each bank, in the accent colour, with their plugs and the loom between them
    for s in (-1, 1):
        q = Part("q")
        for z in zs:
            o = c + (s * .235, .305, z)
            box(q, o, (.022, .012, .030), acc, None, .004)
            box(q, o + (0, .013, 0), (.016, .0008, .022), BLK, None, 0)
            cyl(q, o + (s * .010, -.012, -.022), o + (s * .018, -.022, -.032), .0055, BLK, 8)
        tube(q, [c + (s * .262, .300, zs[0] - .02), c + (s * .262, .300, zs[-1] + .02)], .005, BLK, 8)
        add(q) or add(_lowered(q, -.02))
    # gold heat shields over the exhaust manifolds, down the outside of each bank (ribbed, as pressed foil is)
    for s in (-1, 1):
        q = Part("q")
        o = c + (s * .305, .165, 0)
        B = np.array([[np.cos(np.radians(30)), -s * np.sin(np.radians(30)), 0], [s * np.sin(np.radians(30)), np.cos(np.radians(30)), 0], [0, 0, 1]]).T
        box(q, o, (.045, .003, hl * .9), metal((.93, .72, .32), .16), B, .002)
        for k in range(int(hl * 2 / .03)):
            box(q, o + B @ np.array([0, .0035, -hl * .88 + .03 * k]), (.043, .0012, .002), metal((.86, .66, .30), .20), B, 0)
        add(q) or add(_lowered(q, -.02))
    if itb:
        # the carbon tray down the valley and the trumpets standing up out of it, one per cylinder, two rows
        q = Part("q")
        box(q, c + (0, .325, 0), (.150, .008, hl * .92), CARB, None, .006)
        box(q, c + (0, .3335, hl * .92 - .002), (.150, .0006, .002), acc, None, 0)   # accent edge
        box(q, c + (0, .3335, -hl * .92 + .002), (.150, .0006, .002), acc, None, 0)
        for s in (-1, 1):
            tube(q, [c + (s * .045, .343, zs[0] - .03), c + (s * .045, .343, zs[-1] + .03)], .006, POL, 10)   # fuel rail
            for z in (zs[0] - .03, zs[-1] + .03):
                cyl(q, c + (s * .045, .343, z), c + (s * .045, .343, z - np.sign(z) * .014), .0085, metal((.10, .25, .80), .25), 6)   # anodised AN ends
            for z in zs:
                o = c + (s * .092, .333, z)
                cyl(q, o, o + (0, .030, 0), .025, MACH, 20, bevel=.002)      # throttle body
                cyl(q, o + (s * .028, .015, 0), o + (s * .040, .015, 0), .006, STEEL, 8)   # its spindle end
                # the flared trumpet: satin outside, a dull rolled lip, and its bore running down into a dark throat
                # (a flat polished top read as a white ring from above)
                lathe(q, [(.022, 0), (.022, .030), (.026, .050), (.033, .060), (.035, .066)], o + (0, .030, 0), (0, 1, 0), TRUMP, 28)
                lathe(q, [(.035, .066), (.034, .069), (.030, .070), (.027, .068)], o + (0, .030, 0), (0, 1, 0), LIP, 28)
                lathe(q, [(.027, .068), (.023, .058), (.019, .040), (.018, .010)], o + (0, .030, 0), (0, 1, 0), BORE, 24)
                cyl(q, o + (0, .036, 0), o + (0, .040, 0), .0185, THROAT, 20)      # the throttle plate deep inside
                cyl(q, o + (-s * .040, .010, 0), o + (-s * .048, .028, .010), .004, metal((.60, .55, .40), .3), 6)   # injector
            tube(q, [c + (s * .092 + s * .032, .348, zs[0]), c + (s * .092 + s * .032, .348, zs[-1])], .004, STEEL, 8)   # linkage rod
        if not add(q):
            add(_lowered(q, -.03))
        return
    # the cover: carbon over the plenum, the maker's brushed plaque, cap screws round it, an accent pinstripe
    q = Part("q")
    box(q, c + (0, .335, 0), (.150, .028, hl * .84), CARB, None, .014)
    for s in (-1, 1):
        box(q, c + (s * .1515, .335, 0), (.0008, .012, hl * .80), acc, None, 0)      # pinstripe down each side
    # the maker's badge: a dark anodised plate with big raised polished letters (a pale plate with small dark ones read
    # as a missing texture from above the wing)
    pl = c + (0, .3635, hl * .22)
    box(q, pl, (.090, .0016, .036), metal((.09, .09, .10), .35), None, .005)
    box(q, pl + (0, .0006, 0), (.093, .0010, .039), MACH, None, .006)                 # its polished rim
    text(q, make, min(.034, .165 / (.65 * len(make))), pl + (0, .0017, .009), (-1, 0, 0), (0, 0, 1), POL, depth=.0012, bold=.06)
    text(q, {"v6": "V6", "v8": "V8", "v10": "V10", "v12": "V12", "w16": "W16"}[kind] + (" BITURBO" if spec.get("turbo", True) and kind == "v8" else ""),
         .016, pl + (0, .0017, -.020), (-1, 0, 0), (0, 0, 1), acc, depth=.0010, bold=.04)
    for x in (-.13, .13):
        for z in np.linspace(-hl * .78, hl * .78, max(3, n)):
            cyl(q, c + (x, .3625, z), c + (x, .3665, z), .0045, MACH, 10, bevel=.001)
    # polished runners from under the cover down to each head, one per cylinder
    for s in (-1, 1):
        for z in zs:
            tube(q, catmull([c + (s * .135, .320, z), c + (s * .165, .322, z), c + (s * .185, .300, z)], 4), .016, POL, 14)
        tube(q, [c + (s * .060, .366, -hl * .7), c + (s * .060, .366, hl * .7)], .006, POL, 10)   # fuel rail on top
        for z in (-hl * .7, hl * .7):
            cyl(q, c + (s * .060, .366, z), c + (s * .060, .366, z + np.sign(z) * .016), .009, metal((.75, .10, .08), .25), 6)
    if not add(q):
        add(_lowered(q, -.03))


def pushrods(shut, top, coil, bay0, bay1, placed):
    """vvslov's stand-in showed them, so the bay keeps them: inboard pushrod coil-overs lying across the rear
    subframe over the gearbox, red springs on gold-anodised dampers either side of a polished rocker, the pushrods
    running down and out to the uprights. Placed where it clears the body and everything already in the bay."""
    from dress import _spring
    from scipy.spatial import cKDTree
    GOLD_ = metal((.80, .58, .20), .30)
    RED_ = tone((.72, .06, .04))
    MACH = metal((.80, .80, .81), .18)
    others = cKDTree(placed)
    # where vvslov put them: the stand-in's own coil line, nudged up or along only as far as the new engine needs
    for dy in (0, .02, .04, .06, .08, .10, .13):
        for dz in (0, -.04, .04, -.08, .08, -.12):
            q = Part("q")
            o = np.array([0.0, coil[1] + dy, coil[2] + dz])
            cyl(q, o + (0, -.012, 0), o + (0, .012, 0), .034, MACH, 28, bevel=.003)         # the rocker's hub
            box(q, o + (0, .016, 0), (.050, .006, .020), MACH, None, .003)                  # its arms
            for s in (-1, 1):
                a, b = o + (s * .060, .0, 0), o + (s * .300, .0, 0)
                cyl(q, a, a + (s * .14, 0, 0), .017, GOLD_, 18, bevel=.002)                 # damper body
                cyl(q, a + (s * .14, 0, 0), b, .007, MACH, 12)                              # shaft
                _spring(q, a + (s * .03, 0, 0), b - (s * .02, 0, 0), .030, .0050, 7, RED_)
                for x in (a + (s * .03, 0, 0), b - (s * .02, 0, 0)):
                    cyl(q, x - (s * .004, 0, 0), x + (s * .004, 0, 0), .036, MACH, 20)    # spring seats
                cyl(q, b, b + (s * .02, 0, 0), .012, MACH, 12)
                tube(q, [b + (s * .02, 0, 0), b + (s * .07, -.16, .02)], .010, metal((.42, .42, .44), .38), 10)   # pushrod, down toward the upright
            P = np.concatenate([ch[0] for ch in q.ch])
            if os.environ.get("PUSHDBG"):
                print("  pushrods dz %.2f dy %.2f: top %.3f/%.3f body %.4f others %.4f z %.2f..%.2f bay %.2f..%.2f x %.2f/%.2f" % (
                    dz, dy, P[:, 1].max(), top, shut.kd.query(P)[0].min(), others.query(P)[0].min(), P[:, 2].min(), P[:, 2].max(), bay0[2], bay1[2], np.abs(P[:, 0]).max(), bay1[0]))
            if (P[:, 1].max() < top - .01 and shut.clear(P) and shut.covered(P) and others.query(P)[0].min() > .003
                    and np.all(P[:, 2] > bay0[2]) and np.all(P[:, 2] < bay1[2]) and np.all(np.abs(P[:, 0]) < bay1[0])):
                return q
    return None


def sample_tris(P, T, step=.02):
    """Points over triangles (corners, centres and a grid on the big ones), so clearance checks see large flat faces
    (a side wall made of two long triangles has no corners near the middle of the bay)."""
    A, B, Cc = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    out = [P[np.unique(T.ravel())], (A + B + Cc) / 3]
    L = np.maximum(np.linalg.norm(B - A, axis=1), np.maximum(np.linalg.norm(Cc - A, axis=1), np.linalg.norm(Cc - B, axis=1)))
    for n in (2, 4, 8, 16, 32):
        sel = (L > step * n / 2) & (L <= step * n) if n < 32 else L > step * 16
        if not sel.any():
            continue
        u, v = np.meshgrid(np.linspace(0, 1, n + 1), np.linspace(0, 1, n + 1))
        k = (u + v) <= 1
        u, v = u[k], v[k]
        a, b, c = A[sel], B[sel], Cc[sel]
        out.append((a[:, None] + (b - a)[:, None] * u[None, :, None] + (c - a)[:, None] * v[None, :, None]).reshape(-1, 3))
    return np.concatenate(out)


class Shut:
    """The bay with its lid shut: the body and the engine lid (the pack's trunk piece, in its closed place) as dense
    points. clear(Q) = nothing within r; covered(Q) = every point has body or lid over it (so nothing shows through
    or lies on top of the bodywork outside the opening)."""

    def __init__(self, pts):
        from scipy.spatial import cKDTree
        self.p = pts
        self.kd = cKDTree(pts)
        self.kd2 = cKDTree(pts[:, [0, 2]])

    def clear(self, Q, r=.004):
        return self.kd.query(Q)[0].min() > r

    def covered(self, Q, n=400):
        Q = Q[:: max(1, len(Q) // n)]
        for q, ids in zip(Q, self.kd2.query_ball_point(Q[:, [0, 2]], .03)):
            y = self.p[ids, 1]
            if not np.any((y > q[1] + .004) & (y < q[1] + .9)):
                return False
        return True


def _wall_lamps(P, T, M, b0, b1):
    """Light strips (lamp material) on the bay's side walls, which the bay kit must leave in view."""
    t = T[M[T[:, 0]] == 14]
    Q = P[np.unique(t.ravel())] if len(t) else np.zeros((0, 3))
    s = (Q[:, 2] > b0[2]) & (Q[:, 2] < b1[2]) & (np.abs(Q[:, 0]) > .30) & (Q[:, 1] > b0[1]) & (Q[:, 1] < b1[1])
    return Q[s]


def _lowered(q, dy):
    r = Part("q")
    r.ch = [(p + (0, dy, 0), n_, c_, m_, u_, t_) for (p, n_, c_, m_, u_, t_) in q.ch]
    return r


def brace_look(slug):
    """The strut brace's bar and end plates, and whether the bar is flat, by make: vvslov's painted cover colour where
    he painted the stand-in's cam covers; else Falke burnt titanium, Lancet carbon on polished ends, Serafino polished
    alloy on the car's accent ends, Valdoro gold anodised, Vargr black powder coat on polished ends (flat), Minato
    gunmetal on accent ends, Halcyon brushed alloy on black ends, Sovrano chrome on black ends (flat), Redfield the
    accent anodised."""
    if slug in STANDIN_ACCENT:
        c = tone(STANDIN_ACCENT[slug])
        return c, c, False
    acc = metal(accent_of(slug), .30)
    POL, BLACK = metal((.86, .86, .87), .10), metal((.05, .05, .055), .45)
    looks = {
        "falke": (metal((.52, .45, .42), .22), metal((.52, .45, .42), .22), False),
        "lancet": (CARB, POL, False),
        "serafino": (POL, acc, False),
        "valdoro": (metal((.80, .60, .22), .25), metal((.80, .60, .22), .25), False),
        "vargr": (metal((.04, .04, .045), .55), POL, True),
        "minato": (metal((.30, .31, .33), .30), acc, False),
        "halcyon": (metal((.70, .70, .71), .32), BLACK, False),
        "sovrano": (metal((.92, .92, .93), .05), BLACK, True),
    }
    return looks.get(slug.split("-")[0], (acc, acc, False))


def strut_brace(slug, shut, bay0, bay1, axle_z, top):
    """An anodised strut brace across the bay over the rear axle (accent colour), between the bay's own side walls:
    each end plate bolted flat to its wall, the bar clear of everything and under the lid when it is shut. None where
    the bay has no walls at that height (the bar would lie on the bodywork) or no room."""
    # powder-coated in vvslov's cover colour where he painted them (an anodised orange read red beside orange covers);
    # elsewhere each make's own finish (one accent-red bar on every car read as one kit)
    acc, ends, flat = brace_look(slug)
    BOLT = metal((.80, .80, .81), .18)
    for dy in (-.05, -.08, -.11, -.14, -.17):
        for dz in (0, .06, -.06, .12, -.12):
            y, z = top + dy, axle_z + .04 + dz
            walls = []
            for sgn in (-1, 1):
                xs = np.arange(.18, bay1[0] + .08, .006)
                hit = [x for x in xs if shut.kd.query((sgn * x, y, z))[0] < .010]
                walls.append(hit[0] if hit else None)
            if None in walls:
                continue
            q = Part("q")
            xl, xr = walls[0] - .012, walls[1] - .012
            if flat:   # a machined flat bar, on its edge
                box(q, (0, y, z), ((xr + xl) / 2 - .010, .022, .008), acc, None, .004)
            else:
                cyl(q, (-xl + .010, y, z), (xr - .010, y, z), .016, acc, 20, bevel=.003)
            for sgn, x in ((-1, xl), (1, xr)):
                box(q, (sgn * (x - .004), y, z), (.004, .040, .045), ends, None, .003)      # end plate on the wall
                for by in (-.025, .025):
                    for bz in (-.025, .025):
                        cyl(q, (sgn * (x - .008), y + by, z + bz), (sgn * (x - .014), y + by, z + bz), .005, BOLT, 8)
            P = np.concatenate([ch[0] for ch in q.ch])
            if shut.clear(P, .002) and shut.covered(P) and P[:, 2].min() > bay0[2]:
                return q
    return None


def flat6(c, yr, n=3):
    """An air-cooled flat-six (the mid-1980s kind) at c, the crank's middle, +Z forward (n cylinders a side:
    6 makes the 1970 flat-twelve): a split alloy crankcase,
    three finned barrels a side under black cooling tin, finned heads with cast rocker covers at the outer ends,
    a big horizontal fan in its shroud on top, an intake plenum with six runners down to the heads, a distributor
    with its leads, the alternator belt and the exhaust headers dropping from under each head into the heat boxes."""
    p = Part("engine")
    c = np.asarray(c, float)
    CASE = metal((.62, .61, .58), .42)      # cast magnesium-alloy, dull
    FIN = metal((.40, .40, .41), .40)       # barrels: cast iron finned, grey
    HEADM = metal((.55, .54, .52), .40)
    TIN = tone((.035, .035, .037))
    pt, hl = .108, .108 * n / 2 + .02
    # crankcase: two halves bolted along the centre line, its ribs and the joint's bolts
    box(p, c + (0, -.02, 0), (.10, .13, hl), CASE, None, .02)
    box(p, c + (0, -.02, 0), (.102, .004, hl - .01), metal((.50, .49, .47), .45))
    for z in np.linspace(-hl + .03, hl - .03, 2 * n + 1):
        for yy in (.07, -.10):
            cyl(p, c + (-.11, yy, z), c + (.11, yy, z), .006, STEEL, 8)
    box(p, c + (0, -.17, 0), (.09, .03, hl - .02), metal((.30, .30, .31), .5), None, .01)   # the sump plate
    # cylinders: staggered by half a bore side to side
    for s in (-1, 1):
        for i in range(n):
            z = -hl + .02 + pt * (i + .5) + (pt * .25 * s)
            a = c + (s * .10, 0, z)
            for f in range(9):   # cooling fins: thin discs on the barrel
                x0 = .11 + f * .016
                cyl(p, c + (s * x0, 0, z), c + (s * (x0 + .006), 0, z), .050, FIN, 20)
            cyl(p, a, c + (s * .26, 0, z), .040, FIN, 20)
            # the head: finned block at the barrel's outer end
            hc = c + (s * .30, 0, z)
            box(p, hc, (.04, .060, .050), HEADM, None, .008)
            for f in range(5):
                box(p, hc + (0, .062 + f * .0, 0) + (0, 0, 0), (.036, .003, .047), HEADM)
                box(p, hc + (0, -.040 + f * .02, 0), (.043, .002, .049), HEADM)
            # spark plug + lead on top of each head (pre-1990: a distributor feeds them)
            cyl(p, hc + (-s * .02, .06, .02), hc + (-s * .02, .085, .02), .009, WHT, 10)
        # rocker covers run the length of each bank at the heads' outer ends
        rc = c + (s * .355, 0, 0)
        box(p, rc, (.022, .055, hl - .02), CASE, None, .012)
        for z in np.linspace(-hl + .04, hl - .04, 4):
            cyl(p, rc + (s * .022, .035, z), rc + (s * .030, .035, z), .006, STEEL, 8)
            cyl(p, rc + (s * .022, -.035, z), rc + (s * .030, -.035, z), .006, STEEL, 8)
        # cooling tin over the barrels (black pressed steel), its edges rolled
        box(p, c + (s * .20, .085, 0), (.10, .008, hl + .01), TIN, None, .004)
        box(p, c + (s * .295, .055, 0), (.008, .035, hl + .01), TIN, None, .003)
        # exhaust: a header from under each head down and back into the heat box
        for i in range(n):
            z = -hl + .02 + pt * (i + .5) + (pt * .25 * s)
            hc = c + (s * .30, -.06, z)
            tube(p, catmull([hc, hc + (0, -.06, 0), hc + (-s * .04, -.13, -.03), c + (s * .22, -.20, -hl - .02 + i * .01)], 6), .019, metal((.36, .30, .26), .55), 10)
        cyl(p, c + (s * .22, -.20, hl * .6), c + (s * .22, -.20, -hl - .06), .045, metal((.33, .29, .25), .6), 16, bevel=.01)   # heat exchanger
    # the fan: a big horizontal fan in a shroud on top, with the alternator in its hub and the belt down to the crank
    fc = c + (0, .23, .02)
    lathe(p, [(.0, -.06), (.17, -.06), (.185, -.04), (.19, .03), (.17, .05), (.0, .05)], fc, (0, 1, 0), TIN, 40)
    torus(p, fc + (0, .052, 0), (0, 1, 0), .155, .008, metal((.08, .08, .085), .5), 40, 8)
    lathe(p, [(.0, .05), (.07, .05), (.075, .09), (.0, .10)], fc, (0, 1, 0), metal((.52, .52, .54), .35), 28)   # alternator housing
    for a in np.radians(np.arange(0, 360, 30)):
        d = np.array([np.cos(a), 0, np.sin(a)])
        box(p, fc + d * .12 + (0, .056, 0), (.04, .003, .010), metal((.10, .10, .11), .4),
            np.c_[d, (0, 1, 0), np.cross(d, (0, 1, 0))], .001)   # the fan's vanes seen through the guard
    # belt from the alternator pulley down the front to the crank pulley
    tube(p, catmull([c + (.05, .23, hl + .04), c + (.06, .05, hl + .05), c + (.04, -.06, hl + .05)], 6), .006, BLK, 8)
    lathe(p, [(.0, 0), (.075, 0), (.075, .02), (.0, .02)], c + (0, -.04, hl + .03), (0, 0, 1), metal((.25, .25, .26), .4), 28)
    # intake: a log plenum along each bank beside the fan, its throttle body at the front, three short runners
    # down to that bank's heads
    for s in (-1, 1):
        pl = c + (s * .215, .20, 0)
        cyl(p, pl + (0, 0, -hl + .01), pl + (0, 0, hl - .01), .030, CASE, 18, bevel=.008)
        cyl(p, pl + (0, 0, hl - .01), pl + (0, .01, hl + .07), .028, metal((.10, .10, .11), .4), 16)   # throttle body
        torus(p, pl + (0, .005, hl + .07), (0, 0, 1), .028, .005, BLK, 18, 6)
        for i in range(n):
            z = -hl + .02 + pt * (i + .5) + (pt * .25 * s)
            tube(p, catmull([c + (s * .215, .18, z), c + (s * .26, .14, z), c + (s * .29, .09, z), c + (s * .30, .065, z)], 6), .016, CASE, 10)
    # distributor with its cap and leads out to the plugs
    dc = c + (.05, .20, -hl + .03)
    cyl(p, dc, dc + (0, .07, 0), .030, DARK, 16)
    lathe(p, [(.0, .07), (.038, .07), (.034, .10), (.0, .105)], dc, (0, 1, 0), tone((.09, .09, .10)), 20)
    for s in (-1, 1):
        for i in range(n):
            z = -hl + .02 + pt * (i + .5) + (pt * .25 * s)
            hc = c + (s * .28, .085, z + .02)
            tube(p, catmull([dc + (s * .02, .09, 0), dc + (s * .10, .12, (z - dc[2]) * .5), hc + (0, .04, 0), hc], 6), .0035, BLK, 6)
    box(p, c + (-.12, .14, hl - .02), (.03, .025, .04), DARK, None, .006)   # coil
    cyl(p, c + (.12, .12, hl - .03), c + (.12, .19, hl - .03), .022, BLK, 14)   # oil filler + cap
    p.ncore = len(p.ch)
    return p


def read_points(path):
    """The .parts file's wheels, axles, tyres and named points."""
    d = {"point": {}, "wheel": {}}
    for ln in open(path):
        w = ln.split()
        if not w or w[0].startswith("#"):
            continue
        if w[0] in ("point", "wheel"):
            d[w[0]][w[1]] = np.array([float(x) for x in w[2:5]])
        elif w[0] in ("axles", "tyre", "tyre_rear", "size"):
            d[w[0]] = [float(x) for x in w[1:]]
    return d


def find_standin(P, C, T, lab, k):
    """The stand-in's two red coils: red pieces about .19 x .10 x .09 m, mirrored across the centre line, behind the
    seats. Returns their centre (x 0) or None."""
    order = np.argsort(lab)
    b = np.searchsorted(lab[order], np.arange(k + 1))
    coils = []
    for i in range(k):
        idx = order[b[i]:b[i + 1]]
        if not len(idx):
            continue
        c = C[T[idx[0], 0]]
        if not (c[0] > .5 and c[1] < .25 and c[2] < .25):
            continue
        Q = P[T[idx].ravel()]
        lo, hi = Q.min(0), Q.max(0)
        ext = hi - lo
        if abs(ext[0] - .19) < .04 and abs(ext[1] - .10) < .03 and abs(ext[2] - .09) < .03 and hi[2] < -.3 and .05 < abs((lo[0] + hi[0]) / 2) < .30:
            coils.append((lo + hi) / 2)
    L = [q for q in coils if q[0] > 0]
    R = [q for q in coils if q[0] < 0]
    for a in L:
        for r in R:
            if abs(a[0] + r[0]) < .01 and abs(a[1] - r[1]) < .01 and abs(a[2] - r[2]) < .01:
                return (a + r) / 2
    return None


def rebay(slug, src, dst, parts_path, ao=True):
    spec = SPECS[slug]
    pts = read_points(parts_path)
    m = pack.read(src)
    P, N, C, M, U, T = m["body"]
    lab, k = _comps(P, T)
    coil = find_standin(P, C, T, lab, k)
    if coil is None:
        raise SystemExit("no stand-in engine found in " + src)
    # the box the stand-in fills, placed from its coils (measured on the Falke One, where it was fitted by hand)
    cz, top = coil[2], coil[1] + .05   # (Falke One: coils' centre y .72, z -1.385)
    half = min(.65, abs(pts["wheel"]["RL"][0]) - .14)
    # (and never past the tail: the Lancet R's stand-in sits so far back that the box took its plate, diffuser mesh and
    # pipes; the Falke One's tail is .27 behind the box)
    b0, b1 = np.array([-half, .10, max(cz - .715, float(P[:, 2].min()) + .27)]), np.array([half, top + .18, cz + .885])
    order = np.argsort(lab)
    bounds = np.searchsorted(lab[order], np.arange(k + 1))
    drop = np.zeros(len(T), bool)
    n = 0
    dropped = []
    ccands = []
    for i in range(k):
        idx = order[bounds[i]:bounds[i + 1]]
        if not len(idx):
            continue
        Q = P[T[idx].ravel()]
        a, b = Q.min(0), Q.max(0)
        ext = b - a
        c0 = C[T[idx[0], 0]]
        sheet = np.sort(ext)[1] > .3 and ext.min() < .02          # the bay's walls and lids stay
        # the bay's light strips and vvslov's coloured accents stay (a lime strip has red in it too)
        # (but not the stand-in's own red coils and gold-anodised bits)
        standin_red = c0[0] > .5 and c0[1] < .25 and c0[2] < .25
        glow = M[T[idx[0], 0]] == 14 or (c0.max() > .6 and c0.max() - c0.min() > .45 and not standin_red and c0[1] > .8 * c0[0])
        floor = (ext[0] > 1.0 and ext[2] > 1.0) or (c0.max() < .15 and ext[2] > .4 and a[2] < b0[2] + .55)   # tray, diffuser fins
        tail = np.all(a >= (-half, .10, b0[2] - .10)) and np.all(b <= (half, top - .02, b1[2])) and c0.max() > .4   # its grey tail pipes
        if np.all(a >= b0) and np.all(b <= b1) and M[T[idx[0], 0]] != 14:
            ccands.append((ext.max(), c0))
        if (tail or (np.all(a >= b0) and np.all(b <= b1))) and not sheet and not glow and not floor:
            drop[idx] = True
            n += 1
            dropped.append((idx, a, b, c0, standin_red))
            if os.environ.get("DROPDBG"):
                print("  dropped %5d tris mat %2d col %s  x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f" % (len(idx), M[T[idx[0], 0]], c0.round(2), a[0], b[0], a[1], b[1], a[2], b[2]))
            if os.environ.get("REBAYDBG") and (a[2] < b0[2] or tail):
                print("  drop", "tail" if tail else "box", len(idx), a.round(2), b.round(2), c0.round(2))
    print("stand-in: coils at", coil.round(3), "removed", n, "pieces,", int(drop.sum()), "triangles")
    # vvslov coloured some stand-ins' cam covers to match the car (the Umbra's orange): long saturated pieces in the bay,
    # not the short red coils or the gold dampers
    best, longest = None, .30
    for L_, c0 in ccands:
        gold = c0[0] > .7 and .5 < c0[1] < .78 and c0[2] < .35
        if c0[:3].max() - c0[:3].min() > .50 and not gold and L_ > longest:   # (the shared copper pipes are .47)
            best, longest = c0, L_
    if best is not None:
        STANDIN_ACCENT[slug] = tuple(np.asarray(best[:3], float) * min(1.5, .85 / max(best[:3])))
        print("stand-in cam cover colour", np.round(STANDIN_ACCENT[slug], 2))
    keep = ~drop
    ep = pts["point"].get("engine", np.array([0, .34, cz + .38]))
    ey, ez = float(ep[1]) + .06, float(cz + .335)
    kind = spec["kind"]
    if kind in ("flat6", "flat12"):
        E = flat6((0, ey, ez), spec["yr"], 6 if kind == "flat12" else 3)
    else:
        # cam covers: open-trumpet engines wear crinkle paint in the car's accent colour, the covered modern ones bare cast
        # alloy beside their carbon centre cover (all black read as a dark hole from above), older ones their own
        itb = not spec.get("turbo", True) and kind in ("v10", "v12") and spec["yr"] >= 1990
        # (where vvslov painted the stand-in's whole cam covers, the new ones are painted the same, as he did)
        cam = (tone(STANDIN_ACCENT[slug]) if slug in STANDIN_ACCENT else metal(accent_of(slug), .55) if itb else metal((.62, .62, .60), .36) if spec["cover"] is not None and spec["yr"] >= 1990
               else spec["cover"] or metal((.42, .42, .44), .4))
        E = engine(kind, (0, ey, ez), True, cov=cam,
                   block=metal(spec["block"], .45), yr=spec["yr"], gb=metal((.30, .30, .32), .45))
    gi = [i for i, ch in enumerate(E.ch[:getattr(E, "ncore", len(E.ch))]) if ch[0][:, 2].min() < ez - .5 and ch[0][:, 0].max() > .15]
    E.ch = [ch for i, ch in enumerate(E.ch) if i not in gi]
    EP = np.concatenate([ch[0] for ch in E.ch])
    rest = P[np.unique(T[keep].ravel())]
    obst = rest[(rest[:, 2] < b1[2] + .05) & (rest[:, 2] > b0[2] - .3) & (np.abs(rest[:, 0]) < half + .2)]
    from scipy.spatial import cKDTree
    kd = cKDTree(obst)
    d, _ = kd.query(EP)
    print("engine clear of the body by", d.min().round(4))
    # the bay as it is with the lid shut: kept body faces and the engine lid (the trunk piece) as dense points
    near = lambda Q: (Q[:, 2] < b1[2] + .10) & (Q[:, 2] > b0[2] - .35) & (np.abs(Q[:, 0]) < half + .25)
    Tk = T[keep]
    Tk = Tk[near(P[Tk].mean(1))]
    sp = [sample_tris(P, Tk)]
    for lid in ["trunk", "hood"] + [k_ for k_ in m if k_.startswith("glass")]:   # (an engine window over the bay covers it too)
        if lid in m:
            Lq = m[lid]
            Lt = Lq[5][near(Lq[0][Lq[5]].mean(1))]
            if len(Lt):
                sp.append(sample_tris(Lq[0], Lt))
    sp = np.concatenate(sp)
    shut = Shut(sp[near(sp)])
    n0 = len(E.ch)
    dress_engine(E, slug, spec, (0, ey, ez), shut, b1[1])
    print("engine dressing pieces", len(E.ch) - n0)
    EP = np.concatenate([ch[0] for ch in E.ch])
    zs = np.arange(b1[2] - .10, b0[2] - .10, -.05)
    fy = []
    for z in zs:
        q = obst[(np.abs(obst[:, 2] - z) < .03) & (np.abs(obst[:, 0]) < .45)][:, 1]
        q = q[q < q.min() + .08] if len(q) else np.array([.10])
        fy.append(q.max())
    # the engine's half length, as parts.engine builds it (pitch .108; the W16's is .085 over 8 a bank)
    hl = {"v6": .182, "v8": .236, "v10": .29, "v12": .344, "w16": .36, "i4": .236, "i6": .344, "flat6": .182, "flat12": .344, "ev": .20}[kind]
    import midbay
    # the engine's half length, as parts.engine builds it (pitch .108; the W16's is .085 over 8 a bank)
    hl = {"v6": .182, "v8": .236, "v10": .29, "v12": .344, "w16": .36, "i4": .236, "i6": .344, "flat6": .182, "flat12": .344, "ev": .20}[kind]
    wl = pts["wheel"]["RL"]
    tr = pts.get("tyre_rear", pts["tyre"])
    tips = [tuple(v) for kk, v in sorted(pts["point"].items()) if kk.startswith("exhaust_tip")]
    bay0, bay1 = b0 + (0, -.01, -.08), b1
    Mb = midbay.midbay((0, ey, ez), hl, spec["yr"], obst, bay0, bay1, pts["axles"][1], (wl[0], wl[1], tr[0], tr[1]),
                       tips, (list(zs), list(fy)), EP, hybrid=spec["hybrid"], turbo=spec.get("turbo", True), electric=kind == "ev",
                       lamps=_wall_lamps(P, T[keep], M, b0, b1))
    print("bay kit triangles", Mb.tris())
    mb0 = len(E.ch)
    E.ch += Mb.ch
    mb1 = len(E.ch)
    sb = strut_brace(slug, shut, bay0, bay1, pts["axles"][1], b1[1])
    if sb is not None:
        E.ch += sb.ch
    print("strut brace", "in" if sb is not None else "doesn't fit")
    # vvslov's own bay pieces around the stand-in (tube frame, fluid bottle, side boxes, strips) come back wherever the
    # new engine and its dressing leave them room; a bay-kit piece in the way of one gives way to it; the stand-in itself (its red coils, gold dampers) stays out
    from scipy.spatial import cKDTree
    samp = [sample_tris(ch[0], ch[5]) for ch in E.ch]
    kdE = cKDTree(np.concatenate(samp))
    owner_of = np.repeat(np.arange(len(E.ch)), [len(q_) for q_ in samp])
    gone = set()
    back = 0
    restored = np.zeros(len(T), bool)
    for idx, a, b, c0, red in dropped:
        gold = c0[0] > .7 and .5 < c0[1] < .78 and c0[2] < .35
        mid = (a + b) / 2
        over = abs(mid[0]) < .24 and ez - hl - .08 < mid[2] < ez + hl + .08    # over the engine: the stand-in's own slab and filter
        if red or gold or over:
            continue
        Q = sample_tris(P, T[idx])
        dq, iq = kdE.query(Q)
        if dq.min() <= .005:
            hit = set(owner_of[iq[dq <= .005]].tolist())
            if all(mb0 <= h < mb1 for h in hit) and len(hit) <= 3 and len(idx) >= 150:
                gone |= hit
                dq = np.ones(1)
        if os.environ.get("RESTDBG") and dq.min() <= .005 and len(idx) > 150:
            owner = owner_of[iq[np.argmin(dq)]]
            print("  not back: %d tris col %s at %s..%s, hits kit piece %d (%s)" % (len(idx), c0.round(2), a.round(2), b.round(2), owner, E.ch[owner][2][0].round(2)))
        if dq.min() <= .005 and (b - a).max() < .25 and len(idx) >= 100:
            # a small piece (a fluid bottle, a box) where the new engine now sits: moved the least distance clear of it,
            # still clear of the body and under the shut lid
            vi = np.unique(T[idx].ravel())
            for off in ((0, .03, 0), (0, .06, 0), (.04, 0, 0), (-.04, 0, 0), (0, 0, .05), (0, 0, -.05), (.04, .04, 0), (-.04, .04, 0),
                        (0, .04, .05), (0, .04, -.05), (.08, 0, 0), (-.08, 0, 0), (0, .09, 0)):
                o = np.array(off, float) * (np.sign(mid[0]) if off[0] else 1, 1, 1)
                Qo = Q + o
                if kdE.query(Qo)[0].min() > .005 and shut.clear(Qo, .003) and shut.covered(Qo):
                    P[vi] += o
                    dq = np.ones(1)
                    break
        if dq.min() > .005:
            keep[idx] = True
            restored[idx] = True
            back += 1
    E.ch = [ch for i, ch in enumerate(E.ch) if i not in gone]
    print("vvslov's bay pieces kept around the new engine:", back, "of", len(dropped), "; bay-kit pieces given way:", len(gone))
    if kind != "ev":
        pr = pushrods(shut, b1[1], coil, bay0, bay1, np.concatenate([ch[0] for ch in E.ch] + [sample_tris(P, T[restored]) if restored.any() else np.zeros((0, 3))]))
        if pr is not None:
            E.ch += pr.ch
        print("pushrod coil-overs", "in" if pr is not None else "don't fit")
    # and with the lid shut nothing of the new kit may come through it or lie on the bodywork
    # (nor reach back to the tail, where a silencer box showed under the Seraph's bumper)
    ncore = getattr(E, "ncore", 0)
    zt = float(P[np.unique(T[keep].ravel()), 2].min())
    bad = [i for i, ch in enumerate(E.ch) if i >= ncore and not (shut.clear(ch[0], .001) and shut.covered(ch[0]) and ch[0][:, 2].min() > zt + .10)]
    badc = [i for i, ch in enumerate(E.ch) if i < ncore and not shut.covered(ch[0])]
    print("lid-shut check: kit pieces out", len(bad), "; engine pieces showing", len(badc))
    E.ch = [ch for i, ch in enumerate(E.ch) if i not in set(bad)]
    if os.environ.get("WHITEDBG"):
        for i, ch in enumerate(E.ch):
            cc = ch[2].mean(0)
            if cc[:3].min() > .6 and np.abs(ch[0][:, 0]).max() < .12:
                print("  pale piece", i, "of core" if i < ncore else "kit", len(ch[5]), ch[0].min(0).round(3), ch[0].max(0).round(3), cc.round(2), np.unique(ch[3]))
    if os.environ.get("TAILDBG"):
        zt = float(P[np.unique(T[keep].ravel()), 2].min())
        for i, ch in enumerate(E.ch):
            if ch[0][:, 2].min() < zt + .25:
                print("  tail piece", i, len(ch[5]), "z %.3f..%.3f y %.3f..%.3f x %.2f col %s (body tail %.3f)" % (
                    ch[0][:, 2].min(), ch[0][:, 2].max(), ch[0][:, 1].min(), ch[0][:, 1].max(), np.abs(ch[0][:, 0]).max(), ch[2][0].round(2), zt))
    Lp = midbay.bay_liners(P, T[keep], bay0, bay1, np.concatenate([EP] + [ch[0] for ch in Mb.ch]), (list(zs), list(fy)))
    print("liner triangles", Lp.tris())
    E.ch += Lp.ch
    body = Part("body")
    body.ch = [(P, N, C, M, U, T[keep])]
    if ao:
        import bpy
        for o in list(bpy.data.objects):
            bpy.data.objects.remove(o)
        E = pack.shade(E, pack.bake({"e": E}, 32, .30, others=[body])["e"])
    # inside the car: no road mud on the bay (uv.y -1, as convert.mark_inside does for plain and metal surfaces)
    E.ch = [(p, n_, c, mm, np.where(((mm == 0) | (mm == 12))[:, None] & (u[:, 1:2] > -.5), np.c_[u[:, 0], -np.ones(len(u))], u), t)
            for (p, n_, c, mm, u, t) in E.ch]
    body.ch += E.ch
    parts = {kk: (body if kk == "body" else _as_part(kk, v)) for kk, v in m.items()}
    pack.write(dst, parts)
    print("wrote", dst, "engine", kind, "triangles", sum(len(ch[5]) for ch in E.ch))


def _as_part(name, arrays):
    q = Part(name)
    q.ch = [arrays]
    return q


if __name__ == "__main__":
    av = sys.argv[1:]
    if "--parts" in av:
        i = av.index("--parts"); av = av[:i] + av[i + 2:]
    args = [a for a in av if not a.startswith("--")]
    slug, src, dst = args[:3]
    pp = sys.argv[sys.argv.index("--parts") + 1] if "--parts" in sys.argv else os.path.join(os.path.dirname(os.path.abspath(src)), slug + ".parts")
    rebay(slug, src, dst, pp, ao="--noao" not in sys.argv)
