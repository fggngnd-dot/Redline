"""The three gaming tables: roulette, craps, blackjack.

Sizes. Craps: a 12 ft table, felt 28 in up, padded rail 40 in, 1.24 m between the
side walls (loaded_deck/src/TableDice.h throws its dice in exactly this box).
Roulette: felt 0.78, the double-zero layout reading from the player's side, wheel on
the left. Blackjack: seven places round a D. The wording follows this game's own
rules (DESIGN.md). Everything stands on bolted deck flanges: she rolls.
"""
import math

import numpy as np

from fk_art import Art, text_mesh
from fk_geo import R, S, T, arc, box, circle, dups, extrude, fillet, flat, lathe, place, rad, rrect, spread, sweep, tube
from fk_joinery import CHIP_R, ccw, chip_rack, deck_flange, drop_box, drop_slot, felt_top, inset, pad_profile, pedestal, rail_and_lip, rim, table_body
from fk_kit import meta, propset
from fk_surface import SURF, felt, printed_felt, surf
from fk_wheel import RED

GOLD, IVORY, INK_RED, INK_BLACK = "#d8b061", "#efe5cc", "#a3151c", "#0d0c0d"

# --- Roulette -----------------------------------------------------------------------

RT_Y, RT_W, RT_D, WHEEL_X, WHEEL_Z = 0.78, 2.70, 1.35, -0.80, -0.05
NX, NZ, CW, CH = -0.17, 0.335, 0.105, 0.115  # numbers: left edge, edge nearest the player, cell size


def roulette_outline():
    hx, hz = RT_W / 2, RT_D / 2
    pts = [(hx, -hz), (hx, hz), (-hx, hz), (-hx, -hz), (-0.30, -hz), (-0.16, -hz + 0.17), (0.96, -hz + 0.17), (1.10, -hz)]
    return ccw(fillet(pts, [0.12, 0.30, 0.30, 0.30, 0.14, 0.14, 0.14, 0.08], 8, closed=True))


def roulette_bets():
    b = {}
    for n in range(1, 37):
        c, r = (n - 1) // 3, (n - 1) % 3
        b[str(n)] = (NX + c * CW, NZ - (r + 1) * CH, NX + (c + 1) * CW, NZ - r * CH)
    b["0"] = (NX - 0.115, NZ - 1.5 * CH, NX, NZ)
    b["00"] = (NX - 0.115, NZ - 3 * CH, NX, NZ - 1.5 * CH)
    for k in range(3):
        b[f"column {k + 1}"] = (NX + 12 * CW, NZ - (k + 1) * CH, NX + 12 * CW + 0.10, NZ - k * CH)
        b[("1st 12", "2nd 12", "3rd 12")[k]] = (NX + 4 * k * CW, NZ, NX + 4 * (k + 1) * CW, NZ + 0.085)
    for k, nm in enumerate(("1 to 18", "even", "red", "black", "odd", "19 to 36")):
        b[nm] = (NX + 2 * k * CW, NZ + 0.085, NX + 2 * (k + 1) * CW, NZ + 0.17)
    return b


