"""Builds the interiors' clutter kit in Blender (headless): the small things people own.

    python tools/blender/make_clutter_kit.py -- <out dir>   (bpy wheel, ~3 min)
    blender -b -P tools/blender/make_clutter_kit.py -- <out dir>

Interiors I4. What makes a room look lived in: books standing and lying,
magazines, mugs, plates and cutlery, a fruit bowl, kettle, toaster, coffee
maker, knife block, pots on the stove, a dish rack; lamps, clocks, framed
pictures and posters for the walls, a mirror, coats on hooks; towels, soap,
toothbrushes, a laundry basket and a heap of clothes; shoes by the door; a
laptop, monitor, keyboard, phone, files and binders for desks; toys, a
guitar, dumbbells, a pet bed, a bin; and the things a thief might pocket:
a wallet, a cash roll, a phone, a watch, car keys, pill bottles.

Same rules as the fixture kit (make_interior_kit.py, whose helpers this
uses): real sizes, every item standing on z = 0 and centred in x, its front
toward -Y (game +Z), wall pieces with their back on the wall at +Y; ONE
material and one 2048 atlas for all of it (one texture set in the engine).
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_interior_kit as K  # noqa: E402

from make_interior_kit import box, span, cyl, sphere, torus, tube, lathe, mat  # noqa: E402

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
K.OUT = argv[0] if argv else "redline_interior"
R = random.Random(1907)

# --- Materials (on top of the fixture kit's) ---
PAPER = mat("paper", (0.86, 0.84, 0.78), 0.8, 0.0, 0.08)
CARDBOARD = mat("cardboard", (0.55, 0.42, 0.27), 0.85, 0.0, 0.25)
CERAMIC_W = mat("ceramic_white", (0.88, 0.87, 0.84), 0.15, 0.0, 0.05)
CERAMIC_B = mat("ceramic_blue", (0.16, 0.27, 0.42), 0.18, 0.0, 0.08)
CERAMIC_T = mat("ceramic_terra", (0.62, 0.3, 0.18), 0.5, 0.0, 0.15)
CERAMIC_G = mat("ceramic_green", (0.28, 0.4, 0.3), 0.2, 0.0, 0.08)
GLASS_G = mat("glass_green", (0.08, 0.2, 0.1), 0.05, 0.0, 0.02)
GLASS_B = mat("glass_brown", (0.2, 0.09, 0.03), 0.05, 0.0, 0.02)
GLASS_C = mat("glass_clear", (0.55, 0.6, 0.6), 0.04, 0.0, 0.02)
WOOD_L = mat("wood_light", (0.62, 0.46, 0.28), 0.5, 0.0, 0.15)
WOOD_D = mat("wood_dark", (0.24, 0.14, 0.08), 0.45, 0.0, 0.15)
K.GRAINED.update({"wood_light", "wood_dark"})
STEEL = mat("steel_brushed", (0.6, 0.6, 0.61), 0.3, 1.0, 0.06)
CHROME = K.CHROME
BRASS = K.BRASS
BLACK = K.BLACK
SCREEN = K.SCREEN
RUBBER = K.RUBBER
GLOW = K.GLOW
GOLD = mat("gold", (0.92, 0.72, 0.32), 0.2, 1.0, 0.03)
LEATHER = mat("leather", (0.28, 0.15, 0.08), 0.55, 0.0, 0.2)
LEATHER_K = mat("leather_black", (0.05, 0.045, 0.045), 0.5, 0.0, 0.15)
CASH = mat("cash", (0.5, 0.58, 0.44), 0.8, 0.0, 0.1)
PLASTIC_R = mat("plastic_red", (0.62, 0.08, 0.06), 0.35, 0.0, 0.05)
PLASTIC_Y = mat("plastic_yellow", (0.86, 0.66, 0.1), 0.35, 0.0, 0.05)
PLASTIC_B = mat("plastic_blue", (0.1, 0.28, 0.6), 0.35, 0.0, 0.05)
PLASTIC_W = mat("plastic_white", (0.86, 0.86, 0.84), 0.35, 0.0, 0.05)
PLASTIC_O = mat("plastic_orange", (0.85, 0.38, 0.08), 0.35, 0.0, 0.05)
PLASTIC_G = mat("plastic_grey", (0.32, 0.33, 0.34), 0.45, 0.0, 0.08)
TOWEL_W = mat("towel_white", (0.84, 0.83, 0.8), 0.95, 0.0, 0.05)
TOWEL_B = mat("towel_blue", (0.22, 0.34, 0.46), 0.95, 0.0, 0.05)
TOWEL_R = mat("towel_rust", (0.56, 0.24, 0.14), 0.95, 0.0, 0.05)
CLOTH_D = mat("cloth_denim", (0.14, 0.2, 0.32), 0.9, 0.0, 0.1)
CLOTH_G = mat("cloth_grey", (0.38, 0.38, 0.37), 0.9, 0.0, 0.1)
CLOTH_K = mat("cloth_khaki", (0.5, 0.44, 0.3), 0.9, 0.0, 0.1)
CLOTH_R = mat("cloth_red", (0.5, 0.1, 0.1), 0.9, 0.0, 0.1)
CLOTH_C = mat("cloth_cream", (0.8, 0.75, 0.64), 0.9, 0.0, 0.1)
WICKER = mat("wicker", (0.58, 0.44, 0.24), 0.85, 0.0, 0.2)
LEAF = mat("leaf", (0.12, 0.3, 0.1), 0.6, 0.0, 0.1)
LEAF_L = mat("leaf_light", (0.3, 0.45, 0.16), 0.6, 0.0, 0.1)
SOIL = mat("soil", (0.09, 0.06, 0.04), 1.0, 0.0, 0.1)
APPLE = mat("apple", (0.6, 0.06, 0.05), 0.35, 0.0, 0.05)
ORANGE = mat("orange", (0.9, 0.45, 0.06), 0.5, 0.0, 0.05)
BANANA = mat("banana", (0.9, 0.76, 0.2), 0.5, 0.0, 0.08)
LIMEC = mat("lime", (0.45, 0.6, 0.12), 0.45, 0.0, 0.05)
SHADE = mat("lamp_shade", (0.88, 0.8, 0.64), 0.9, 0.0, 0.05, glow=0.4)
CANDLE = mat("candle", (0.93, 0.9, 0.82), 0.6, 0.0, 0.05)
FLAME = mat("flame", (1.0, 0.72, 0.3), 0.5, 0.0, 0.0, glow=1.0)
LED = mat("led_red", (1.0, 0.15, 0.08), 0.3, 0.0, 0.0, glow=1.0)
LCD = mat("lcd_blue", (0.35, 0.55, 0.75), 0.1, 0.0, 0.0, glow=0.5)
PIZZA = mat("pizza_box", (0.72, 0.6, 0.44), 0.8, 0.0, 0.2)
CAN_R = mat("can_red", (0.65, 0.1, 0.08), 0.25, 1.0, 0.05)
CAN_S = mat("can_silver", (0.7, 0.7, 0.72), 0.25, 1.0, 0.05)
PILL = mat("pill_amber", (0.62, 0.32, 0.06), 0.15, 0.0, 0.03)
CORK = mat("cork", (0.6, 0.45, 0.3), 0.85, 0.0, 0.1)
HAIR = mat("fur", (0.45, 0.32, 0.2), 0.95, 0.0, 0.1)

# Book spines: a library of dull cloth colours and a few bright jackets.
SPINES = [mat("spine_%d" % i, c, 0.7, 0.0, 0.2) for i, c in enumerate([
    (0.42, 0.08, 0.07), (0.1, 0.18, 0.3), (0.12, 0.26, 0.16), (0.55, 0.45, 0.25), (0.08, 0.08, 0.08),
    (0.7, 0.62, 0.45), (0.3, 0.12, 0.2), (0.62, 0.3, 0.08), (0.2, 0.35, 0.42), (0.78, 0.74, 0.62),
    (0.85, 0.7, 0.1), (0.5, 0.15, 0.1)])]
# Painting colours: four palettes the art is composed from.
ART = [[mat("art_%d_%d" % (p, i), c, 0.75, 0.0, 0.02) for i, c in enumerate(cols)] for p, cols in enumerate([
    [(0.75, 0.32, 0.14), (0.86, 0.68, 0.36), (0.18, 0.25, 0.32), (0.9, 0.86, 0.76)],  # rust and ochre
    [(0.12, 0.22, 0.34), (0.3, 0.5, 0.62), (0.72, 0.8, 0.82), (0.9, 0.88, 0.82)],     # lake blues
    [(0.25, 0.36, 0.2), (0.55, 0.6, 0.34), (0.8, 0.72, 0.5), (0.36, 0.26, 0.18)],     # prairie
    [(0.08, 0.08, 0.09), (0.86, 0.15, 0.12), (0.92, 0.9, 0.84), (0.9, 0.72, 0.15)],   # poster red/black
])]


def rnd(a, b):
    return R.uniform(a, b)


# --- Books, paper ---
def book(x, y, z, w, d, h, standing=True, tilt=0.0, spine=None):
    """A hardback: a cover in the spine colour round a block of pages."""
    sp = spine or R.choice(SPINES)
    if standing:
        # w = thickness along x, d = depth (y), h = height
        o = box(sp, (x, y, z + h / 2), (w, d, h), 0.003, rot=(0, tilt, 0))
        box(PAPER, (x, y + 0.004, z + h / 2), (w * 0.86, d - 0.004, h - 0.008), 0.0, rot=(0, tilt, 0))
        return o
    box(sp, (x, y, z + d / 2), (h, w, d), 0.003)
    box(PAPER, (x + 0.004, y, z + d / 2), (h - 0.006, w - 0.006, d * 0.82), 0.0)


def books_row():
    """About 45 cm of standing books, the last two leaning."""
    x = -0.22
    while x < 0.14:
        t = rnd(0.022, 0.05)
        h = rnd(0.2, 0.28)
        book(x + t / 2, 0.0, 0.0, t, rnd(0.14, 0.18), h)
        x += t + 0.002
    t = 0.035
    book(x + 0.05, 0.0, 0.0, t, 0.16, 0.24, tilt=math.radians(-22))


def book_stack():
    z = 0.0
    for i in range(R.randint(3, 5)):
        th = rnd(0.025, 0.045)
        w, l = rnd(0.15, 0.19), rnd(0.21, 0.27)
        o = box(R.choice(SPINES), (rnd(-0.015, 0.015), rnd(-0.01, 0.01), z + th / 2), (l, w, th), 0.003,
                rot=(0, 0, rnd(-0.18, 0.18)))
        box(PAPER, (o.location.x + 0.004, o.location.y, z + th / 2), (l - 0.008, w - 0.008, th * 0.8), 0.0,
            rot=(0, 0, o.rotation_euler.z))
        z += th


def magazines():
    z = 0.0
    for i in range(5):
        th = 0.006
        box(R.choice(SPINES + [PAPER]), (rnd(-0.02, 0.02), rnd(-0.02, 0.02), z + th / 2), (0.28, 0.21, th), 0.0,
            rot=(0, 0, rnd(-0.3, 0.3)))
        z += th


def paper_stack():
    z = 0.0
    for i in range(14):
        th = 0.004
        box(PAPER, (rnd(-0.006, 0.006), rnd(-0.006, 0.006), z + th / 2), (0.216, 0.279, th), 0.0,
            rot=(0, 0, rnd(-0.06, 0.06)))
        z += th


def binders_row():
    x = -0.2
    for i in range(6):
        col = R.choice([PLASTIC_B, PLASTIC_R, BLACK, PLASTIC_G, PLASTIC_W])
        span(col, x, x + 0.06, -0.15, 0.15, 0.0, 0.31, 0.004)
        span(PAPER, x + 0.004, x + 0.056, -0.15, 0.13, 0.005, 0.305, 0.0)
        cyl(PLASTIC_W, (x + 0.03, -0.152, 0.06), 0.012, 0.004, 12, rot=(math.radians(90), 0, 0))
        x += 0.064


# --- Kitchen ---
def mug(m=None, at=(0, 0, 0)):
    m = m or R.choice([CERAMIC_W, CERAMIC_B, CERAMIC_T, CERAMIC_G])
    lathe(m, [(0.0, 0.0), (0.04, 0.0), (0.042, 0.005), (0.042, 0.095), (0.038, 0.095), (0.038, 0.01), (0.0, 0.01)],
          center=at, verts=24)
    torus(m, (at[0] + 0.05, at[1], at[2] + 0.05), 0.025, 0.006, rot=(math.radians(90), 0, 0))


def plate_setting():
    lathe(CERAMIC_W, [(0.0, 0.0), (0.07, 0.0), (0.09, 0.008), (0.13, 0.014), (0.135, 0.02), (0.11, 0.016),
                      (0.0, 0.01)], verts=40)
    # Fork left, knife right, a napkin under the fork.
    span(CLOTH_C, -0.24, -0.16, -0.12, 0.08, 0.0, 0.004, 0.0)
    span(STEEL, -0.21, -0.195, -0.1, 0.09, 0.004, 0.008, 0.001)
    span(STEEL, 0.18, 0.192, -0.1, 0.1, 0.0, 0.004, 0.001)
    lathe(GLASS_C, [(0.0, 0.0), (0.03, 0.0), (0.032, 0.002), (0.034, 0.12), (0.031, 0.12), (0.03, 0.006), (0.0, 0.006)],
          center=(0.17, 0.16, 0), verts=20)


def fruit_bowl():
    lathe(WOOD_L, [(0.0, 0.0), (0.06, 0.0), (0.09, 0.02), (0.14, 0.08), (0.145, 0.09), (0.13, 0.085), (0.08, 0.03),
                   (0.0, 0.02)], verts=36)
    for (x, y, z, m, r) in ((-0.05, 0.02, 0.07, APPLE, 0.04), (0.05, -0.02, 0.07, ORANGE, 0.042),
                            (0.0, 0.06, 0.08, APPLE, 0.038), (0.02, -0.06, 0.07, LIMEC, 0.03),
                            (-0.03, -0.03, 0.105, ORANGE, 0.04)):
        sphere(m, (x, y, z), r, (1, 1, 0.94), 16)
    # A banana bunch across the top.
    for k in range(3):
        tube(BANANA, [(-0.1, 0.02 + k * 0.02, 0.1), (-0.02, 0.0 + k * 0.02, 0.13), (0.08, 0.03 + k * 0.02, 0.12),
                      (0.12, 0.06 + k * 0.02, 0.1)], 0.016)


def kettle():
    lathe(STEEL, [(0.0, 0.015), (0.08, 0.015), (0.09, 0.03), (0.09, 0.16), (0.07, 0.2), (0.03, 0.21), (0.0, 0.215)],
          verts=32)
    cyl(BLACK, (0, 0, 0.007), 0.095, 0.014, 32)
    tube(BLACK, [(-0.06, 0, 0.19), (-0.07, 0, 0.25), (0.05, 0, 0.25), (0.07, 0, 0.18)], 0.012)
    tube(STEEL, [(0.08, 0, 0.1), (0.13, 0, 0.16), (0.15, 0, 0.17)], 0.014)
    sphere(BLACK, (0, 0, 0.22), 0.014, (1, 1, 1), 10)


def toaster():
    span(R.choice([STEEL, PLASTIC_R, CERAMIC_W]), -0.14, 0.14, -0.09, 0.09, 0.0, 0.19, 0.03, segs=4)
    for y in (-0.03, 0.03):
        span(BLACK, -0.1, 0.1, y - 0.012, y + 0.012, 0.185, 0.192, 0.002)
    span(BLACK, 0.11, 0.13, -0.095, -0.085, 0.11, 0.14, 0.002)
    span(BLACK, -0.12, 0.12, -0.08, 0.08, 0.0, 0.01, 0.002)


def coffee_maker():
    span(BLACK, -0.1, 0.1, -0.06, 0.14, 0.0, 0.34, 0.012)
    span(BLACK, -0.1, 0.1, -0.12, 0.14, 0.27, 0.34, 0.012)
    span(STEEL, -0.08, 0.08, -0.12, -0.06, 0.0, 0.02, 0.004)
    lathe(GLASS_C, [(0.0, 0.02), (0.07, 0.02), (0.075, 0.08), (0.06, 0.14), (0.055, 0.16)], center=(0, -0.05, 0),
          verts=24)
    lathe(GLASS_B, [(0.0, 0.022), (0.069, 0.022), (0.072, 0.07), (0.0, 0.07)], center=(0, -0.05, 0), verts=24)
    tube(BLACK, [(0.07, -0.05, 0.05), (0.11, -0.05, 0.06), (0.11, -0.05, 0.13), (0.065, -0.05, 0.14)], 0.01)
    span(LED, 0.06, 0.075, -0.121, -0.119, 0.3, 0.31, 0.0)


def knife_block():
    box(WOOD_D, (0, 0.02, 0.11), (0.1, 0.16, 0.24), 0.008, rot=(math.radians(-18), 0, 0))
    for i, x in enumerate((-0.03, -0.01, 0.01, 0.03)):
        cyl(BLACK, (x, -0.03 + i * 0.008, 0.25 + i * 0.005), 0.009, 0.1, 10, rot=(math.radians(-18), 0, 0))


def utensil_crock():
    lathe(CERAMIC_T, [(0.0, 0.0), (0.06, 0.0), (0.065, 0.14), (0.058, 0.14), (0.058, 0.01), (0.0, 0.01)], verts=24)
    for i in range(6):
        a = i * 1.05
        x, y = 0.025 * math.cos(a), 0.025 * math.sin(a)
        tube(R.choice([WOOD_L, BLACK, STEEL]), [(x, y, 0.01), (x * 1.6, y * 1.6, 0.3)], 0.007)
    sphere(WOOD_L, (0.04, 0.0, 0.3), 0.025, (1, 0.6, 1.2), 10)


def cutting_board():
    span(WOOD_L, -0.2, 0.2, -0.14, 0.14, 0.0, 0.02, 0.006)
    sphere(ORANGE, (0.08, -0.03, 0.04), 0.035, (1, 1, 0.9), 14)
    span(STEEL, -0.15, 0.0, 0.03, 0.05, 0.02, 0.024, 0.001)
    span(BLACK, 0.0, 0.1, 0.03, 0.05, 0.02, 0.035, 0.004)


def turn(o, rot):
    import bpy
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    o.rotation_euler = rot
    bpy.ops.object.transform_apply(rotation=True)
    return o


def dish_rack():
    for x in (-0.2, 0.2):
        tube(CHROME, [(x, -0.15, 0.0), (x, -0.15, 0.1), (x, 0.15, 0.1), (x, 0.15, 0.0)], 0.004)
    for y in (-0.15, 0.15):
        tube(CHROME, [(-0.2, y, 0.1), (0.2, y, 0.1)], 0.004)
    span(PLASTIC_G, -0.22, 0.22, -0.17, 0.17, 0.0, 0.012, 0.003)
    for i in range(5):
        o = lathe(CERAMIC_W, [(0.0, -0.004), (0.09, -0.004), (0.12, 0.008), (0.0, 0.002)], verts=28)
        turn(o, (0, math.radians(80), 0))
        o.location = (-0.12 + i * 0.05, 0.04, 0.135)
    mug(CERAMIC_B, (0.12, -0.1, 0.012))


def pot_on_stove():
    lathe(STEEL, [(0.0, 0.0), (0.1, 0.0), (0.105, 0.01), (0.105, 0.14), (0.11, 0.145), (0.1, 0.145), (0.1, 0.012),
                  (0.0, 0.012)], verts=32)
    lathe(STEEL, [(0.0, 0.17), (0.04, 0.165), (0.1, 0.15), (0.108, 0.145)], verts=32)
    sphere(BLACK, (0, 0, 0.175), 0.016, (1, 1, 0.7), 12)
    for s in (-1, 1):
        tube(BLACK, [(s * 0.105, 0, 0.12), (s * 0.15, 0, 0.12)], 0.012)


def frying_pan():
    lathe(CAST_IRON_(), [(0.0, 0.0), (0.11, 0.0), (0.13, 0.04), (0.135, 0.045), (0.125, 0.045), (0.105, 0.008),
                         (0.0, 0.008)], verts=36)
    tube(CAST_IRON_(), [(0.13, 0, 0.04), (0.3, 0, 0.06)], 0.012)


def CAST_IRON_():
    return K.CAST_IRON


def canisters():
    for i, (x, h) in enumerate(((-0.12, 0.2), (0.0, 0.16), (0.11, 0.12))):
        lathe(CERAMIC_W, [(0.0, 0.0), (0.055, 0.0), (0.055, h), (0.0, h)], center=(x, 0, 0), verts=24)
        cyl(WOOD_L, (x, 0, h + 0.01), 0.056, 0.02, 24)
        sphere(WOOD_L, (x, 0, h + 0.025), 0.012, (1, 1, 1), 10)


def paper_towel():
    cyl(WOOD_L, (0, 0, 0.008), 0.08, 0.016, 24)
    cyl(WOOD_L, (0, 0, 0.16), 0.008, 0.3, 10)
    cyl(PAPER, (0, 0, 0.14), 0.06, 0.26, 28)


def wine_bottle():
    lathe(R.choice([GLASS_G, GLASS_B]), [(0.0, 0.0), (0.037, 0.0), (0.038, 0.01), (0.038, 0.2), (0.03, 0.24),
                                         (0.014, 0.27), (0.013, 0.31), (0.0, 0.31)], verts=24)
    span(PAPER, -0.03, 0.03, -0.041, -0.037, 0.06, 0.15, 0.0)
    cyl(CLOTH_R, (0, 0, 0.3), 0.0145, 0.03, 12)


def herb_pots():
    for x in (-0.11, 0.0, 0.11):
        lathe(CERAMIC_T, [(0.0, 0.0), (0.04, 0.0), (0.05, 0.1), (0.054, 0.11), (0.0, 0.1)], center=(x, 0, 0), verts=20)
        for k in range(7):
            a = k * 0.9
            sphere(LEAF_L if k % 2 else LEAF, (x + 0.02 * math.cos(a), 0.02 * math.sin(a), 0.13 + (k % 3) * 0.025),
                   0.025, (1, 1, 0.7), 10)


def beer_cans():
    for (x, y, tip) in ((-0.05, 0.0, 0), (0.03, 0.03, 0), (0.07, -0.05, 1)):
        m = R.choice([CAN_R, CAN_S])
        if tip:
            cyl(m, (x, y, 0.033), 0.033, 0.122, 20, rot=(0, math.radians(90), math.radians(30)))
        else:
            cyl(m, (x, y, 0.061), 0.033, 0.122, 20)


def pizza_box():
    span(PIZZA, -0.2, 0.2, -0.2, 0.2, 0.0, 0.045, 0.003)
    span(PIZZA, -0.2, 0.2, -0.2, 0.2, 0.045, 0.052, 0.003)
    span(PLASTIC_R, -0.08, 0.08, -0.06, 0.06, 0.052, 0.053, 0.0)


def ashtray():
    lathe(GLASS_C, [(0.0, 0.0), (0.06, 0.0), (0.065, 0.025), (0.055, 0.025), (0.045, 0.01), (0.0, 0.01)], verts=24)
    for k in range(3):
        cyl(PAPER, (0.02 * math.cos(k * 2), 0.02 * math.sin(k * 2), 0.014), 0.004, 0.03, 8,
            rot=(0, math.radians(80), k * 2.0))


# --- Living ---
def table_lamp():
    lathe(CERAMIC_B, [(0.0, 0.0), (0.07, 0.0), (0.09, 0.08), (0.08, 0.2), (0.03, 0.26), (0.02, 0.3)], verts=28)
    cyl(BRASS, (0, 0, 0.34), 0.01, 0.1, 10)
    lathe(SHADE, [(0.16, 0.36), (0.1, 0.55)], verts=32)
    lathe(SHADE, [(0.1, 0.55), (0.16, 0.36)], verts=32)  # both faces


def floor_lamp():
    cyl(BRASS, (0, 0, 0.012), 0.14, 0.024, 28)
    cyl(BRASS, (0, 0, 0.75), 0.012, 1.48, 12)
    lathe(SHADE, [(0.22, 1.38), (0.16, 1.64)], verts=32)
    lathe(SHADE, [(0.16, 1.64), (0.22, 1.38)], verts=32)


def candles():
    for (x, h) in ((-0.06, 0.22), (0.06, 0.18)):
        lathe(BRASS, [(0.0, 0.0), (0.05, 0.0), (0.04, 0.02), (0.015, 0.04), (0.012, 0.1), (0.03, 0.11), (0.0, 0.115)],
              center=(x, 0, 0), verts=20)
        cyl(CANDLE, (x, 0, 0.11 + h / 2), 0.011, h, 14)
        sphere(FLAME, (x, 0, 0.12 + h), 0.008, (1, 1, 2.2), 8)


def vase_flowers():
    lathe(GLASS_C, [(0.0, 0.0), (0.05, 0.0), (0.065, 0.08), (0.045, 0.2), (0.05, 0.24), (0.0, 0.23)], verts=24)
    for k in range(9):
        a = k * 0.7
        top = (0.06 * math.cos(a), 0.06 * math.sin(a), 0.36 + (k % 3) * 0.05)
        tube(LEAF, [(0, 0, 0.1), top], 0.003)
        sphere(R.choice([PLASTIC_R, PLASTIC_Y, CLOTH_C, PLASTIC_O]), top, 0.025, (1, 1, 0.7), 10)


def remote():
    span(BLACK, -0.025, 0.025, -0.09, 0.09, 0.0, 0.018, 0.006)
    for i in range(4):
        span(PLASTIC_G, -0.015, 0.015, -0.06 + i * 0.03, -0.045 + i * 0.03, 0.018, 0.021, 0.002)
    span(PLASTIC_R, -0.008, 0.008, 0.06, 0.07, 0.018, 0.021, 0.002)


def game_console():
    span(BLACK, -0.18, 0.18, -0.15, 0.15, 0.0, 0.06, 0.01)
    span(PLASTIC_W, -0.18, 0.18, -0.151, -0.149, 0.02, 0.025, 0.0)
    span(LED, 0.14, 0.16, -0.152, -0.15, 0.035, 0.04, 0.0)
    # The controller on top.
    sphere(BLACK, (-0.04, -0.02, 0.08), 0.05, (1.0, 0.6, 0.35), 14)
    sphere(BLACK, (0.04, -0.02, 0.08), 0.05, (1.0, 0.6, 0.35), 14)


def picture_frame_small():
    box(WOOD_D, (0, 0.0, 0.09), (0.15, 0.015, 0.2), 0.003, rot=(math.radians(-12), 0, 0))
    box(R.choice(R.choice(ART)), (0, -0.009, 0.09), (0.11, 0.002, 0.15), 0.0, rot=(math.radians(-12), 0, 0))
    box(WOOD_D, (0, 0.04, 0.07), (0.02, 0.01, 0.14), 0.0, rot=(math.radians(25), 0, 0))


def throw_blanket():
    # Folded over itself, two soft layers.
    span(CLOTH_K, -0.25, 0.25, -0.18, 0.18, 0.0, 0.05, 0.02, segs=4)
    span(CLOTH_K, -0.25, 0.25, -0.18, -0.12, 0.05, 0.07, 0.01, segs=3)


def cushion():
    sphere(R.choice([CLOTH_R, CLOTH_C, CLOTH_G, CLOTH_D]), (0, 0, 0.2), 0.22, (1.0, 0.3, 0.9), 16)


def guitar():
    # On a stand, body leaning back.
    rot = (math.radians(-14), 0, 0)
    sphere(WOOD_L, (0, 0.03, 0.25), 0.18, (1.0, 0.25, 1.0), 20)
    sphere(WOOD_L, (0, 0.06, 0.48), 0.14, (1.0, 0.25, 1.0), 20)
    cyl(BLACK, (0, -0.02, 0.4), 0.04, 0.01, 18, rot=(math.radians(90), 0, 0))
    box(WOOD_D, (0, 0.1, 0.8), (0.05, 0.03, 0.52), 0.003, rot=rot)
    box(WOOD_D, (0, 0.17, 1.08), (0.07, 0.03, 0.17), 0.003, rot=rot)
    tube(BLACK, [(-0.15, -0.06, 0.0), (-0.12, -0.0, 0.12), (0.12, -0.0, 0.12), (0.15, -0.06, 0.0)], 0.008)


def dumbbells():
    for y in (-0.06, 0.06):
        cyl(STEEL, (0, y, 0.05), 0.012, 0.3, 10, rot=(0, math.radians(90), 0))
        for x in (-0.11, 0.11):
            cyl(BLACK, (x, y, 0.05), 0.05, 0.05, 6, rot=(0, math.radians(90), 0))


def toys():
    # Wooden blocks, a ball, a truck.
    for i in range(6):
        box(R.choice([PLASTIC_R, PLASTIC_Y, PLASTIC_B, WOOD_L]), (rnd(-0.2, 0.0), rnd(-0.12, 0.12), 0.025),
            (0.05, 0.05, 0.05), 0.004, rot=(0, 0, rnd(0, 1.5)))
    box(PLASTIC_R, (-0.1, 0.0, 0.075), (0.05, 0.05, 0.05), 0.004, rot=(0, 0, 0.4))
    sphere(PLASTIC_Y, (0.12, 0.08, 0.08), 0.08, (1, 1, 1), 18)
    span(PLASTIC_B, 0.04, 0.2, -0.16, -0.08, 0.03, 0.08, 0.008)
    span(PLASTIC_R, 0.04, 0.1, -0.16, -0.08, 0.08, 0.12, 0.008)
    for x in (0.07, 0.17):
        for y in (-0.165, -0.075):
            cyl(BLACK, (x, y, 0.025), 0.025, 0.012, 14, rot=(math.radians(90), 0, 0))


def pet_bed():
    torus(CLOTH_G, (0, 0, 0.07), 0.26, 0.07, scale=(1.0, 0.8, 1.0))
    cyl(CLOTH_C, (0, 0, 0.03), 0.26, 0.05, 32, )
    lathe(STEEL, [(0.0, 0.0), (0.07, 0.0), (0.08, 0.05), (0.07, 0.05), (0.06, 0.01), (0.0, 0.01)], center=(0.42, -0.15, 0),
          verts=20)


def trash_can():
    lathe(STEEL, [(0.0, 0.0), (0.13, 0.0), (0.14, 0.6), (0.0, 0.6)], verts=28)
    lathe(STEEL, [(0.0, 0.66), (0.08, 0.65), (0.14, 0.61), (0.145, 0.6)], verts=28)
    span(BLACK, -0.06, 0.06, -0.18, -0.12, 0.0, 0.025, 0.004)


def laundry_basket():
    lathe(WICKER, [(0.0, 0.0), (0.2, 0.0), (0.22, 0.5), (0.2, 0.5), (0.18, 0.02), (0.0, 0.02)], verts=28)
    for m, z in ((CLOTH_D, 0.46), (CLOTH_G, 0.5), (TOWEL_W, 0.52)):
        sphere(m, (rnd(-0.06, 0.06), rnd(-0.06, 0.06), z), 0.13, (1.1, 0.9, 0.35), 14)


def clothes_heap():
    """Jeans, a shirt and a sweater dropped on the floor: soft folded slabs, a leg or two."""
    z = 0.0
    for m, (w, l), (x, y), a in ((CLOTH_G, (0.42, 0.34), (0.0, 0.0), 0.3), (CLOTH_R, (0.36, 0.3), (0.08, -0.05), -0.5),
                                 (CLOTH_C, (0.3, 0.26), (-0.1, 0.06), 1.1)):
        box(m, (x, y, z + 0.012), (w, l, 0.024), 0.01, rot=(rnd(-0.05, 0.05), rnd(-0.05, 0.05), a), segs=3)
        z += 0.016
    # A pair of jeans, legs splayed over the pile.
    span(CLOTH_D, -0.18, 0.02, -0.12, 0.08, z, z + 0.03, 0.012, segs=3)
    for dy, a in ((-0.06, -0.25), (0.05, 0.2)):
        tube(CLOTH_D, [(0.0, dy, z + 0.02), (0.18, dy + math.sin(a) * 0.18, z + 0.01),
                       (0.34, dy + math.sin(a) * 0.34, 0.03)], 0.03)
    # A sleeve hanging off.
    tube(CLOTH_R, [(0.05, -0.12, 0.03), (0.02, -0.24, 0.02), (-0.06, -0.3, 0.015)], 0.025)


def shoes_pair():
    for x in (-0.06, 0.06):
        sphere(LEATHER, (x, 0.0, 0.04), 0.1, (0.42, 1.2, 0.42), 14)
        span(RUBBER, x - 0.045, x + 0.045, -0.13, 0.13, 0.0, 0.015, 0.008)


def sneakers_pair():
    for x, a in ((-0.07, 0.15), (0.06, -0.3)):
        sphere(PLASTIC_W, (x, 0.0, 0.045), 0.1, (0.44, 1.25, 0.45), 14)
        span(RUBBER, x - 0.048, x + 0.048, -0.14, 0.14, 0.0, 0.02, 0.01)


def umbrella_stand():
    lathe(CERAMIC_G, [(0.0, 0.0), (0.1, 0.0), (0.11, 0.45), (0.1, 0.45), (0.09, 0.02), (0.0, 0.02)], verts=24)
    tube(BLACK, [(0.0, 0.02, 0.05), (0.02, 0.0, 0.85)], 0.02)
    tube(LEATHER, [(0.02, 0.0, 0.85), (0.03, -0.03, 0.9), (0.05, -0.04, 0.86)], 0.01)
    tube(CLOTH_R, [(-0.03, 0.0, 0.05), (-0.06, 0.02, 0.8)], 0.025)


def coat_hooks():
    # A board on the wall with three hooks, two coats and a bag hanging.
    span(WOOD_D, -0.45, 0.45, 0.0, 0.025, 0.0, 0.1, 0.004)
    for x in (-0.3, 0.0, 0.3):
        tube(BRASS, [(x, 0.0, 0.05), (x, -0.06, 0.05), (x, -0.07, 0.08)], 0.006)
    sphere(CLOTH_D, (-0.3, -0.07, -0.35), 0.4, (0.5, 0.17, 1.0), 16)
    sphere(CLOTH_K, (0.0, -0.08, -0.4), 0.45, (0.5, 0.17, 1.0), 16)
    span(LEATHER, 0.22, 0.38, -0.08, -0.02, -0.38, -0.12, 0.02)
    tube(LEATHER, [(0.24, -0.05, -0.12), (0.3, -0.06, 0.04), (0.36, -0.05, -0.12)], 0.006)


# --- Walls ---
def art(palette, kind, w, h):
    """A framed picture: its composition built from flat colour panels."""
    pal = ART[palette]
    fw = 0.04
    span(WOOD_D if palette != 3 else BLACK, -w / 2, w / 2, 0.0, 0.03, 0.0, h, 0.004)
    span(CLOTH_C, -w / 2 + fw, w / 2 - fw, -0.001, 0.0, fw, h - fw, 0.0)  # mat
    x0, x1, z0, z1 = -w / 2 + fw * 2, w / 2 - fw * 2, fw * 2, h - fw * 2
    y = -0.003
    if kind == "blocks":
        # Colour field: three stacked bands, soft edges.
        n = 3
        for i in range(n):
            a = z0 + (z1 - z0) * i / n
            span(pal[i], x0, x1, y, y + 0.002, a + 0.008, a + (z1 - z0) / n - 0.008, 0.0)
    elif kind == "landscape":
        span(pal[3], x0, x1, y, y + 0.002, z0 + (z1 - z0) * 0.45, z1, 0.0)  # sky
        span(pal[1], x0, x1, y - 0.0005, y + 0.002, z0 + (z1 - z0) * 0.3, z0 + (z1 - z0) * 0.5, 0.0)  # far hills
        span(pal[0], x0, x1, y - 0.001, y + 0.002, z0, z0 + (z1 - z0) * 0.33, 0.0)  # field
        cyl(pal[2], (x0 + (x1 - x0) * 0.7, y - 0.002, z0 + (z1 - z0) * 0.75), (x1 - x0) * 0.08, 0.002, 24,
            rot=(math.radians(90), 0, 0))  # sun
    elif kind == "grid":
        cols = [pal[3], pal[1], pal[3], pal[0], pal[3], pal[2]]
        for i in range(2):
            for j in range(3):
                a = x0 + (x1 - x0) * i / 2
                b = z0 + (z1 - z0) * j / 3
                span(cols[i * 3 + j], a + 0.006, a + (x1 - x0) / 2 - 0.006, y, y + 0.002, b + 0.006,
                     b + (z1 - z0) / 3 - 0.006, 0.0)
    else:  # poster: big type bars and a circle
        span(pal[2], x0 - fw, x1 + fw, y, y + 0.002, z0 - fw, z1 + fw, 0.0)
        cyl(pal[1], (0, y - 0.001, z0 + (z1 - z0) * 0.62), (x1 - x0) * 0.32, 0.002, 32, rot=(math.radians(90), 0, 0))
        for k in range(3):
            span(pal[0], x0, x0 + (x1 - x0) * (0.9 - k * 0.2), y - 0.002, y, z0 + 0.03 + k * 0.05,
                 z0 + 0.06 + k * 0.05, 0.0)


def mirror_round():
    cyl(BRASS, (0, 0.012, 0.3), 0.3, 0.024, 48, rot=(math.radians(90), 0, 0))
    cyl(K.MIRROR, (0, -0.001, 0.3), 0.28, 0.004, 48, rot=(math.radians(90), 0, 0))


def wall_clock():
    cyl(WOOD_D, (0, 0.02, 0.17), 0.17, 0.04, 40, rot=(math.radians(90), 0, 0))
    cyl(CLOTH_C, (0, -0.001, 0.17), 0.15, 0.002, 40, rot=(math.radians(90), 0, 0))
    for k in range(12):
        a = k * math.pi / 6
        span(BLACK, 0.13 * math.cos(a) - 0.004, 0.13 * math.cos(a) + 0.004, -0.004, -0.002,
             0.17 + 0.13 * math.sin(a) - 0.004, 0.17 + 0.13 * math.sin(a) + 0.004, 0.0)
    box(BLACK, (0.03, -0.005, 0.2), (0.008, 0.002, 0.08), 0.0, rot=(0, math.radians(40), 0))
    box(BLACK, (-0.045, -0.006, 0.17), (0.006, 0.002, 0.11), 0.0, rot=(0, math.radians(-90), 0))


def photo_frames():
    for (x, z, w, h) in ((-0.32, 0.25, 0.2, 0.26), (-0.06, 0.3, 0.26, 0.2), (0.2, 0.22, 0.2, 0.26),
                         (-0.06, 0.04, 0.18, 0.22), (0.26, -0.06, 0.14, 0.18)):
        span(R.choice([BLACK, WOOD_D, CLOTH_C]), x - w / 2, x + w / 2, 0.0, 0.02, z, z + h, 0.002)
        pal = R.choice(ART)
        span(pal[3], x - w / 2 + 0.02, x + w / 2 - 0.02, -0.002, 0.0, z + 0.02, z + h - 0.02, 0.0)
        sphere(pal[0], (x, -0.003, z + h * 0.45), min(w, h) * 0.2, (1, 0.05, 1.3), 10)


def calendar():
    span(PAPER, -0.15, 0.15, 0.0, 0.006, 0.0, 0.46, 0.0)
    span(R.choice(ART)[1], -0.15, 0.15, -0.002, 0.0, 0.25, 0.44, 0.0)
    for j in range(5):
        for i in range(7):
            span(PLASTIC_G, -0.13 + i * 0.038, -0.1 + i * 0.038, -0.002, 0.0, 0.03 + j * 0.042, 0.032 + j * 0.042, 0.0)


def towel_rail():
    for x in (-0.3, 0.3):
        cyl(CHROME, (x, -0.03, 0.0), 0.012, 0.06, 12, rot=(math.radians(90), 0, 0))
    tube(CHROME, [(-0.3, -0.06, 0.0), (0.3, -0.06, 0.0)], 0.01)
    m = R.choice([TOWEL_W, TOWEL_B, TOWEL_R])
    span(m, -0.24, 0.24, -0.075, -0.045, -0.5, 0.012, 0.012, segs=3)
    span(m, -0.24, 0.24, -0.075, -0.07, -0.2, 0.0, 0.0)


# --- Bath ---
def towels_folded():
    for i, m in enumerate((TOWEL_W, TOWEL_B, TOWEL_W)):
        span(m, -0.16, 0.16, -0.12, 0.12, i * 0.05, i * 0.05 + 0.05, 0.02, segs=3)


def toothbrush_cup():
    lathe(GLASS_C, [(0.0, 0.0), (0.035, 0.0), (0.038, 0.1), (0.033, 0.1), (0.032, 0.006), (0.0, 0.006)], verts=20)
    for k, m in enumerate((PLASTIC_B, PLASTIC_R)):
        tube(m, [(0.01 * (k * 2 - 1), 0, 0.01), (0.025 * (k * 2 - 1), 0, 0.18)], 0.005)
    # Soap pump beside it.
    lathe(PLASTIC_W, [(0.0, 0.0), (0.03, 0.0), (0.032, 0.12), (0.012, 0.13), (0.01, 0.16)], center=(0.08, 0, 0), verts=18)
    span(PLASTIC_W, 0.075, 0.12, -0.006, 0.006, 0.155, 0.165, 0.002)


def shampoo():
    for x, h, m in ((-0.06, 0.22, PLASTIC_O), (0.0, 0.2, PLASTIC_W), (0.06, 0.16, PLASTIC_B)):
        span(m, x - 0.027, x + 0.027, -0.018, 0.018, 0.0, h, 0.012, segs=3)
        cyl(BLACK if m != PLASTIC_W else PLASTIC_G, (x, 0, h + 0.012), 0.013, 0.025, 12)


def toilet_paper():
    cyl(PAPER, (0, 0, 0.055), 0.055, 0.11, 24)
    cyl(CARDBOARD, (0, 0, 0.055), 0.022, 0.112, 14)
    cyl(PAPER, (0.13, 0, 0.055), 0.055, 0.11, 24)


def bath_mat():
    span(R.choice([TOWEL_W, TOWEL_B]), -0.35, 0.35, -0.24, 0.24, 0.0, 0.012, 0.01, segs=3)


# --- Office ---
def monitor():
    span(BLACK, -0.3, 0.3, -0.015, 0.015, 0.12, 0.47, 0.006)
    span(SCREEN, -0.29, 0.29, -0.017, -0.015, 0.13, 0.46, 0.0)
    span(LCD, -0.27, 0.27, -0.0175, -0.017, 0.15, 0.44, 0.0)
    span(BLACK, -0.025, 0.025, 0.0, 0.04, 0.02, 0.2, 0.005)
    span(BLACK, -0.12, 0.12, -0.08, 0.1, 0.0, 0.02, 0.006)


def keyboard_mouse():
    span(BLACK, -0.22, 0.22, -0.07, 0.07, 0.0, 0.022, 0.006)
    for j in range(5):
        for i in range(14):
            span(PLASTIC_G, -0.2 + i * 0.029, -0.177 + i * 0.029, -0.06 + j * 0.026, -0.04 + j * 0.026, 0.022, 0.027, 0.001)
    sphere(BLACK, (0.32, 0.0, 0.018), 0.035, (0.85, 1.4, 0.55), 14)


def laptop():
    span(STEEL, -0.16, 0.16, -0.11, 0.11, 0.0, 0.012, 0.005)
    span(BLACK, -0.14, 0.14, -0.08, 0.06, 0.012, 0.013, 0.0)
    box(STEEL, (0, 0.13, 0.11), (0.32, 0.008, 0.22), 0.004, rot=(math.radians(-15), 0, 0))
    box(LCD, (0, 0.125, 0.11), (0.29, 0.001, 0.19), 0.0, rot=(math.radians(-15), 0, 0))


def desk_phone():
    span(BLACK, -0.1, 0.1, -0.1, 0.1, 0.0, 0.05, 0.015)
    span(BLACK, -0.11, -0.04, -0.1, 0.1, 0.05, 0.08, 0.012)
    span(LCD, -0.02, 0.08, 0.04, 0.08, 0.05, 0.051, 0.0)
    tube(BLACK, [(-0.075, -0.1, 0.05), (-0.12, -0.14, 0.02), (-0.06, -0.16, 0.0)], 0.004)


def pen_cup():
    lathe(BLACK, [(0.0, 0.0), (0.04, 0.0), (0.04, 0.1), (0.036, 0.1), (0.036, 0.004), (0.0, 0.004)], verts=18)
    for k, m in enumerate((PLASTIC_B, BLACK, PLASTIC_R, PLASTIC_Y)):
        a = k * 1.6
        tube(m, [(0.012 * math.cos(a), 0.012 * math.sin(a), 0.005), (0.03 * math.cos(a), 0.03 * math.sin(a), 0.15)], 0.0045)


def desk_plant():
    lathe(CERAMIC_W, [(0.0, 0.0), (0.05, 0.0), (0.06, 0.1), (0.0, 0.1)], verts=20)
    cyl(SOIL, (0, 0, 0.098), 0.055, 0.004, 20)
    for k in range(10):
        a = k * 0.63
        r = 0.04 + (k % 3) * 0.02
        tube(LEAF if k % 2 else LEAF_L, [(0, 0, 0.1), (r * math.cos(a) * 0.5, r * math.sin(a) * 0.5, 0.18),
                                         (r * math.cos(a), r * math.sin(a), 0.25 + (k % 4) * 0.02)], 0.008)


def in_tray():
    for z in (0.0, 0.06):
        span(PLASTIC_G, -0.14, 0.14, -0.17, 0.17, z, z + 0.005, 0.002)
        span(PLASTIC_G, -0.14, -0.135, -0.17, 0.17, z, z + 0.05, 0.0)
        span(PLASTIC_G, 0.135, 0.14, -0.17, 0.17, z, z + 0.05, 0.0)
        span(PAPER, -0.105, 0.105, -0.14, 0.14, z + 0.005, z + 0.02, 0.0)


def desk_lamp_small():
    cyl(BLACK, (0, 0, 0.01), 0.07, 0.02, 24)
    tube(BLACK, [(0, 0, 0.02), (0.02, 0.0, 0.26), (0.14, 0.0, 0.34)], 0.007)
    lathe(BLACK, [(0.02, 0.0), (0.07, -0.08)], center=(0.15, 0, 0.36), verts=24)
    sphere(GLOW, (0.15, 0, 0.3), 0.02, (1, 1, 1), 10)


# --- Things a thief pockets ---
def wallet():
    span(LEATHER, -0.055, 0.055, -0.045, 0.045, 0.0, 0.018, 0.006)
    span(CASH, -0.05, 0.02, -0.046, -0.04, 0.008, 0.016, 0.0)


def cash_roll():
    cyl(CASH, (0, 0, 0.022), 0.022, 0.15, 18, rot=(0, math.radians(90), 0))
    torus(PLASTIC_O, (0, 0, 0.022), 0.022, 0.003, rot=(0, math.radians(90), 0))
    for i in range(3):
        span(CASH, -0.078, 0.078, -0.034 + i * 0.004, 0.034 + i * 0.004, i * 0.003, i * 0.003 + 0.002, 0.0)


def phone():
    span(BLACK, -0.037, 0.037, -0.078, 0.078, 0.0, 0.008, 0.008, segs=3)
    span(SCREEN, -0.034, 0.034, -0.075, 0.075, 0.008, 0.0085, 0.0)


def watch():
    torus(GOLD, (0, 0, 0.004), 0.02, 0.004)
    cyl(GOLD, (0, 0, 0.008), 0.019, 0.008, 24)
    cyl(CLOTH_C, (0, 0, 0.0125), 0.016, 0.001, 24)
    for s in (-1, 1):
        span(LEATHER_K, -0.011, 0.011, s * 0.02, s * 0.09, 0.0, 0.004, 0.002)


def car_keys():
    span(BLACK, -0.018, 0.018, -0.03, 0.03, 0.0, 0.014, 0.006)
    torus(STEEL, (0, 0.05, 0.004), 0.016, 0.002)
    span(STEEL, -0.006, 0.006, 0.065, 0.11, 0.002, 0.005, 0.001)
    span(STEEL, 0.02, 0.03, 0.04, 0.09, 0.001, 0.004, 0.001)


def pill_bottles():
    for x, h in ((-0.03, 0.08), (0.025, 0.06)):
        cyl(PILL, (x, 0, h / 2), 0.02, h, 18)
        cyl(PLASTIC_W, (x, 0, h + 0.008), 0.022, 0.016, 18)
        cyl(PAPER, (x, 0, h * 0.45), 0.0205, h * 0.5, 18)


def jewelry_box():
    span(WOOD_D, -0.1, 0.1, -0.07, 0.07, 0.0, 0.07, 0.006)
    box(WOOD_D, (0, 0.07, 0.13), (0.2, 0.012, 0.13), 0.004, rot=(math.radians(-20), 0, 0))
    span(CLOTH_R, -0.09, 0.09, -0.06, 0.06, 0.066, 0.07, 0.0)
    torus(GOLD, (0.03, -0.02, 0.075), 0.02, 0.003, scale=(1, 1, 0.5))
    for k in range(6):
        sphere(CLOTH_C, (-0.06 + k * 0.012, 0.01, 0.075), 0.005, (1, 1, 1), 8)


def alarm_clock():
    span(BLACK, -0.07, 0.07, -0.04, 0.04, 0.0, 0.07, 0.01)
    span(LED, -0.05, 0.05, -0.041, -0.04, 0.02, 0.05, 0.0)


def glasses_case():
    sphere(LEATHER_K, (0, 0, 0.018), 0.08, (1.0, 0.35, 0.22), 14)
    torus(BLACK, (-0.03, -0.06, 0.012), 0.022, 0.0025)
    torus(BLACK, (0.03, -0.06, 0.012), 0.022, 0.0025)


def cardboard_boxes():
    span(CARDBOARD, -0.25, 0.25, -0.2, 0.2, 0.0, 0.35, 0.004)
    span(PAPER, -0.25, 0.25, -0.02, 0.02, 0.349, 0.352, 0.0)
    span(CARDBOARD, -0.18, 0.16, -0.15, 0.15, 0.35, 0.6, 0.004)
    span(PAPER, -0.18, 0.16, -0.02, 0.02, 0.599, 0.602, 0.0)


CLUTTER = {
    # books and paper
    "books_row": books_row, "book_stack": book_stack, "magazines": magazines, "paper_stack": paper_stack,
    "binders_row": binders_row,
    # kitchen and dining
    "mug": mug, "plate_setting": plate_setting, "fruit_bowl": fruit_bowl, "kettle": kettle, "toaster": toaster,
    "coffee_maker": coffee_maker, "knife_block": knife_block, "utensil_crock": utensil_crock,
    "cutting_board": cutting_board, "dish_rack": dish_rack, "pot": pot_on_stove, "frying_pan": frying_pan,
    "canisters": canisters, "paper_towel": paper_towel, "wine_bottle": wine_bottle, "herb_pots": herb_pots,
    "beer_cans": beer_cans, "pizza_box": pizza_box, "ashtray": ashtray,
    # living
    "table_lamp": table_lamp, "floor_lamp": floor_lamp, "candles": candles, "vase_flowers": vase_flowers,
    "remote": remote, "game_console": game_console, "picture_frame": picture_frame_small,
    "throw_blanket": throw_blanket, "cushion": cushion, "guitar": guitar, "dumbbells": dumbbells, "toys": toys,
    "pet_bed": pet_bed, "trash_can": trash_can, "laundry_basket": laundry_basket, "clothes_heap": clothes_heap,
    "shoes": shoes_pair, "sneakers": sneakers_pair, "umbrella_stand": umbrella_stand, "coat_hooks": coat_hooks,
    "cardboard_boxes": cardboard_boxes,
    # walls
    "art_blocks": lambda: art(0, "blocks", 0.62, 0.82), "art_lake": lambda: art(1, "landscape", 0.9, 0.62),
    "art_prairie": lambda: art(2, "landscape", 0.7, 0.5), "art_grid": lambda: art(1, "grid", 0.56, 0.76),
    "art_poster": lambda: art(3, "poster", 0.62, 0.9), "art_wide": lambda: art(0, "landscape", 1.2, 0.5),
    "mirror_round": mirror_round, "wall_clock": wall_clock, "photo_frames": photo_frames, "calendar": calendar,
    "towel_rail": towel_rail,
    # bath
    "towels": towels_folded, "toothbrush_cup": toothbrush_cup, "shampoo": shampoo, "toilet_paper": toilet_paper,
    "bath_mat": bath_mat,
    # office
    "monitor": monitor, "keyboard": keyboard_mouse, "laptop": laptop, "desk_phone": desk_phone, "pen_cup": pen_cup,
    "desk_plant": desk_plant, "in_tray": in_tray, "desk_lamp": desk_lamp_small,
    # pocketables
    "wallet": wallet, "cash_roll": cash_roll, "phone": phone, "watch": watch, "car_keys": car_keys,
    "pill_bottles": pill_bottles, "jewelry_box": jewelry_box, "alarm_clock": alarm_clock, "glasses": glasses_case,
}

if __name__ == "__main__":
    K.reset()
    objs = K.build_all(CLUTTER, cols=10, spacing=1.6)
    color_img, arm_img = K.bake(objs, name="clutter_kit", walls=False)
    K.export(objs, color_img, arm_img, name="clutter_kit")
    with open(os.path.join(K.OUT, "clutter_kit_sizes.txt"), "w") as f:
        for o in objs:
            if o.name.endswith("_glow"):
                continue
            d = o.dimensions
            f.write("%s %.3f %.3f %.3f\n" % (o.name, d.x, d.z, d.y))  # width, height, depth
