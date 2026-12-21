"""Redline's bins and back-of-building clutter (prop kit PK4), built in Blender (headless) and baked.

    python tools/blender/make_bin_kit.py -- assets/models/redline_kits/bins [names...]

From real-world reference (city cart spec sheets and photos of Chicago-style
gangways and back lots): the black 96-gallon garbage cart and the blue
recycling cart (about 0.74 x 0.86 x 1.1 m, moulded body, hinged lid, axle
wheels, a hot-stamped city crest of our own: SHY TOWN STREETS & SANITATION
as a plain plate), a 20-yard roll-off (6.7 x 2.4 x 1.4 m, rails, ribs, a
swing door), a supermarket cart, a sofa and a mattress left out on the curb,
flattened cardboard tied in a stack, a heap of bags, and a stack of old tyres.
Fronts face game +Z; everything stands on y = 0.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import propkit as pk  # noqa: E402
from propkit import box, cyl, mat, tube, lumpy  # noqa: E402

R = math.radians


def cart(color):
    body = mat("cart_body", color, 0.55, 0.0, 0.8)
    dark = mat("cart_dark", (0.015, 0.015, 0.015), 0.7, 0.0, 0.5)
    plate = mat("cart_plate", (0.7, 0.7, 0.66), 0.5, 0.0, 0.4)
    import bpy
    import bmesh
    # The body: narrower at the bottom, a lip at the top.
    bpy.ops.mesh.primitive_cube_add(size=1.0)
    o = bpy.context.active_object
    o["mat"] = body
    bm = bmesh.new()
    bm.from_mesh(o.data)
    for v in bm.verts:
        x, y, z = v.co
        top = z > 0
        v.co = (x * (0.6 if top else 0.5), y * (0.74 if top else 0.6) + (0.0 if top else 0.04), 0.08 + (z + 0.5) * 0.92)
    bm.to_mesh(o.data)
    bm.free()
    m = o.modifiers.new("bevel", "BEVEL"); m.width = 0.03; m.segments = 3
    box(body, (0, 0, 1.0), (0.64, 0.78, 0.04), 0.01)  # rim
    box(body, (0, -0.02, 1.05), (0.66, 0.84, 0.05), 0.015, rot=(R(2), 0, 0))  # lid
    box(body, (0, 0.42, 1.0), (0.5, 0.06, 0.06), 0.01)  # handle bar behind
    tube(dark, [(-0.24, 0.45, 0.98), (0.24, 0.45, 0.98)], 0.018, 8)
    # Axle and wheels at the back, a lifting bar at the front.
    cyl(dark, (0, 0.33, 0.13), 0.02, 0.62, 10, rot=(0, R(90), 0))
    for x in (-0.31, 0.31):
        cyl(dark, (x, 0.33, 0.13), 0.13, 0.06, 20, rot=(0, R(90), 0))
    box(body, (0, -0.36, 0.78), (0.42, 0.04, 0.05), 0.01)
    plate_ = box(plate, (0, -0.335, 0.5), (0.26, 0.004, 0.16), 0.0, rot=(R(-5), 0, 0))
    return plate_


def garbage_cart():
    cart((0.02, 0.022, 0.024))


def recycling_cart():
    cart((0.03, 0.12, 0.38))


def roll_off():
    """A 20-yard roll-off: steel tub on rails, ribs, a swing door at the back."""
    steel = mat("rolloff_paint", (0.3, 0.12, 0.05), 0.65, 0.3, 1.0)
    dark = mat("rolloff_dark", (0.05, 0.04, 0.035), 0.7, 0.4, 0.9)
    junk = mat("junk", (0.25, 0.22, 0.18), 0.9, 0.0, 1.0)
    L, W, H = 6.7, 2.4, 1.4
    for y in (-0.6, 0.6):
        box(dark, (0, y, 0.08), (L, 0.16, 0.16), 0.01)
    for x in (-L / 2 + 0.2, L / 2 - 0.2):
        cyl(dark, (x, -0.6, 0.12), 0.1, 0.12, 12, rot=(R(90), 0, 0))
        cyl(dark, (x, 0.6, 0.12), 0.1, 0.12, 12, rot=(R(90), 0, 0))
    # Tub: floor and walls (open top).
    z0 = 0.18
    box(steel, (0, 0, z0 + 0.03), (L, W, 0.06), 0.01)
    for y in (-W / 2, W / 2):
        box(steel, (0, y, z0 + H / 2), (L, 0.04, H), 0.01)
    for x in (-L / 2, L / 2):
        box(steel, (x, 0, z0 + H / 2), (0.04, W, H), 0.01)
    box(steel, (0, -W / 2, z0 + H), (L, 0.12, 0.08), 0.01)
    box(steel, (0, W / 2, z0 + H), (L, 0.12, 0.08), 0.01)
    for i in range(9):
        x = -L / 2 + 0.4 + i * (L - 0.8) / 8
        for y in (-W / 2 - 0.05, W / 2 + 0.05):
            box(steel, (x, y, z0 + H / 2), (0.08, 0.08, H), 0.01)
    # The door end: hinges and the cam lock bar, the winch hook at the front.
    for z in (z0 + 0.3, z0 + H - 0.3):
        box(dark, (L / 2 + 0.04, -W / 2 + 0.1, z), (0.08, 0.15, 0.1), 0.01)
    tube(dark, [(L / 2 + 0.06, W / 2 - 0.2, z0 + 0.1), (L / 2 + 0.06, W / 2 - 0.2, z0 + H - 0.1)], 0.025, 8)
    tube(dark, [(-L / 2 - 0.05, 0, z0 + 0.6), (-L / 2 - 0.35, 0, z0 + 0.6), (-L / 2 - 0.35, 0, z0 + 0.4)], 0.04, 8)
    # Some of what's inside, poking up.
    rnd = random.Random(4)
    for _ in range(9):
        box(junk, (rnd.uniform(-2.8, 2.8), rnd.uniform(-0.9, 0.9), z0 + rnd.uniform(0.9, 1.3)),
            (rnd.uniform(0.4, 1.2), rnd.uniform(0.3, 0.9), rnd.uniform(0.2, 0.5)), 0.01,
            rot=(rnd.uniform(-0.3, 0.3), rnd.uniform(-0.3, 0.3), rnd.uniform(0, 3)))


def shopping_cart():
    wire = mat("cart_wire", (0.55, 0.56, 0.57), 0.3, 1.0, 0.5)
    red = mat("cart_red", (0.45, 0.03, 0.02), 0.5, 0.0, 0.5)
    rubber = mat("rubber", (0.015, 0.015, 0.015), 0.9, 0.0, 0.3)
    # Basket: a tapered wire box (bars only), the handle in red plastic.
    def bars(p0, p1, q0, q1, n):
        for i in range(n + 1):
            t = i / n
            a = [p0[k] + (p1[k] - p0[k]) * t for k in range(3)]
            b = [q0[k] + (q1[k] - q0[k]) * t for k in range(3)]
            tube(wire, [tuple(a), tuple(b)], 0.004, 4)
    top, bot = 0.95, 0.5
    # sides
    for x in (-0.27, 0.27):
        bars((x, -0.45, bot), (x, 0.38, bot), (x * 1.1, -0.48, top), (x * 1.1, 0.45, top), 10)
    bars((-0.27, -0.45, bot), (0.27, -0.45, bot), (-0.3, -0.48, top), (0.3, -0.48, top), 6)
    for z in (bot, (bot + top) / 2, top):
        k = 1.0 + 0.1 * (z - bot) / (top - bot)
        tube(wire, [(-0.27 * k, -0.45, z), (0.27 * k, -0.45, z), (0.27 * k, 0.38 + 0.07 * (z - bot) / (top - bot), z),
                    (-0.27 * k, 0.38 + 0.07 * (z - bot) / (top - bot), z), (-0.27 * k, -0.45, z)], 0.005, 4)
    # Frame, wheels, handle.
    for x in (-0.25, 0.25):
        tube(wire, [(x, -0.4, 0.12), (x, 0.45, 0.12), (x * 1.1, 0.5, top + 0.05)], 0.012, 6)
    for x in (-0.22, 0.22):
        for y in (-0.38, 0.4):
            cyl(rubber, (x, y, 0.06), 0.06, 0.035, 14, rot=(0, R(90), 0))
    tube(red, [(-0.3, 0.52, top + 0.06), (0.3, 0.52, top + 0.06)], 0.02, 10)


def sofa():
    """A worn three-seater left out by the cart for bulk pickup."""
    fabric = mat("sofa_fabric", (0.22, 0.17, 0.12), 0.95, 0.0, 1.0)
    cushion = mat("sofa_cushion", (0.26, 0.2, 0.14), 0.95, 0.0, 0.9)
    leg = mat("sofa_leg", (0.1, 0.07, 0.04), 0.6, 0.0, 0.5)
    box(fabric, (0, 0.05, 0.3), (1.95, 0.85, 0.3), 0.06)
    box(fabric, (0, 0.38, 0.62), (1.95, 0.2, 0.55), 0.07, rot=(R(-8), 0, 0))
    for x in (-0.93, 0.93):
        box(fabric, (x, 0.05, 0.5), (0.2, 0.85, 0.42), 0.07)
    rnd = random.Random(2)
    for i, x in enumerate((-0.55, 0.0, 0.55)):
        box(cushion, (x, -0.02, 0.5 + rnd.uniform(0, 0.03)), (0.55, 0.68, 0.14), 0.05,
            rot=(rnd.uniform(-0.06, 0.06), rnd.uniform(-0.05, 0.05), rnd.uniform(-0.08, 0.08)))
    for x in (-0.88, 0.88):
        for y in (-0.3, 0.4):
            cyl(leg, (x, y, 0.07), 0.03, 0.14, 8)


def mattress():
    """A mattress leaning against the wall (back at y = +), a bit bowed."""
    tick = mat("mattress", (0.62, 0.6, 0.55), 0.9, 0.0, 1.0)
    piping = mat("mattress_edge", (0.3, 0.3, 0.32), 0.8, 0.0, 0.8)
    box(tick, (0, 0.2, 0.98), (1.52, 0.26, 2.0), 0.08, rot=(R(-12), 0, 0))
    box(piping, (0, 0.06, 1.0), (1.55, 0.02, 2.0), 0.0, rot=(R(-12), 0, 0))


def box_pile():
    """Flattened cardboard, tied in a bundle against the wall, a few loose boxes."""
    card = mat("cardboard", (0.42, 0.3, 0.17), 0.9, 0.0, 0.7)
    card2 = mat("cardboard_wet", (0.3, 0.21, 0.12), 0.85, 0.0, 0.9)
    twine = mat("twine", (0.55, 0.48, 0.3), 0.8, 0.0, 0.4)
    rnd = random.Random(7)
    for i in range(14):
        box(card if i % 3 else card2, (rnd.uniform(-0.04, 0.04), 0.25 + i * 0.012, 0.55), (1.0, 0.01, 1.1), 0.0,
            rot=(R(-6), 0, rnd.uniform(-0.05, 0.05)))
    tube(twine, [(-0.5, 0.2, 0.75), (0.5, 0.2, 0.75)], 0.006, 4)
    for (x, y, s) in [(-0.3, -0.25, 0.45), (0.25, -0.3, 0.38), (0.0, -0.2, 0.3)]:
        z = s / 2 + (0.45 if s == 0.3 else 0.0)
        box(card, (x, y, z), (s * 1.2, s, s), 0.005, rot=(0, 0, rnd.uniform(-0.4, 0.4)))


def bag_pile():
    black = mat("bag_black", (0.012, 0.012, 0.014), 0.25, 0.0, 0.4)
    white = mat("bag_white", (0.55, 0.55, 0.52), 0.35, 0.0, 0.6)
    clear = mat("bag_blue", (0.08, 0.15, 0.35), 0.3, 0.0, 0.5)
    rnd = random.Random(11)
    for i in range(10):
        x, y = rnd.uniform(-0.8, 0.8), rnd.uniform(-0.4, 0.4)
        r = rnd.uniform(0.28, 0.4)
        z = r * 0.45 + (0.3 if i >= 7 else 0.0)
        lumpy([black, black, white, clear][i % 4], (x, y, z), r, 0.8, i + 20)


def tyre_stack():
    rubber = mat("tyre", (0.02, 0.02, 0.02), 0.85, 0.0, 0.8)
    import bpy
    rnd = random.Random(9)
    for col, (x, y) in enumerate([(0, 0), (0.75, 0.1), (0.3, 0.65)]):
        n = [5, 3, 1][col]
        for i in range(n):
            bpy.ops.mesh.primitive_torus_add(major_radius=0.27, minor_radius=0.1, major_segments=24, minor_segments=8,
                                             location=(x + rnd.uniform(-0.04, 0.04), y + rnd.uniform(-0.04, 0.04), 0.1 + i * 0.2))
            o = bpy.context.active_object
            o.scale = (1, 1, 1.0)
            o["mat"] = rubber
    # One tyre leaning on the stack.
    bpy.ops.mesh.primitive_torus_add(major_radius=0.3, minor_radius=0.1, major_segments=24, minor_segments=8,
                                     location=(-0.45, 0.0, 0.32), rotation=(0, R(70), 0))
    bpy.context.active_object["mat"] = rubber


PROPS = {
    "garbage_cart": (garbage_cart, 256),
    "recycling_cart": (recycling_cart, 256),
    "roll_off": roll_off,
    "shopping_cart": (shopping_cart, 256),
    "sofa": (sofa, 256),
    "mattress": (mattress, 256),
    "box_pile": (box_pile, 256),
    "bag_pile": (bag_pile, 256),
    "tyre_stack": (tyre_stack, 256),
}

if __name__ == "__main__":
    pk.run(PROPS)
