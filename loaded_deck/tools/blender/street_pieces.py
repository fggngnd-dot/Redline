"""The street kit's pieces: Tokyo, September 1964. Sizes in metres; see docs/STREET-KIT.md for sources.

Each function builds one piece at its real size, origin on the ground under its middle and
front facing +Z, unless its line in the kit's table says otherwise. Lit parts go in their own
nodes (`.glow`, `.red`...), glass in `.glass`.
"""
import math

from mathutils import Vector

TAU = math.tau
PIECES = {}


def piece(fn):
    PIECES[fn.__name__] = fn
    return fn


def variant(name, fn, *args):
    PIECES[name] = lambda k: fn(k, *args)


def ang(a, r=1.0, y=0.0):
    """A point round the Y axis: 0 degrees is the front, + to the right."""
    return (r * math.sin(math.radians(a)), y, r * math.cos(math.radians(a)))


# --- Poles and wires ------------------------------------------------------------------------

def pin_insulator(k, x, y, z, s=1.0):
    k.tube("rust", [(x, y, z), (x, y + 0.09 * s, z)], 0.010, 5, caps=False)
    with k.at(x, y + 0.05 * s, z, s=s):
        k.lathe("porcelain", [(0.030, 0.0), (0.062, 0.010), (0.056, 0.036), (0.034, 0.044), (0.048, 0.054), (0.044, 0.078), (0.026, 0.088),
                              (0.026, 0.098), (0.036, 0.106), (0.030, 0.124), (0.0, 0.130)], 10)


def shackle(k, x, y, z):
    """A low-voltage reel insulator on its strap."""
    k.lathe("porcelain", [(0.030, -0.036), (0.038, -0.028), (0.026, -0.006), (0.026, 0.006), (0.038, 0.028), (0.030, 0.036)], 9, (x, y, z))
    if not k.far:
        k.tube("rust", [(x, y - 0.05, z), (x, y + 0.05, z)], 0.007, 4)


def crossarm(k, y, half, z, pins, steel=False, big=1.0, braces=True):
    strip = "galv" if steel else "creosote"
    k.box(strip, (0, y, z), (2 * half, 0.075, 0.075) if steel else (2 * half, 0.095, 0.085), 0.006)
    for x in pins:
        pin_insulator(k, x, y + 0.035, z, big)
    if braces:
        for s in (-1, 1):
            k.beam("rust" if not steel else "galv", (s * half * 0.58, y - 0.03, z + 0.045), (0, y - 0.42, z + 0.045), 0.035, 0.007, up=(0, 0, 1))
    if not k.far:
        k.tube("rust", [(0, y, z + 0.07), (0, y, z - 0.30)], 0.011, 6)


def timber_pole(k, h, r0, r1, x=0.0, z=0.0, bend=0.02):
    n = 7
    pts = [(x + bend * math.sin(i * 1.7 + x), h * i / (n - 1), z + bend * math.cos(i * 2.1 + x)) for i in range(n)]
    pts[0], pts[-1] = (x, -0.25, z), (x, h, z)
    k.tube("creosote", pts, [r0 + (r1 - r0) * i / (n - 1) for i in range(n)], 14, off=0.13)
    k.lathe("galv", [(r1 + 0.012, h - 0.03), (r1 + 0.012, h + 0.005), (0.0, h + 0.07)], 14, (x, 0, z), caps=False)


def foot_spikes(k, r, y0, y1, x=0.0, gap=0.45):
    if k.far:
        return
    y, s = y0, 1
    while y < y1:
        k.tube("rust", [(x + s * r * 0.8, y, 0), (x + s * (r + 0.13), y + 0.012, 0), (x + s * (r + 0.135), y + 0.045, 0)], 0.009, 5)
        y, s = y + gap, -s


def band(k, r, y, h=0.04, strip="galv", x=0.0):
    k.lathe(strip, [(r, y - h / 2), (r + 0.007, y - h / 2), (r + 0.007, y + h / 2), (r, y + h / 2)], 14, (x, 0, 0), caps=False)


def transformer(k, x, y, z, s=1.0):
    """An oil-filled can: fins, lid, two high-voltage bushings on top, three low ones at the side."""
    with k.at(x, y, z, s=s):
        k.lathe("grey", [(0.235, 0.0), (0.25, 0.02), (0.25, 0.66), (0.272, 0.665), (0.272, 0.70), (0.235, 0.725), (0.0, 0.75)], 20)
        for i in range(8 if not k.far else 0):
            with k.at(ry=22.5 + i * 45):
                k.box("grey", (0, 0.34, 0.275), (0.018, 0.50, 0.07), 0.003)
        for sx in (-1, 1):
            k.lathe("porcelain", [(0.030, 0.0), (0.052, 0.02), (0.030, 0.05), (0.047, 0.07), (0.026, 0.10), (0.040, 0.12), (0.020, 0.16), (0.010, 0.20)], 9, (sx * 0.11, 0.73, 0))
            k.box("grey", (sx * 0.262, 0.56, 0), (0.05, 0.10, 0.03), 0.004)
        for sx in (-0.09, 0, 0.09):
            k.lathe("porcelain", [(0.020, 0.0), (0.030, 0.02), (0.018, 0.05), (0.012, 0.09)], 8, (sx, 0.58, 0.24), normal=(0, -0.3, 1))
        if not k.far:
            k.box("brass", (0, 0.36, 0.262), (0.11, 0.07, 0.03), 0.002)


@piece
def pole_wood(k):
    timber_pole(k, 8.0, 0.140, 0.095)
    crossarm(k, 7.62, 0.75, 0.135, (-0.68, -0.30, 0.68))
    crossarm(k, 6.75, 0.60, 0.140, ())
    for x in (-0.5, -0.2, 0.2, 0.5):
        shackle(k, x, 6.86, 0.14)
    for s in (-1, 1):  # telephone cable bracket
        k.beam("rust", (0, 5.35, 0.13), (s * 0.34, 5.35, 0.13), 0.05, 0.05)
        shackle(k, s * 0.30, 5.43, 0.13)
    foot_spikes(k, 0.125, 1.9, 7.2)
    for y in (7.62, 6.75, 5.35):
        band(k, 0.105 + (8 - y) * 0.0056, y - 0.09)
    k.wrap("pole_ad_0", 0.139, -62, 62, 1.85, 2.60, 5, both=True)
    k.tube("galv", [(-0.10, -0.1, -0.095), (-0.10, 2.4, -0.092), (-0.075, 2.5, -0.09)], 0.017, 6)
    if not k.far:
        k.box("white", (0, 2.86, 0.133), (0.07, 0.16, 0.006))
        k.tube("rubber", [(0.10, 2.5, -0.09), (0.09, 5.2, -0.085), (0.085, 6.7, -0.075)], 0.011, 5)
        for i in range(3):  # a coil of spare drop wire
            k.ring("rubber", (0.13, 5.0, 0.04), 0.15 + 0.012 * i, 0.007, 18, 4, (1, 0.05 * i, 0.12))


@piece
def pole_wood_transformer(k):
    for x in (-0.80, 0.80):
        timber_pole(k, 8.0, 0.145, 0.100, x)
        foot_spikes(k, 0.13, 1.9, 4.2, x)
    for z in (-0.16, 0.16):
        k.beam("creosote", (-1.10, 4.55, z), (1.10, 4.55, z), 0.10, 0.12, 0.006)
        k.beam("creosote", (-1.25, 7.55, z), (1.25, 7.55, z), 0.09, 0.09, 0.006)
    for z in (-0.42, -0.21, 0.0, 0.21, 0.42) if not k.far else (0.0,):  # the deck
        k.box("creosote", (0, 4.635, z), (2.05, 0.045, 0.17 if not k.far else 1.01), 0.004)
    for x in (-0.80, 0.80):
        for s in (-1, 1):
            k.beam("creosote", (x, 4.0, s * 0.12), (x, 4.60, s * 0.46), 0.07, 0.07)
    crossarm(k, 6.55, 1.15, 0.15, (), braces=False)
    for x in (-1.0, -0.45, 0.45, 1.0):
        shackle(k, x, 6.66, 0.15)
    for x in (-1.12, -0.35, 0.35, 1.12):
        pin_insulator(k, x, 7.59, 0.16)
    transformer(k, -0.36, 4.66, 0, 1.0)
    transformer(k, 0.36, 4.66, 0, 1.0)
    for x in (-0.47, -0.25, 0.25, 0.47):  # drops from the fuses
        k.tube("rubber", [(x, 5.60, 0), (x * 1.05, 6.05, 0.09), (x * 1.0, 6.85, 0.14)], 0.009, 4)
        k.lathe("porcelain", [(0.02, -0.09), (0.034, -0.07), (0.034, 0.07), (0.02, 0.09)], 8, (x, 6.93, 0.15))
        k.tube("rubber", [(x, 7.0, 0.14), (x * 1.6, 7.35, 0.18), (x * 2.2, 7.68, 0.16)], 0.008, 4)
    with k.at(0.80):
        k.wrap("pole_ad_2", 0.145, -62, 62, 1.85, 2.60, 5, both=True)
    with k.at(-0.80):
        k.box("white", (0, 2.86, 0.140), (0.07, 0.16, 0.006))


def concrete_shaft(k, h=9.0):
    k.tube("concrete", [(0, -0.25, 0), (0, h * 0.33, 0), (0, h * 0.66, 0), (0, h, 0)], [0.175, 0.154, 0.132, 0.110], 18, off=0.4)
    k.lathe("concrete", [(0.110, h), (0.095, h + 0.02), (0.0, h + 0.03)], 18, caps=False)
    if not k.far:
        y, s = 2.0, 1
        while y < 8.0:  # climbing bolts
            r = 0.175 - y * 0.0072
            k.tube("galv", [(s * r * 0.8, y, 0), (s * (r + 0.15), y, 0)], 0.009, 6)
            k.lathe("galv", [(0.018, 0), (0.018, 0.012)], 6, (s * (r + 0.15), y, 0), normal=(s, 0, 0))
            y, s = y + 0.45, -s


@piece
def pole_concrete(k):
    concrete_shaft(k)
    crossarm(k, 8.65, 0.90, 0.155, (-0.80, 0.30, 0.80), True)
    crossarm(k, 8.05, 0.90, 0.160, (-0.80, 0.30, 0.80), True)
    crossarm(k, 7.10, 0.60, 0.165, (), True, braces=False)
    for x in (-0.5, -0.2, 0.2, 0.5):
        shackle(k, x, 7.20, 0.165)
    for y in (8.65, 8.05, 7.10, 5.6):
        band(k, 0.177 - y * 0.0072, y - 0.10, 0.045)
    for s in (-1, 1):
        k.beam("galv", (0, 5.6, 0.14), (s * 0.30, 5.6, 0.14), 0.05, 0.05)
        shackle(k, s * 0.27, 5.68, 0.14)
    k.wrap("pole_ad_3", 0.170, -52, 52, 1.90, 2.65, 5, both=True)
    k.tube("galv", [(0.12, -0.1, -0.135), (0.115, 2.7, -0.125)], 0.020, 7)
    if not k.far:
        k.box("white", (0, 2.95, 0.157), (0.08, 0.18, 0.006))