def art_roulette(cache):
    a = Art("felt_roulette", -1.30, -0.62, 1.30, 0.62, 6144)
    L = 0.0042
    for nm, (x0, z0, x1, z1) in roulette_bets().items():
        cx, cy = (x0 + x1) / 2, -(z0 + z1) / 2
        if nm in ("0", "00"):
            q = 0.028
            a.line([(x1, -z1), (x1, -z0), (x0 + q, -z0), (x0, cy), (x0 + q, -z1)], L, IVORY, closed=True)
            a.disc(cx + 0.008, cy, 0.030, "#0d6b3f", ry=0.042)
            a.text(nm, cx + 0.008, cy, 0.036, IVORY, "fat", rot=90, sx=0.9)
            continue
        a.frame(x0, -z1, x1, -z0, L, IVORY)
        if nm.isdigit():
            a.disc(cx, cy, 0.0385, INK_RED if int(nm) in RED else INK_BLACK, ry=0.0465)
            a.text(nm, cx, cy, 0.043, IVORY, "fat", sx=0.86 if len(nm) == 2 else 1.0)
        elif nm.startswith("column"):
            a.text("2 to 1", cx, cy, 0.024, IVORY, "deco", rot=90)
        elif nm in ("red", "black"):
            a.diamond(cx, cy, 0.150, 0.060, INK_RED if nm == "red" else INK_BLACK)
            a.line([(cx + 0.075, cy), (cx, cy + 0.030), (cx - 0.075, cy), (cx, cy - 0.030)], 0.0026, GOLD, closed=True)
        else:
            a.text(nm.upper() if nm in ("even", "odd") else nm, cx, cy, 0.031, IVORY, "deco")
    # The house's name along the dealer's side, between two running waves.
    a.text("Fathom Club", 0.47, 0.150, 0.066, GOLD, "script")
    for s in (-1, 1):
        for k in range(3):
            c = 0.47 + s * 0.45
            a.wave(c - 0.19, c + 0.19, 0.150 + (k - 1) * 0.017, 0.006, 0.076, 0.0032, GOLD, phase=0.17 * k)
        a.star(0.47 + s * 0.225, 0.150, 0.014, GOLD, 4, 0.3)
    a.text("S. S.  BELLWETHER", 0.47, 0.084, 0.013, GOLD, "deco", spacing=1.35)
    x0 = NX - 0.135
    a.line([(x0, -0.562), (1.232, -0.562), (1.232, 0.215), (x0, 0.215)], 0.0034, GOLD)
    a.line([(x0, -0.552), (1.222, -0.552), (1.222, 0.205), (x0, 0.205)], 0.0014, GOLD)
    a.ring(WHEEL_X, -WHEEL_Z, 0.478, 0.0034, GOLD, n=160)
    a.ring(WHEEL_X, -WHEEL_Z, 0.487, 0.0014, GOLD, n=160)
    a.render(cache)


SURF["felt_roulette"] = lambda n: printed_felt(n, "felt_roulette", "#0c474b", n.x, n.z * -1.0,
                                               n.ss(n.abs(n.z - 0.3), 0.35, 0.05) * n.ss(n.noise(n.P, 3.0, 3), 0.4, 0.7))


def build_roulette(cache):
    art_roulette(cache)
    o, y = roulette_outline(), RT_Y
    wood = [table_body(o, y, 0.10), rail_and_lip(o, y, (RT_W / 2 - 0.04, -0.52), (-RT_W / 2 + 0.05, -0.40), "leather_ox", 0.048)]
    wood += spread(pedestal(0.17, 0.24, y - 0.19), [T(-0.80, 0, -0.03), T(0.80, 0, -0.03)])
    # A brass foot rail for the players, on stanchions.
    wood += [tube([(-0.80, 0.16, 0.215), (-0.80, 0.16, 0.40), (0.80, 0.16, 0.40), (0.80, 0.16, 0.215)], 0.019, "brass", 16, smooth=0.09, step=0.2)]
    st = [lathe([(0.0245, -0.016), (0.0245, 0.016)], "brass", 20, dens=0.6).at(T(0, 0.16, 0.40) @ R("z", 90)), tube([(0, 0.16, 0.38), (0, 0.16, 0.34), (0, 0.015, 0.30)], 0.010, "brass", 10, smooth=0.04), deck_flange(0, 0.30)]
    wood += spread(st, [T(x, 0, 0) for x in (-0.40, 0.0, 0.40)])
    # A lacquered roundel for the wheel to stand on, and a brass bead round it.
    wood += [lathe([(0.452, y - 0.002), (0.452, y + 0.0004), (0.450, y + 0.0012), (0.0, y + 0.0012)], "mahog_x", 96, dens=0.6).at(T(WHEEL_X, 0, WHEEL_Z)),
             lathe([(0.459, y - 0.001), (0.459, y + 0.003), (0.4555, y + 0.0055), (0.452, y + 0.003), (0.452, y)], "brass", 96, dens=0.7).at(T(WHEEL_X, 0, WHEEL_Z))]
    wood += place(chip_rack(12, 0.20), T(0.47, y + 0.026, -0.335))
    wood += place(drop_slot(), T(0.98, y, -0.33), R("y", 90)) + place(drop_box(), T(0.98, y - 0.34, -0.33))
    meta("roulette_table", felt_y=y, wheel=[WHEEL_X, y + 0.0912, WHEEL_Z],
         chip_rack={"tubes": 12, "pitch": 0.0455, "along": "z", "center": [0.47, y + 0.027, -0.335], "length": 0.20, "tube_radius": CHIP_R},
         bets_x0z0x1z1={k: [round(q, 4) for q in v] for k, v in roulette_bets().items()})
    return flat(wood), [felt_top(inset(o, 0.075), y, "felt_roulette")]


