"""The ship herself: the clinometer over the bar, and below decks the heeling pump's
valve and control board and a watertight door.

A clinometer is a pendulum before a scale of degrees: she heels to starboard, the
pointer swings to starboard. The door is the quick-acting kind, whose handwheel draws
every dog at once. The board's gauges read the two heeling tanks, port and starboard.
"""
import math

import numpy as np

from fk_art import Art
from fk_geo import PI, R, S, T, arc, box, circle, dups, extrude, fillet, flat, grid, hexbolt, lathe, place, rad, ring_of, rrect, screw, sphere, spread, sweep, tube
from fk_joinery import ccw, inset
from fk_kit import meta, propset
from fk_machines import Z, knurl, plate
from fk_surface import BRASS, SURF, metal, paint, smudge

INK, OX, GOLD, PAPER = "#14100d", "#8c1218", "#d8b061", "#f1e8cf"


def polar(r, deg):
    """A point on a dial, degrees counted from straight down toward the right."""
    return r * math.sin(rad(deg)), -r * math.cos(rad(deg))


# --- Clinometer --------------------------------------------------------------------------

def art_clino(cache):
    a = Art("clino", -0.2, -0.2, 0.2, 0.2, 4096)
    a.disc(0, 0, 0.199, PAPER, n=160)
    a.ring(0, 0, 0.1935, 0.0010, INK, n=180)
    for lo, hi, col in ((0, 10, "#2c6b4c"), (10, 20, "#d08a1c"), (20, 40, OX)):
        for s in (-1, 1):
            q = [polar(0.1600, s * (lo + (hi - lo) * k / 20)) for k in range(21)] + [polar(0.1530, s * (lo + (hi - lo) * k / 20)) for k in range(20, -1, -1)]
            a.poly(q, col)
    for d in range(-40, 41):
        L, w = (0.0200, 0.0018) if d % 10 == 0 else (0.0140, 0.0013) if d % 5 == 0 else (0.0085, 0.0008)
        a.line([polar(0.1620, d), polar(0.1620 + L, d)], w, INK)
    a.line([polar(0.1620, d / 2) for d in range(-80, 81)], 0.0011, INK)
    for d in range(-40, 41, 10):
        a.text(str(abs(d)), *polar(0.1385, d), 0.0125, INK if abs(d) < 20 else OX, "fat", rot=d, sx=0.80)
    a.text("PORT", *polar(0.166, -62), 0.0125, OX, "deco", rot=-62, spacing=1.15)
    a.text("STARBOARD", *polar(0.166, 66), 0.0125, "#2c6b4c", "deco", rot=66, spacing=1.05, bend=-0.166)
    a.text("S. S.  BELLWETHER", 0, 0.1420, 0.0135, INK, "deco", bend=0.142, spacing=1.2)
    a.text("Clinometer", 0, 0.0980, 0.0190, OX, "script")
    a.text("DEGREES OF HEEL", 0, 0.0740, 0.0068, INK, "sans", spacing=1.35)
    a.text("HARGREAVE & DAUGHTERS   INSTRUMENT MAKERS", 0, 0.1720, 0.0052, INK, "sans", bend=0.172, spacing=1.2)
    for s in (-1, 1):
        a.wave(s * 0.082 - 0.026, s * 0.082 + 0.026, 0.0745, 0.0024, 0.0173, 0.0012, OX)
    for k in range(16):
        q = 22.5 * k
        a.line([polar(0.024, q), polar(0.050 if k % 2 == 0 else 0.040, q)], 0.0060 if k % 2 == 0 else 0.0040, GOLD if k % 2 == 0 else INK, taper=lambda t: 1.0 - t * 0.96)
    a.ring(0, 0, 0.0275, 0.0012, INK)
    a.render(cache)


def clino_face(n):
    c, cover, _ = n.art("clino", n.x, n.y)
    r = n.radius(n.x, n.y)
    c = n.mix(PAPER, c, cover)
    c = n.mix(c, "#a98a55", n.ss(n.noise(n.P, 16, 5, 0.65), 0.48, 0.80) * 0.30 + n.ss(r, 0.165, 0.200) * 0.25)
    return dict(c=c, r=smudge(n, 0.12, 0.24))


SURF["clino_face"] = clino_face
SURF["needle_black"] = lambda n: dict(c="#0b0a0a", r=smudge(n, 0.2, 0.34), bevel=0.0004)
SURF["needle_red"] = lambda n: dict(c="#a5121a", r=smudge(n, 0.2, 0.34), bevel=0.0004)


