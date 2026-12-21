"""Redline's shopfront and sidewalk coin-op kit (prop kit PK6), built in Blender (headless) and baked.

    python tools/blender/make_street_kit.py -- assets/models/redline_kits/street [names...]

From real-world reference (manufacturer spec sheets and photos of Chicago
corner stores, diners and laundromats): a cold-drink vending machine with a
lit front (0.95 x 0.8 x 1.83 m), a glass-front snack machine, the insulated
ice merchandiser outside a corner store, a propane exchange cage, an A-frame
chalk board, a bistro table with two chairs, a concrete planter, and a
steel clothing donation bin. Every graphic is our own and generic (the
lettering is Blender's built-in font, converted to geometry and baked).
Fronts face game +Z (Blender -Y); everything stands on y = 0.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import propkit as pk  # noqa: E402
from propkit import box, cyl, mat, tube, lumpy  # noqa: E402

R = math.radians


def text(mname, body, center, size, depth=0.004, align="CENTER", rot=(R(90), 0, 0)):
    """Raised lettering on a face looking down -Y (the prop's front)."""
    import bpy
    bpy.ops.object.text_add(location=center, rotation=rot)
    o = bpy.context.active_object
    o.data.body = body
    o.data.size = size
    o.data.extrude = depth
    o.data.align_x = align
    o.data.align_y = "CENTER"
    bpy.ops.object.convert(target="MESH")
    o = bpy.context.active_object
    o["mat"] = mname
    return o


def blob(mname, center, radius, seed, subdiv=1):
    """A low-poly leafy clump: a jittered icosphere (lumpy() is far too dense for dozens of them)."""
    import bpy
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=subdiv, radius=radius, location=center)
    o = bpy.context.active_object
    o["mat"] = mname
    rnd = random.Random(seed)
    for v in o.data.vertices:
        v.co *= rnd.uniform(0.8, 1.15)
    return o


def vending_soda():
    """A cold-drink machine: the tall lit picture panel, the selection buttons, the coin and bill column."""
    body = mat("vend_body", (0.6, 0.04, 0.04), 0.45, 0.1, 0.6)
    trim = mat("vend_trim", (0.08, 0.08, 0.085), 0.5, 0.3, 0.5)
    panel = mat("vend_panel", (0.78, 0.1, 0.08), 0.3, 0.0, 0.2)
    wave = mat("vend_wave", (0.95, 0.93, 0.9), 0.3, 0.0, 0.2)
    steel = mat("vend_steel", (0.62, 0.63, 0.64), 0.3, 1.0, 0.4)
    btn = mat("vend_button", (0.9, 0.88, 0.8), 0.4, 0.0, 0.2)
    box(body, (0, 0, 0.94), (0.95, 0.8, 1.8), 0.01)
    box(trim, (0, 0, 0.04), (0.97, 0.82, 0.08), 0.005)
    # The picture panel (left two thirds): a sweep of white over red, and the words.
    box(panel, (-0.12, -0.405, 1.02), (0.62, 0.015, 1.45), 0.004)
    for i, (z, tilt) in enumerate(((0.55, 9), (0.95, -6))):
        box(wave, (-0.12, -0.4135, z), (0.6, 0.002, 0.07 - 0.015 * i), 0.0, rot=(0, R(tilt), 0))
    box(wave, (-0.12, -0.4135, 0.75), (0.6, 0.002, 0.18), 0.0, rot=(0, R(-4), 0))
    text(wave, "ICE COLD", (-0.12, -0.418, 1.55), 0.12)
    text(wave, "DRINKS", (-0.12, -0.418, 1.4), 0.1)
    # The column: buttons, price label, coin slot, bill slot, coin return.
    box(trim, (0.33, -0.405, 1.02), (0.25, 0.015, 1.45), 0.004)
    for i in range(8):
        box(btn, (0.33, -0.418, 1.55 - i * 0.075), (0.17, 0.01, 0.05), 0.004)
    box(steel, (0.33, -0.418, 0.86), (0.12, 0.01, 0.16), 0.004)
    box(trim, (0.33, -0.425, 0.9), (0.012, 0.005, 0.04), 0.0)
    box(trim, (0.33, -0.425, 0.8), (0.08, 0.005, 0.012), 0.0)
    box(steel, (0.33, -0.418, 0.62), (0.12, 0.012, 0.08), 0.004)
    # The can drop at the bottom, its flap.
    box(trim, (-0.12, -0.41, 0.26), (0.5, 0.02, 0.2), 0.004)
    box(steel, (-0.12, -0.42, 0.26), (0.46, 0.008, 0.16), 0.004)


