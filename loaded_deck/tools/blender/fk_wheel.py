"""The roulette wheel: bowl and rotor.

Sizes: a commercial 32 in wheel is about 830 mm across, its bowl 195 mm tall on
its feet and 336 mm to the top of the turret (TCS John Huxley's data sheets).
The running surfaces are exactly the ones loaded_deck/src/Roulette.h rolls the
ball on: origin on the spindle, y = 0 at the bottom of the pockets.
"""
import math

from fk_art import Art
from fk_geo import PI, R, S, T, box, circle, fillet, grid, hexbolt, lathe, place, rad, ring_of, screw, sphere, spread, tube
from fk_kit import meta, propset
from fk_surface import BRASS, MAHOG, SATIN, SURF, metal, smudge, surf, wood

ORDER = [0, 28, 9, 26, 30, 11, 7, 20, 32, 17, 5, 22, 34, 15, 3, 24, 36, 13, 1, 37, 27, 10, 25, 29, 12, 8, 19, 31, 18, 6, 21, 33, 16, 4, 23, 35, 14, 2]
RED = {1, 3, 5, 7, 9, 12, 14, 16, 18, 19, 21, 23, 25, 27, 30, 32, 34, 36}
RIM_R, DEFL_R, ROTOR_R, POCKET_OUT, POCKET_IN, BALL_R, FRET_H = 0.385, 0.322, 0.262, 0.222, 0.178, 0.0095, 0.013
SLOPE, ROTOR_SLOPE, DROP, CONE = 0.31, 0.22, 0.016, 0.42
TOP = DROP + (ROTOR_R - POCKET_OUT) * math.tan(ROTOR_SLOPE)
PITCH = 360.0 / 38


def label(n):
    return "00" if n == 37 else str(n)


def ink(n):
    return "#0a5a35" if n in (0, 37) else "#a3121a" if n in RED else "#0b0a0c"


def stator(r):
    return TOP + (r - ROTOR_R) * math.tan(SLOPE)


def veneer(n, sectors, c1, c2, gloss=(0.06, 0.16)):
    """Book-matched veneer laid like the slices of a pie, grain running outward."""
    a = n.angle(n.z, n.x) * (sectors / (2 * PI)) + sectors
    k = n.m("FLOOR", a)
    f = a - k
    side = n.m("PINGPONG", k, 1.0)  # every second leaf is turned over
    q = n.lerp(f, 1.0 - f, side) - 0.5
    r = n.radius(n.x, n.z)
    d = wood(n, r + q * q * 0.25, q * r * (2 * PI / sectors), n.m("FLOOR", k / 2.0) * 0.37, c1, c2, gloss, 1.6)
    seam = n.ss(n.abs(n.abs(q) - 0.5) * r * (2 * PI / sectors), 0.0004, 0.0001)
    d["c"] = n.mix(d["c"], "#150705", seam * 0.7)
    return d, r


def inlay(n, d, mask, col=BRASS):
    """Brass or wood let into the surface."""
    m = metal(n, col, (0.12, 0.24), tarnish="#7a5120", tar=0.25)
    d["c"] = n.mix(d["c"], m["c"], mask)
    d["m"] = mask
    d["r"] = n.lerp(d["r"], m["r"], mask)
    return d


def line_at(n, r, at, w):
    return n.ss(n.abs(r - at), w / 2 + 0.00015, w / 2 - 0.00015)


@surf("bowl_cone")
def _(n):
    d, r = veneer(n, 16, "#8d4722", "#3f180a")
    ring = n.max(line_at(n, r, 0.2705, 0.0016), n.max(line_at(n, r, 0.3795, 0.0012), line_at(n, r, 0.2745, 0.0007)))
    return inlay(n, d, ring)


@surf("bowl_track")
def _(n):
    # The ball has polished a paler band into the lacquer.
    d = wood(n, n.angle(n.z, n.x) * 0.39, n.y, n.radius(n.x, n.z), "#7a3a1c", "#341007", (0.05, 0.14))
    band = n.ss(n.abs(n.y - 0.0735), 0.0045, 0.0005)
    d["c"] = n.mix(d["c"], "#b9763f", band * 0.45)
    d["r"] = d["r"] + band * 0.08
    return d