@propset("clinometer")
def _(cache):
    art_clino(cache)
    face = [place([lathe(fillet([(0.236, 0.0), (0.236, 0.012), (0.226, 0.018), (0.226, 0.040), (0.232, 0.046), (0.232, 0.054), (0.222, 0.061), (0.209, 0.060), (0.203, 0.052), (0.201, 0.050), (0.201, 0.026)], 0.0025, 3), "brass_turned", 112, dens=1.1),
                   lathe([(0.2015, 0.0262), (0.0, 0.0262)], "clino_face", 96, dens=1.5), lathe([(0.0, 0.0), (0.236, 0.0)], "brass_old", 48, dens=0.2)], Z)]
    # A cast rope moulding inside the flange, eight fixing screws, a hinge and a catch.
    strand = [tube([((0.2302 + 0.0022 * math.cos(24 * t + ph)) * math.cos(t), (0.2302 + 0.0022 * math.cos(24 * t + ph)) * math.sin(t), 0.0172 + 0.0022 * math.sin(24 * t + ph)) for t in (2 * PI * k / 480 for k in range(480))], 0.0025, "brass", 6, closed=True, dens=0.7) for ph in (0, PI)]
    face += strand
    face += spread(screw("brass", 0.0042, 0.0018), [T(0.2170 * math.cos(rad(45 * k + 22.5)), 0.2170 * math.sin(rad(45 * k + 22.5)), 0.0603) @ Z @ R("y", 31 * k) for k in range(8)])
    face += [tube([(-0.2375, -0.030, 0.045), (-0.2375, 0.030, 0.045)], 0.0062, "brass", 14), box(0.016, 0.050, 0.010, "brass", 0.003, at=(-0.2310, 0, 0.045))]
    face += place(knurl("brass_turned", 0.0065), T(0.2295, 0.0, 0.045), R("z", -90))
    face += [lathe(fillet([(0.0150, 0.0), (0.0150, 0.0015), (0.0090, 0.0030), (0, 0.0030)], 0.0005, 2), "brass_turned", 28).at(T(0, 0, 0.0262) @ Z)]
    # Needle: a lance with a crescent, a counter-tail and a turned bob.
    zz = 0.0350
    blade = fillet([(-0.0042, 0.0), (-0.0030, -0.060), (-0.0052, -0.112), (-0.0024, -0.126), (0.0, -0.1615), (0.0024, -0.126), (0.0052, -0.112), (0.0030, -0.060), (0.0042, 0.0), (0.0052, 0.034), (0.0, 0.046), (-0.0052, 0.034)], [0, 0.03, 0.004, 0.004, 0, 0.004, 0.004, 0.03, 0, 0.004, 0.003, 0.004], 4, True)
    nd = [extrude(blade, 0.0016, "needle_black", "z", r=0.0005, at=(0, 0, zz), dens=1.2),
          place([lathe(fillet([(0.0, -0.0045), (0.0135, -0.0045), (0.0150, -0.0015), (0.0150, 0.0015), (0.0135, 0.0045), (0.0085, 0.0060), (0, 0.0062)], 0.001, 2), "brass_turned", 36)], T(0, -0.090, zz), Z),
          place([lathe(fillet([(0.0, -0.0040), (0.0100, -0.0040), (0.0100, 0.0040), (0.0060, 0.0065), (0.0040, 0.0100), (0, 0.0105)], 0.0008, 2), "brass_turned", 32)], T(0, 0, zz), Z),
          lathe([(0.0042, 0.0), (0.0042, 0.0007), (0, 0.0008)], "needle_red", 20, dens=1.2).at(T(0, -0.090, zz + 0.0060) @ Z)]
    pane = [lathe([(0.2030, 0.0), (0.2030, 0.0012), (0.150, 0.0032), (0.080, 0.0046), (0, 0.0052)], "pane", 72, dens=0.5).at(T(0, 0, 0.0505) @ Z)]
    meta("clinometer_face", origin="the needle's pivot, on the wall", wall_z=0, across=0.472, scale="0 straight down, 40 degrees each side at radius 0.162; +x is starboard")
    meta("clinometer_needle", origin="its pivot (the same origin as the face)", hangs="-y", turns_about="z", about="a positive turn about z swings it to +x, starboard")
    return {"clinometer_face": face, "clinometer_needle": nd, "clinometer_face.glass": pane}


# --- Below decks ----------------------------------------------------------------------------