@propset("roulette_table")
def _(cache):
    wood, cloth = build_roulette(cache)
    dolly = [lathe(fillet([(0.0, 0.0), (0.017, 0.0), (0.018, 0.002), (0.0165, 0.008), (0.0095, 0.018), (0.0075, 0.034), (0.0105, 0.042), (0.0125, 0.050), (0.0095, 0.058), (0, 0.061)], 0.002, 2), "brass_turned", 28)]
    meta("roulette_dolly", origin="bottom centre", about="the marker the dealer puts on the winning number")
    return {"roulette_table": wood, "roulette_dolly": dolly, "!": cloth}


@propset("roulette_felt")
def _(cache):
    wood, cloth = build_roulette(cache)
    return {"roulette_table": cloth, "!": wood}


# --- Craps ----------------------------------------------------------------------------

CR_Y, CR_L, CR_W, CR_H = 0.71, 3.50, 1.24, 0.26  # felt height; inside length, width, wall height
CRAPS_BETS = {}


def die(a, x, y, s, n, rot=0, face="#c4161c", pip="#f6efe0"):
    c, k = math.cos(rad(rot)), math.sin(rad(rot))
    a.poly([(x + p * c - q * k, y + p * k + q * c) for p, q in rrect(s, s, s * 0.18, 5)], face)
    d = s * 0.27
    spots = {1: [(0, 0)], 2: [(-1, 1), (1, -1)], 3: [(-1, 1), (0, 0), (1, -1)], 4: [(-1, 1), (1, 1), (-1, -1), (1, -1)], 5: [(-1, 1), (1, 1), (-1, -1), (1, -1), (0, 0)],
             6: [(-1, 1), (1, 1), (-1, 0), (1, 0), (-1, -1), (1, -1)]}[n]
    for p, q in spots:
        a.disc(x + (p * c - q * k) * d, y + (p * k + q * c) * d, s * 0.105, pip, n=20)