@piece
def pole_concrete_transformer(k):
    concrete_shaft(k)
    crossarm(k, 8.65, 0.90, 0.155, (-0.80, 0.30, 0.80), True)
    crossarm(k, 7.85, 0.90, 0.160, (), True)
    for x in (-0.62, -0.38, 0.38, 0.62):  # fused cut-outs
        k.lathe("porcelain", [(0.030, -0.15), (0.052, -0.12), (0.034, -0.08), (0.052, -0.04), (0.034, 0.0), (0.052, 0.04), (0.030, 0.10)], 9, (x, 7.66, 0.22))
        k.tube("rubber", [(x, 7.78, 0.22), (x * 1.1, 8.2, 0.24), (x * 1.28, 8.74, 0.16)], 0.008, 4)
    for s in (-1, 1):  # one can each side on a steel frame
        for z in (-0.17, 0.17):
            k.beam("galv", (0, 5.72, z), (s * 0.80, 5.72, z), 0.06, 0.09)
            k.beam("galv", (s * 0.12, 5.10, z), (s * 0.70, 5.68, z), 0.05, 0.05)
        k.box("galv", (s * 0.47, 5.785, 0), (0.60, 0.03, 0.46), 0.003)
        transformer(k, s * 0.47, 5.80, 0, 1.12)
        for i in (-1, 1):
            x = s * 0.47 + i * 0.12
            k.tube("rubber", [(x, 6.82, 0), (x, 7.15, 0.12), (s * (0.5 + i * s * 0.12), 7.52, 0.22)], 0.009, 4)
        k.tube("rubber", [(s * 0.47, 6.42, 0.36), (s * 0.40, 6.15, 0.40), (s * 0.16, 6.05, 0.20), (s * 0.12, 5.2, 0.15)], 0.016, 5)
    crossarm(k, 4.95, 0.60, 0.170, (), True, braces=False)
    for x in (-0.5, -0.2, 0.2, 0.5):
        shackle(k, x, 5.05, 0.17)
    for y in (8.65, 7.85, 5.72, 5.10, 4.95):
        band(k, 0.177 - y * 0.0072, y - 0.09, 0.045)
    k.wrap("pole_ad_1", 0.170, -52, 52, 1.90, 2.65, 5, both=True)


def tram_mast(k):
    """A stepped steel mast in municipal green, with a cast collar at each step."""
    k.lathe("green", [(0.20, 0.0), (0.20, 0.10), (0.165, 0.16), (0.150, 0.62), (0.165, 0.66), (0.165, 0.72), (0.112, 0.78)], 16, caps=False)
    k.tube("green", [(0, 0.7, 0), (0, 3.2, 0)], 0.110, 14, caps=False)
    k.lathe("green", [(0.110, 3.12), (0.128, 3.15), (0.128, 3.24), (0.094, 3.32)], 14, caps=False)
    k.tube("green", [(0, 3.2, 0), (0, 5.4, 0)], 0.092, 14, caps=False)
    k.lathe("green", [(0.092, 5.32), (0.108, 5.35), (0.108, 5.43), (0.076, 5.50)], 14, caps=False)
    k.tube("green", [(0, 5.4, 0), (0, 7.5, 0)], 0.074, 14, caps=False)
    k.lathe("green", [(0.074, 7.46), (0.095, 7.49), (0.095, 7.53), (0.035, 7.58), (0.060, 7.64), (0.060, 7.70), (0.0, 7.80)], 14, caps=False)
    if not k.far:
        for i in range(8):  # fluting on the base
            k.box("green", ang(22.5 + 45 * i, 0.158, 0.39), (0.022, 0.40, 0.022), 0.006)
        k.box("iron", (0, 1.15, 0.108), (0.09, 0.14, 0.012), 0.003)