def art_ship(cache):
    v = Art("valve_tag", -0.060, -0.030, 0.060, 0.030, 1024)
    v.rect(-0.060, -0.030, 0.060, 0.030, "#1b1208")
    v.frame(-0.056, -0.026, 0.056, 0.026, 0.0011, GOLD, 0.003, foil=1)
    v.text("HEELING  MAIN", 0, 0.0130, 0.0085, GOLD, "deco", foil=1, spacing=1.1)
    v.text("PORT", -0.032, -0.0025, 0.0062, GOLD, "sans", foil=1, spacing=1.2)
    v.text("STBD", 0.032, -0.0025, 0.0062, GOLD, "sans", foil=1, spacing=1.2)
    v.line([(-0.017, 0.0006), (0.017, 0.0006)], 0.0011, GOLD, foil=1)
    for s in (-1, 1):
        v.poly([(s * 0.0205, 0.0006), (s * 0.0145, 0.0034), (s * 0.0145, -0.0022)], GOLD, foil=1)
    v.text("BRIDGE ORDERS ONLY", 0, -0.0165, 0.0058, "#ff5a3c", "sans", spacing=1.15)
    v.render(cache)

    d = Art("door_stencil", 0.03, 0.05, 0.95, 2.05, 4096)
    d.text("W.T.D.", 0.49, 1.735, 0.052, OX, "sans", spacing=1.15)
    d.text("14", 0.49, 1.630, 0.085, OX, "sans", spacing=1.1)
    d.rect(0.285, 0.395, 0.695, 0.500, OX)
    d.text("KEEP SHUT AT SEA", 0.49, 0.4475, 0.046, "#f1e8cf", "sans", fit=0.37, spacing=1.05)
    for s, t in ((-1, "OPEN"), (1, "SHUT")):
        d.text(t, 0.49 + s * 0.120, 1.315, 0.024, INK, "sans", spacing=1.1)
        d.line([(0.49 + 0.215 * math.sin(rad(s * q)), 1.045 + 0.215 * math.cos(rad(s * q))) for q in range(6, 27, 2)], 0.007, INK)
        q = rad(s * 32)
        c = np.array([0.49 + 0.215 * math.sin(q), 1.045 + 0.215 * math.cos(q)])
        t_, n_ = np.array([math.cos(q), -math.sin(q)]) * s, np.array([math.sin(q), math.cos(q)])
        d.poly([tuple(c + t_ * 0.004), tuple(c - t_ * 0.018 + n_ * 0.012), tuple(c - t_ * 0.018 - n_ * 0.012)], INK)
    d.render(cache)

    p = Art("board", -0.60, 0.98, 0.60, 1.76, 8192)
    p.text("HEELING  TANKS", 0, 1.690, 0.030, PAPER, "deco", spacing=1.25)
    p.text("S. S.  BELLWETHER", 0, 1.654, 0.0125, GOLD, "deco", spacing=1.3)
    for s in (-1, 1):
        p.wave(s * 0.400 - 0.120, s * 0.400 + 0.120, 1.690, 0.006, 0.060, 0.0026, GOLD)
        # Gauge dials.
        cx, cy, nm = s * 0.370, 1.430, "PORT" if s < 0 else "STARBOARD"
        p.disc(cx, cy, 0.127, PAPER, n=140)
        p.ring(cx, cy, 0.1215, 0.0008, INK, n=140)
        for k in range(51):
            q = rad(210 - 240 * k / 50)
            L, w = (0.0150, 0.0020) if k % 10 == 0 else (0.0110, 0.0014) if k % 5 == 0 else (0.0065, 0.0009)
            u = np.array([math.cos(q), math.sin(q)])
            p.line([(cx + u[0] * 0.1110, cy + u[1] * 0.1110), (cx + u[0] * (0.1110 - L), cy + u[1] * (0.1110 - L))], w, INK)
            if k % 10 == 0:
                p.text(str(2 * k), cx + u[0] * 0.0820, cy + u[1] * 0.0820, 0.0130, INK, "fat")
        p.ring(cx, cy, 0.1150, 0.0050, OX, -30, 18)
        p.ring(cx, cy, 0.1150, 0.0050, "#2c6b4c", 18, 210)
        p.text(nm, cx, cy + 0.0400, 0.0105, INK, "deco", spacing=1.1)
        p.text("TANK", cx, cy + 0.0245, 0.0075, INK, "sans", spacing=1.3)
        p.text("PER CENT FULL", cx, cy - 0.0560, 0.0062, INK, "sans", spacing=1.2)
        p.text("HARGREAVE & DAUGHTERS", cx, cy - 0.0850, 0.0042, INK, "sans", spacing=1.2)
    # The mimic: her midship section, the two wing tanks and the pump between them.
    hull = [(-0.170, 1.555), (-0.170, 1.375)] + arc(-0.105, 1.350, 0.065, 180, 270, 8) + arc(0.105, 1.350, 0.065, 270, 360, 8) + [(0.170, 1.375), (0.170, 1.555)]
    p.line(hull, 0.0055, PAPER, closed=True)
    p.poly([(-0.118, 1.560), (0.118, 1.560), (0.104, 1.592), (-0.104, 1.592)], PAPER)
    p.poly([(-0.072, 1.595), (0.072, 1.595), (0.062, 1.618), (-0.062, 1.618)], PAPER)
    for y in (1.510, 1.460):
        p.line([(-0.168, y), (0.168, y)], 0.0020, PAPER)
    p.wave(-0.232, 0.232, 1.452, 0.0045, 0.058, 0.0026, "#59b8c4")
    for s, col in ((-1, "#c8322c"), (1, "#3aa86c")):
        p.poly([(s * 0.163, 1.448), (s * 0.112, 1.448), (s * 0.112, 1.300), (s * 0.140, 1.305), (s * 0.158, 1.330), (s * 0.163, 1.352)], col)
        p.line([(s * 0.110, 1.318), (s * 0.030, 1.318)], 0.0060, GOLD)
        p.poly([(s * 0.076, 1.318), (s * 0.058, 1.330), (s * 0.058, 1.306)], GOLD)
        p.text("P" if s < 0 else "S", s * 0.137, 1.395, 0.0220, PAPER, "fat")
    p.disc(0, 1.318, 0.0270, GOLD)
    p.disc(0, 1.318, 0.0215, "#1d2a28")
    p.poly([(0.0130, 1.318), (-0.0090, 1.3305), (-0.0090, 1.3055)], GOLD)
    # Names under the lamps and switches.
    for x, t in ((-0.105, "TO PORT"), (0.0, "PUMP"), (0.105, "TO STBD")):
        p.text(t, x, 1.190, 0.0092, PAPER, "sans", spacing=1.15)
    p.text("LIST ALARM", 0.225, 1.190, 0.0092, "#ffb23c", "sans", spacing=1.15)
    p.text("MAINS", -0.225, 1.190, 0.0092, PAPER, "sans", spacing=1.15)
    p.frame(-0.565, 1.010, 0.565, 1.730, 0.0030, GOLD, 0.020)
    p.frame(-0.556, 1.019, 0.556, 1.721, 0.0010, GOLD, 0.016)
    p.text("SHIFT NO WATER WITHOUT THE BRIDGE", 0, 1.043, 0.0160, "#ff5a3c", "deco", fit=0.70)
    for i, t in enumerate(("BILGE", "FIRE MAIN", "CROSS-OVER", "SEA INLET", "AIR", "TRIM")):
        p.text(t, -0.4375 + 0.175 * i, 1.078, 0.0085, PAPER, "sans", spacing=1.1)
    p.render(cache)


def on_paint(sheet, base, keep=None):
    """Lettering painted over a surface that is already painted and worn."""
    def fn(n):
        d = SURF[base](n)
        c, cover, _ = n.art(sheet, n.x, n.y)
        worn = n.ss(n.noise(n.P, 60.0, 5, 0.7), 0.30, 0.40)
        if keep:  # printed dials behind glass don't wear
            worn = n.max(worn, keep(n))
        k = cover * worn * n.ss(n.nz, 0.2, 0.5)  # front only
        d["c"] = n.mix(d["c"], c, k * 0.94)
        return d
    return fn