def craps_wing(a, s):
    """One dealer's end of the layout (s = 1 right, -1 left). y here is -z: the players
    stand at the bottom of the sheet, the box men at the top."""
    W, G, L = IVORY, GOLD, 0.0045
    x_in, x_dp, x_ps, x_out = 0.40, 1.43, 1.52, 1.655
    yp0, yp1, yd1, yf1, yc1, yn1 = -0.555, -0.425, -0.335, -0.135, 0.105, 0.440

    def rec(nm, xa, ya, xb, yb):
        CRAPS_BETS.setdefault(nm, []).append([round(min(xa, xb), 4), round(-yb, 4), round(max(xa, xb), 4), round(-ya, 4)])

    def cell(ya, yb):
        a.frame(min(s * x_in, s * x_dp), ya, max(s * x_in, s * x_dp), yb, L, W)

    def lane(y0, y1, xa, xb, r0, r1):
        """A lane that turns the corner and runs on up the end of the table."""
        outer = [(x_in, y0)] + arc(xb - r0, y0 + r0, r0, -90, 0, 10) + [(xb, yn1)]
        inner = [(xa, yn1)] + arc(xa - r1, y1 + r1, r1, 0, -90, 10) + [(x_in, y1)]
        a.line([(s * p, q) for p, q in outer + inner], L, W, closed=True)

    lane(yp0, yp1, x_ps, x_out, 0.165, 0.060)
    lane(yp1, yd1, x_dp, x_ps, 0.060, 0.030)
    mid, fx = s * (x_in + 1.45) / 2, s * (x_in + x_dp) / 2
    a.text("PASS LINE", mid, (yp0 + yp1) / 2, 0.066, INK_RED, "deco", spacing=1.25)
    a.text("PASS LINE", s * (x_ps + x_out) / 2, 0.06, 0.066, INK_RED, "deco", rot=90 * s, spacing=1.2)
    a.text("DON'T PASS BAR", mid - 0.09, (yp1 + yd1) / 2, 0.036, W, "deco", spacing=1.1)
    die(a, mid + 0.245, (yp1 + yd1) / 2, 0.040, 6, -8)
    die(a, mid + 0.295, (yp1 + yd1) / 2, 0.040, 6, 9)
    a.text("DON'T PASS BAR", s * (x_dp + x_ps) / 2, 0.02, 0.032, W, "deco", rot=90 * s)
    rec("pass", s * x_in, yp0, s * 1.45, yp1)
    rec("don't pass", s * x_in, yp1, s * 1.38, yd1)
    rec("odds", s * x_in, yp0 - 0.05, s * 1.45, yp0)
    # Field
    cell(yd1, yf1)
    a.text("FIELD", fx, yd1 + 0.045, 0.048, G, "deco", spacing=1.3)
    for k, t in enumerate(("3", "4", "9", "10", "11")):
        a.text(t, fx + (k - 2) * 0.115, yd1 + 0.142, 0.056, W, "fat")
        if k < 4:
            a.disc(fx + (k - 1.5) * 0.115, yd1 + 0.142, 0.0055, G, n=20)
    for t, off, sub in (("2", -0.42, "PAYS DOUBLE"), ("12", 0.42, "PAYS TRIPLE")):
        a.ring(fx + off, yd1 + 0.112, 0.056, 0.0035, G)
        a.text(t, fx + off, yd1 + 0.112, 0.056, G, "fat")
        a.text(sub, fx + off, yd1 + 0.031, 0.0155, W, "sans", spacing=1.1)
    rec("field", s * x_in, yd1, s * x_dp, yf1)
    # Come
    cell(yf1, yc1)
    a.text("COME", fx, (yf1 + yc1) / 2, 0.115, INK_RED, "deco", spacing=1.2)
    for yy in (yf1 + 0.030, yc1 - 0.030):
        a.wave(fx - 0.44, fx + 0.44, yy, 0.006, 0.088, 0.003, G)
    rec("come", s * x_in, yf1, s * x_dp, yc1)
    # The point boxes, reading 4 to 10 from left to right on both wings
    bw = (x_dp - 0.13 - x_in) / 6
    nums = [("4", 4), ("5", 5), ("SIX", 6), ("8", 8), ("NINE", 9), ("10", 10)]
    for k in range(6):
        t, v = nums[k if s > 0 else 5 - k]
        xa, xb = sorted((s * (x_in + k * bw), s * (x_in + (k + 1) * bw)))
        a.frame(xa, yc1, xb, yn1, L, W)
        a.line([(xa, yn1 - 0.075), (xb, yn1 - 0.075)], 0.003, W)
        a.line([(xa, yc1 + 0.075), (xb, yc1 + 0.075)], 0.003, W)
        word = len(t) > 2
        a.text(t, (xa + xb) / 2, (yc1 + yn1) / 2, 0.062 if word else 0.085, G if word else INK_RED, "deco" if word else "fat", fit=bw * 0.84)
        a.text("PLACE", (xa + xb) / 2, yc1 + 0.037, 0.018, W, "sans", spacing=1.3)
        a.text("BUY    LAY", (xa + xb) / 2, yn1 - 0.037, 0.016, W, "sans", spacing=1.2)
        rec(f"place {v}", xa, yc1, xb, yc1 + 0.075)
        rec(f"point {v}", xa, yn1 - 0.075, xb, yn1)
    xa, xb = sorted((s * (x_dp - 0.13), s * x_dp))
    a.frame(xa, yc1, xb, yn1, L, W)
    a.text("DON'T COME BAR", (xa + xb) / 2 - 0.022, (yc1 + yn1) / 2, 0.026, W, "deco", rot=90, fit=0.30)
    die(a, (xa + xb) / 2 + 0.028, (yc1 + yn1) / 2 + 0.03, 0.032, 6, 5)
    die(a, (xa + xb) / 2 + 0.028, (yc1 + yn1) / 2 - 0.03, 0.032, 6, -7)
    a.line([(s * x_in, 0.505), (s * 1.60, 0.505)], 0.0030, G)
    a.line([(s * x_in, 0.495), (s * 1.60, 0.495)], 0.0013, G)