def strain(k, a, b):
    """A span wire's end: two egg insulators and a turnbuckle between a and b."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    k.tube("galv", [a, b], 0.005, 4)
    for t in (0.35, 0.75):
        p = a.lerp(b, t)
        k.lathe("porcelain", [(0.0, -0.05), (0.028, -0.034), (0.032, -0.012), (0.020, 0.0), (0.032, 0.012), (0.028, 0.034), (0.0, 0.05)], 8, p, normal=d, caps=False)
    if not k.far:
        k.tube("rust", [a + d * 0.03, a + d * 0.15], 0.013, 6)


@piece
def tram_pole(k):
    tram_mast(k)
    band(k, 0.074, 6.40, 0.06)
    k.ring("galv", (0, 6.40, 0.105), 0.026, 0.008, 12, 5, (1, 0, 0))
    strain(k, (0, 6.40, 0.13), (0, 6.36, 0.68))
    band(k, 0.074, 6.95, 0.05)
    k.tube("rust", [(0, 6.95, -0.08), (0, 6.95, -0.16), (0, 6.90, -0.18)], 0.010, 5)
    k.wrap("pole_ad_1", 0.114, -80, 80, 1.75, 2.35, 5, both=True)


@piece
def tram_pole_arm(k):
    tram_mast(k)
    for y in (6.05, 7.05):
        band(k, 0.074, y, 0.08)
    k.tube("green", [(0, 6.05, 0.05), (0, 6.05, 3.35)], [0.034, 0.028], 10)
    k.ball("green", (0, 6.05, 3.38), 0.045, 10)
    k.tube("galv", [(0, 7.05, 0.07), (0, 6.09, 2.55)], 0.010, 5)
    scroll = []
    for i in range(17):  # wrought scroll under the arm
        a = i / 16 * TAU * 1.15
        r = 0.27 * (1 - i / 20)
        scroll.append((0, 5.72 + r * math.sin(a - 0.4) * 0.95, 0.42 + r * math.cos(a + 2.4)))
    k.tube("green", scroll, 0.011, 5)
    k.tube("green", [(0, 5.35, 0.08), (0, 5.62, 0.52), (0, 5.90, 0.95), (0, 6.03, 1.45)], 0.014, 6, bend=3)
    for z in (1.75, 3.10):
        hanger(k, 0, 5.70, z, 0.33)


def hanger(k, x, y, z, up):
    """The bell that holds the trolley wire; the wire itself runs along x at y."""
    k.tube("galv", [(x, y + 0.10, z), (x, y + up, z)], 0.008, 5)
    k.lathe("porcelain", [(0.018, 0.05), (0.045, 0.06), (0.040, 0.095), (0.022, 0.11), (0.030, 0.13), (0.0, 0.15)], 10, (x, y, z))
    k.beam("brass", (x - 0.11, y + 0.022, z), (x + 0.11, y + 0.022, z), 0.012, 0.03)
    k.tube("brass", [(x, y + 0.02, z), (x, y + 0.06, z)], 0.011, 6)


@piece
def tram_hanger(k):
    # Origin at the trolley wire. The span wire crosses 0.18 above, along z.
    hanger(k, 0, 0, 0, 0.18)
    for s in (-1, 1):
        strain(k, (0, 0.18, s * 0.02), (0, 0.185, s * 0.62))


# --- Lamps and signals --------------------------------------------------------------------------

def fluted_base(k, strip, r, h):
    k.lathe(strip, [(r * 1.75, 0.0), (r * 1.75, 0.07), (r * 1.5, 0.12), (r * 1.35, h * 0.75), (r * 1.55, h * 0.80), (r * 1.55, h * 0.86), (r * 1.1, h)], 16, caps=False)
    if not k.far:
        for i in range(8):
            k.tube(strip, [ang(i * 45, r * 1.46, 0.13), ang(i * 45, r * 1.33, h * 0.74)], 0.013, 5)


@piece
def lamp_ginza(k):
    # Twin opal lanterns standing on a bow-shaped arm: the avenue's lamps before the 1968 rebuilding.
    fluted_base(k, "white", 0.085, 0.75)
    k.tube("white", [(0, 0.7, 0), (0, 2.6, 0), (0, 4.62, 0)], [0.082, 0.068, 0.054], 14, caps=False)
    k.lathe("white", [(0.054, 4.52), (0.085, 4.56), (0.085, 4.62), (0.050, 4.68), (0.050, 4.80), (0.070, 4.83), (0.0, 4.98)], 14, caps=False)
    k.lathe("white", [(0.066, 2.62), (0.084, 2.65), (0.084, 2.69), (0.064, 2.72)], 14, caps=False)
    bow = [(-0.74 + 0.074 * i, 4.60 + 0.11 * abs(-1 + 0.1 * i) ** 1.7, 0) for i in range(21)]
    k.tube("white", bow, [0.026 + 0.016 * (1 - abs(-1 + 0.1 * i)) for i in range(21)], 10)
    for s in (-1, 1):
        x = s * 0.66
        k.lathe("white", [(0.030, 4.68), (0.055, 4.72), (0.100, 4.80), (0.128, 4.83), (0.128, 4.86), (0.10, 4.87)], 14, (x, 0, 0))
        with k.part("glow"):
            k.lathe("=glow_mercury", [(0.108, 4.865), (0.150, 4.96), (0.172, 5.10), (0.166, 5.24), (0.128, 5.33)], 16, (x, 0, 0))
        k.lathe("white", [(0.128, 5.325), (0.158, 5.335), (0.158, 5.355), (0.105, 5.39), (0.060, 5.43), (0.024, 5.45), (0.030, 5.49), (0.0, 5.55)], 14, (x, 0, 0))
        if not k.far:
            for i in range(6):  # the lantern's ribs
                k.tube("white", [ang(i * 60, r + 0.004, y) for r, y in ((0.110, 4.865), (0.152, 4.96), (0.174, 5.10), (0.168, 5.24), (0.130, 5.33))], 0.006, 4)
                k.parts[""].verts[-20:] = [v + (k.stack[-1].to_3x3() @ Vector((x, 0, 0))) for v in k.parts[""].verts[-20:]]
    k.box("iron", (0, 1.05, 0.078), (0.09, 0.16, 0.010), 0.003)


@piece
def lamp_suzuran(k):
    # The shopping streets' "lily of the valley" lamp: three opal bells on curling stems.
    fluted_base(k, "green", 0.060, 0.60)
    k.tube("green", [(0, 0.55, 0), (0, 3.70, 0)], [0.056, 0.042], 12, caps=False)
    k.lathe("green", [(0.042, 3.62), (0.066, 3.66), (0.066, 3.72), (0.035, 3.80), (0.020, 4.15), (0.034, 4.19), (0.0, 4.32)], 12, caps=False)
    for a in (0, 120, 240):
        with k.at(ry=a):
            k.tube("green", [(0, 3.66, 0.04), (0, 3.92, 0.13), (0, 4.10, 0.28), (0, 4.12, 0.44), (0, 4.02, 0.54), (0, 3.90, 0.55)], 0.015, 7, bend=3)
            if not k.far:
                k.tube("green", [(0, 3.78, 0.08), (0, 3.80, 0.22), (0, 3.90, 0.30), (0, 3.98, 0.25), (0, 3.95, 0.18)], 0.008, 5, bend=3)
            k.lathe("brass", [(0.018, 3.915), (0.052, 3.90), (0.060, 3.86), (0.052, 3.855)], 12, (0, 0, 0.55))
            with k.part("glow"):
                k.lathe("=glow_warm", [(0.052, 3.858), (0.082, 3.80), (0.100, 3.70), (0.118, 3.61), (0.150, 3.565), (0.138, 3.560), (0.06, 3.60), (0.0, 3.61)], 14, (0, 0, 0.55), caps=False)


@piece
def lamp_pole_arm(k):
    # For the side of a utility pole. Origin where it meets the pole; the lamp hangs forward.
    k.box("rust", (0, 0, 0.006), (0.07, 0.26, 0.012), 0.002)
    k.tube("galv", [(0, 0.05, 0.01), (0, 0.20, 0.10), (0, 0.28, 0.30), (0, 0.27, 0.62), (0, 0.21, 0.72), (0, 0.13, 0.74)], 0.014, 7, bend=3)
    k.tube("galv", [(0, -0.09, 0.01), (0, 0.26, 0.40)], 0.008, 5)
    k.lathe("white", [(0.020, 0.15), (0.040, 0.13), (0.046, 0.07), (0.090, 0.050), (0.205, -0.030), (0.210, -0.040), (0.200, -0.034), (0.085, 0.040), (0.03, 0.05)], 18, (0, 0, 0.74), caps=False)
    with k.part("glow"):
        k.lathe("=glow_warm", [(0.016, 0.045), (0.020, 0.02), (0.040, -0.025), (0.042, -0.050), (0.026, -0.078), (0.0, -0.088)], 12, (0, 0, 0.74), caps=False)


@piece
def traffic_signal(k):
    # One face, over the road from the kerb at the driver's left. Green, amber, red from the left.
    k.lathe("galv", [(0.17, 0), (0.17, 0.05), (0.125, 0.08), (0.11, 0.35), (0.095, 0.38)], 14, caps=False)
    k.tube("galv", [(0, 0.3, 0), (0, 5.9, 0)], [0.092, 0.070], 14, caps=False)
    k.lathe("galv", [(0.070, 5.9), (0.080, 5.91), (0.0, 5.97)], 14, caps=False)
    k.tube("galv", [(0, 5.10, 0), (0.6, 5.42, 0), (1.3, 5.52, 0), (3.05, 5.52, 0)], 0.038, 10, bend=3)
    k.tube("galv", [(0, 5.80, 0), (2.0, 5.56, 0)], 0.009, 5)
    band(k, 0.074, 5.10, 0.09)
    cx, y, z = 2.35, 5.18, 0.10
    for x in (cx - 0.38, cx + 0.38):
        k.box("galv", (x, 5.44, 0.03), (0.05, 0.20, 0.10), 0.004)
    k.sheet("zebra", lambda u, v: (cx + (u - 0.5) * 1.52, y + (v - 0.5) * 0.76, z - 0.075), 1, 1, False)
    k.box("green", (cx, y, z - 0.088), (1.54, 0.78, 0.022), 0.004)
    k.box("green", (cx, y, z), (1.13, 0.37, 0.15), 0.03)
    for i, name in enumerate(("green", "amber", "red")):
        x = cx + (i - 1) * 0.355
        k.ring("iron", (x, y, z + 0.078), 0.135, 0.012, 20, 5, (0, 0, 1))
        with k.part(name):
            k.lathe(f"=lens_{name}", [(0.128, 0.0), (0.110, 0.016), (0.070, 0.028), (0.0, 0.034)], 18, (x, y, z + 0.074), normal=(0, 0, 1), caps=False)

        def hood(u, v, x=x):  # a visor, open underneath
            a = math.radians(-125 + 250 * u)
            return (x + 0.147 * math.sin(a), y + 0.147 * math.cos(a), z + 0.075 + (1 - v) * (0.20 + 0.05 * math.cos(a)))
        k.sheet("green", hood, 14, 1)
    k.box("green", (0.0, 1.45, 0.17), (0.34, 0.55, 0.22), 0.012)  # the controller
    k.box("galv", (0.12, 1.45, 0.285), (0.02, 0.07, 0.02), 0.003)
    for y_ in (1.25, 1.65):
        band(k, 0.088, y_, 0.05)
    k.tube("galv", [(0.0, 1.72, 0.11), (0.0, 4.9, 0.10)], 0.013, 6)


# --- Police box -------------------------------------------------------------------------------------

@piece
def police_box(k):
    W, D, H, t = 3.3, 2.7, 2.75, 0.14
    k.box("granite", (0, 0.06, 0.08), (W + 0.24, 0.12, D + 0.40), 0.015)
    with k.at(0, 0.12, 0):
        door, win = (-1.25, -0.30, 0.0, 2.10), (0.10, 1.35, 0.85, 2.10)
        k.wall("tile", W, H, t, [door, win], (0, 0, D / 2 - t / 2))
        for s in (-1, 1):
            k.wall("tile", D - 2 * t, H, t, [(-0.70, 0.70, 0.95, 2.10)], (s * (W / 2 - t / 2), 0, 0), 90 * s)
        k.wall("tile", W, H, t, [], (0, 0, -D / 2 + t / 2), 180)
        for x in (-W / 2, W / 2):  # corner piers and plinth
            for z in (-D / 2, D / 2):
                k.box("concrete", (x, H / 2, z), (0.20, H, 0.20), 0.012)
        k.box("concrete", (0, H + 0.09, 0.14), (W + 0.50, 0.18, D + 0.74), 0.02)  # flat roof and canopy
        k.box("galv", (0, H + 0.19, 0.14), (W + 0.54, 0.03, D + 0.78), 0.004)
        k.box("cream", (0, H - 0.01, 0), (W - 2 * t, 0.02, D - 2 * t))
        k.box("concrete", (0, 0.01, 0), (W - 2 * t, 0.02, D - 2 * t))

        def window(x0, x1, y0, y1, z, bars):
            k.box("white", ((x0 + x1) / 2, y0, z), (x1 - x0, 0.05, 0.09), 0.004)
            k.box("white", ((x0 + x1) / 2, y1, z), (x1 - x0, 0.05, 0.09), 0.004)
            for i in range(bars + 1):
                k.box("white", (x0 + (x1 - x0) * i / bars, (y0 + y1) / 2, z), (0.045, y1 - y0, 0.07), 0.004)
            k.box("white", ((x0 + x1) / 2, y0 + (y1 - y0) * 0.62, z), (x1 - x0, 0.03, 0.05), 0.003)
            with k.part("glass"):
                k.box("=glass", ((x0 + x1) / 2, (y0 + y1) / 2, z), (x1 - x0, y1 - y0, 0.006))
        window(win[0], win[1], win[2], win[3], D / 2 - 0.06, 3)
        for s in (-1, 1):
            with k.at(s * (W / 2 - 0.06), 0, 0, ry=90 * s):
                window(-0.70, 0.70, 0.95, 2.10, 0, 3)
        for x in (door[0], door[1]):
            k.box("white", (x, 1.05, D / 2 - 0.05), (0.06, 2.10, 0.12), 0.005)
        k.box("white", ((door[0] + door[1]) / 2, 2.12, D / 2 - 0.05), (0.98, 0.07, 0.12), 0.005)
        # A half-glazed door, standing open into the room.
        with k.at(door[0] + 0.05, 0.03, D / 2 - 0.12, ry=78):
            for x in (0.04, 0.82):
                k.box("white", (x, 1.02, 0), (0.08, 2.02, 0.04), 0.004)
            for y in (0.05, 0.85, 1.99):
                k.box("white", (0.43, y, 0), (0.72, 0.10, 0.038), 0.004)
            k.box("white", (0.43, 0.45, 0), (0.72, 0.75, 0.018))
            k.ball("brass", (0.80, 0.98, 0.045), 0.026, 8)
            with k.part("glass"):
                k.box("=glass", (0.43, 1.42, 0), (0.72, 1.06, 0.005))
        # Inside: desk, chair, telephone, cupboard, the ward map.
        k.box("plank", (0.55, 0.74, 0.35), (1.15, 0.04, 0.60), 0.005)
        for x in (0.02, 1.08):
            k.box("plank", (x, 0.37, 0.35), (0.05, 0.72, 0.54), 0.004)
        k.box("plank", (0.55, 0.60, 0.61), (1.05, 0.24, 0.02))
        k.box("plank", (0.55, 0.44, -0.30), (0.42, 0.04, 0.42), 0.008)
        for x in (0.37, 0.73):
            k.box("plank", (x, 0.45, -0.49), (0.04, 0.90, 0.04))
            k.box("plank", (x, 0.21, -0.12), (0.04, 0.42, 0.04))
        k.box("plank", (0.55, 0.78, -0.49), (0.40, 0.16, 0.025))
        k.box("grey", (-1.10, 0.85, -0.95), (0.80, 1.70, 0.42), 0.01)
        k.box("iron", (0.90, 0.81, 0.36), (0.17, 0.11, 0.18), 0.03)
        k.tube("iron", [(0.80, 0.90, 0.36), (0.83, 0.92, 0.36), (0.97, 0.92, 0.36), (1.00, 0.90, 0.36)], 0.018, 6)
        k.sign("tram_lines", (0.40, 1.60, -D / 2 + t + 0.012), 0.60, 0.80)
        k.sign("typhoon_notice", (-0.25, 1.62, -D / 2 + t + 0.012), 0.42, 0.56)
        with k.part("glow"):
            k.lathe("=glow_warm", [(0.05, 2.70), (0.13, 2.66), (0.15, 2.58), (0.11, 2.50), (0.0, 2.47)], 14, (0.1, 0, 0.1), caps=False)
        # The red lamp over the door, the name board, notices.
        k.lathe("brass", [(0.045, 0.0), (0.045, 0.02), (0.020, 0.04), (0.020, 0.13)], 10, ((door[0] + door[1]) / 2, 2.46, D / 2), normal=(0, 0, 1))
        k.lathe("brass", [(0.05, 2.54), (0.065, 2.555), (0.02, 2.58)], 12, ((door[0] + door[1]) / 2, 0, D / 2 + 0.16), caps=False)
        with k.part("red"):
            k.ball("=lamp_red", ((door[0] + door[1]) / 2, 2.455, D / 2 + 0.16), 0.105, 18)
        k.box("white", (0.72, 2.46, D / 2 + 0.035), (1.44, 0.38, 0.05), 0.006)
        k.sign("sign_police", (0.72, 2.46, D / 2 + 0.0615), 1.40, 0.35)
        k.box("plank", (0.725, 0.44, D / 2 + 0.02), (1.06, 0.62, 0.04), 0.005)
        k.sign("typhoon_notice", (0.42, 0.44, D / 2 + 0.042), 0.40, 0.53)
        k.sign("poster_4", (1.00, 0.44, D / 2 + 0.042), 0.36, 0.54)
        k.tube("galv", [(1.72, H, -1.42), (1.72, 0.0, -1.42)], 0.035, 8)


# --- Telephones -----------------------------------------------------------------------------------------

def rounded(hw, z0, z1, y, r, n=5):
    """A rounded rectangle outline, level at y, or sloping if y is (front, back)."""
    pts = []
    yf, yb = y if isinstance(y, tuple) else (y, y)
    for cx, cz, a0 in ((hw - r, z1 - r, 0), (-hw + r, z1 - r, 90), (-hw + r, z0 + r, 180), (hw - r, z0 + r, 270)):
        for i in range(n):
            a = math.radians(a0 + 90 * i / (n - 1))
            z = cz + r * math.sin(a)
            pts.append((cx + r * math.cos(a), yb + (yf - yb) * (z - z0) / (z1 - z0), z))
    return pts


def telephone(k, colour):
    """Our own coin telephone in the 1955 pattern: sloping face, dial, coin return, handset on top."""
    n = 5 if not k.far else 2
    k.loft(colour, [rounded(0.108, -0.095, 0.105, 0.012, 0.022, n), rounded(0.110, -0.097, 0.107, 0.030, 0.022, n), rounded(0.108, -0.095, 0.102, 0.105, 0.024, n),
                    rounded(0.100, -0.088, 0.068, 0.205, 0.026, n), rounded(0.088, -0.078, 0.038, 0.248, 0.028, n), rounded(0.070, -0.060, 0.015, 0.262, 0.028, n)])
    for x in (-0.085, 0.085):
        for z in (-0.07, 0.08):
            k.lathe("rubber", [(0.012, 0), (0.012, 0.014)], 6, (x, 0, z))
    slope = math.degrees(math.atan2(0.034, 0.100))
    with k.at(0, 0.155, 0.0870, rx=-slope):
        k.lathe("chrome", [(0.060, 0.0), (0.060, 0.006), (0.056, 0.008)], 22, normal=(0, 0, 1))

        def face(u, v):
            a = TAU * u
            return (0.057 * v * math.sin(a), 0.057 * v * math.cos(a), 0.0088)
        R = k.region("dial")
        m = k.sides(22, 10)
        ps = [(0.057 * math.cos(TAU * i / m), 0.057 * math.sin(TAU * i / m), 0.0088) for i in range(m)]
        k.put(ps, [(list(range(m)), [R(0.5 + 0.484 * math.cos(TAU * i / m), 0.5 + 0.484 * math.sin(TAU * i / m)) for i in range(m)], "street_print", False)], closed=False)
        k.sign("phone_card", (0, 0.076, 0.004), 0.10, 0.030)
    k.box("iron", (0.045, 0.058, 0.1045), (0.066, 0.052, 0.008), 0.002)
    k.sign("coin_label", (0.045, 0.070, 0.1090), 0.050, 0.020)
    k.box("chrome", (0.045, 0.050, 0.1070), (0.040, 0.020, 0.006), 0.002)
    k.box("chrome", (0.040, 0.266, -0.030), (0.045, 0.008, 0.030), 0.002)  # the 10 yen slot
    for x in (-0.055, 0.055):
        k.box(colour, (x, 0.272, -0.025), (0.018, 0.024, 0.050), 0.004)
    k.tube(colour, [(-0.105, 0.272, -0.025), (-0.075, 0.298, -0.025), (0, 0.304, -0.025), (0.075, 0.298, -0.025), (0.105, 0.272, -0.025)], 0.0135, 9, bend=2)
    for s in (-1, 1):
        k.lathe(colour, [(0.018, 0.024), (0.031, 0.008), (0.033, -0.010), (0.026, -0.018)], 14, (s * 0.108, 0.268, -0.025), normal=(s * 0.25, 1, 0))
    if not k.far:  # curly cord
        pts = []
        for i in range(72):
            t = i / 71
            a = i * TAU / 6
            c = Vector((-0.115 - 0.05 * math.sin(math.pi * t), 0.245 - 0.20 * t - 0.03 * math.sin(math.pi * t), -0.03 - 0.03 * t))
            pts.append(c + Vector((0.008 * math.cos(a), 0, 0.008 * math.sin(a))))
        k.tube(colour, pts, 0.0026, 3, least=3)


@piece
def red_phone(k):
    # The telephone alone, for a shop counter: origin under it.
    telephone(k, "red")


@piece
def red_phone_stand(k):
    k.box("plank", (0, 0.86, 0), (0.46, 0.03, 0.36), 0.005)
    k.box("plank", (0, 0.45, 0), (0.40, 0.022, 0.30), 0.004)
    for x in (-0.20, 0.20):
        for z in (-0.15, 0.15):
            k.box("plank", (x, 0.42, z), (0.035, 0.85, 0.035), 0.004)
        k.box("plank", (x, 0.80, 0), (0.020, 0.07, 0.28))
    for z in (-0.15, 0.15):
        k.box("plank", (0, 0.80, z), (0.38, 0.07, 0.020))
    for i, (x, t) in enumerate(((-0.11, 0.05), (-0.055, 0.045), (0.0, 0.05))):  # directories
        k.box(("canvas", "navy", "canvas")[i], (x, 0.575, 0.0), (t, 0.23, 0.17), 0.004)
    for x in (-0.19, 0.19):
        k.box("plank", (x, 1.10, -0.155), (0.025, 0.46, 0.025))
    k.box("white", (0, 1.28, -0.140), (0.50, 0.13, 0.018), 0.003)
    k.sign("sign_phone", (0, 1.28, -0.1305), 0.49, 0.082 * 1.35)
    with k.at(0, 0.875, 0.02):
        telephone(k, "red")


@piece
def phone_box(k):
    # The 1954 steel box: cream body, red roof, named for the red-crowned crane.
    w, h = 0.90, 2.12
    k.box("concrete", (0, 0.05, 0), (1.02, 0.10, 1.02), 0.012)
    c = w / 2 - 0.035
    for x in (-c, c):
        for z in (-c, c):
            k.box("cream", (x, 0.10 + h / 2, z), (0.075, h, 0.075), 0.010)
    for a in range(4):
        with k.at(ry=90 * a):
            k.box("cream", (0, 0.16, c), (w - 0.14, 0.12, 0.05), 0.005)
            k.box("cream", (0, 2.12, c), (w - 0.14, 0.20, 0.06), 0.005)
            k.box("cream", (0, 0.53, c), (w - 0.14, 0.62, 0.022))
            if a != 2:
                k.box("cream", (0, 0.53, c + 0.014), (w - 0.30, 0.44, 0.012), 0.005)
            for y in (0.86, 1.24, 1.62, 2.01):
                k.box("cream", (0, y, c), (w - 0.14, 0.040, 0.045), 0.004)
            k.box("cream", (0, 1.43, c), (0.030, 1.18, 0.040), 0.004)
            with k.part("glass"):
                k.box("=glass", (0, 1.43, c), (w - 0.14, 1.16, 0.005))
            k.sign("sign_phone", (0, 2.12, c + 0.0315), 0.74, 0.74 / 6 * 1.25)
    k.box("chrome", (0.31, 1.10, c + 0.045), (0.020, 0.20, 0.030), 0.004)  # the door's pull, hinges
    for y in (0.35, 1.10, 1.90):
        k.tube("galv", [(-c - 0.02, y - 0.05, c + 0.04), (-c - 0.02, y + 0.05, c + 0.04)], 0.012, 6)
    n = 5 if not k.far else 2
    k.loft("red", [rounded(0.515, -0.515, 0.515, 2.22, 0.05, n), rounded(0.525, -0.525, 0.525, 2.245, 0.05, n), rounded(0.525, -0.525, 0.525, 2.285, 0.05, n),
                   rounded(0.44, -0.44, 0.44, 2.36, 0.08, n), rounded(0.27, -0.27, 0.27, 2.42, 0.10, n), rounded(0.12, -0.12, 0.12, 2.44, 0.06, n)])
    # Inside: the blue wall telephone, a shelf of directories, the light.
    k.box("rubber", (0, 0.108, 0), (0.80, 0.016, 0.80))
    k.box("galv", (0, 1.25, -c + 0.05), (0.42, 0.75, 0.02), 0.003)
    k.box("poly", (0.02, 1.32, -c + 0.14), (0.26, 0.40, 0.15), 0.02)
    with k.at(0.02, 1.38, -c + 0.216):
        k.lathe("chrome", [(0.060, 0.0), (0.060, 0.006), (0.054, 0.008)], 18, normal=(0, 0, 1))
        R, m = k.region("dial"), k.sides(18, 8)
        k.put([(0.056 * math.cos(TAU * i / m), 0.056 * math.sin(TAU * i / m), 0.009) for i in range(m)],
              [(list(range(m)), [R(0.5 + 0.48 * math.cos(TAU * i / m), 0.5 + 0.48 * math.sin(TAU * i / m)) for i in range(m)], "street_print", False)], closed=False)
        k.sign("phone_card", (0, 0.095, 0.002), 0.13, 0.05)
        k.sign("coin_label", (0.06, -0.18, 0.002), 0.07, 0.035)
    k.tube("iron", [(-0.145, 1.24, -c + 0.17), (-0.165, 1.27, -c + 0.15), (-0.165, 1.43, -c + 0.15), (-0.145, 1.46, -c + 0.17)], 0.013, 7)
    k.tube("rubber", [(-0.15, 1.24, -c + 0.17), (-0.16, 1.02, -c + 0.20), (-0.05, 0.98, -c + 0.18), (-0.04, 1.12, -c + 0.15)], 0.006, 5)
    k.box("galv", (0, 0.92, -c + 0.15), (0.66, 0.02, 0.24), 0.003)
    for i in range(3):
        k.box(("canvas", "navy", "canvas")[i], (-0.20 + i * 0.03, 0.955 + i * 0.045, -c + 0.15), (0.20, 0.042, 0.17), 0.004)
    with k.part("glow"):
        k.lathe("=glow_warm", [(0.16, 2.20), (0.16, 2.17), (0.10, 2.13), (0.0, 2.12)], 14, caps=False)


# --- The food stall ------------------------------------------------------------------------------------------

def spoked_wheel(k, c, R, tyre, spokes, strip_rim, strip_spoke, axis=(1, 0, 0), hub=0.03, hub_w=0.05, sr=0.006):
    k.ring("rubber", c, R - tyre, tyre, 28, 6, axis)
    k.ring(strip_rim, c, R - tyre * 2.1, tyre * 0.75, 28, 5, axis)
    c, ax = Vector(c), Vector(axis).normalized()
    q = Vector((0, 1, 0)).rotation_difference(ax)
    k.lathe(strip_rim, [(hub * 0.6, -hub_w), (hub, -hub_w), (hub, -hub_w * 0.7), (hub * 0.6, -hub_w * 0.6), (hub * 0.6, hub_w * 0.6), (hub, hub_w * 0.7), (hub, hub_w), (hub * 0.6, hub_w)], 10, c, normal=ax)
    m = spokes if not k.far else spokes // 2
    for i in range(m):
        a = TAU * i / m
        side = ax * (hub_w * 0.8 * (1 if i % 2 else -1))
        k.tube(strip_spoke, [c + side + q @ Vector((hub * 0.8 * math.cos(a), 0, hub * 0.8 * math.sin(a))), c + q @ Vector(((R - tyre * 2.2) * math.cos(a + 0.12), 0, (R - tyre * 2.2) * math.sin(a + 0.12)))], sr, 3, caps=False, least=3)


def cloth(k, look, w, h, panels, y, z, sway=0.018, loops=True):
    """Noren: separate panels hung on a pole, each with its own folds."""
    p = w / panels
    for i in range(panels):
        x0, ph = -w / 2 + i * p, k.rng.uniform(0, 6)

        def fn(u, v, x0=x0, ph=ph):
            d = 1 - v
            fold = math.sin(u * 7.5 + ph) * sway * (0.35 + d) + math.sin(u * 3 + ph * 2) * sway * 1.4 * d
            return (x0 + 0.006 + (p - 0.012) * u + 0.010 * math.sin(ph + d * 3) * d, y - h * d - 0.006 * math.sin(u * 5 + ph), z + fold)
        k.sheet(look, fn, 9, 4, cut=(i / panels, (i + 1) / panels, 0, 1))
        if loops and not k.far:
            for u in (0.12, 0.5, 0.88):
                x = x0 + p * u
                k.sheet(look, lambda a, b, x=x: (x + (a - 0.5) * 0.045, y - 0.01 + 0.027 * math.sin(b * math.pi) + 0.0 * b, z + 0.022 * math.cos(b * math.pi)), 1, 6, cut=(0.01, 0.03, 0.88, 0.97))


def bottle(k, x, y, z, low=False):
    prof = [(0.036, 0.0), (0.0375, 0.01), (0.0375, 0.165), (0.030, 0.205), (0.0145, 0.245), (0.0135, 0.280)]
    if low:
        prof = [(0.0375, 0.150), (0.030, 0.205), (0.0145, 0.245), (0.0135, 0.280)]
    k.lathe("bottle", prof, 9 if not low else 7, (x, y, z), caps=False)
    k.lathe("brass", [(0.0150, 0.274), (0.0150, 0.286), (0.0, 0.290)], 7, (x, y, z), caps=False)
    if not low:
        with k.at(x, y, z):
            k.wrap("beer_label", 0.0382, -75, 75, 0.05, 0.14, 4)


def stool(k, x, z, ry=0.0):
    with k.at(x, 0, z, ry=ry):
        k.lathe("plank", [(0.150, 0.44), (0.155, 0.45), (0.155, 0.47), (0.14, 0.478)], 12)
        for s in (-1, 1):
            for sz in (-0.09, 0.09):
                k.beam("plank", (s * 0.15, 0.0, sz + 0.015 * s), (-s * 0.09, 0.44, sz + 0.015 * s), 0.024, 0.030, up=(0, 0, 1))
            k.tube("plank", [(s * 0.13, 0.06, -0.10), (s * 0.13, 0.06, 0.10)], 0.010, 5)


def paper_lantern(k, look, y, r=0.17, h=0.44):
    """Hung from y: a red or white chochin between black hoops."""
    k.ring("iron", (0, y - 0.03, 0), 0.028, 0.004, 10, 4, (1, 0, 0))
    k.lathe("iron", [(0.0, y - 0.055), (r * 0.50, y - 0.06), (r * 0.56, y - 0.065), (r * 0.56, y - 0.10), (r * 0.48, y - 0.10)], 14, caps=False)
    b = y - 0.10
    with k.part("glow"):
        m = 12 if not k.far else 5
        prof = []
        for i in range(m + 1):
            t = i / m
            prof.append((r * (0.52 + 0.48 * math.sin(math.pi * t) ** 0.55), b - h + h * t))
        k.lathe(None, prof, 20, caps=False, region=look, least=8)
    k.lathe("iron", [(r * 0.48, b - h), (r * 0.56, b - h), (r * 0.56, b - h - 0.035), (r * 0.40, b - h - 0.04)], 14)
    if not k.far:
        k.tube("red", [(0, b - h - 0.03, 0), (0, b - h - 0.09, 0)], [0.004, 0.014], 6)


@piece
def yatai(k):
    # A noodle cart, pulled by hand: two big wheels, a counter, a plank roof and a skirt of red cloth.
    L, D, y0 = 1.90, 0.86, 0.46
    for x in (-L / 2 + 0.04, L / 2 - 0.04):
        for z in (-D / 2 + 0.03, D / 2 - 0.03):
            k.box("plank", (x, 1.16, z), (0.055, 1.62, 0.055), 0.004)
    for z in (-0.28, 0.28):  # the shafts run through and become the handles
        k.beam("plank", (-L / 2 - 0.62, 0.52, z), (L / 2, 0.44, z), 0.055, 0.07, 0.006)
    k.tube("plank", [(-L / 2 - 0.58, 0.525, -0.30), (-L / 2 - 0.58, 0.525, 0.30)], 0.018, 8)
    k.box("plank", (0, y0 + 0.02, 0), (L, 0.035, D - 0.04))
    for i in range(3):  # boarded sides
        y = y0 + 0.10 + 0.148 * i
        k.box("plank", (0, y, D / 2 - 0.02), (L - 0.10, 0.142, 0.018), 0.004)
        k.box("plank", (0, y, -D / 2 + 0.02), (L - 0.10, 0.142, 0.018))
        for s in (-1, 1):
            k.box("plank", (s * (L / 2 - 0.03), y, 0), (0.018, 0.142, D - 0.10))
    k.box("plank", (0, 0.93, D / 2 + 0.10), (L + 0.14, 0.032, 0.34), 0.006)  # the counter
    for x in (-0.80, 0.0, 0.80):
        k.beam("plank", (x, 0.66, D / 2), (x, 0.905, D / 2 + 0.20), 0.03, 0.04)
    k.box("galv", (0, 0.905, -0.03), (L - 0.12, 0.02, D - 0.14), 0.002)  # tin work top
    for x in (-0.30,):
        for s in (-1, 1):
            spoked_wheel(k, (x + 0.42, 0.36, s * (D / 2 + 0.05)), 0.36, 0.022, 16, "rust", "rust", (0, 0, 1), 0.035, 0.05, 0.005)
        k.tube("rust", [(x + 0.42, 0.36, -D / 2 - 0.08), (x + 0.42, 0.36, D / 2 + 0.08)], 0.016, 6)
    k.box("plank", (-L / 2 + 0.10, 0.22, 0.30), (0.05, 0.44, 0.05), 0.004)  # props while it stands
    k.box("plank", (-L / 2 + 0.10, 0.22, -0.30), (0.05, 0.44, 0.05), 0.004)
    # The roof: boards under tin, a low pitch.
    for s in (-1, 1):
        tilt = math.radians(9)
        with k.at(0, 2.05, s * 0.33, rx=s * 9):
            k.box("plank", (0, 0, 0), (L + 0.36, 0.022, 0.70), 0.003)
            for i in range(8 if not k.far else 0):
                k.tube("galv", [(-L / 2 - 0.15 + i * (L + 0.30) / 7, 0.018, -0.35), (-L / 2 - 0.15 + i * (L + 0.30) / 7, 0.018, 0.35)], 0.010, 4)
            k.box("galv", (0, 0.014, 0), (L + 0.38, 0.006, 0.72))
    k.beam("plank", (-L / 2 - 0.16, 1.965, D / 2 - 0.03), (L / 2 + 0.16, 1.965, D / 2 - 0.03), 0.04, 0.05)
    k.beam("plank", (-L / 2 - 0.16, 1.965, -D / 2 + 0.03), (L / 2 + 0.16, 1.965, -D / 2 + 0.03), 0.04, 0.05)
    k.tube("log", [(-L / 2 - 0.12, 1.90, D / 2 + 0.17), (L / 2 + 0.12, 1.90, D / 2 + 0.17)], 0.013, 7)
    cloth(k, "noren_red", L + 0.06, 0.44, 4, 1.89, D / 2 + 0.17, 0.016)
    # The kitchen.
    k.lathe("chrome", [(0.17, 0.92), (0.175, 0.93), (0.175, 1.20), (0.185, 1.205), (0.165, 1.205), (0.165, 1.12), (0.0, 1.12)], 16, (-0.55, 0, -0.06), caps=False)
    k.lathe("chrome", [(0.188, 1.205), (0.188, 1.215), (0.03, 1.245), (0.0, 1.245)], 20, (-0.52, 0.004, -0.10), caps=False)
    k.ball("iron", (-0.52, 1.262, -0.10), 0.018, 8)
    k.box("galv", (0.05, 0.975, -0.04), (0.56, 0.12, 0.40), 0.008)
    k.box("bottle", (0.05, 1.030, -0.04), (0.52, 0.006, 0.36))
    for i, (x, z) in enumerate(((-0.12, 0.04), (0.02, -0.12), (0.14, 0.06), (0.24, -0.08), (-0.10, -0.14), (0.06, 0.08))):
        k.ball(("porcelain", "straw", "canvas")[i % 3], (x, 1.034, z), 0.030, 8, 0.7)
    for i in range(4):  # bowls
        k.lathe("porcelain", [(0.030, 0.0), (0.034, 0.012), (0.070, 0.050), (0.078, 0.066), (0.070, 0.062), (0.030, 0.018)], 10, (0.55, 0.918 + 0.024 * i, -0.18), caps=False)
    for x in (0.52, 0.72):
        k.lathe("porcelain", [(0.034, 0.0), (0.040, 0.012), (0.078, 0.055), (0.088, 0.075), (0.080, 0.070), (0.0, 0.050)], 11, (x - 1.05, 0.947, D / 2 + 0.10), caps=False)
    k.lathe("log", [(0.030, 0.0), (0.034, 0.10), (0.029, 0.10), (0.0, 0.02)], 10, (0.36, 0.947, D / 2 + 0.03), caps=False)
    for i in range(4):
        k.tube("log", [(0.36, 0.97, D / 2 + 0.03), (0.36 + 0.022 * math.cos(i), 1.15, D / 2 + 0.03 + 0.022 * math.sin(i))], 0.003, 3, least=3)
    for i in range(3):
        bottle(k, 0.66 + 0.085 * i, 0.947, D / 2 + 0.05)
    k.box("plank", (0, 1.55, -D / 2 + 0.10), (L - 0.10, 0.02, 0.18), 0.003)  # shelf
    for i in range(5):
        k.lathe("porcelain", [(0.030, 0.0), (0.070, 0.05), (0.078, 0.066), (0.030, 0.018)], 10, (-0.70 + 0.17 * i, 1.56, -D / 2 + 0.10), caps=False)
    k.sheet("canvas", lambda u, v: (-0.93 + 1.86 * u, 1.05 + 0.86 * v, -D / 2 - 0.006 + 0.012 * math.sin(u * 22)), 14, 1)  # canvas at the back
    k.box("plank", (L / 2 + 0.06, 1.72, 0.06), (0.10, 0.27, 0.52), 0.006)
    with k.part("glow"):
        with k.at(L / 2 + 0.112, 1.72, 0.06, ry=90):
            k.sign("sign_oden", (0, 0, 0), 0.48, 0.24)
        for x in (-0.42, 0.40):
            k.lathe("=glow_warm", [(0.012, 1.80), (0.028, 1.755), (0.026, 1.73), (0.0, 1.71)], 10, (x, 0, 0.02), caps=False)
    for x in (-0.42, 0.40):
        k.tube("rubber", [(x, 2.05, 0.02), (x, 1.83, 0.02)], 0.004, 4)
        k.lathe("white", [(0.018, 1.85), (0.026, 1.81), (0.095, 1.775), (0.090, 1.775), (0.02, 1.80)], 14, (x, 0, 0.02), caps=False)
    with k.at(-L / 2 - 0.10, 0, D / 2 + 0.13):
        k.tube("rust", [(0.10, 1.93, -0.12), (0, 1.93, 0)], 0.007, 4)
        paper_lantern(k, "lantern_red", 1.94, 0.13, 0.34)
    stool(k, -0.62, 1.02, 12)
    stool(k, 0.02, 1.08, -8)
    stool(k, 0.66, 1.00, 25)
    k.lathe("galv", [(0.105, 0.0), (0.145, 0.27), (0.150, 0.275), (0.140, 0.27), (0.105, 0.04), (0.0, 0.04)], 12, (0.70, 0, -0.62), caps=False)  # washing-up pail


# --- Shopfronts: lanterns, noren, awnings --------------------------------------------------------------------------

variant("lantern_red", lambda k: paper_lantern(k, "lantern_red", 0.0))
variant("lantern_white", lambda k: paper_lantern(k, "lantern_white", 0.0, 0.21, 0.50))


@piece
def lantern_string(k):
    # Seven small lanterns on a sagging wire, 4 m long. Origin at the wire's middle, level with its ends.
    y = lambda x: -0.34 * (1 - (x / 2) ** 2)
    k.tube("rubber", [(-2 + 0.25 * i, y(-2 + 0.25 * i), 0) for i in range(17)], 0.005, 4)
    for i in range(7):
        x = -1.68 + 0.56 * i
        with k.at(x, y(x), 0, ry=k.rng.uniform(-25, 25), rz=k.rng.uniform(-4, 4)):
            paper_lantern(k, "lantern_white" if i % 2 else "lantern_red", 0.0, 0.105, 0.25)


def noren(k, look, w=1.75, h=0.62):
    # Origin at the pole's middle.
    k.tube("log", [(-w / 2 - 0.09, 0, 0), (0, -0.004, 0), (w / 2 + 0.09, 0, 0)], 0.014, 8)
    cloth(k, look, w, h, 4, -0.012, 0.0)
    for s in (-1, 1):
        k.tube("rust", [(s * (w / 2 + 0.06), 0.0, -0.085), (s * (w / 2 + 0.06), -0.022, -0.02), (s * (w / 2 + 0.06), -0.022, 0.018), (s * (w / 2 + 0.06), 0.012, 0.024)], 0.005, 5)


variant("noren_indigo", noren, "noren_indigo")
variant("noren_red", noren, "noren_red")
variant("noren_white", noren, "noren_white", 1.9, 0.594)


def awning(k, striped):
    # Origin on the wall at the top rail's middle. 2.7 m wide (a shop bay and a half), 1.3 m out.
    w, out, drop = 2.70, 1.30, 0.62
    sag = lambda u, v: -0.035 * abs(math.sin(math.pi * v)) * (0.4 + 0.6 * abs(math.sin(u * math.pi * 3)))
    k.tube("iron", [(-w / 2, 0, 0.03), (w / 2, 0, 0.03)], 0.018, 8)
    k.tube("iron", [(-w / 2, -drop, out), (w / 2, -drop, out)], 0.014, 8)
    for x in (-w / 2 + 0.01, -w / 6, w / 6, w / 2 - 0.01):
        k.tube("iron", [(x, -0.02, 0.03), (x, -drop - 0.012, out)], 0.010, 6)
    for x in (-w / 2 + 0.02, w / 2 - 0.02):
        k.tube("iron", [(x, -0.95, 0.02), (x, -drop - 0.01, out - 0.02)], 0.011, 6)
        k.box("iron", (x, -0.95, 0.012), (0.05, 0.12, 0.024), 0.003)
    if striped:
        for i in range(3):
            k.sheet("awning", lambda u, v, i=i: (-w / 2 + w * (i + u) / 3, 0.022 - drop * (1 - v) + sag((i + u) / 3, v), 0.03 + (out - 0.03) * (1 - v)), 6, 5)
        for i in range(3):
            def fall(u, v, i=i):
                U = (i + u) / 3
                scallop = 0.03 * abs(math.sin(U * math.pi * 12)) if v < 0.01 else 0.0
                return (-w / 2 + w * U, -drop + 0.022 - (0.24 - scallop) * (1 - v), out + 0.004 + 0.012 * math.sin(U * 40) * (1 - v))
            if i == 1:
                k.sheet("valance", fall, 16, 2)
            else:
                k.sheet("awning", fall, 16, 2, cut=(0, 1, 0.1, 0.4))
    else:
        for i in range(8):
            k.sheet("canvas", lambda u, v, i=i: (-w / 2 + w * (i + u) / 8, 0.022 - drop * (1 - v) + sag((i + u) / 8, v), 0.03 + (out - 0.03) * (1 - v)), 2, 5)
        k.sheet("canvas", lambda u, v: (-w / 2 + w * u, -drop + 0.022 - 0.20 * (1 - v), out + 0.004 + 0.014 * math.sin(u * 40) * (1 - v)), 24, 1)
    for s in (-1, 1):
        look = "canvas"

        def cheek(u, v, s=s):  # the side gusset
            z = 0.03 + (out - 0.03) * u
            top = 0.018 - drop * u
            return (s * w / 2, top - 0.20 * (1 - v) * min(1, u * 1.6 + 0.15), z)
        k.sheet(look, cheek, 6, 1)


variant("awning_striped", awning, True)
variant("awning_canvas", awning, False)


# --- Bicycles --------------------------------------------------------------------------------------------------------

def roadster(k, colour, delivery=False):
    """A 26 inch roadster on its stand: rod brakes, chain case, big carrier. Nose toward +Z."""
    R, zf, zr, up = 0.335, 0.60, -0.56, 0.015  # the stand lifts the back wheel
    hub_f, hub_r = Vector((0, R, zf)), Vector((0, R + up, zr))
    for c in (hub_f, hub_r):
        spoked_wheel(k, c, R, 0.017, 24, "chrome", "chrome", (1, 0, 0), 0.020, 0.045, 0.0014)
    bb, seat, head, crown = Vector((0, 0.30, -0.12)), Vector((0, 0.80, -0.27)), Vector((0, 0.86, 0.36)), Vector((0, 0.70, 0.405))
    t = lambda *p, r=0.014, n=8: k.tube(colour, [Vector(q) for q in p], r, n)
    t(bb, seat, (0, 0.86, -0.288))
    t(seat - Vector((0, 0.02, 0)), head - Vector((0, 0.03, -0.01)))
    t(bb, crown + Vector((0, 0.02, 0)), r=0.016)
    t(crown - Vector((0, 0.03, -0.01)), head + Vector((0, 0.03, -0.01)), r=0.019)
    for s in (-1, 1):
        t(bb + Vector((s * 0.02, 0, 0)), hub_r + Vector((s * 0.055, 0, 0)), r=0.009, n=6)
        t(seat + Vector((s * 0.015, -0.02, 0)), hub_r + Vector((s * 0.055, 0, 0)), r=0.008, n=6)
        t(crown + Vector((s * 0.040, -0.04, 0.01)), (s * 0.050, 0.55, 0.445), hub_f + Vector((s * 0.052, 0.05, -0.045)), hub_f + Vector((s * 0.052, 0, 0)), r=0.010, n=6)
    k.box(colour, crown + Vector((0, -0.03, 0.01)), (0.10, 0.035, 0.045), 0.008)
    # Mudguards, with their stays; a brass fin on the front one.
    for c, a0, a1 in ((hub_f, -28, 128), (hub_r, 38, 212)):
        def guard(u, v, c=c, a0=a0, a1=a1):
            a = math.radians(a0 + (a1 - a0) * v)
            w = (u - 0.5) * 2
            r = R + 0.032 - 0.014 * w * w
            return (c.x - w * 0.030, c.y + r * math.sin(a), c.z + r * math.cos(a) * (1 if c is hub_f else 1))
        k.sheet(colour, guard, 3, 14 if not k.far else 27)
    for c, a in ((hub_f, -25), (hub_r, 205)):
        for s in (-1, 1):
            e = c + Vector((s * 0.028, (R + 0.02) * math.sin(math.radians(a)), (R + 0.02) * math.cos(math.radians(a))))
            k.tube("chrome", [c + Vector((s * 0.055, 0, 0)), e], 0.003, 4, least=3)
    k.sheet("brass", lambda u, v: (0, hub_f.y + R + 0.030 + 0.045 * v * (1 - (2 * u - 1) ** 2), hub_f.z + 0.09 - 0.18 * u), 6, 1)
    # Handlebars, brake rods, bell, lamp.
    k.tube("chrome", [head + Vector((0, 0, 0)), head + Vector((0, 0.10, -0.025))], 0.013, 8)
    bar = [(-0.27, 0.965, 0.10), (-0.265, 0.975, 0.22), (-0.20, 0.985, 0.33), (-0.08, 0.960, 0.355), (0, 0.955, 0.35), (0.08, 0.960, 0.355), (0.20, 0.985, 0.33), (0.265, 0.975, 0.22), (0.27, 0.965, 0.10)]
    k.tube("chrome", bar, 0.0115, 8, bend=2)
    for s in (-1, 1):
        k.tube("rubber", [(s * 0.27, 0.964, 0.085), (s * 0.266, 0.974, 0.20)], 0.017, 8)
        k.tube("chrome", [(s * 0.262, 0.930, 0.10), (s * 0.255, 0.938, 0.22), (s * 0.19, 0.950, 0.315), (s * 0.03, 0.925, 0.375)], 0.005, 5)
    k.tube("chrome", [(0.03, 0.925, 0.375), (0.028, 0.74, 0.435), (0.036, 0.62, 0.45)], 0.004, 4)
    k.tube("chrome", [(-0.03, 0.925, 0.375), (-0.026, 0.80, 0.37), (-0.022, 0.32, -0.08), (-0.03, 0.40, -0.22)], 0.004, 4)
    k.lathe("chrome", [(0.026, 0.0), (0.028, 0.008), (0.020, 0.024), (0.0, 0.030)], 12, (0.13, 0.990, 0.345), caps=False)
    k.lathe("chrome", [(0.020, -0.05), (0.036, -0.02), (0.040, 0.03), (0.034, 0.036)], 14, (0, 0.80, 0.49), normal=(0, -0.06, 1))
    with k.part("glow"):
        k.lathe("=glow_warm", [(0.036, 0.036), (0.022, 0.044), (0.0, 0.047)], 12, (0, 0.80, 0.49), normal=(0, -0.06, 1), caps=False)
    k.beam("chrome", (0, 0.80, 0.45), (0, 0.80, 0.39), 0.025, 0.008)
    k.lathe("chrome", [(0.012, -0.04), (0.020, -0.03), (0.020, 0.03), (0.010, 0.045)], 8, hub_f + Vector((0.075, 0.24, 0.05)))  # dynamo
    # Saddle on its springs.
    rings = []
    for z, w, y in ((0.085, 0.018, 0.925), (0.03, 0.030, 0.935), (-0.05, 0.055, 0.935), (-0.12, 0.092, 0.940), (-0.165, 0.100, 0.950), (-0.185, 0.080, 0.945)):
        rings.append([(w * math.cos(a), y + (0.016 if math.sin(a) > 0 else 0.035) * math.sin(a), z - 0.25) for a in [TAU * i / 12 for i in range(12)]])
    k.loft("rubber", rings)
    for s in (-1, 1):
        k.tube("chrome", [(s * 0.055, 0.87, -0.405), (s * 0.055, 0.92, -0.405)], 0.014, 7)
    k.tube("chrome", [(0, 0.86, -0.288), (0, 0.915, -0.300)], 0.012, 7)
    # Chain case, cranks, pedals.
    case = []
    for x in (0.030, 0.052):
        o = []
        for i in range(9):
            a = math.radians(-90 + 180 * i / 8)
            o.append((x, bb.y + 0.110 * math.sin(a), bb.z + 0.110 * math.cos(a)))
        for i in range(9):
            a = math.radians(90 + 180 * i / 8)
            o.append((x, hub_r.y + 0.060 * math.sin(a), hub_r.z + 0.060 * math.cos(a)))
        case.append(o)
    k.loft(colour, case)
    for s in (-1, 1):
        a = math.radians(35 + (180 if s < 0 else 0))
        e = bb + Vector((s * 0.075, 0.165 * math.sin(a), 0.165 * math.cos(a)))
        k.beam("chrome", bb + Vector((s * 0.068, 0, 0)), e, 0.014, 0.022, up=(1, 0, 0))
        k.box("rubber", e + Vector((s * 0.050, 0, 0)), (0.085, 0.024, 0.065), 0.006)
    k.tube("chrome", [bb - Vector((0.07, 0, 0)), bb + Vector((0.07, 0, 0))], 0.012, 6)
    # The carrier and the two-legged stand.
    y, half = 0.745, 0.105 if not delivery else 0.17
    z0, z1 = -0.36, -0.86 if not delivery else -0.92
    k.tube(colour, [(-half, y, z0), (-half, y, z1), (half, y, z1), (half, y, z0)], 0.008, 6, closed=True)
    for x in (-half / 3, half / 3):
        k.tube(colour, [(x, y, z0), (x, y, z1)], 0.006, 5)
    for s in (-1, 1):
        k.tube(colour, [(s * half, y, z1 + 0.08), hub_r + Vector((s * 0.062, 0, 0))], 0.007, 5)
        k.tube(colour, [(s * half, y, z0 - 0.10), hub_r + Vector((s * 0.062, 0, 0.0))], 0.006, 5)
        k.tube("galv", [hub_r + Vector((s * 0.066, 0, 0)), (s * 0.125, 0.012, zr - 0.10)], 0.010, 6)
    k.tube("galv", [(-0.15, 0.010, zr - 0.10), (0.15, 0.010, zr - 0.10)], 0.010, 6)
    k.lathe("=lens_red", [(0.024, 0), (0.018, 0.010), (0.0, 0.013)], 10, (0, 0.52, hub_r.z - 0.345), normal=(0, 0.1, -1), caps=False)
    if delivery:
        k.box("navy", (0, 0.575, 0.045), (0.012, 0.20, 0.34), 0.003)  # the shop's plate in the frame
        for s in (-1, 1):
            with k.at(s * 0.0075, 0.575, 0.045, ry=90 * s):
                k.sign("sign_oden", (0, 0, 0), 0.31, 0.155)
        with k.at(0, y + 0.010, (z0 + z1) / 2 - 0.02, ry=90):
            beer_box(k, True)
        k.tube("straw", [(-0.18, y, -0.50), (-0.180, y + 0.31, -0.50), (0.180, y + 0.31, -0.50), (0.18, y, -0.50)], 0.007, 5)


# --- Crates and bins ------------------------------------------------------------------------------------------------------

def beer_box(k, full, bottles=True):
    """A slatted wooden case for two dozen big bottles, 46 x 33 x 27 cm."""
    w, d, h = 0.46, 0.33, 0.27
    for i in range(3):
        y = 0.045 + 0.088 * i
        for s in (-1, 1):
            k.box("plank", (0, y, s * (d / 2 - 0.006)), (w, 0.076, 0.012), 0.002)
            if i != 2:
                k.box("plank", (s * (w / 2 - 0.007), y, 0), (0.014, 0.076, d - 0.024), 0.002)
    for s in (-1, 1):
        k.box("plank", (s * (w / 2 - 0.007), 0.245, s * 0.0), (0.014, 0.040, d - 0.024), 0.002)
        for sz in (-1, 1):
            k.box("plank", (s * (w / 2 - 0.026), h / 2, sz * (d / 2 - 0.022)), (0.022, h - 0.01, 0.022))
        with k.at(ry=0 if s > 0 else 180):
            k.sign("crate", (0, 0.135, d / 2 + 0.0008), 0.44, 0.1375)
        k.box("rust", (s * (w / 2 + 0.0015), 0.045, 0), (0.003, 0.018, d + 0.004))
    k.box("plank", (0, 0.008, 0), (w - 0.02, 0.012, d - 0.02))
    if full and bottles:
        for i in range(6):
            for j in range(4):
                if k.far and (i + j) % 2:
                    continue
                bottle(k, -0.19 + 0.076 * i, 0.012, -0.115 + 0.0767 * j, True)


variant("beer_crate", beer_box, True)
variant("beer_crate_empty", beer_box, False)


@piece
def beer_crate_stack(k):
    for i, (x, z, r) in enumerate(((0, 0, 0), (0.012, -0.008, 2.5), (-0.010, 0.006, -3), (0.008, 0.0, 1.5))):
        with k.at(x, 0.267 * i, z, ry=r):
            beer_box(k, i == 3)
    with k.at(0.50, 0, 0.03, ry=8):
        beer_box(k, True)


@piece
def dustbin_poly(k):
    # The lidded polyethylene pail the city took up with timed collection.
    k.lathe("poly", [(0.165, 0.0), (0.170, 0.012), (0.176, 0.05), (0.186, 0.20), (0.192, 0.205), (0.192, 0.222), (0.187, 0.225), (0.200, 0.44), (0.215, 0.445), (0.215, 0.475), (0.200, 0.48)], 24)
    with k.at(0.006, 0.0, 0.0, rz=1.5):
        k.lathe("poly", [(0.222, 0.462), (0.224, 0.490), (0.205, 0.505), (0.110, 0.528), (0.0, 0.532)], 24, caps=False)
        k.tube("poly", [(-0.06, 0.524, 0), (-0.05, 0.560, 0), (0.05, 0.560, 0), (0.06, 0.524, 0)], 0.010, 7)
    for s in (-1, 1):
        k.tube("galv", [(s * 0.212, 0.44, -0.06), (s * 0.245, 0.36, -0.05), (s * 0.245, 0.36, 0.05), (s * 0.212, 0.44, 0.06)], 0.005, 5)


@piece
def dustbin_street(k):
    # The older kind, on its way out: a concrete bunker with a sloping wooden lid and a hatch in front.
    k.loft("concrete", [[(-0.42, 0, 0.30), (0.42, 0, 0.30), (0.42, 0, -0.30), (-0.42, 0, -0.30)], [(-0.42, 0.66, 0.30), (0.42, 0.66, 0.30), (0.42, 0.84, -0.30), (-0.42, 0.84, -0.30)]])
    k.box("concrete", (0, 0.03, 0), (0.90, 0.06, 0.66), 0.012)
    with k.at(0, 0.775, 0.01, rx=16.7):
        for i in range(4):
            k.box("creosote", (-0.33 + 0.22 * i, 0, 0), (0.212, 0.026, 0.70), 0.004)
        for z in (-0.22, 0.22):
            k.box("creosote", (0, 0.024, z), (0.80, 0.024, 0.06), 0.003)
        k.tube("rust", [(-0.07, 0.036, 0.29), (-0.07, 0.065, 0.29), (0.07, 0.065, 0.29), (0.07, 0.036, 0.29)], 0.007, 5)
    k.box("creosote", (0, 0.28, 0.305), (0.44, 0.38, 0.022), 0.004)
    for x in (-0.24, 0.24):
        k.box("rust", (x, 0.28, 0.312), (0.03, 0.46, 0.03), 0.003)
    k.tube("rust", [(-0.05, 0.38, 0.316), (-0.05, 0.38, 0.345), (0.05, 0.38, 0.345), (0.05, 0.38, 0.316)], 0.006, 5)
    k.sheet("typhoon_notice", lambda u, v: (-0.4215, 0.24 + 0.32 * v, -0.12 + 0.24 * u), 1, 1, False)


@piece
def litter_basket(k):
    # A park and pavement wastepaper basket of welded wire.
    n = 28 if not k.far else 12
    for i in range(n):
        a = 360 * i / n
        k.tube("green", [ang(a, 0.145, 0.05), ang(a + 9, 0.19, 0.62)], 0.0035, 4, caps=False, least=3)
    for r, y, t in ((0.145, 0.05, 0.007), (0.160, 0.24, 0.005), (0.175, 0.43, 0.005), (0.192, 0.62, 0.009)):
        k.ring("green", (0, y, 0), r, t, 24, 5)
    k.lathe("green", [(0.145, 0.045), (0.145, 0.055)], 20)
    for a in (0, 120, 240):
        k.tube("green", [ang(a, 0.15, 0.06), ang(a, 0.17, 0.0)], 0.008, 5)
    for i, (x, y, z, r) in enumerate(((0.03, 0.14, 0.02, 0.06), (-0.05, 0.12, -0.03, 0.055), (0.02, 0.22, -0.05, 0.06), (-0.03, 0.24, 0.05, 0.05))):
        k.ball(("canvas", "straw", "white", "canvas")[i], (x, y, z), r, 6, 0.8)


# --- Roadworks and scaffolding ------------------------------------------------------------------------------------------------

def oil_lantern(k, x, y, z):
    """The watchman's red hurricane lamp."""
    with k.at(x, y, z):
        k.lathe("iron", [(0.062, 0.0), (0.066, 0.02), (0.060, 0.045), (0.036, 0.055)], 14)
        k.lathe("iron", [(0.036, 0.155), (0.054, 0.165), (0.044, 0.185), (0.030, 0.195), (0.030, 0.215), (0.0, 0.222)], 14, caps=False)
        with k.part("glow"):
            k.lathe("=lamp_red", [(0.034, 0.055), (0.052, 0.085), (0.052, 0.115), (0.036, 0.155)], 14, caps=False)
        for s in (-1, 1):
            k.tube("iron", [(s * 0.058, 0.03, 0), (s * 0.072, 0.06, 0), (s * 0.072, 0.15, 0), (s * 0.040, 0.19, 0)], 0.005, 5)
        k.tube("iron", [(-0.070, 0.15, 0), (-0.060, 0.25, 0.01), (0, 0.29, 0.015), (0.060, 0.25, 0.01), (0.070, 0.15, 0)], 0.003, 4)