SURF["valve_tag"] = plate("valve_tag", "#1b1208", lambda n: (n.x, n.y - 0.690))
SURF["door_white"] = on_paint("door_stencil", "ship_white")
SURF["board_green"] = lambda n: paint(n, "#24453c", (0.28, 0.42), chips=0.5, peel=0.00005)
SURF["board"] = on_paint("board", "board_green", lambda n: n.ss(n.radius(n.abs(n.x) - 0.370, n.y - 1.430), 0.1285, 0.1275))
SURF["jewel_red"] = lambda n: dict(c=n.mix("#ff2a14", "#ff7a50", n.ss(n.sin(n.angle(n.x, n.y) * 8.0), 0.0, 1.0)), r=0.15)
SURF["jewel_green"] = lambda n: dict(c="#2dff86", r=0.15)
SURF["jewel_amber"] = lambda n: dict(c="#ffae2e", r=0.15)
SURF["jewel_white"] = lambda n: dict(c="#fff0cc", r=0.15)
SURF["band_red"] = lambda n: dict(c=n.mix("#a81812", "#5f0f0c", n.ss(n.noise(n.P, 30, 5, 0.65), 0.45, 0.75)), r=smudge(n, 0.3, 0.45))
SURF["wheel_red"] = lambda n: paint(n, "#a81812", (0.22, 0.38), "#a3a7ab", 1.0, 1.1, 0.00005, rust=0.15)


def rivet(r=0.0075):
    return [lathe([(r, -0.0005), (r * 0.94, r * 0.32), (r * 0.62, r * 0.62), (0, r * 0.72)], "ship_grey", 14, dens=0.7)]


def handwheel(r, tube_r, spokes, mat="wheel_red"):
    """A cast wheel facing +Z, its hub at the origin: finger scallops, dished spokes, a nut on the stem."""
    def rimf(u, v):
        a, b = 2 * PI * u, 2 * PI * v
        k = tube_r * (1 + 0.13 * math.cos(spokes * 5 * a))
        return ((r + k * math.cos(b)) * math.cos(a), (r + k * math.cos(b)) * math.sin(a), k * math.sin(b))
    out = [grid(rimf, spokes * 25, 12, mat, wrap_u=True, wrap_v=True, close=True)]
    sp = tube([(r * 0.14, 0, -0.030), (r * 0.40, 0, -0.026), (r * 0.75, 0, -0.008), (r * 0.98, 0, 0.0)], tube_r * 0.62, mat, 10, smooth=r * 0.25, scale=lambda t: 1.35 - 0.45 * t)
    out += spread([sp], [R("z", 360 * k / spokes) for k in range(spokes)])
    out += place([lathe(fillet([(0.0, -0.046), (r * 0.17, -0.046), (r * 0.20, -0.040), (r * 0.20, -0.018), (r * 0.15, -0.010), (0, -0.010)], 0.003, 3), mat, 32)], Z)
    out += place(hexbolt("steel", r * 0.080, r * 0.060), T(0, 0, -0.010), Z) + place([lathe([(r * 0.040, 0), (r * 0.040, 0.010), (r * 0.030, 0.013), (0, 0.013)], "steel", 16)], T(0, 0, 0.000), Z)
    return out


def pipe_flange(r, mat, bolts=8, t=0.018):
    """A bolted joint across a pipe that runs along Y; the joint is at y 0."""
    half = lathe(fillet([(r, 0.040), (r * 1.14, 0.030), (r * 1.18, t), (r * 1.72, t), (r * 1.72, 0.0015), (r, 0.0015)][::-1], 0.003, 2), mat, 40)
    out = [half, half.dup(S(1, -1, 1)), lathe([(r * 1.66, -0.0018), (r * 1.66, 0.0018)], "gasket", 40, dens=0.6)]
    b = hexbolt("steel", 0.0095, 0.008)
    out += spread(b, [R("y", 360 * k / bolts + 11) @ T(r * 1.46, t, 0) @ R("y", 20 * k) for k in range(bolts)] + [R("y", 360 * k / bolts + 11) @ T(r * 1.46, -t, 0) @ R("x", 180) for k in range(bolts)])
    return out


