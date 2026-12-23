"""The edge pass: crisp shoulders, folded side creases, hood creases, flat glass and squared arches.
Cars that were round in their own day (1926-55, the Holloway coachbuilts, the old cab, the
wind-tunnel electric) are left out on purpose."""
import numpy as np
from kit import pch, sstep

SHARP = .72   # round 3: every listed car's shoulders and roof edges a further 28 % tighter

BOX = [(0, .950), (.10, .985), (.50, 1.0), (.82, .994), (1, .968)]
# soft: shoulder radius kept (fraction); sq: added to the plan corners; lines: [(points (d, y), depth, up, down)] folds down the side;
# hood: (half width, rise, slope) of the raised middle; arch: how square the arches are; glass: roof radius kept
E = {
    "lakefront-special": dict(soft=.42, sq=1.2, glass=.55, arch=2.7, hood=(.46, .016, .030), lines=[([(.25, .80), (1.6, .80), (3.2, .79), (5.3, .83)], .013, .10, .05)]),
    "gilt-coast": dict(soft=.45, sq=.9, glass=.6, arch=2.7, hood=(.50, .018, .028), lines=[([(.25, .775), (2.0, .75), (3.6, .73), (5.5, .80)], .015, .13, .05), ([(1.2, .42), (4.3, .42)], .008, .12, .05)]),
    "night-mayor": dict(soft=.45, sq=1.2, glass=.45, arch=2.9, tuck=BOX, hood=(.40, .018, .026), lines=[([(.15, .725), (2.0, .72), (3.3, .73), (5.3, .775)], .017, .16, .035), ([(1.3, .40), (4.0, .40)], .009, .18, .04)]),
    "hustle-street": dict(soft=.42, sq=1.0, glass=.5, arch=None, hood=(.42, .016, .024), lines=[([(.12, .72), (1.8, .72), (2.9, .73), (4.75, .79)], .016, .14, .035)]),
    "lincoln-ghost": dict(soft=.60, sq=1.5, glass=.55, arch=3.0, tuck=BOX, hood=(.30, .020, .022), lines=[([(.12, .50), (5.5, .52)], .008, .30, .05)]),
    "fireball": dict(soft=.42, sq=1.0, glass=.5, arch=2.5, hood=(.44, .017, .026), lines=[([(.55, .57), (1.5, .71), (3.2, .72), (5.4, .775)], .017, .15, .035)]),
    "ironside": dict(soft=.60, sq=1.5, glass=.55, arch=3.0, tuck=BOX, hood=(.44, .016, .022), lines=[([(.12, .735), (4.8, .755)], .011, .22, .03), ([(1.3, .36), (3.6, .36)], .008, .13, .03)]),
    "south-shoar": dict(soft=.60, sq=1.5, glass=.55, arch=2.6, tuck=BOX, hood=(.36, .013, .020), lines=[([(.12, .715), (4.55, .74)], .010, .13, .028)]),
    "corner-kid": dict(soft=.38, sq=1.0, glass=.48, arch=2.5, tuck=BOX, hood=(.40, .013, .022), lines=[([(.3, .665), (1.3, .72), (3.9, .775)], .013, .12, .030), ([(1.1, .33), (3.0, .33)], .011, .16, .03)]),
    "last-run": dict(soft=.45, sq=.7, glass=.6, arch=2.4, hood=(.36, .014, .026), lines=[([(.4, .72), (1.4, .775), (4.2, .825)], .012, .12, .030)]),
    "pemberton-bespoke": dict(soft=.32, sq=.6, glass=.42, arch=2.3, hood=(.26, .024, .020), lines=[([(.35, .56), (1.0, .70), (1.8, .585), (2.6, .56), (3.4, .72), (4.75, .745)], .026, .11, .022), ([(1.55, .30), (2.4, .36), (3.05, .48)], .020, .15, .025)]),
    "millennial": dict(soft=.42, sq=1.2, glass=.45, arch=2.9, tuck=BOX, hood=(.44, .018, .022), lines=[([(.10, .655), (1.2, .715), (2.6, .765), (4.2, .845)], .017, .15, .030), ([(1.15, .30), (2.2, .33), (3.10, .42)], .014, .17, .03)]),
    "stockyard-bull": dict(soft=.55, sq=1.0, glass=.55, arch=2.8, tuck=BOX, hood=(.46, .018, .024), lines=[([(.2, .90), (5.1, .90)], .013, .10, .03), ([(1.4, .56), (5.1, .56)], .012, .18, .03)]),
    "snowbird": dict(soft=.55, sq=1.3, glass=.55, arch=3.0, tuck=BOX, hood=(.48, .018, .022), lines=[([(.2, 1.00), (4.6, 1.00)], .013, .10, .03), ([(1.3, .62), (4.6, .62)], .012, .20, .03)]),
    "riverboat": dict(soft=.60, sq=.4, glass=.7, arch=None, hood=(.20, .014, .024), lines=[([(.3, .86), (2.4, .80), (4.2, .90)], .012, .10, .03)]),
}


def apply(S):
    e = E.get(S["id"])
    if not e: return S
    b, g = S["body"], S.get("gh"); b["soft"] = b.get("soft", .03) * e["soft"] * SHARP; b["sq"] = tuple(q + e["sq"] for q in b["sq"]); b["pt"] = b.get("pt", 3.) + 1.0
    if "tuck" in e: b["tuck"] = e["tuck"]
    if g: g["soft"] = g.get("soft", .035) * e["glass"] * SHARP; g["bulge"] = .006; g["sq"] = tuple(q + .5 * e["sq"] for q in g.get("sq", (3.2, 3.))); g["rp"] = 3.2
    if e.get("arch"):
        for k in ("af", "ar"): a = S.setdefault(k, {}); a["p"] = max(e["arch"], a.get("p", 0))
    old = b.get("disp"); L2 = S["L"] / 2; ln = [(pch(*np.array(p, float).T), p[0][0], p[-1][0], a, u, dn) for p, a, u, dn in e["lines"]]
    def disp(x, y, z, A, c):
        d = L2 - z; o = old(x, y, z, A, c) if old else np.zeros(len(x)); side = np.clip((A[:, 0] - .86) / .14, 0, 1) * np.clip((2.14 - A[:, 0]) / .14, 0, 1) * (A[:, 1] < 1.0)
        for f, d0, d1, a, u, dn in ln:
            t = y - f(d); o = o + side * a * np.maximum(0, np.where(t > 0, 1 - t / u, 1 + t / dn)) * sstep(d0, d0 + .30, d) * (1 - sstep(d1 - .30, d1, d))
        return o
    b["disp"] = disp; bo = b.get("bump"); hw, r, sl = e["hood"]; dh = S.get("hood", {}).get("d", (.1, 1.5))
    b["bump"] = lambda x, z, c: (bo(x, z, c) if bo else 0) + r * np.clip((hw * (.78 + .22 * sstep(dh[0], dh[1], L2 - z)) - np.abs(x)) / sl, 0, 1) * sstep(dh[0], dh[0] + .30, L2 - z) * (1 - sstep(dh[1] - .10, dh[1] + .25, L2 - z))
    return S