def art_craps(cache):
    a = Art("felt_craps", -1.75, -0.62, 1.75, 0.62, 8192)
    W, G = IVORY, GOLD
    CRAPS_BETS.clear()
    craps_wing(a, 1)
    craps_wing(a, -1)
    # The middle: hard ways and one-roll bets, read from the stick side.
    a.frame(-0.33, -0.36, 0.33, 0.44, 0.006, G)
    a.frame(-0.318, -0.348, 0.318, 0.428, 0.002, G)
    a.rect(-0.318, 0.365, 0.318, 0.428, "#5a0f16")
    a.text("SEVEN   5 for 1   SEVEN", 0, 0.3965, 0.030, W, "deco")
    for r, (d1, t1, d2, t2) in enumerate(((3, "10 for 1", 5, "8 for 1"), (4, "10 for 1", 2, "8 for 1"))):
        y0 = 0.365 - (r + 1) * 0.135
        for sgn, d, t in ((-1, d1, t1), (1, d2, t2)):
            cx = sgn * 0.159
            a.frame(cx - 0.159, y0, cx + 0.159, y0 + 0.135, 0.0035, W)
            die(a, cx - 0.036, y0 + 0.084, 0.056, d)
            die(a, cx + 0.036, y0 + 0.084, 0.056, d)
            a.text(t, cx, y0 + 0.027, 0.022, W, "deco")
    a.rect(-0.318, 0.050, 0.318, 0.095, "#5a0f16")
    a.text("ONE ROLL BETS", 0, 0.0725, 0.022, G, "deco", spacing=1.2)
    for k, (d, t) in enumerate((((1, 2), "15 for 1"), ((1, 1), "30 for 1"), ((6, 6), "30 for 1"), ((5, 6), "15 for 1"))):
        cx = -0.2385 + k * 0.159
        a.frame(cx - 0.0795, -0.100, cx + 0.0795, 0.050, 0.0035, W)
        die(a, cx - 0.029, -0.012, 0.046, d[0])
        die(a, cx + 0.029, -0.012, 0.046, d[1])
        a.text(t, cx, -0.072, 0.019, W, "deco")
    a.text("ANY CRAPS   8 for 1", 0, -0.143, 0.036, INK_RED, "deco")
    a.wave(-0.29, 0.29, -0.183, 0.005, 0.0725, 0.003, G)
    a.text("Fathom Club", 0, -0.250, 0.060, G, "script")
    a.text("S. S.  BELLWETHER", 0, -0.312, 0.013, G, "deco", spacing=1.3)
    a.render(cache)


SURF["felt_craps"] = lambda n: printed_felt(n, "felt_craps", "#0d5145", n.x, n.z * -1.0, n.ss(n.noise(n.P, 2.5, 4), 0.42, 0.7))
SURF["wall_felt"] = lambda n: felt(n, "#0c463d")


@surf("pyramid_rubber")
def _(n):
    """The moulded diamond rubber that lines a craps table: rows of one-inch pyramids."""
    p = n.min(n.tri((n.u + n.v) / 0.0254, 1.0), n.tri((n.u - n.v) / 0.0254, 1.0))
    c = n.mix("#0a3b34", "#155c50", n.ss(p, 0.05, 0.9))
    c = n.mix(c, "#7a8a7c", n.ss(p, 0.86, 1.0) * n.ss(n.noise(n.P, 60, 3), 0.42, 0.62) * 0.5)
    return dict(c=c, r=n.ss(p, 0.0, 1.0, 0.8, 0.55), h=p * 0.0062, bevel=0.0005)


def inward_strip(outline, y0, y1, mat, dens):
    """A wall facing the middle of the table."""
    p = rim(outline, [(0.0, y0), (0.0, y1)], mat, closed_prof=False, step=0.2, dens=dens)
    c = p.v[list(p.f[0])]
    if np.cross(c[1] - c[0], c[2] - c[0]) @ np.array([-c[0][0], 0, -c[0][2]]) < 0:
        p.f, p.uv = [q[::-1] for q in p.f], [q[::-1] for q in p.uv]
    return p