@piece
def works_barrier(k):
    # Timber trestle, 1.8 m, with a red lamp hung on it at night.
    for x in (-0.72, 0.72):
        for s in (-1, 1):
            k.beam("plank", (x, 0.0, s * 0.27), (x, 0.99, s * 0.025), 0.07, 0.035, 0.004)
        k.beam("plank", (x, 0.26, -0.20), (x, 0.26, 0.20), 0.05, 0.025)
    k.box("hazard", (0, 0.86, 0.080), (1.80, 0.20, 0.024), 0.004)
    k.box("hazard", (0, 0.50, 0.170), (1.80, 0.20, 0.024), 0.004)
    k.box("hazard", (0, 0.86, -0.080), (1.80, 0.20, 0.024), 0.004)
    if not k.far:
        for x in (-0.72, 0.72):
            for y, z in ((0.82, 0.094), (0.90, 0.094), (0.46, 0.184), (0.54, 0.184)):
                k.lathe("rust", [(0.011, 0), (0.008, 0.006)], 6, (x, y, z), normal=(0, 0, 1))
    k.box("plank", (0.0, 0.975, 0), (1.62, 0.030, 0.10), 0.003)
    oil_lantern(k, 0.55, 0.99, 0)


@piece
def works_sign(k):
    for x in (-0.36, 0.36):
        k.beam("plank", (x, 0.0, 0.10), (x, 1.32, -0.02), 0.05, 0.035, 0.003)
        k.beam("plank", (x, 0.0, -0.42), (x, 1.15, -0.03), 0.045, 0.03)
    k.beam("plank", (-0.36, 0.28, 0.09), (0.36, 0.28, 0.09), 0.03, 0.05)
    with k.at(0, 0.86, 0.045, rx=-5.2):
        k.box("white", (0, 0, 0), (0.82, 0.82, 0.018), 0.003)
        k.sign("works_sign", (0, 0, 0.0095), 0.80, 0.80)
    k.tube("straw", [(-0.36, 0.45, 0.06), (-0.36, 0.38, -0.12), (-0.36, 0.45, -0.28)], 0.004, 4)
    oil_lantern(k, 0.0, 1.275, 0.0)
    k.box("plank", (0, 1.265, -0.01), (0.80, 0.025, 0.10), 0.003)