@propset("deck_gear")
def _(cache):
    art_ship(cache)
    r, vy = 0.062, 1.05
    v = [lathe(fillet([(0.175, 0.0), (0.175, 0.016), (0.160, 0.020), (0.085, 0.022), (0.072, 0.034), (r, 0.050)], 0.004, 3), "ship_green", 48)]
    v += spread(hexbolt("steel", 0.012, 0.010), [R("y", 45 * k + 22.5) @ T(0.140, 0.0205, 0) @ R("y", 13 * k) for k in range(8)])
    v += [lathe([(r, 0.045), (r, 0.30), (r, 0.55), (r, 0.80)], "ship_green", 36)] + place(pipe_flange(r, "ship_green"), T(0, 0.840, 0)) + place(pipe_flange(r, "ship_green"), T(0, 1.262, 0))
    v += [lathe([(r * 1.012, 0.330), (r * 1.012, 0.372)], "band_red", 36, dens=0.9), lathe([(r * 1.012, 0.392), (r * 1.012, 0.434)], "band_red", 36, dens=0.9)]
    # The globe body, its bonnet, yoke and stem.
    v += [lathe(fillet([(r * 1.05, -0.180), (r * 1.05, -0.140), (0.092, -0.105), (0.118, -0.045), (0.121, 0.0), (0.118, 0.045), (0.092, 0.105), (r * 1.05, 0.140), (r * 1.05, 0.180)], 0.08, 7), "ship_green", 48).at(T(0, vy, 0))]
    v += place([lathe(fillet([(0.082, 0.070), (0.082, 0.118), (0.116, 0.122), (0.116, 0.140)], 0.004, 3), "ship_green", 44), lathe([(0.112, 0.1395), (0.112, 0.1430)], "gasket", 40, dens=0.6),
                lathe(fillet([(0.116, 0.1425), (0.116, 0.160), (0.074, 0.164), (0.054, 0.186), (0.038, 0.196), (0.038, 0.212), (0.026, 0.216), (0.026, 0.230), (0.0105, 0.232)], 0.004, 3), "ship_green", 44), lathe([(0.0100, 0.225), (0.0100, 0.298)], "steel", 20)], T(0, vy, 0), Z)
    v += spread(hexbolt("steel", 0.0090, 0.0075), [T(0.097 * math.cos(rad(45 * k + 22.5)), vy + 0.097 * math.sin(rad(45 * k + 22.5)), 0.1605) @ Z for k in range(8)])
    yoke = tube([(0.046, 0, 0.186), (0.056, 0, 0.215), (0.046, 0, 0.262), (0.012, 0, 0.268)], 0.0100, "ship_green", 12, smooth=0.022)
    v += spread([yoke], [T(0, vy, 0) @ R("z", 90), T(0, vy, 0) @ R("z", -90)]) + place([lathe(fillet([(0.0105, 0.256), (0.020, 0.256), (0.020, 0.280), (0.0105, 0.280)], 0.002, 2), "brass", 24)], T(0, vy, 0), Z)
    # Up and back into the bulkhead.
    bend = [(0, 1.300, 0), (0, 1.560, 0), (0, 1.560, -0.300)]
    v += [tube(fillet(bend, 0.15, 12), r, "ship_green", 32, caps=False, step=0.2)]
    v += place([lathe(fillet([(r, 0.070), (r * 1.14, 0.040), (r * 1.18, 0.018), (0.128, 0.018), (0.128, 0.0)][::-1], 0.003, 2), "ship_green", 40)], T(0, 1.560, -0.300), Z) + spread(hexbolt("steel", 0.0095, 0.008), [T(0.100 * math.cos(rad(60 * k)), 1.560 + 0.100 * math.sin(rad(60 * k)), -0.2820) @ Z for k in range(6)])
    # A brass gauge on a tapped cock, a drain, and the nameplate.
    v += [tube([(0.055, 1.395, 0.010), (0.112, 1.395, 0.020), (0.112, 1.440, 0.020)], 0.0075, "copper", 12, smooth=0.02)]
    v += [box(0.126, 0.066, 0.0030, "ship_green", 0.0012, at=(0, 0.690, 0.0650), dens=0.8), box(0.120, 0.060, 0.0025, "valve_tag", 0.0010, at=(0, 0.690, 0.0672), dens=2.2)] + spread(screw("brass", 0.0030, 0.0012), [T(s * 0.0535, 0.690 + q * 0.0235, 0.0682) @ Z for s, q in ((1, 1), (-1, 1), (-1, -1), (1, -1))])
    v += place([lathe(fillet([(0.0, -0.012), (0.036, -0.012), (0.039, -0.008), (0.039, 0.008), (0.036, 0.013), (0.032, 0.013), (0.0315, 0.009)], 0.0015, 2), "brass_turned", 40), lathe([(0.0317, 0.0092), (0, 0.0092)], "ivory", 32), box(0.0022, 0.0010, 0.028, "needle_black", 0.0004, 1).at(R("y", 38) @ T(0, 0.0105, -0.007))], T(0.112, 1.468, 0.022), Z)
    v += [tube([(-0.050, 0.945, 0.020), (-0.100, 0.945, 0.034), (-0.100, 0.900, 0.034)], 0.0085, "brass", 12, smooth=0.02), box(0.046, 0.008, 0.010, "brass", 0.003, at=(-0.100, 0.962, 0.036))]
    wheel = handwheel(0.186, 0.0135, 6)
    meta("ballast_valve", wheel=[0, vy, 0.300], bulkhead_z=-0.30)
    meta("ballast_valve.wheel", origin="on its stem", sits_at=[0, vy, 0.300], turns_about="z", across=0.40)
    return {"ballast_valve": v, "ballast_valve.wheel": wheel}