def build_craps(cache):
    art_craps(cache)
    y, top = CR_Y, CR_Y + CR_H
    inside, outer = ccw(rrect(CR_L, CR_W, 0.05, 6)), ccw(rrect(3.66, 1.40, 0.13, 10))  # 80 mm of wall between
    rails = [inward_strip(inside, y - 0.004, y + 0.150, "pyramid_rubber", 1.0), inward_strip(inside, y + 0.150, top, "wall_felt", 0.7),
            rim(inside, circle(0.005, 8, 0.0, y + 0.150), "brass", step=0.2, dens=0.6)]
    # The rail: an inner lip, two chip grooves, then the leather elbow rest.
    t, g = 1.004, 0.0212
    prof = [(-0.083, top - 0.012), (0.100, top - 0.012), (0.100, t - 0.014), (0.0185, t - 0.014), (0.0185, t)]
    for c in (-0.0075, -0.0525):
        prof += [(c + g * math.cos(rad(q)), t + 0.003 + g * math.sin(rad(q))) for q in range(-8, -173, -15)]
    prof += [(-0.078, t), (-0.083, t - 0.005)]
    rails += [rim(outer, prof, "mahog_u", step=0.14, dens=1.1), rim(inset(outer, -0.060), pad_profile(0.084, 0.034, t - 0.016), "leather_ox", step=0.12),
             rim(outer, circle(0.005, 8, 0.103, top - 0.004), "brass", step=0.14, dens=0.6)]
    # The case: a panelled side with a brass bead and aluminium speed-lines round the waist.
    wood = [rim(outer, fillet([(0.0, top - 0.012), (0.0, top - 0.060), (-0.010, top - 0.066), (-0.010, 0.60), (0.0, 0.594), (0.004, 0.585), (0.004, 0.560), (-0.004, 0.548), (-0.030, 0.520),
                                (-0.055, 0.500), (-0.066, 0.496), (-0.066, top - 0.012)], 0.003, 2, True), "mahog_u", step=0.16),
             [rim(outer, circle(0.0052, 8, -0.009, yy), "alu", step=0.16, dens=0.6) for yy in (0.665, 0.685, 0.705)], rim(outer, circle(0.0048, 8, 0.004, 0.5725), "brass", step=0.16, dens=0.6)]

    def panel(w):  # lacquer let into the side, brass-framed, a turned boss in the middle; faces +Z
        return [extrude(rrect(w, 0.150, 0.030, 5), 0.008, "panel_ox", "z", r=0.0025, at=(0, 0, 0.692), r_back=0), tube([(px, py, 0.6945) for px, py in rrect(w + 0.01, 0.160, 0.034, 5)], 0.0032, "brass", 8, closed=True, dens=0.7),
                lathe([(0.030, 0), (0.030, 0.003), (0.026, 0.005), (0.012, 0.0055), (0.010, 0.009), (0, 0.010)], "brass_turned", 32).at(T(0, 0, 0.6955) @ R("x", 90))]
    spots = [T(-1.36 + i * 0.68, 0.822, 0) for i in range(5)]
    wood += spread(panel(0.60), spots + [R("y", 180) @ m for m in spots])
    wood += spread(panel(0.96), [R("y", 90) @ T(0, 0.822, 1.13), R("y", -90) @ T(0, 0.822, 1.13)])
    wood += [extrude(rrect(3.50, 1.24, 0.10, 6), 0.010, "enamel_black", "y", cut=0.6, at=(0, 0.498, 0), dens=0.25)]
    wood += spread(pedestal(0.26, 0.26, 0.50, 32), [T(-1.10, 0, 0), T(1.10, 0, 0)])
    wood += [tube([(-0.90, 0.17, 0), (0.90, 0.17, 0)], 0.030, "alu", 20, step=0.2, dens=0.8)]
    wood += spread([lathe([(0.046, -0.010), (0.046, 0.010), (0.031, 0.022)], "brass", 28, dens=0.7)], [T(-0.835, 0.17, 0) @ R("z", -90), T(0.835, 0.17, 0) @ R("z", 90)])
    wood += place(drop_slot(), T(0.22, y, -0.545)) + place(drop_box(), T(0.22, 0.35, -0.42))
    meta("craps_table", felt_y=y, inside=[CR_L, CR_W], wall_top_y=top, rail_top_y=1.022, chip_grooves={"y": t + 0.003, "radius": g, "outward_of_the_inside_wall": [0.0275, 0.0725]}, bets_x0z0x1z1=dict(CRAPS_BETS))
    return flat(wood), flat(rails), [felt_top(ccw(rrect(CR_L + 0.004, CR_W + 0.004, 0.052, 6)), y, "felt_craps")]


@propset("craps_table")
def _(cache):
    wood, rails, cloth = build_craps(cache)
    return {"craps_table": wood, "!": rails + cloth}


@propset("craps_rail")
def _(cache):
    wood, rails, cloth = build_craps(cache)
    return {"craps_table": rails, "!": wood + cloth}


@propset("craps_felt")
def _(cache):
    wood, rails, cloth = build_craps(cache)
    return {"craps_table": cloth, "!": wood + rails}


# --- Blackjack --------------------------------------------------------------------------

BJ_Y, BJ_W, BJ_D = 0.78, 1.95, 1.15


def bj_curve(k=1.0, a0=0, a1=180, n=48):
    """The players' side: half an oval, scaled by k about the dealer."""
    return [(BJ_W / 2 * k * math.cos(rad(a)), -0.25 + 0.825 * k * math.sin(rad(a))) for a in np.linspace(a0, a1, n + 1)]