@piece
def works_board(k):
    # The builder's apology.
    for x in (-0.42, 0.42):
        k.box("plank", (x, 0.80, 0), (0.05, 1.60, 0.05), 0.004)
        k.box("concrete", (x, 0.06, 0), (0.22, 0.12, 0.34), 0.015)
    k.box("white", (0, 1.14, 0.034), (0.98, 0.90, 0.020), 0.003)
    k.sign("works_board", (0, 1.14, 0.0445), 0.94, 0.86)
    k.box("plank", (0, 1.62, 0.02), (1.10, 0.025, 0.14), 0.004)


def lashing(k, x, y, z, r=0.055):
    """Annealed wire twisted round a joint."""
    if k.far:
        return
    for i in range(3):
        k.ring("rust", (x, y - 0.012 + 0.012 * i, z), r, 0.0035, 10, 3, (0.35 * (i - 1), 1, 0.5))


@piece
def scaffold_log(k):
    # One bay of cedar poles bound with wire: 1.8 wide, 0.9 deep, 1.8 to a lift. Bays repeat along x and up.
    W, D, H = 1.8, 0.9, 1.8
    for x in (-W / 2, W / 2):
        for z in (-D / 2, D / 2):
            k.tube("log", [(x, 0, z), (x + 0.012, 0.6, z), (x - 0.008, 1.2, z), (x, H, z)], 0.048, 10, off=0.2 + z, bend=2)
            lashing(k, x, H - 0.09, z)
    for z, s in ((-D / 2, -1), (D / 2, 1)):
        k.tube("log", [(-W / 2 - 0.10, H - 0.12, z + s * 0.085), (W / 2 + 0.10, H - 0.10, z + s * 0.085)], 0.040, 9, off=0.5 + z)
        k.tube("log", [(-W / 2 - 0.10, 0.98, z + s * 0.080), (W / 2 + 0.10, 0.99, z + s * 0.080)], 0.034, 8, off=0.7 + z)
    for x in (-W / 2 + 0.10, 0.0, W / 2 - 0.10):
        k.tube("log", [(x, H - 0.035, -D / 2 - 0.22), (x, H - 0.030, D / 2 + 0.22)], 0.035, 8)
        for z in (-D / 2 - 0.085, D / 2 + 0.085):
            lashing(k, x, H - 0.07, z, 0.045)
    for i in range(3):
        k.box("plank", (0.01 * (i - 1), H + 0.020, -0.25 + 0.25 * i), (W, 0.032, 0.235), 0.004)
    k.tube("log", [(-W / 2 - 0.05, 0.05, D / 2 + 0.17), (W / 2 + 0.05, H - 0.15, D / 2 + 0.17)], 0.034, 8)