@propset("watertight_door")
def _(cache):
    art_ship(cache)
    cy, ow, oh = 1.045, 0.80, 1.85
    hole = rrect(ow, oh, 0.20, 10, 0, cy)
    f = [extrude(rrect(1.16, 2.150, 0.05, 4, 0, 1.075), 0.012, "ship_grey", "z", r=0.003, seg=2, holes=[rrect(ow + 0.050, oh + 0.050, 0.225, 10, 0, cy)], at=(0, 0, -0.044), cut=0.35),
         extrude(rrect(ow + 0.056, oh + 0.056, 0.228, 10, 0, cy), 0.150, "ship_grey", "z", r=0.004, seg=2, holes=[hole], at=(0, 0, -0.005), cut=0.4)]
    # The knife edge the gasket seats on, and welds where the coaming meets the plate.
    f += [tube([(x, y, 0.0705) for x, y in rrect(ow + 0.028, oh + 0.028, 0.214, 10, 0, cy)], 0.0065, "steel", 8, closed=True)]
    f += [tube([(x, y, z) for x, y in rrect(ow + 0.060, oh + 0.060, 0.230, 10, 0, cy)], 0.0060, "ship_grey", 6, closed=True, dens=0.6) for z in (-0.0365,)]
    spots = [(s * 0.545, 0.10 + 0.130 * k) for s in (-1, 1) for k in range(16)] + [(-0.42 + 0.12 * k, 2.115) for k in range(8)] + [(-0.42 + 0.12 * k, 0.038) for k in range(8)]
    f += spread(rivet(), [T(x, y, -0.038) @ Z for x, y in spots])
    # A worn steel tread on the sill, hinge posts, and wedges for the dogs to ride up on.
    f += [box(0.56, 0.008, 0.120, "steel", 0.003, at=(0, 0.1235, -0.005))]
    hx, hz = -0.500, 0.105
    lug = [extrude(fillet([(-0.055, -0.040), (0.040, -0.040), (0.040, 0.010), (0.022, 0.115), (-0.022, 0.115), (-0.055, 0.040)], [0.004, 0.004, 0.02, 0.018, 0.018, 0.03], 5, True), 0.034, "ship_grey", "y", r=0.003)]
    f += spread(lug, [T(hx, y, 0.0) for y in (0.505, 0.575, 1.515, 1.585)])
    dogs = [(1, 1.045 + q) for q in (-0.62, 0.0, 0.62)] + [(-1, 1.045 + q) for q in (-0.75, 0.0, 0.75)]
    wedge = [extrude(fillet([(-0.026, 0.0), (0.026, 0.0), (0.020, 0.030), (-0.026, 0.014)], 0.002, 2, True), 0.060, "steel", "y", r=0.002)]
    f += spread(wedge, [T(s * 0.452, y, -0.036 + 0.036) @ S(s, 1, 1) for s, y in dogs])

    # The leaf, in its own frame: origin on the hinge pin, at deck level; closed it covers the opening.
    ox = -hx
    out = rrect(0.905, 1.955, 0.250, 12, ox, cy)
    z0 = 0.076 - hz
    L = [extrude(out, 0.012, "door_white", "z", r=0.003, at=(0, 0, z0 + 0.020), cut=0.33), extrude(out, 0.034, "ship_white", "z", r=0.003, holes=[rrect(0.880, 1.930, 0.238, 12, ox, cy)], at=(0, 0, z0 + 0.005), cut=0.5, dens=0.8),
         extrude(rrect(0.878, 1.928, 0.236, 12, ox, cy), 0.016, "gasket", "z", r=0.003, holes=[rrect(0.796, 1.846, 0.198, 10, ox, cy)], at=(0, 0, z0 + 0.0055), dens=0.5)]
    zf = z0 + 0.026
    # Pressed stiffeners and the spindle gear.
    rib = fillet([(-0.034, 0.0), (0.034, 0.0), (0.020, 0.022), (-0.020, 0.022)], [0, 0, 0.007, 0.007], 3, True)
    for y in (0.300, 0.590, 1.500):
        L.append(sweep([(ox - 0.370, y, zf), (ox + 0.370, y, zf)], [(x, z) for x, z in rib], "ship_white", up=(0, 0, 1), step=0.3))
    L += place([lathe(fillet([(0.098, 0.0), (0.098, 0.010), (0.070, 0.018), (0.052, 0.040), (0.036, 0.046), (0.036, 0.058), (0, 0.059)], 0.004, 3), "ship_white", 44)], T(ox, cy, zf), Z)
    L += spread(hexbolt("steel", 0.0085, 0.007), [T(ox + 0.084 * math.cos(rad(60 * k + 30)), cy + 0.084 * math.sin(rad(60 * k + 30)), zf + 0.0110) @ Z for k in range(6)])
    # Six dogs, each on a stub shaft, with rods and links back to the wheel.
    dog = [place([lathe(fillet([(0.030, 0.0), (0.030, 0.014), (0.021, 0.022), (0.021, 0.044), (0, 0.045)], 0.002, 2), "steel", 28)], Z), extrude(fillet([(-0.020, -0.017), (0.012, -0.017), (0.092, -0.011), (0.092, 0.011), (0.012, 0.017), (-0.020, 0.017)], 0.008, 3, True), 0.014, "steel", "z", r=0.002, at=(0, 0, 0.032)),
           place(hexbolt("steel", 0.0095, 0.007), T(0, 0, 0.0445), Z)]
    L += spread(dog, [T(ox + s * 0.375, y, zf) @ R("z", 0 if s > 0 else 180) for s, y in dogs])
    for s in (1, -1):
        ys = [y for q, y in dogs if q == s]
        L.append(tube([(ox + s * 0.352, ys[0] - 0.02, zf + 0.0520), (ox + s * 0.352, ys[-1] + 0.02, zf + 0.0520)], 0.0085, "steel", 12, step=0.3))
        L.append(tube([(ox + s * 0.030, cy + s * 0.018, zf + 0.0520), (ox + s * 0.352, cy + s * 0.055, zf + 0.0520)], 0.0085, "steel", 12))
        L += place([lathe(fillet([(0.0, -0.013), (0.016, -0.013), (0.016, 0.013), (0, 0.013)], 0.002, 2), "brass", 20)], T(ox + s * 0.352, cy + s * 0.055, zf + 0.0520), Z)
    guide = [box(0.044, 0.022, 0.050, "ship_white", 0.004, at=(0, 0, 0.025))]
    L += spread(guide, [T(ox + s * 0.352, cy + q, zf + 0.002) for s in (-1, 1) for q in (-0.36, 0.36)])
    # Hinge straps and their pins.
    strap = [extrude(fillet([(0.0, -0.030), (0.235, -0.022), (0.250, 0.0), (0.235, 0.022), (0.0, 0.030)], [0.004, 0.012, 0.012, 0.012, 0.004], 4, True), 0.012, "ship_white", "z", r=0.003, at=(0, 0, zf + 0.006)),
             lathe(fillet([(0.0, -0.0165), (0.026, -0.0165), (0.026, 0.0165), (0, 0.0165)], 0.002, 2), "ship_white", 28), lathe(fillet([(0.0, -0.064), (0.0115, -0.064), (0.0115, 0.060), (0.018, 0.061), (0.018, 0.070), (0, 0.072)], 0.001, 2), "steel", 20), box(0.030, 0.0325, 0.022, "ship_white", 0.003, at=(0.018, 0, zf - 0.002))]
    strap += spread(hexbolt("steel", 0.0085, 0.007), [T(x, 0, zf + 0.0115) @ Z for x in (0.075, 0.140, 0.205)])
    L += spread(strap, [T(0, y, 0) for y in (0.540, 1.550)])
    L += [tube([(ox + 0.300, 0.860, zf), (ox + 0.300, 0.860, zf + 0.050), (ox + 0.300, 0.720, zf + 0.050), (ox + 0.300, 0.720, zf)], 0.0095, "steel", 12, smooth=0.018)]
    wheel = handwheel(0.150, 0.0120, 5)
    wz = zf + 0.110
    L += place([lathe([(0.0120, 0.050), (0.0120, 0.100)], "steel", 20)], T(ox, cy, zf), Z)
    meta("watertight_door", opening=[ow, oh], sill_y=0.12, bulkhead_z=-0.044, leaf=[hx, 0, hz], about="the frame; the leaf shuts on its +z side")
    meta("watertight_door.leaf", origin="on the hinge pin, at deck level", sits_at=[hx, 0, hz], turns_about="y", open_degrees=-110, wheel=[ox, cy, round(wz, 4)])
    meta("watertight_door.wheel", origin="on its spindle", sits_at=[ox, cy, round(wz, 4)], sits_in="the leaf's frame", turns_about="z", about="a positive turn about z (anticlockwise) opens")
    return {"watertight_door": f, "watertight_door.leaf": L, "watertight_door.wheel": wheel}