def bj_spots():
    out = []
    for i in range(7):  # seat 1 is on the dealer's left, dealt first
        a = 14 + i * (180 - 28) / 6
        out.append((BJ_W / 2 * 0.70 * math.cos(rad(a)), -0.25 + 0.825 * 0.735 * math.sin(rad(a)), 90 - a))
    return out


def art_blackjack(cache):
    a = Art("felt_blackjack", -0.92, -0.53, 0.92, 0.53, 6144)
    for x, z, turn in bj_spots():
        a.ring(x, -z, 0.056, 0.0040, IVORY)
        a.ring(x, -z, 0.0485, 0.0014, GOLD)
        a.star(x, -z, 0.034, GOLD, 8, 0.38, rot=90 - turn)
        a.disc(x, -z, 0.0085, "#4e0f15")

    def oval_text(s, k, h, col, spacing=1.0):
        """Letters that follow the curve of the seats, walked by length so they keep their size."""
        v, t = text_mesh(s, "deco", spacing)
        v = v * h
        pts = np.array([(x, -z) for x, z in bj_curve(k, 180, 0, 240)])
        d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
        q = d[-1] / 2 - v[:, 0].max() / 2 + v[:, 0]
        at = lambda e: np.stack([np.interp(q + e, d, pts[:, 0]), np.interp(q + e, d, pts[:, 1])], axis=1)
        tan = at(1e-3) - at(-1e-3)
        tan /= np.linalg.norm(tan, axis=1, keepdims=True)
        a.tris(at(0) + np.stack([-tan[:, 1], tan[:, 0]], axis=1) * (v[:, 1:] - h / 2), t, col)

    def oval(k, w, col, a0=3, a1=177):
        a.line([(x, -z) for x, z in bj_curve(k, a0, a1, 120)], w, col)
    oval_text("BLACKJACK PAYS 3 TO 2", 0.335, 0.046, GOLD, 1.08)
    oval_text("Dealer must draw to 16, and stand on all 17s", 0.445, 0.0225, IVORY, 1.05)
    oval_text("INSURANCE  PAYS  2  TO  1", 0.545, 0.0330, IVORY, 1.35)
    oval(0.500, 0.0034, IVORY, 9, 171)
    oval(0.590, 0.0034, IVORY, 7.6, 172.4)
    for q0, q1 in ((9, 7.6), (171, 172.4)):
        (px, pz), (qx, qz) = bj_curve(0.500, q0, q0, 1)[0], bj_curve(0.590, q1, q1, 1)[0]
        a.line([(px, -pz), (qx, -qz)], 0.0034, IVORY)
    oval(0.862, 0.0030, GOLD, 1, 179)
    oval(0.872, 0.0012, GOLD, 1, 179)
    a.text("Fathom Club", 0, 0.215, 0.046, GOLD, "script")
    for k in (-1, 1):
        a.star(k * 0.165, 0.215, 0.011, GOLD, 4, 0.3)
    a.render(cache)


SURF["felt_blackjack"] = lambda n: printed_felt(n, "felt_blackjack", "#4a0d14", n.x, n.z * -1.0, n.ss(n.noise(n.P, 3.0, 3), 0.42, 0.7))
SURF["smoke_acrylic"] = lambda n: dict(c="#2a1210", r=0.08)


@surf("card_stock")
def _(n):
    """The edges of a packed deck: hundreds of fine paper lines."""
    k = n.noise(n.vec(n.x * 40, n.y * 900 + n.z * 2600, n.z * 2600), 1.0, 2, 0.7)
    return dict(c=n.mix("#efe9dc", "#b5ab99", n.ss(k, 0.35, 0.75)), r=0.6, h=k * 0.00006)