@piece
def scaffold_steel(k):
    # The new steel frames of the big sites: 1.83 between frames, 0.9 deep, 1.7 to a lift.
    W, D, H = 1.829, 0.914, 1.70
    for x in (-W / 2, W / 2):
        for s in (-1, 1):
            k.tube("oxide", [(x, 0, s * D / 2), (x, H, s * D / 2)], 0.0213, 9, off=0.3)
            k.tube("galv", [(x, H - 0.02, s * D / 2), (x, H + 0.07, s * D / 2)], 0.017, 7)
            k.tube("oxide", [(x, 0.10, s * (D / 2 - 0.13)), (x, 1.28, s * (D / 2 - 0.13)), (x, 1.52, s * (D / 2 - 0.20)), (x, H - 0.10, s * (D / 2 - 0.34))], 0.0136, 7)
            for y in (0.12, 0.50, 0.88, 1.26):
                k.tube("oxide", [(x, y, s * D / 2), (x, y, s * (D / 2 - 0.13))], 0.0136, 6)
            for y in (0.42, 1.32):
                k.tube("galv", [(x, y, s * D / 2), (x, y, s * (D / 2 + 0.045))], 0.007, 5)
        k.tube("oxide", [(x, H - 0.05, -D / 2), (x, H - 0.05, D / 2)], 0.0213, 9)
    for s in (-1, 1):
        z = s * (D / 2 + 0.034)
        k.tube("galv", [(-W / 2, 0.42, z), (W / 2, 1.32, z)], 0.0110, 6)
        k.tube("galv", [(-W / 2, 1.32, z + s * 0.022), (W / 2, 0.42, z + s * 0.022)], 0.0110, 6)
    for z in (-0.25, 0.25):
        k.box("galv", (0, H - 0.005, z), (W, 0.035, 0.48), 0.004)
        for s in (-1, 1):
            k.box("galv", (0, H - 0.03, z + s * 0.235), (W, 0.05, 0.008))
    for x in (-W / 2, W / 2):
        for s in (-1, 1):
            k.box("galv", (x, 0.004, s * D / 2), (0.14, 0.008, 0.14))