@surf("bowl_rim")
def _(n):
    a = n.angle(n.z, n.x)
    d = wood(n, a * 0.41, n.radius(n.x, n.z), n.y, *MAHOG, (0.05, 0.15), 1.5)
    r = n.radius(n.x, n.z)
    return inlay(n, d, line_at(n, r, 0.4045, 0.0014) * n.ss(n.y, 0.1, 0.103))


@surf("number_ring")
def _(n):
    c, cover, foil = n.art("numbers", n.x, n.z * -1.0)
    r = smudge(n, 0.07, 0.17)
    g = metal(n, "#e2b45c", (0.16, 0.26))
    c = n.mix(n.mix("#0b0a0c", c, cover), g["c"], foil)
    c = n.mix(c, "#070504", n.cavity(0.004) * 0.6)
    return dict(c=c, r=n.lerp(r, g["r"], foil), m=foil, h=foil * 0.00012 + (n.noise(n.P, 70, 2) - 0.5) * 0.00002, bevel=0.0006)


@surf("rotor_cone")
def _(n):
    d, r = veneer(n, 24, "#8a4320", "#3a140a")
    c, cover, foil = n.art("cone", n.x, n.z * -1.0)
    d["c"] = n.mix(d["c"], c, cover * (1.0 - foil))
    return inlay(n, d, foil)


@propset("roulette_bowl")
def bowl(cache):
    y0 = -0.09
    prof = [(0.250, -0.078), (0.300, -0.078), (0.305, -0.074), (0.318, -0.0735), (0.338, -0.069), (0.352, -0.060), (0.360, -0.048), (0.366, -0.044),
            (0.384, -0.040), (0.398, -0.028), (0.405, -0.012), (0.406, 0.004), (0.4075, 0.008), (0.4155, 0.012), (0.4185, 0.018), (0.4185, 0.084),
            (0.4165, 0.0955), (0.411, 0.1025), (0.404, 0.105), (0.397, 0.1035), (0.3925, 0.099), (0.3905, 0.092), (0.3915, 0.0865), (0.3945, 0.0835)]
    outer = lathe(fillet(prof[:16], 0.004, 3) + prof[16:19], "mahog_u", 128)
    rim = lathe(prof[18:], "bowl_rim", 128, dens=1.2)
    foot_y = stator(RIM_R)
    corner = fillet([(0.3945, 0.0835), (0.3945, foot_y + 0.0035), (0.3795, stator(0.3795))], BALL_R * 1.05, 8)
    track = lathe(corner, "bowl_track", 128, dens=1.3)
    cone = lathe([(0.3795 - (0.3795 - 0.2635) * i / 4, stator(0.3795 - (0.3795 - 0.2635) * i / 4)) for i in range(5)]
                 + [(0.2632, TOP - 0.0012), (0.2632, TOP - 0.006)], "bowl_cone", 128, dens=1.25)
    well = lathe([(0.2632, TOP - 0.006), (0.2632, -0.034), (0.255, -0.040), (0.0, -0.040)], "steel_dark", 48, dens=0.25)
    # Eight brass deflectors, canoe-shaped, turn and turn about (kDeflectors, half sizes 22 x 7 x 6 mm).
    lean = math.degrees(SLOPE)

    def canoe(u, v):
        t = 2 * u - 1
        k = max(0.0, 1 - abs(t) ** 2.2) ** 0.75
        a = PI * v
        return (0.022 * t, 0.0063 * math.sin(a) * (0.35 + 0.65 * k) * (1 if 0 < u < 1 else 0) - 0.0002, 0.0072 * k * math.cos(a))
    stop = [grid(canoe, 18, 8, "brass", close=True, dens=1.6)]
    for x in (-0.0125, 0.0125):
        stop += place(screw("brass", 0.0021, 0.0008), T(x, 0.0053, 0), R("y", 30))
    defl = []
    for i in range(8):
        m = R("y", -(i + 0.5) * 45.0) @ T(DEFL_R, stator(DEFL_R), 0) @ R("z", lean) @ (R("y", 0) if i % 2 else R("y", 90))
        defl += spread(stop, [m]) if i == 0 else [p.dup(m) for p in _flat(stop)]
    # Four turned feet with levelling screws, as casino wheels have.
    foot = [lathe([(0.0, -0.090), (0.022, -0.090), (0.0245, -0.0885), (0.0245, -0.0865), (0.019, -0.0845), (0.019, -0.077)], "brass_turned", 28),
            lathe([(0.0, -0.0905), (0.018, -0.0905), (0.018, -0.0895)], "rubber_black", 20, dens=0.3)]
    feet = ring_of(place(foot, T(0.285, 0, 0)), 4, 45)
    # A maker's plate on the player's side.
    plate = place([box(0.074, 0.020, 0.0016, "maker_plate", 0.0007, dens=1.8)] + place(screw("brass", 0.0016, 0.0006), T(0.0325, 0, 0.0008), R("x", 90))
                  + place(screw("brass", 0.0016, 0.0006), T(-0.0325, 0, 0.0008), R("x", 90)), T(0, 0.052, 0.4186))
    a = Art("maker", -0.037, -0.01, 0.037, 0.01, 1024)
    a.rect(-0.037, -0.01, 0.037, 0.01, "#1b1208")
    a.frame(-0.035, -0.0082, 0.035, 0.0082, 0.0005, "#d9a950", foil=1)
    a.text("BELLWETHER LINE", 0, 0.0035, 0.0034, "#d9a950", "deco", foil=1, spacing=1.1)
    a.text("FATHOM CLUB   No. 2", 0, -0.0033, 0.0026, "#d9a950", "sans", foil=1, spacing=1.2)
    a.render(cache)
    meta("roulette_bowl", origin="on the spindle, at the bottom of the pockets", feet_y=y0, rim_top_y=0.105)
    return {"roulette_bowl": [outer, rim, track, cone, well, defl, feet, plate]}