@propset("ballast_panel")
def _(cache):
    art_ship(cache)
    # A steel desk with a raised board: the player reads it from +z.
    side = fillet([(-0.200, 0.100), (0.100, 0.100), (0.100, 0.800), (0.200, 0.880), (0.200, 0.915), (0.020, 1.000), (0.020, 1.735), (0.000, 1.750), (-0.200, 1.750)], [0.01, 0.01, 0.04, 0.02, 0.012, 0.02, 0.01, 0.01, 0.02], 4, True)
    p = [extrude(side, 1.200, "ship_grey", "x", r=0.010, seg=3, cut=0.3), box(1.10, 0.100, 0.270, "steel_dark", 0.004, at=(0, 0.050, -0.050), dens=0.5),
         extrude(rrect(1.150, 0.740, 0.024, 5, 0, 1.370), 0.008, "board", "z", r=0.002, r_back=0, at=(0, 0, 0.024), cut=0.4, dens=1.5)]
    p += spread(screw("brass", 0.0062, 0.0025), [T(x, y, 0.028) @ Z @ R("y", 29 * k) for k, (x, y) in enumerate([(s * 0.5655, 1.370 + q * 0.3605) for s in (-1, 1) for q in (-1, 0, 1)] + [(0.0, 1.7305), (0.0, 1.0095)])])
    gz = 0.028
    ring = place([lathe(fillet([(0.146, 0.0), (0.146, 0.010), (0.138, 0.024), (0.128, 0.026), (0.126, 0.022), (0.126, 0.0)], 0.002, 3), "brass_turned", 72)], Z) + spread(screw("brass", 0.0036, 0.0014), [T(0.1375 * math.cos(rad(90 * k + 45)), 0.1375 * math.sin(rad(90 * k + 45)), 0.0215) @ R("z", 90 * k + 45) @ R("y", 38) @ Z for k in range(4)])
    p += spread(ring, [T(s * 0.370, 1.430, gz) for s in (-1, 1)])
    nd = [extrude(fillet([(-0.0030, -0.030), (0.0030, -0.030), (0.0042, 0.0), (0.0024, 0.060), (0.0, 0.100), (-0.0024, 0.060), (-0.0042, 0.0)], 0.002, 2, True), 0.0014, "needle_black", "z", r=0.0004, at=(0, 0, 0.0100), dens=1.4),
          lathe([(0.0085, 0.0), (0.0085, 0.010), (0.0060, 0.0135), (0, 0.0138)], "brass_turned", 28).at(Z)]
    needles = {"ballast_panel.needle_port": [q for q in flat(nd)], "ballast_panel.needle_stbd": dups(nd)}
    for nm, s in (("port", -1), ("stbd", 1)):
        meta("ballast_panel.needle_" + nm, origin="on its pivot", sits_at=[s * 0.370, 1.430, gz], turns_about="z", empty_degrees=120, full_degrees=-120, about="points up at half full")
    # Lamps: brass collars on the panel, jewels in nodes of their own.
    collar = place([lathe(fillet([(0.0200, 0.0), (0.0200, 0.006), (0.0165, 0.013), (0.0140, 0.013), (0.0135, 0.004)], 0.001, 2), "brass_turned", 32)], Z)
    lx = {"mains": -0.225, "port": -0.105, "pump": 0.0, "stbd": 0.105, "alarm": 0.225}
    p += spread(collar, [T(x, 1.232, gz) for x in lx.values()])

    def jewel(u, v):
        a, b = 2 * PI * u, PI / 2 * v
        k = 0.0138 * (1 - 0.05 * (0.5 + 0.5 * math.cos(16 * a)) * math.cos(b))
        return (k * math.cos(b) * math.cos(a), k * math.cos(b) * math.sin(a), 0.004 + 0.0135 * math.sin(b))
    lens = lambda k, mat: [grid(jewel, 32, 6, mat, wrap_u=True, close=False).at(T(lx[k], 1.232, gz))]
    # Six rotary switches along the foot of the board.
    knob = [lathe(fillet([(0.024, 0.0), (0.024, 0.004), (0.0175, 0.007), (0.0165, 0.022), (0.014, 0.025), (0, 0.0255)], 0.001, 2), "bakelite", 32), box(0.0065, 0.010, 0.038, "bakelite", 0.002, at=(0, 0.027, 0)), box(0.0014, 0.0006, 0.012, "ivory", 0.0002, 1, at=(0, 0.0321, -0.011))]
    p += spread(place(knob, Z), [T(-0.4375 + 0.175 * i, 1.118, gz) @ R("z", (35, -35, 0, 35, -35, 35)[i]) for i in range(6)])
    # On the desk: the transfer lever in its slotted quadrant, two push buttons, a logbook clip.
    tilt = math.degrees(math.atan2(0.085, 0.180))
    desk = lambda x, up=0.0, dz=0.0: T(x, 0.9575, 0.110) @ R("x", tilt) @ T(0, up, dz)
    p += place([extrude(rrect(0.300, 0.110, 0.020, 5), 0.006, "brass", "y", r=0.002, holes=[rrect(0.230, 0.016, 0.007, 4)], at=(0, 0.003, 0)), box(0.228, 0.001, 0.014, "slotblack", 0.0003, 1, at=(0, 0.0012, 0))]
               + spread(screw("steel", 0.0040, 0.0016), [T(sx * 0.137, 0.006, sz * 0.042) for sx in (-1, 1) for sz in (-1, 1)]), desk(0))
    lever = [tube([(0, 0.0, 0), (0, 0.120, 0)], 0.0075, "chrome", 14), sphere(0.021, "bakelite_red", 28, 14).at(T(0, 0.132, 0)), lathe(fillet([(0.0135, 0.0), (0.0135, 0.010), (0.0095, 0.014), (0.0075, 0.014)], 0.001, 2), "brass", 24)]
    btn = [lathe(fillet([(0.030, 0.0), (0.030, 0.006), (0.024, 0.010), (0.021, 0.010), (0.021, 0.004)], 0.001, 2), "chrome_turned", 32)]
    cap = lambda m: [lathe(fillet([(0.0200, 0.002), (0.0200, 0.014), (0.0160, 0.018), (0, 0.0185)], 0.001, 2), m, 28)]
    p += spread(btn, [desk(x) for x in (-0.270, 0.270)]) + place(cap("bakelite_red"), desk(-0.270)) + place(cap("jewel_green"), desk(0.270))
    book = [box(0.200, 0.018, 0.130, "card_stock", 0.002, at=(0, 0.012, 0)), box(0.208, 0.004, 0.138, "enamel_ox", 0.0015, at=(0, 0.0225, 0)), box(0.208, 0.004, 0.138, "enamel_ox", 0.0015, at=(0, 0.002, 0)), box(0.110, 0.0010, 0.036, "brass", 0.0004, 1, at=(0, 0.0250, -0.020))]
    p += place(book, desk(-0.455), R("y", 0)) + [box(0.230, 0.012, 0.008, "brass", 0.003).at(desk(-0.455, 0.004, 0.078))]
    p += [tube([(-0.560, 0.862, 0.200), (-0.560, 0.862, 0.236), (0.560, 0.862, 0.236), (0.560, 0.862, 0.200)], 0.0135, "brass", 16, smooth=0.03, step=0.25)]
    p += spread([lathe(fillet([(0.026, 0.0), (0.026, 0.005), (0.014, 0.010)], 0.001, 2), "brass", 24, dens=0.8)], [T(s * 0.560, 0.862, 0.1945) @ Z for s in (-1, 1)])
    # Doors, louvres, conduit.
    dr = [box(0.520, 0.610, 0.010, "ship_grey", 0.004, cut=0.35), box(0.480, 0.570, 0.005, "ship_grey", 0.002, cut=0.35, at=(0, 0, 0.0065))]
    dr += spread([sweep([(-0.150, 0, 0), (0.150, 0, 0)], fillet([(-0.013, 0.0), (0.013, 0.0), (0.010, 0.012), (0.004, 0.012)], 0.003, 2, True), "ship_grey", up=(0, 0, 1))], [T(0, 0.120 + 0.034 * k, 0.0085) for k in range(4)])
    dr += place([lathe(fillet([(0.020, 0.0), (0.020, 0.005), (0.013, 0.009), (0.013, 0.016), (0, 0.0165)], 0.001, 2), "steel", 28), box(0.012, 0.012, 0.074, "steel", 0.004, at=(0, 0.020, 0.020))], T(0.215, 0.0, 0.0085), Z)
    p += spread(dr, [T(-0.278, 0.440, 0.1035), T(0.278, 0.440, 0.1035) @ S(-1, 1, 1)])
    p += spread(rivet(0.006), [T(s * 0.578, y, 0.1005) @ Z for s in (-1, 1) for y in np.linspace(0.15, 0.76, 7)])
    p += spread([tube([(0, 1.735, 0), (0, 1.750, 0)], 0.026, "ship_grey", 18, caps=False), lathe(fillet([(0.034, 1.745), (0.034, 1.760), (0.021, 1.768), (0.021, 1.800), (0, 1.800)], 0.002, 2), "steel", 24)], [T(x, 0, -0.110) for x in (-0.42, -0.32, 0.40)])
    # A hooded strip light over the board.
    hood = fillet([(0.020, 1.742), (0.095, 1.742), (0.110, 1.728), (0.114, 1.731), (0.098, 1.7495), (0.020, 1.7495)], 0.003, 2, True)
    p += [extrude(hood, 1.120, "ship_grey", "x", r=0.0008, seg=1, cut=0.3)]
    glow = [tube([(-0.530, 1.728, 0.080), (0.530, 1.728, 0.080)], 0.0085, "jewel_white", 12, step=0.3, dens=0.5)] + lens("mains", "jewel_white")
    glass = spread([lathe([(0.1262, 0.0), (0.1262, 0.0010), (0.060, 0.0026), (0, 0.0030)], "pane", 48, dens=0.5).at(Z)], [T(s * 0.370, 1.430, gz + 0.0185) for s in (-1, 1)])
    lv = place(lever, T())
    meta("ballast_panel", desk_y=0.95, lamps={k: [x, 1.232, 0.04] for k, x in lx.items()})
    meta("ballast_panel.lever", origin="where it leaves its slot", sits_at=[0, 0.963, 0.113], leans=[round(tilt, 2), "degrees about x"], travel=[-0.105, 0.105], about="slide along x: toward -x pumps to port, +x to starboard")
    meta("ballast_panel.glow", about="always lit: the strip light and the mains lamp")
    for k, t in (("port", "pumping to port"), ("stbd", "pumping to starboard"), ("pump", "pump running"), ("alarm", "too much list")):
        meta("ballast_panel.glow_" + k, about=t)
    return {"ballast_panel": p, **needles, "ballast_panel.lever": place(lv, R("x", tilt)), "ballast_panel.glow": glow, "ballast_panel.glow_port": lens("port", "jewel_red"), "ballast_panel.glow_stbd": lens("stbd", "jewel_green"),
            "ballast_panel.glow_pump": lens("pump", "jewel_white"), "ballast_panel.glow_alarm": lens("alarm", "jewel_amber"), "ballast_panel.glass": glass}