@piece
def scaffold_screen(k):
    # Rush matting tied to the outside of a bay, one lift high. Origin at its foot.
    for i in range(3):
        k.sheet("straw", lambda u, v, i=i: (-0.9 + 0.6 * (i + u), 0.02 + 1.78 * v, 0.012 * math.sin(v * 9 + i * 2) + 0.018 * math.sin((i + u) * 6)), 5, 8)
    for y in (0.10, 0.70, 1.25, 1.74):
        k.tube("log", [(-0.94, y, 0.035), (0, y + 0.006, 0.040), (0.94, y, 0.035)], 0.013, 6)


# --- Tram stop ---------------------------------------------------------------------------------------------------------------------

def island(k, x0, x1, w=1.5, h=0.20):
    c, L = (x0 + x1) / 2, x1 - x0
    k.box("concrete", (c, h / 2 - 0.005, 0), (L, h, w - 0.36))
    n = max(1, round(L / 1.0))
    for i in range(n):  # granite kerbs, a joint between each
        for s in (-1, 1):
            k.box("granite", (x0 + L * (i + 0.5) / n, h / 2, s * (w / 2 - 0.09)), (L / n - 0.008, h, 0.18), 0.012)
    k.box("white", (c, h + 0.0005, -w / 2 + 0.25), (L, 0.003, 0.08))
    if not k.far:
        for i in range(1, round(L / 0.5)):  # scored joints
            k.box("rubber", (x0 + 0.5 * i, h - 0.0042, 0.03), (0.008, 0.003, w - 0.44))