def shoe():
    """A six-deck shoe, mouth toward +Z: lacquered case, polished throat, a weighted wedge behind the cards."""
    side = fillet([(-0.17, 0.0), (0.155, 0.0), (0.180, 0.030), (0.125, 0.092), (0.095, 0.104), (-0.17, 0.104)], [0.006, 0.004, 0.006, 0.02, 0.03, 0.01], 4, True)
    p = spread([extrude(side, 0.008, "lacquer_black", "x", r=0.0016)], [T(-0.0375, 0, 0), T(0.0375, 0, 0)])
    p += [box(0.068, 0.006, 0.318, "lacquer_black", 0.0015, at=(0, 0.004, -0.008)), box(0.068, 0.100, 0.007, "lacquer_black", 0.0015, at=(0, 0.052, -0.165)),
          box(0.068, 0.058, 0.004, "chrome", 0.0012).at(T(0, 0.066, 0.147) @ R("x", -41.5)), box(0.070, 0.004, 0.030, "chrome", 0.0012).at(T(0, 0.018, 0.158) @ R("x", 12)),
          box(0.064, 0.080, 0.010, "brass", 0.002).at(T(0, 0.052, -0.075) @ R("x", -14))]
    p += spread([box(0.0632, 0.0885, 0.034, "card_stock", 0.0025, 2).at(R("x", -14))], [T(0, 0.0545, 0.105 - i * 0.0352) for i in range(5)])
    p += spread([tube([(0, 0.1045, -0.150), (0, 0.1045, 0.085)], 0.0022, "brass", 6, dens=0.7)], [T(-0.0375, 0, 0), T(0.0375, 0, 0)])
    return p


def build_blackjack(cache):
    art_blackjack(cache)
    y, back = BJ_Y, -BJ_D / 2
    o = ccw(fillet([(0.895, back), (0.975, back + 0.08)] + bj_curve(1.0, 0, 180, 40) + [(-0.975, back + 0.08), (-0.895, back)], [0.10, 0.10] + [0] * 41 + [0.10, 0.10], 5, True))
    wood = [table_body(o, y, 0.085), rail_and_lip(o, y, (BJ_W / 2 - 0.02, -0.40), (-BJ_W / 2 + 0.02, -0.40), "leather_black", 0.056)]
    wood += place(pedestal(0.30, 0.22, y - 0.175, 34), T(0, 0, -0.03))
    wood += [tube([(x, 0.17, z) for x, z in bj_curve(0.62, 8, 172, 40)], 0.019, "brass", 16, dens=0.9)]
    for ang in (12, 64, 116, 168):
        (x, z), (x2, z2) = bj_curve(0.62, ang, ang, 1)[0], bj_curve(0.47, ang, ang, 1)[0]
        wood += [tube([(x, 0.17, z), ((x + x2) / 2, 0.17, (z + z2) / 2), (x2, 0.015, z2)], 0.010, "brass", 10, smooth=0.05), deck_flange(x2, z2), place([lathe([(0, -0.026), (0.020, -0.017), (0.026, 0), (0.020, 0.017), (0, 0.026)], "brass", 20, dens=0.6)], T(x, 0.17, z))]
    wood += place(chip_rack(10, 0.165), T(0, y + 0.026, -0.435))
    wood += place(drop_slot(), T(-0.335, y, -0.44), R("y", 90)) + place(drop_box(), T(-0.335, y - 0.32, -0.40))
    wood += place(shoe(), T(0.585, y, -0.36), R("y", -38))
    # Discard holder on the dealer's right.
    dis = [box(0.108, 0.005, 0.082, "lacquer_black", 0.002, at=(0, 0.0025, 0)), box(0.108, 0.092, 0.0045, "smoke_acrylic", 0.0015, at=(0, 0.050, -0.0388)),
           spread([box(0.0045, 0.092, 0.050, "smoke_acrylic", 0.0015)], [T(-0.0518, 0.050, -0.013), T(0.0518, 0.050, -0.013)]), box(0.089, 0.024, 0.0635, "card_stock", 0.002, at=(0, 0.017, -0.004))]
    wood += place(dis, T(-0.60, y, -0.38), R("y", 38))
    c, k = math.cos(rad(-38)), math.sin(rad(-38))
    meta("blackjack_table", felt_y=y, spots=[{"seat": i + 1, "at": [round(x, 4), y, round(z, 4)], "degrees_about_y": round(t, 2)} for i, (x, z, t) in enumerate(bj_spots())],
         chip_rack={"tubes": 10, "pitch": 0.0455, "along": "z", "center": [0, y + 0.027, -0.435], "length": 0.165, "tube_radius": CHIP_R},
         shoe_mouth=[round(0.585 + 0.175 * k, 4), y + 0.02, round(-0.36 + 0.175 * c, 4)], discard=[-0.60, y + 0.03, -0.38])
    return flat(wood), [felt_top(inset(o, 0.075), y, "felt_blackjack")]


@propset("blackjack_table")
def _(cache):
    wood, cloth = build_blackjack(cache)
    return {"blackjack_table": wood, "!": cloth}


@propset("blackjack_felt")
def _(cache):
    wood, cloth = build_blackjack(cache)
    return {"blackjack_table": cloth, "!": wood}
