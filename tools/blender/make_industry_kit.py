"""Redline's loading-bay and works-yard kit (prop kit PK7), built in Blender (headless) and baked.

    python tools/blender/make_industry_kit.py -- assets/models/redline_kits/industry [names...]

From real-world reference (maker spec sheets and photos of loading bays):
the hand pallet jack (forks 1.15 m x 0.54 m, tiller about 1.2 m), the
1,000-litre IBC tote (1.2 x 1.0 x 1.16 m, white tank in a galvanised
lattice cage on a pallet), an empty cable drum on its rim (1.2 m flanges),
a forklift-cylinder cage with six 33 lb propane bottles, a wrapped load of
cartons on a pallet, a stack of empty pallets, a folding wire stillage and
a yellow two-drum spill pallet. Pallets are the 48 x 40 in kind
(1.22 x 1.02 m). Fronts face game +Z; everything stands on y = 0.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import propkit as pk  # noqa: E402
from propkit import box, cyl, mat, tube  # noqa: E402

R = math.radians


def pallet(z0=0.0, wood=None, seed=0):
    """A 48 x 40 in stringer pallet, 0.14 m tall, bottom at z0. Long side along X."""
    rnd = random.Random(seed)
    wood = wood or mat("pallet", (0.42, 0.33, 0.22), 0.85, 0.0, 0.7)
    for y in (-0.47, 0.0, 0.47):  # three stringers
        box(wood, (0, y, z0 + 0.055), (1.22, 0.04, 0.09), 0.004)
    for i in range(7):  # top deck
        x = -0.55 + i * (1.1 / 6)
        box(wood, (x + rnd.uniform(-0.01, 0.01), 0, z0 + 0.118), (0.09, 1.02, 0.018), 0.003)
    for x in (-0.55, 0.0, 0.55):  # bottom boards
        box(wood, (x, 0, z0 + 0.008), (0.1, 1.02, 0.016), 0.003)


def pallet_jack():
    paint = mat("jack_paint", (0.6, 0.06, 0.04), 0.45, 0.0, 0.7)
    steel = mat("jack_steel", (0.12, 0.12, 0.12), 0.5, 1.0, 0.5)
    poly = mat("jack_wheel", (0.75, 0.72, 0.6), 0.6, 0.0, 0.6)
    # Forks along -Y (towards the front, game +Z), the pump body at the back.
    for x in (-0.19, 0.19):
        box(paint, (x, -0.2, 0.07), (0.16, 1.15, 0.05), 0.01)
        box(paint, (x, -0.2, 0.035), (0.16, 1.1, 0.02), 0.005)
        cyl(poly, (x, -0.72, 0.04), 0.04, 0.07, 12, rot=(0, R(90), 0))  # load rollers
    box(paint, (0, 0.42, 0.11), (0.54, 0.14, 0.12), 0.02)
    cyl(steel, (0, 0.47, 0.32), 0.06, 0.42, 16)  # the pump
    for x in (-0.09, 0.09):
        cyl(poly, (x, 0.5, 0.09), 0.09, 0.05, 16, rot=(0, R(90), 0))  # steer wheels
    # The tiller, leaned back a little, with the loop handle.
    tube(paint, [(0, 0.48, 0.5), (0, 0.6, 1.1)], 0.02, 8)
    tube(paint, [(0, 0.6, 1.1), (-0.13, 0.63, 1.2), (-0.13, 0.66, 1.3), (0, 0.68, 1.34),
                 (0.13, 0.66, 1.3), (0.13, 0.63, 1.2), (0, 0.6, 1.1)], 0.016, 8)
    box(steel, (0, 0.66, 1.26), (0.04, 0.03, 0.05), 0.005)  # the lever


def ibc_tote():
    tank = mat("ibc_tank", (0.86, 0.86, 0.82), 0.4, 0.0, 0.6)
    galv = mat("ibc_cage", (0.6, 0.61, 0.6), 0.4, 1.0, 0.6)
    black = mat("ibc_black", (0.03, 0.03, 0.03), 0.6, 0.0, 0.4)
    # A steel pallet base.
    box(galv, (0, 0, 0.07), (1.2, 1.0, 0.14), 0.01)
    # The tank: a rounded box.
    box(tank, (0, 0, 0.62), (1.1, 0.92, 0.94), 0.06)
    cyl(black, (0, 0, 1.1), 0.08, 0.04, 20)  # fill cap
    cyl(black, (0, -0.47, 0.22), 0.05, 0.12, 12, rot=(R(90), 0, 0))  # outlet valve
    box(black, (0, -0.55, 0.22), (0.14, 0.04, 0.03), 0.005)
    # The lattice cage: verticals and horizontals of 20 mm tube.
    for i in range(7):
        x = -0.58 + i * (1.16 / 6)
        for y in (-0.48, 0.48):
            tube(galv, [(x, y, 0.14), (x, y, 1.14)], 0.01, 6)
    for i in range(6):
        y = -0.48 + i * (0.96 / 5)
        for x in (-0.58, 0.58):
            tube(galv, [(x, y, 0.14), (x, y, 1.14)], 0.01, 6)
    for z in (0.14, 0.47, 0.8, 1.14):
        tube(galv, [(-0.58, -0.48, z), (0.58, -0.48, z), (0.58, 0.48, z), (-0.58, 0.48, z), (-0.58, -0.48, z)], 0.011, 6)
    tube(galv, [(-0.58, 0, 1.14), (0.58, 0, 1.14)], 0.011, 6)


def cable_reel():
    wood = mat("reel_wood", (0.5, 0.4, 0.27), 0.85, 0.0, 0.75)
    bolt = mat("reel_bolt", (0.2, 0.18, 0.16), 0.6, 1.0, 0.7)
    # Standing on its rim, axle along X.
    for x in (-0.36, 0.36):
        cyl(wood, (x, 0, 0.6), 0.6, 0.05, 32, rot=(0, R(90), 0), bevel=0.005)
        for a in range(8):
            ang = a * math.pi / 4
            cyl(bolt, (x * 1.08, math.cos(ang) * 0.3, 0.6 + math.sin(ang) * 0.3), 0.015, 0.02, 6, rot=(0, R(90), 0))
    # The barrel: staves round the drum.
    for a in range(14):
        ang = a * 2 * math.pi / 14
        box(wood, (0, math.cos(ang) * 0.3, 0.6 + math.sin(ang) * 0.3), (0.67, 0.13, 0.025), 0.003, rot=(ang + math.pi / 2, 0, 0))
    cyl(bolt, (0, 0, 0.6), 0.06, 0.8, 12, rot=(0, R(90), 0))


def propane_rack():
    cage = mat("cyl_cage", (0.15, 0.17, 0.15), 0.5, 1.0, 0.6)
    bottle = mat("cyl_bottle", (0.72, 0.72, 0.7), 0.35, 1.0, 0.6)
    brass = mat("cyl_brass", (0.6, 0.45, 0.2), 0.4, 1.0, 0.5)
    # A wall cage of angle steel and expanded mesh holding six bottles lying down, two rows of three.
    w, d, h = 1.0, 0.45, 1.45
    for x in (-w / 2, w / 2):
        for y in (-d / 2, d / 2):
            box(cage, (x, y, h / 2), (0.04, 0.04, h), 0.003)
    for z in (0.05, 0.6, 1.1, h - 0.02):
        box(cage, (0, -d / 2, z), (w, 0.04, 0.04), 0.003)
        box(cage, (0, d / 2, z), (w, 0.04, 0.04), 0.003)
        for x in (-w / 2, w / 2):
            box(cage, (x, 0, z), (0.04, d, 0.04), 0.003)
    box(cage, (0, 0, h), (w + 0.04, d + 0.04, 0.02), 0.003)
    for z in (0.6, 1.1):
        box(cage, (0, 0, z - 0.03), (w, d, 0.015), 0.0)  # shelves
    # Mesh on the sides and back: thin bars.
    for i in range(12):
        x = -w / 2 + i * w / 11
        tube(cage, [(x, d / 2, 0.05), (x, d / 2, h)], 0.004, 4)
    for row, z in enumerate((0.75, 1.25)):
        for i in range(3):
            y0 = -0.05
            x = -0.32 + i * 0.32
            cyl(bottle, (x, y0, z - 0.01), 0.15, 0.62 if row == 0 else 0.6, 20, rot=(R(90), 0, 0), bevel=0.02)
            cyl(bottle, (x, y0 - 0.33, z - 0.01), 0.06, 0.05, 12, rot=(R(90), 0, 0))
            cyl(brass, (x, y0 - 0.37, z - 0.01), 0.025, 0.05, 8, rot=(R(90), 0, 0))
    # Two loose bottles on the floor shelf, standing.
    for x in (-0.22, 0.2):
        cyl(bottle, (x, 0, 0.36), 0.15, 0.58, 20, bevel=0.02)
        cyl(brass, (x, 0, 0.7), 0.025, 0.07, 8)


def pallet_load():
    film = mat("wrap_film", (0.6, 0.61, 0.6), 0.2, 0.0, 0.5)
    carton = mat("carton", (0.6, 0.46, 0.3), 0.8, 0.0, 0.6)
    tape = mat("carton_tape", (0.72, 0.6, 0.38), 0.4, 0.0, 0.3)
    label = mat("carton_label", (0.9, 0.9, 0.88), 0.6, 0.0, 0.3)
    pallet(seed=3)
    rnd = random.Random(4)
    # Four layers of cartons, then the wrap round all but the top layer.
    for layer in range(4):
        z = 0.14 + layer * 0.3
        for ix in range(3):
            for iy in range(2):
                x = -0.4 + ix * 0.4 + rnd.uniform(-0.01, 0.01)
                y = -0.25 + iy * 0.5 + rnd.uniform(-0.01, 0.01)
                box(carton, (x, y, z + 0.15), (0.39, 0.49, 0.29), 0.008)
                box(tape, (x, y, z + 0.297), (0.07, 0.49, 0.004), 0.0)
                if iy == 0 and rnd.random() < 0.5:
                    box(label, (x + 0.08, y - 0.247, z + 0.16), (0.12, 0.004, 0.08), 0.0)
    # Stretch wrap over the lower three layers: a slightly bigger box, see-through-ish pale.
    box(film, (0, 0, 0.14 + 0.45), (1.22, 1.02, 0.9), 0.02)


def pallet_stack():
    rnd = random.Random(7)
    woods = [mat("pallet_a", (0.42, 0.33, 0.22), 0.85, 0.0, 0.7), mat("pallet_b", (0.5, 0.42, 0.3), 0.85, 0.0, 0.8),
             mat("pallet_c", (0.32, 0.26, 0.2), 0.9, 0.0, 0.9)]
    import bpy
    for i in range(9):
        before = set(bpy.context.scene.objects)
        pallet(i * 0.14, woods[rnd.randrange(3)], seed=i)
        # Stacked by hand: each one a touch off square.
        dx, dy, rz = rnd.uniform(-0.04, 0.04), rnd.uniform(-0.04, 0.04), R(rnd.uniform(-2.5, 2.5))
        c, sn = math.cos(rz), math.sin(rz)
        for o in set(bpy.context.scene.objects) - before:
            x, y = o.location.x, o.location.y  # turned about the pallet's middle, not each board's
            o.location.x, o.location.y = x * c - y * sn + dx, x * sn + y * c + dy
            o.rotation_euler.z += rz


def stillage():
    galv = mat("still_galv", (0.55, 0.56, 0.55), 0.45, 1.0, 0.7)
    rust = mat("still_rust", (0.32, 0.18, 0.1), 0.8, 0.6, 0.9)
    # A collapsible wire-mesh pallet cage, 1.2 x 1.0 x 0.9, feet at the corners.
    w, d, h = 1.2, 1.0, 0.9
    for x in (-w / 2, w / 2):
        for y in (-d / 2, d / 2):
            box(rust, (x, y, 0.06), (0.08, 0.08, 0.12), 0.005)
            box(galv, (x, y, 0.12 + h / 2), (0.03, 0.03, h), 0.003)
    box(galv, (0, 0, 0.14), (w, d, 0.03), 0.004)
    for z in (0.14, 0.12 + h):
        tube(galv, [(-w / 2, -d / 2, z), (w / 2, -d / 2, z), (w / 2, d / 2, z), (-w / 2, d / 2, z), (-w / 2, -d / 2, z)], 0.012, 6)
    # Mesh: 50 x 100 mm wires on the four sides (the front half-drop gate a touch lower).
    for i in range(1, 12):
        x = -w / 2 + i * w / 12
        for y in (-d / 2, d / 2):
            tube(galv, [(x, y, 0.15), (x, y, 0.12 + h)], 0.0035, 4)
    for i in range(1, 10):
        y = -d / 2 + i * d / 10
        for x in (-w / 2, w / 2):
            tube(galv, [(x, y, 0.15), (x, y, 0.12 + h)], 0.0035, 4)
    for k in range(1, 9):
        z = 0.14 + k * h / 9
        tube(galv, [(-w / 2, -d / 2, z), (w / 2, -d / 2, z), (w / 2, d / 2, z), (-w / 2, d / 2, z), (-w / 2, -d / 2, z)], 0.0035, 4)
    # Some offcuts lying in it.
    wood = mat("still_wood", (0.45, 0.36, 0.25), 0.85, 0.0, 0.7)
    rnd = random.Random(2)
    for i in range(6):
        box(wood, (rnd.uniform(-0.3, 0.3), rnd.uniform(-0.25, 0.25), 0.2 + i * 0.05), (0.9, 0.09, 0.04), 0.004,
            rot=(0, 0, R(rnd.uniform(-20, 20))))


def spill_pallet():
    yellow = mat("spill_yellow", (0.85, 0.66, 0.05), 0.5, 0.0, 0.8)
    grate = mat("spill_grate", (0.1, 0.1, 0.1), 0.6, 0.0, 0.6)
    drums = [mat("drum_blue", (0.08, 0.2, 0.45), 0.45, 1.0, 0.7), mat("drum_red", (0.45, 0.07, 0.05), 0.45, 1.0, 0.8)]
    rim = mat("drum_rim", (0.3, 0.3, 0.3), 0.4, 1.0, 0.7)
    # A moulded sump 1.3 x 0.68 x 0.3 with a black grate, two 55-gallon drums on it.
    box(yellow, (0, 0, 0.15), (1.3, 0.68, 0.3), 0.04)
    box(grate, (0, 0, 0.305), (1.22, 0.6, 0.015), 0.0)
    for i, x in enumerate((-0.31, 0.31)):
        cyl(drums[i], (x, 0, 0.32 + 0.44), 0.29, 0.88, 28, bevel=0.01)
        for z in (0.32 + 0.29, 0.32 + 0.59):
            cyl(rim, (x, 0, z), 0.296, 0.025, 28)
        cyl(rim, (x, 0, 0.32 + 0.875), 0.295, 0.02, 28)
        cyl(rim, (x + 0.15, 0.1, 0.32 + 0.885), 0.03, 0.02, 10)  # bung


PROPS = {
    "pallet_jack": (pallet_jack, 256),
    "ibc_tote": (ibc_tote, 512),
    "cable_reel": (cable_reel, 256),
    "propane_rack": (propane_rack, 256),
    "pallet_load": (pallet_load, 512),
    "pallet_stack": (pallet_stack, 256),
    "stillage": (stillage, 256),
    "spill_pallet": (spill_pallet, 256),
}

if __name__ == "__main__":
    pk.run(PROPS)