@piece
def tram_island(k):
    # 4 m of refuge, boarded from its back (-z) edge. Repeats along x.
    island(k, -2, 2)


@piece
def tram_island_end(k):
    # The nose that meets the traffic, at +x: ramp, buffer and red lamp. Joins a length at x = -1.
    island(k, -1, 0.35)
    n = 8
    out = [(0.35 + 0.75 * math.sin(math.pi * i / n), 0.75 * math.cos(math.pi * i / n)) for i in range(n + 1)]
    k.loft("granite", [[(x, 0, z) for x, z in out], [(x, 0.185, z) for x, z in out], [(0.35 + (x - 0.35) * 0.97, 0.20, z * 0.97) for x, z in out]])
    k.loft("concrete", [[(0.42 + 0.26 * math.sin(a) * (1 if math.sin(a) > 0 else 0.5), 0.19, 0.42 * math.cos(a)) for a in [TAU * i / 16 for i in range(16)]],
                        [(0.42 + 0.23 * math.sin(a) * (1 if math.sin(a) > 0 else 0.5), 0.92, 0.38 * math.cos(a)) for a in [TAU * i / 16 for i in range(16)]],
                        [(0.42 + 0.17 * math.sin(a) * (1 if math.sin(a) > 0 else 0.5), 0.99, 0.32 * math.cos(a)) for a in [TAU * i / 16 for i in range(16)]]])

    def stripe(u, v):
        a = math.radians(5 + 170 * u)
        t = 0.262 - 0.028 * v
        return (0.424 + t * math.sin(a), 0.36 + 0.36 * v, (0.424 - 0.036 * v) * math.cos(a))
    k.sheet("hazard", stripe, 12, 1, False)
    k.tube("iron", [(0.40, 0.98, 0), (0.40, 1.78, 0)], 0.030, 10)
    k.lathe("iron", [(0.030, 1.76), (0.085, 1.79), (0.090, 1.82), (0.080, 1.83)], 14, (0.40, 0, 0))
    with k.part("glow"):
        k.lathe("=lamp_red", [(0.080, 1.83), (0.100, 1.90), (0.098, 1.98), (0.070, 2.05)], 16, (0.40, 0, 0))
    k.lathe("iron", [(0.070, 2.045), (0.108, 2.05), (0.060, 2.10), (0.0, 2.12)], 14, (0.40, 0, 0), caps=False)


@piece
def tram_island_rail(k):
    # Guard rail for the traffic side (+z), 2 m, origin on the ground under the middle of the refuge.
    z = 0.63
    for x in (-1.0, 0.0, 1.0):
        k.tube("white", [(x, 0.18, z), (x, 1.02, z)], 0.024, 9)
        k.lathe("white", [(0.055, 0.20), (0.055, 0.215), (0.026, 0.235)], 10, (x, 0, z), caps=False)
        k.ball("white", (x, 1.035, z), 0.032, 10)
    for y in (0.56, 0.94):
        k.tube("white", [(-1.0, y, z), (1.0, y, z)], 0.017, 8)


@piece
def tram_stop_sign(k):
    k.lathe("iron", [(0.20, 0.0), (0.20, 0.05), (0.14, 0.10), (0.045, 0.14)], 16, caps=False)
    k.tube("white", [(0, 0.10, 0), (0, 2.95, 0)], 0.030, 10)
    k.ball("white", (0, 2.98, 0), 0.042, 10)
    k.box("white", (0, 2.50, 0), (0.62, 0.76, 0.066), 0.008)
    k.box("white", (0, 1.62, 0), (0.42, 0.55, 0.066), 0.006)
    for r in (0, 180):
        with k.at(ry=r):
            k.sign("tram_sign", (0, 2.50, 0.034), 0.58, 0.725)
            k.sign("tram_lines", (0, 1.62, 0.034), 0.39, 0.52)
    k.tube("iron", [(0, 2.94, 0), (0, 3.02, 0.10), (0, 3.02, 0.22), (0, 2.985, 0.25)], 0.009, 6, bend=2)
    k.lathe("white", [(0.02, 2.99), (0.095, 2.945), (0.09, 2.945), (0.02, 2.975)], 14, (0, 0, 0.25), caps=False)
    with k.part("glow"):
        k.lathe("=glow_warm", [(0.018, 2.97), (0.030, 2.93), (0.0, 2.905)], 10, (0, 0, 0.25), caps=False)


# --- Advertising column, post box ------------------------------------------------------------------------------------------------------

@piece
def advert_column(k):
    r = 0.60
    k.lathe("granite", [(0.76, 0.0), (0.76, 0.14), (0.70, 0.18), (0.70, 0.36), (0.64, 0.42)], 28, caps=False)
    k.lathe("concrete", [(r, 0.40), (r, 2.86)], 28, caps=False)
    k.lathe("green", [(0.61, 2.80), (0.66, 2.83), (0.66, 2.92), (0.74, 2.98), (0.78, 3.02), (0.78, 3.09), (0.70, 3.12), (0.62, 3.24), (0.44, 3.40), (0.22, 3.50), (0.09, 3.54), (0.06, 3.60),
                      (0.10, 3.66), (0.10, 3.72), (0.0, 3.86)], 28, caps=False)
    k.lathe("green", [(0.61, 0.42), (0.635, 0.44), (0.635, 0.50), (0.61, 0.52)], 28, caps=False)
    if not k.far:
        for i in range(14):
            a = i * 360 / 14
            with k.at(ry=a):
                k.box("green", (0, 2.93, 0.70), (0.045, 0.10, 0.08), 0.010)
    for i in range(6):  # six sheets round, one a little crooked
        with k.at(ry=0, rz=0):
            a = -30 + 60 * i
            top = 2.52 if i % 2 else 2.44
            k.wrap(f"poster_{i}", r + 0.004 + 0.001 * (i % 2), a + 3.0, a + 57.0, top - 0.84, top, 7)
    for i in range(6):  # a second, lower ring, half of it covered by later bills
        a = -30 + 60 * i + 14
        k.wrap(f"poster_{(i * 5 + 4) % 6}", r + 0.003, a + 5.0, a + 53.0, 0.72, 1.48, 6)
    with k.part("glow"):  # shaded lamps under the crown
        for i in range(6):
            x, y, z = ang(i * 60, 0.715, 2.955)
            k.ball("=glow_warm", (x, y - 0.02, z), 0.030, 8)


@piece
def post_box(k):
    # The round iron pillar box of 1949.
    k.lathe("red", [(0.235, 0.0), (0.235, 0.10), (0.215, 0.13), (0.200, 0.16), (0.200, 0.98), (0.218, 1.00), (0.218, 1.035), (0.200, 1.05), (0.200, 1.20), (0.245, 1.225),
                    (0.250, 1.26), (0.225, 1.30), (0.150, 1.345), (0.055, 1.365), (0.040, 1.385), (0.0, 1.395)], 28, caps=False)
    k.wrap("post_label", 0.2025, -27, 27, 0.42, 0.61, 6, both=False)

    def lip(u, v):  # hood over the slot
        a = math.radians(-34 + 68 * u)
        rr = 0.203 + 0.045 * (1 - v)
        return (rr * math.sin(a), 1.145 + 0.035 * v, rr * math.cos(a))
    k.sheet("red", lip, 8, 2)
    k.wrap("rubber", 0.2015, -26, 26, 1.095, 1.135, 6)
    k.wrap("red", 0.206, -38, 38, 0.24, 0.90, 8)
    k.wrap("post_label", 0.2085, -27, 27, 0.60, 0.78, 6)
    k.lathe("brass", [(0.020, 0.0), (0.020, 0.008), (0.008, 0.010)], 10, ang(24, 0.205, 0.50), normal=ang(24))
    for y in (0.34, 0.82):
        k.tube("red", [ang(-39, 0.212, y - 0.05), ang(-39, 0.212, y + 0.05)], 0.011, 6)


PIECES["bicycle"] = lambda k: roadster(k, "iron")
PIECES["bicycle_green"] = lambda k: roadster(k, "green")
PIECES["bicycle_delivery"] = lambda k: roadster(k, "iron", True)