def vending_snack():
    """A glass-front snack machine: rows of spirals and packets behind the glass, the keypad beside it."""
    body = mat("snack_body", (0.07, 0.07, 0.08), 0.45, 0.2, 0.6)
    shelf = mat("snack_shelf", (0.5, 0.5, 0.52), 0.35, 1.0, 0.3)
    steel = mat("snack_steel", (0.62, 0.63, 0.64), 0.3, 1.0, 0.4)
    keys = mat("snack_keys", (0.8, 0.8, 0.78), 0.4, 0.0, 0.2)
    colours = [(0.8, 0.12, 0.05), (0.95, 0.7, 0.05), (0.1, 0.35, 0.8), (0.1, 0.55, 0.2), (0.6, 0.1, 0.5), (0.9, 0.4, 0.05)]
    packs = [mat("snack_pack_%d" % i, c, 0.35, 0.0, 0.15) for i, c in enumerate(colours)]
    # The cabinet: back, sides, top and base round a recess the rows stand in.
    box(body, (0, 0.17, 0.94), (0.98, 0.54, 1.83), 0.01)
    box(body, (0, -0.25, 0.2), (0.98, 0.32, 0.4), 0.01)
    box(body, (0, -0.25, 1.8), (0.98, 0.32, 0.26), 0.01)
    box(body, (-0.475, -0.25, 1.06), (0.03, 0.32, 1.3), 0.005)
    box(body, (0.33, -0.25, 1.06), (0.26, 0.32, 1.3), 0.005)
    rnd = random.Random(7)
    for row in range(6):
        z = 0.55 + row * 0.2
        box(shelf, (-0.13, -0.3, z), (0.6, 0.2, 0.01), 0.0)
        for col in range(5):
            x = -0.39 + col * 0.13
            p = packs[rnd.randrange(len(packs))]
            for d in range(2):
                box(p, (x, -0.36 + d * 0.06, z + 0.07), (0.1, 0.035, 0.12), 0.006, rot=(R(rnd.uniform(-8, 3)), 0, 0))
            tube(shelf, [(x + 0.04 * math.cos(a), -0.38 + 0.12 * a / (6 * math.pi), z + 0.02 + 0.04 * math.sin(a))
                         for a in [i * 1.1 for i in range(18)]], 0.002, 3)
    # The window: a frame round the opening (the glass itself is left out so the rows show).
    for z in (0.39, 1.73):
        box(body, (-0.13, -0.405, z), (0.7, 0.02, 0.03), 0.003)
    for x in (-0.48, 0.22):
        box(body, (x, -0.405, 1.06), (0.03, 0.02, 1.37), 0.003)
    for i in range(12):
        box(keys, (0.29 + (i % 3) * 0.04, -0.423, 1.25 - (i // 3) * 0.045), (0.03, 0.008, 0.03), 0.003)
    box(steel, (0.33, -0.422, 0.98), (0.12, 0.01, 0.1), 0.004)
    box(steel, (-0.13, -0.42, 0.24), (0.56, 0.02, 0.16), 0.004)


def ice_chest():
    """The insulated ice merchandiser outside a corner store: two doors, the big lettering."""
    white = mat("ice_white", (0.88, 0.89, 0.9), 0.45, 0.0, 0.9)
    blue = mat("ice_blue", (0.06, 0.3, 0.7), 0.4, 0.0, 0.6)
    steel = mat("ice_steel", (0.6, 0.61, 0.62), 0.35, 1.0, 0.5)
    rubber = mat("ice_rubber", (0.03, 0.03, 0.03), 0.8, 0.0, 0.4)
    box(white, (0, 0, 0.66), (1.52, 0.76, 1.18), 0.02)
    box(rubber, (0, 0, 0.035), (1.5, 0.74, 0.07), 0.005)
    # Two doors with gaskets and handles, a hasp for the padlock.
    for x in (-0.37, 0.37):
        box(white, (x, -0.385, 0.68), (0.7, 0.02, 1.05), 0.01)
        box(rubber, (x, -0.38, 0.68), (0.72, 0.01, 1.07), 0.0)
        box(steel, (x + (0.28 if x < 0 else -0.28), -0.405, 0.7), (0.04, 0.03, 0.28), 0.006)
    box(steel, (0, -0.41, 0.9), (0.06, 0.03, 0.08), 0.005)
    box(blue, (0, -0.398, 0.98), (1.38, 0.006, 0.36), 0.0)
    text(white, "ICE", (0, -0.403, 0.98), 0.3, 0.006)
    box(blue, (0, -0.398, 0.32), (1.38, 0.006, 0.08), 0.0)
    text(blue, "PACKAGED ICE  -  KEEP FROZEN", (0, -0.403, 0.48), 0.05)
    # Refrigeration grille on the side.
    for i in range(8):
        box(rubber, (0.765, 0.0, 0.3 + i * 0.05), (0.006, 0.5, 0.02), 0.0)


def propane_cage():
    """A tank-exchange cage: welded wire panels, a padlocked door, the tanks inside."""
    frame = mat("cage_frame", (0.12, 0.22, 0.45), 0.5, 0.4, 0.7)
    wire = mat("cage_wire", (0.6, 0.61, 0.62), 0.35, 1.0, 0.5)
    tank = mat("cage_tank", (0.78, 0.78, 0.76), 0.4, 0.3, 0.6)
    tank_b = mat("cage_tank_blue", (0.15, 0.3, 0.62), 0.4, 0.3, 0.6)
    valve = mat("cage_valve", (0.55, 0.45, 0.2), 0.35, 1.0, 0.4)
    sign = mat("cage_sign", (0.92, 0.92, 0.9), 0.5, 0.0, 0.4)
    red = mat("cage_red", (0.75, 0.08, 0.05), 0.5, 0.0, 0.4)
    w, d, h = 1.3, 0.8, 1.5
    # Frame: angle-iron corners and rails.
    for x in (-w / 2, w / 2):
        for y in (-d / 2, d / 2):
            box(frame, (x, y, h / 2), (0.04, 0.04, h), 0.003)
    for z in (0.06, h / 2, h - 0.02):
        box(frame, (0, -d / 2, z), (w, 0.04, 0.04), 0.003)
        box(frame, (0, d / 2, z), (w, 0.04, 0.04), 0.003)
        box(frame, (-w / 2, 0, z), (0.04, d, 0.04), 0.003)
        box(frame, (w / 2, 0, z), (0.04, d, 0.04), 0.003)
    box(frame, (0, 0, h), (w + 0.04, d + 0.04, 0.03), 0.003)
    # Welded wire: vertical bars on every face, a few horizontals.
    for i in range(1, 13):
        x = -w / 2 + i * w / 13
        tube(wire, [(x, -d / 2, 0.06), (x, -d / 2, h - 0.02)], 0.004, 4)
        tube(wire, [(x, d / 2, 0.06), (x, d / 2, h - 0.02)], 0.004, 4)
    for i in range(1, 8):
        y = -d / 2 + i * d / 8
        for x in (-w / 2, w / 2):
            tube(wire, [(x, y, 0.06), (x, y, h - 0.02)], 0.004, 4)
    for z in (0.35, 0.65, 1.0, 1.25):
        for (a, b) in (((-w / 2, -d / 2), (w / 2, -d / 2)), ((-w / 2, d / 2), (w / 2, d / 2)),
                       ((-w / 2, -d / 2), (-w / 2, d / 2)), ((w / 2, -d / 2), (w / 2, d / 2))):
            tube(wire, [(a[0], a[1], z), (b[0], b[1], z)], 0.004, 4)
    # Two shelves of 20 lb tanks: collar, foot ring, valve.
    rnd = random.Random(3)
    for shelf_z in (0.08, h / 2 + 0.03):
        box(frame, (0, 0, shelf_z - 0.01), (w - 0.04, d - 0.04, 0.02), 0.0)
        for i in range(4):
            if shelf_z > 0.5 and i == 3:
                continue
            x = -0.45 + i * 0.3
            m = tank_b if rnd.random() < 0.5 else tank
            cyl(m, (x, rnd.uniform(-0.12, 0.12), shelf_z + 0.3), 0.155, 0.46, 20, bevel=0.03)
            cyl(m, (x, 0.0, shelf_z + 0.04), 0.12, 0.08, 16)
            cyl(m, (x, 0.0, shelf_z + 0.6), 0.09, 0.1, 16)
            cyl(valve, (x, 0.0, shelf_z + 0.6), 0.025, 0.12, 8)
    # The sign on the door.
    box(sign, (0, -d / 2 - 0.02, 1.15), (0.6, 0.01, 0.28), 0.0)
    text(red, "PROPANE EXCHANGE", (0, -d / 2 - 0.027, 1.2), 0.055)
    text(red, "NO SMOKING", (0, -d / 2 - 0.027, 1.08), 0.05)


def sandwich_board():
    """An A-frame chalk board: two black slates in a wooden frame, hinged at the top."""
    wood = mat("board_wood", (0.42, 0.27, 0.14), 0.7, 0.0, 0.8)
    slate = mat("board_slate", (0.06, 0.065, 0.065), 0.85, 0.0, 0.4)
    chalk = mat("board_chalk", (0.92, 0.92, 0.88), 0.9, 0.0, 0.2)
    chalk_y = mat("board_chalk_yellow", (0.95, 0.85, 0.3), 0.9, 0.0, 0.2)
    lean = R(14)
    for side in (-1, 1):
        # Each leaf leans in from its foot to the hinge at 0.98 m.
        foot = side * 0.24
        rot = (side * lean, 0, 0)
        cy = foot / 2
        box(wood, (0.0, cy, 0.5), (0.6, 0.03, 1.0), 0.006, rot=rot)
        box(slate, (0.0, cy + side * 0.012, 0.52), (0.5, 0.012, 0.8), 0.0, rot=rot)
        if side < 0:
            # Chalk on the front leaf: on its leaning face, a little proud of the slate.
            def face_y(z):
                return foot * (1.0 - z / 0.98) - 0.045
            text(chalk_y, "TODAY", (0.0, face_y(0.8), 0.8), 0.09, 0.002, rot=(R(90) - lean, 0, 0))
            for i, line in enumerate(("COFFEE", "SOUP", "SPECIALS")):
                z = 0.62 - i * 0.13
                text(chalk, line, (0.0, face_y(z), z), 0.065, 0.002, rot=(R(90) - lean, 0, 0))
    tube(wood, [(-0.27, 0.0, 0.98), (0.27, 0.0, 0.98)], 0.012, 6)


def cafe_set():
    """A bistro table and two folding chairs outside a diner."""
    iron = mat("cafe_iron", (0.05, 0.05, 0.055), 0.45, 0.6, 0.6)
    top = mat("cafe_top", (0.7, 0.7, 0.68), 0.35, 0.8, 0.5)
    slat = mat("cafe_slat", (0.48, 0.3, 0.15), 0.6, 0.0, 0.7)
    cyl(top, (0, 0, 0.74), 0.32, 0.025, 32, bevel=0.005)
    cyl(iron, (0, 0, 0.37), 0.025, 0.72, 10)
    for a in range(4):
        t = a * math.pi / 2 + math.pi / 4
        tube(iron, [(0, 0, 0.04), (0.24 * math.cos(t), 0.24 * math.sin(t), 0.015)], 0.012, 6)
    for side in (-1, 1):
        x = side * 0.55
        # Seat of slats, frame, back.
        for i in range(5):
            box(slat, (x, -0.16 + i * 0.08, 0.46), (0.4, 0.06, 0.02), 0.004)
        for dx in (-0.18, 0.18):
            for dy in (-0.18, 0.18):
                tube(iron, [(x + dx, dy, 0.0), (x + dx * 0.9, dy * 0.9, 0.45)], 0.01, 6)
        bx = x + side * 0.2
        tube(iron, [(bx, -0.18, 0.45), (bx + side * 0.05, -0.18, 0.88), (bx + side * 0.05, 0.18, 0.88), (bx, 0.18, 0.45)], 0.01, 6)
        for i in range(3):
            box(slat, (bx + side * 0.04, 0.0, 0.62 + i * 0.09), (0.02, 0.36, 0.06), 0.004, rot=(0, side * R(-6), 0))


def planter():
    """A cast concrete planter by a shop door, a clipped boxwood and some ivy."""
    conc = mat("planter_concrete", (0.6, 0.58, 0.54), 0.9, 0.0, 1.0)
    soil = mat("planter_soil", (0.12, 0.09, 0.06), 0.95, 0.0, 0.4)
    leaf = mat("planter_leaf", (0.12, 0.25, 0.08), 0.8, 0.0, 0.3)
    leaf2 = mat("planter_leaf_dark", (0.07, 0.17, 0.06), 0.8, 0.0, 0.3)
    box(conc, (0, 0, 0.3), (1.2, 0.6, 0.6), 0.03)
    box(conc, (0, 0, 0.61), (1.26, 0.66, 0.05), 0.01)
    box(soil, (0, 0, 0.6), (1.1, 0.5, 0.04), 0.0)
    rnd = random.Random(5)
    for i, x in enumerate((-0.32, 0.0, 0.32)):
        # A clipped boxwood: a dome of small leafy clumps.
        for k in range(26):
            a = rnd.uniform(0, 2 * math.pi)
            r = rnd.uniform(0.0, 0.22)
            z = 0.66 + rnd.uniform(0.05, 0.3) * (1.0 - (r / 0.24) ** 2) ** 0.5
            blob(leaf if (k + i) % 3 else leaf2, (x + r * math.cos(a), r * math.sin(a) * 0.8, z), rnd.uniform(0.07, 0.11), 100 * i + k)
    # Ivy trailing over the front lip: strings of small leaves.
    for i in range(7):
        x = -0.52 + i * 0.17 + rnd.uniform(-0.03, 0.03)
        n = rnd.randint(3, 6)
        for k in range(n):
            blob(leaf2, (x + rnd.uniform(-0.02, 0.02), -0.33 - 0.01 * k, 0.6 - k * 0.06), 0.035, 900 + i * 10 + k)


def donation_bin():
    """A steel clothing donation bin: the pull-down chute, the sloped roof, the stencilled lettering."""
    paint = mat("bin_green", (0.1, 0.32, 0.16), 0.5, 0.3, 0.8)
    white = mat("bin_white", (0.9, 0.9, 0.88), 0.5, 0.0, 0.6)
    steel = mat("bin_steel", (0.55, 0.56, 0.57), 0.35, 1.0, 0.6)
    box(paint, (0, 0, 0.9), (1.2, 1.2, 1.8), 0.01)
    box(paint, (0, 0.05, 1.86), (1.24, 1.3, 0.12), 0.01, rot=(R(-6), 0, 0))
    # The chute: a drum door you pull down.
    box(steel, (0, -0.62, 1.3), (0.7, 0.06, 0.4), 0.01)
    tube(steel, [(-0.2, -0.67, 1.48), (0.2, -0.67, 1.48)], 0.014, 6)
    box(white, (0, -0.603, 0.78), (1.0, 0.004, 0.42), 0.0)
    text(paint, "CLOTHING", (0, -0.608, 0.86), 0.12)
    text(paint, "& SHOES", (0, -0.608, 0.7), 0.1)
    text(white, "DONATIONS ONLY  -  NO TRASH", (0, -0.605, 0.4), 0.05)
    for x in (-0.55, 0.55):
        box(steel, (x, -0.55, 0.04), (0.1, 0.1, 0.08), 0.004)


PROPS = {
    "vending_soda": vending_soda,
    "vending_snack": vending_snack,
    "ice_chest": ice_chest,
    "propane_cage": propane_cage,
    "sandwich_board": (sandwich_board, 256),
    "cafe_set": (cafe_set, 256),
    "planter": (planter, 256),
    "donation_bin": donation_bin,
}

if __name__ == "__main__":
    pk.run(PROPS)