def _flat(x):
    from fk_geo import flat
    return flat(x)


@surf("maker_plate")
def _(n):
    c, cover, foil = n.art("maker", n.x, n.y - 0.052)
    g = metal(n, BRASS, (0.16, 0.3), tarnish="#7a5120", tar=0.3)
    f = n.max(foil, 1.0 - cover)
    return dict(c=n.mix(c, g["c"], f), r=n.lerp(0.45, g["r"], f), m=f, h=f * 0.0002)


@propset("roulette_rotor")
def rotor(cache):
    a = Art("numbers", -0.265, -0.265, 0.265, 0.265, 4096)
    for i, num in enumerate(ORDER):
        # Seen from above the wheel's own angle runs clockwise.
        a0, a1 = -(i * PITCH), -((i + 1) * PITCH)
        a.poly([(q * math.cos(rad(a0 + (a1 - a0) * k / 6)), q * math.sin(rad(a0 + (a1 - a0) * k / 6))) for q, ks in ((0.263, range(7)), (0.170, range(6, -1, -1))) for k in ks], ink(num))
    for i, num in enumerate(ORDER):
        mid = -(i + 0.5) * PITCH
        r = 0.2425
        t = label(num)
        a.text(t, r * math.cos(rad(mid)), r * math.sin(rad(mid)), 0.0215, "#f1dfae", "fat", rot=mid - 90, sx=0.80 if len(t) == 2 else 1.0, foil=1)
        q = -(i * PITCH)
        a.line([(0.2235 * math.cos(rad(q)), 0.2235 * math.sin(rad(q))), (0.2608 * math.cos(rad(q)), 0.2608 * math.sin(rad(q)))], 0.0010, "#e2b45c", foil=1)
    a.ring(0, 0, 0.2600, 0.0012, "#e2b45c", foil=1, n=180)
    a.ring(0, 0, 0.2240, 0.0012, "#e2b45c", foil=1, n=180)
    a.render(cache)
    # Inlay on the middle cone: an eight-pointed compass star and stringing.
    c = Art("cone", -0.18, -0.18, 0.18, 0.18, 3072)
    for k in range(8):
        q = 45 * k
        for s in (-1, 1):
            tip, side = 0.158 if k % 2 == 0 else 0.128, 22.5 * s
            pts = [(0.052 * math.cos(rad(q)), 0.052 * math.sin(rad(q))), (tip * math.cos(rad(q)), tip * math.sin(rad(q))), (0.083 * math.cos(rad(q + side)), 0.083 * math.sin(rad(q + side)))]
            c.poly(pts, "#d8a45a" if s > 0 else "#1a0a06")
        c.line([(0.05 * math.cos(rad(q)), 0.05 * math.sin(rad(q))), ((0.159 if k % 2 == 0 else 0.129) * math.cos(rad(q)), (0.159 if k % 2 == 0 else 0.129) * math.sin(rad(q)))], 0.0007, BRASS, foil=1)
        c.diamond(0.143 * math.cos(rad(q + 22.5)), 0.143 * math.sin(rad(q + 22.5)), 0.010, 0.010, BRASS, foil=1)
    for r_, w in ((0.1625, 0.0010), (0.1650, 0.0004), (0.0500, 0.0010)):
        c.ring(0, 0, r_, w, BRASS, foil=1, n=160)
    c.render(cache)

    ring_ = lathe([(0.2618, -0.020), (0.2618, TOP - 0.0012), (0.2612, TOP - 0.0002), (POCKET_OUT + 0.0006, DROP), (POCKET_OUT, DROP - 0.0006),
                   (POCKET_OUT, 0.0006), (POCKET_OUT - 0.0006, 0.0), (POCKET_IN, 0.0)], "number_ring", 152, dens=1.5)
    cone_y = lambda r: (POCKET_IN - r) * math.tan(CONE)
    sill = lathe([(POCKET_IN, 0.0), (POCKET_IN - 0.0005, 0.0011), (POCKET_IN - 0.0060, cone_y(POCKET_IN - 0.0060) + 0.0004), (POCKET_IN - 0.0075, cone_y(POCKET_IN - 0.0075))], "brass", 152)
    cone = lathe([(POCKET_IN - 0.0075 - 0.1235 * i / 6, cone_y(POCKET_IN - 0.0075 - 0.1235 * i / 6)) for i in range(7)], "rotor_cone", 96, dens=1.25)
    fret = box(POCKET_OUT - POCKET_IN + 0.001, FRET_H + 0.004, 0.0016, "brass", 0.00072, 2, at=((POCKET_OUT + POCKET_IN) / 2, FRET_H / 2 - 0.002, 0), dens=1.3)
    frets = ring_of([fret], 38)
    y = cone_y(0.047)
    turret = lathe(fillet([(0.047, y), (0.047, y + 0.004), (0.040, y + 0.008), (0.029, y + 0.0105), (0.0235, y + 0.020), (0.0215, y + 0.034), (0.026, y + 0.040),
                           (0.026, y + 0.046), (0.0185, y + 0.052), (0.0150, y + 0.066), (0.0135, y + 0.088), (0.0165, y + 0.094), (0.0200, y + 0.097), (0.0200, y + 0.113),
                           (0.0165, y + 0.116), (0.0120, y + 0.121), (0.0135, y + 0.126)], 0.0012, 3), "brass_turned", 48, dens=1.2)
    y2 = y + 0.126
    top = 0.246 - y2
    finial = lathe([(0.0135, y2), (0.0160, y2 + top * 0.12), (0.0175, y2 + top * 0.30), (0.0160, y2 + top * 0.50), (0.0115, y2 + top * 0.72), (0.0060, y2 + top * 0.88),
                    (0.0050, y2 + top * 0.92), (0.0042, y2 + top * 0.97), (0, y2 + top)], "brass_turned", 40, dens=1.2)
    # Four spinning arms with ivory-coloured knobs.
    arm = [tube([(0.017, 0, 0), (0.056, 0, 0)], 0.0042, "brass", 12, scale=lambda t: 1.25 - 0.35 * t),
           place([lathe([(0.0, 0.0), (0.0062, 0.0), (0.0070, 0.002), (0.0052, 0.004), (0.0088, 0.008), (0.0102, 0.013), (0.0088, 0.018), (0.0050, 0.0215), (0, 0.0225)], "brass", 20)], T(0.054, 0, 0), R("z", -90))]
    arms = ring_of(place(arm, T(0, y + 0.105, 0)), 4, 0)
    under = lathe([(0.0, -0.028), (0.225, -0.028), (0.2618, -0.020)], "steel_dark", 48, dens=0.2)
    meta("roulette_rotor", origin="on the spindle, at the bottom of the pockets", turns_about="y",
         pockets="pocket i lies between i and i+1 pitches of 360/38 degrees, angle = atan2(z, x)", order=[label(q) for q in ORDER],
         pocket_out=POCKET_OUT, pocket_in=POCKET_IN, fret_height=FRET_H)
    return {"roulette_rotor": [ring_, sill, cone, frets, turret, finial, arms, under]}
