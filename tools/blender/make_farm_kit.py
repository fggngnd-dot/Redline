"""Redline's farmstead kit (prop kit PK9), built in Blender (headless) and baked.

    python tools/blender/make_farm_kit.py -- assets/models/redline_kits/farm [names...]

From real-world reference (maker spec sheets and photos of Midwest farms):
a net-wrapped round bale (1.5 m across, 1.2 m wide), a stack of small
square bales (0.36 x 0.46 x 0.9 m each), a corrugated steel grain bin
(8.2 m across, 6.4 m to the eaves, a 30-degree cone roof with its fill cap,
a ladder and the bottom door), a concrete stave silo (5.5 m across,
16 m tall, hooped, with its dome and chute), a galvanised stock tank, a
round-bale feeder ring, a farm diesel tank up on its stand with the hose,
and a 500-gallon propane tank on its blocks. Fronts face game +Z; everything stands on y = 0.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import propkit as pk  # noqa: E402
from propkit import box, cyl, mat, tube  # noqa: E402

R = math.radians


def round_bale():
    hay = mat("bale_hay", (0.62, 0.52, 0.3), 0.9, 0.0, 0.6)
    net = mat("bale_net", (0.74, 0.7, 0.58), 0.75, 0.0, 0.6)
    import bpy
    import bmesh
    # Lying on its round side, axis along X; ends a little domed, the bottom a touch flattened.
    o = cyl(hay, (0, 0, 0.75), 0.75, 1.2, 32, rot=(0, R(90), 0), bevel=0.12)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    rnd = random.Random(3)
    for v in bm.verts:
        v.co.x *= 1.0 + rnd.uniform(-0.015, 0.015)
        v.co.y *= 1.0 + rnd.uniform(-0.015, 0.015)
    bm.to_mesh(o.data)
    bm.free()
    for v in o.data.vertices:
        w = o.matrix_world @ v.co
        if w.z < 0.06:
            v.co = o.matrix_world.inverted() @ w.__class__((w.x, w.y, 0.06 + (w.z - 0.06) * 0.2))
    # Net wrap: a thin shell over the middle.
    cyl(net, (0, 0, 0.75), 0.758, 1.0, 32, rot=(0, R(90), 0))


def square_bales():
    hay = mat("sq_hay", (0.66, 0.58, 0.36), 0.9, 0.0, 0.6)
    twine = mat("sq_twine", (0.75, 0.55, 0.15), 0.6, 0.0, 0.4)
    rnd = random.Random(5)
    # Three layers, crossed, three bales wide; the top layer short of one.
    for layer in range(3):
        z = 0.18 + layer * 0.36
        for i in range(3 if layer < 2 else 2):
            if layer % 2 == 0:
                c = (-0.46 + i * 0.46 + rnd.uniform(-0.02, 0.02), rnd.uniform(-0.02, 0.02), z)
                size = (0.45, 0.9, 0.35)
            else:
                c = (rnd.uniform(-0.02, 0.02), -0.46 + i * 0.46 + rnd.uniform(-0.02, 0.02), z)
                size = (0.9, 0.45, 0.35)
            box(hay, c, size, 0.03, rot=(0, 0, R(rnd.uniform(-3, 3))))
            for k in (-0.22, 0.22):  # two strings round each bale
                if size[0] > size[1]:
                    box(twine, (c[0] + k, c[1], c[2]), (0.012, size[1] + 0.01, size[2] + 0.01), 0.0)
                else:
                    box(twine, (c[0], c[1] + k, c[2]), (size[0] + 0.01, 0.012, size[2] + 0.01), 0.0)


def grain_bin():
    steel = mat("bin_steel", (0.66, 0.67, 0.66), 0.35, 1.0, 0.6)
    dark = mat("bin_dark", (0.48, 0.48, 0.47), 0.45, 1.0, 0.7)
    conc = mat("bin_conc", (0.6, 0.59, 0.56), 0.9, 0.0, 0.8)
    import bpy
    import bmesh
    r, eave = 4.1, 6.4
    cyl(conc, (0, 0, 0.1), r + 0.4, 0.2, 48)
    # The wall: corrugated (rings of shallow ribs), the stiffeners outside.
    cyl(steel, (0, 0, 0.2 + eave / 2), r, eave, 64)
    for i in range(16):
        z = 0.2 + (i + 0.5) * eave / 16
        cyl(steel, (0, 0, z), r + 0.03, 0.12, 64)
    for a in range(24):
        ang = a * 2 * math.pi / 24
        box(dark, (math.cos(ang) * (r + 0.05), math.sin(ang) * (r + 0.05), 0.2 + eave / 2), (0.06, 0.06, eave), 0.0,
            rot=(0, 0, ang))
    # The cone roof with its ribs and the fill cap.
    bpy.ops.mesh.primitive_cone_add(vertices=64, radius1=r + 0.25, radius2=0.55, depth=(r - 0.3) * math.tan(R(30)),
                                    location=(0, 0, 0.2 + eave + (r - 0.3) * math.tan(R(30)) / 2))
    bpy.context.active_object["mat"] = steel
    top = 0.2 + eave + (r - 0.3) * math.tan(R(30))
    cyl(steel, (0, 0, top + 0.25), 0.6, 0.5, 24)
    bpy.ops.mesh.primitive_cone_add(vertices=24, radius1=0.7, radius2=0.05, depth=0.4, location=(0, 0, top + 0.7))
    bpy.context.active_object["mat"] = dark
    for a in range(32):
        ang = a * 2 * math.pi / 32
        p0 = (math.cos(ang) * (r + 0.2), math.sin(ang) * (r + 0.2), 0.2 + eave + 0.05)
        p1 = (math.cos(ang) * 0.6, math.sin(ang) * 0.6, top - 0.02)
        tube(dark, [p0, p1], 0.025, 4)
    # The ladder up the side (facing front, -Y), its cage, and the walk-in door at the bottom.
    for x in (-0.22, 0.22):
        tube(dark, [(x, -(r + 0.3), 0.6), (x, -(r + 0.3), eave + 0.2)], 0.025, 6)
    for k in range(int(eave / 0.3)):
        tube(dark, [(-0.22, -(r + 0.3), 0.6 + k * 0.3), (0.22, -(r + 0.3), 0.6 + k * 0.3)], 0.015, 4)
    for k in range(6):
        z = 2.6 + k * 0.75
        tube(dark, [(-0.35, -(r + 0.15), z), (-0.4, -(r + 0.65), z), (0.4, -(r + 0.65), z), (0.35, -(r + 0.15), z)], 0.015, 4)
    box(dark, (1.6, -(r - 0.2), 1.1), (1.0, 0.5, 1.6), 0.02)
    box(steel, (1.6, -(r + 0.06), 1.1), (0.85, 0.04, 1.45), 0.01)


def stave_silo():
    stave = mat("silo_stave", (0.66, 0.64, 0.6), 0.9, 0.0, 0.8)
    hoop = mat("silo_hoop", (0.25, 0.22, 0.2), 0.6, 1.0, 0.8)
    dome = mat("silo_dome", (0.6, 0.62, 0.63), 0.4, 1.0, 0.7)
    chute = mat("silo_chute", (0.55, 0.15, 0.1), 0.6, 0.6, 0.8)
    import bpy
    r, h = 2.75, 16.0
    cyl(stave, (0, 0, h / 2), r, h, 48)
    for i in range(40):  # steel hoops, closer near the bottom
        z = 0.4 + (h - 0.8) * (i / 39) ** 1.35
        cyl(hoop, (0, 0, z), r + 0.03, 0.03, 48)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=12, radius=r + 0.05, location=(0, 0, h))
    o = bpy.context.active_object
    o["mat"] = dome
    o.scale = (1, 1, 0.45)
    bpy.ops.object.transform_apply(scale=True)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < -0.01], context="VERTS")
    bm.to_mesh(o.data)
    bm.free()
    # The unloading chute up the front, and its roof hood.
    box(chute, (0, -(r + 0.45), h / 2), (0.75, 0.7, h), 0.02)
    box(chute, (0, -(r + 0.35), h + 0.6), (0.85, 0.9, 1.0), 0.02, rot=(R(-20), 0, 0))
    cyl(stave, (0, 0, 0.15), r + 0.5, 0.3, 48)


def stock_tank():
    galv = mat("tank_galv", (0.64, 0.65, 0.63), 0.35, 1.0, 0.7)
    water = mat("tank_water", (0.06, 0.09, 0.07), 0.05, 0.0, 0.2)
    import bpy
    # An oval 8 ft tank, 2 ft deep: two half-round ends and straight sides, filled to a hand below the rim.
    for x in (-0.6, 0.6):
        cyl(galv, (x, 0, 0.25), 0.6, 0.5, 32)
        cyl(water, (x, 0, 0.505), 0.58, 0.01, 32)
    box(galv, (0, 0, 0.25), (1.2, 1.2, 0.5), 0.0)
    box(water, (0, 0, 0.505), (1.2, 1.16, 0.01), 0.0)
    for y in (-0.59, 0.59):
        box(galv, (0, y, 0.55), (1.2, 0.02, 0.1), 0.0)
    for x, a0 in ((-0.6, 90), (0.6, -90)):  # the rolled rim round each round end (outer half only)
        pts = [(x + math.cos(R(a0 + k * 180 / 16)) * 0.6, math.sin(R(a0 + k * 180 / 16)) * 0.6, 0.58) for k in range(17)]
        tube(galv, pts, 0.025, 6)


def bale_feeder():
    paint = mat("feeder_paint", (0.12, 0.3, 0.14), 0.55, 0.6, 0.8)
    hay = mat("feeder_hay", (0.6, 0.5, 0.3), 0.9, 0.0, 0.7)
    import bpy
    r = 1.2
    for z in (0.15, 0.75, 1.25):
        bpy.ops.mesh.primitive_torus_add(major_radius=r, minor_radius=0.03, major_segments=40, location=(0, 0, z))
        bpy.context.active_object["mat"] = paint
    for a in range(20):  # the slanted bars
        ang = a * 2 * math.pi / 20
        p0 = (math.cos(ang) * r, math.sin(ang) * r, 0.15)
        p1 = (math.cos(ang + 0.18) * r, math.sin(ang + 0.18) * r, 1.25)
        tube(paint, [p0, p1], 0.022, 5)
    # Hay left in the ring: a squashed, half-eaten bale.
    o = cyl(hay, (0, 0, 0.45), 0.85, 0.9, 32, bevel=0.15)
    o.scale = (1.0, 0.85, 1.0)


def fuel_tank():
    red = mat("fuel_red", (0.55, 0.08, 0.05), 0.45, 0.6, 0.8)
    steel = mat("fuel_steel", (0.25, 0.25, 0.25), 0.6, 1.0, 0.7)
    hose = mat("fuel_hose", (0.03, 0.03, 0.03), 0.7, 0.0, 0.5)
    # A 300-gallon skid tank up on an angle-iron stand, gravity-fed hose and nozzle.
    cyl(red, (0, 0, 2.05), 0.55, 1.9, 32, rot=(0, R(90), 0), bevel=0.05)
    for x in (-0.7, 0.7):
        for y in (-0.5, 0.5):
            tube(steel, [(x, y * 1.15, 0.0), (x * 0.9, y * 0.75, 1.55)], 0.03, 4)
        tube(steel, [(x * 0.9, -0.4, 1.55), (x * 0.9, 0.4, 1.55)], 0.03, 4)
    tube(steel, [(-0.72, -0.4, 0.6), (0.72, -0.4, 0.6)], 0.025, 4)
    tube(steel, [(-0.72, 0.4, 0.6), (0.72, 0.4, 0.6)], 0.025, 4)
    cyl(steel, (0.0, 0, 2.62), 0.06, 0.1, 10)  # fill cap and vent
    tube(steel, [(0.5, 0, 2.6), (0.5, 0, 2.85), (0.56, 0, 2.9)], 0.02, 6)
    tube(hose, [(-0.85, 0, 1.6), (-1.0, -0.1, 1.2), (-0.95, -0.25, 0.9), (-0.8, -0.3, 1.0), (-0.75, -0.3, 1.3)], 0.022, 8)
    box(steel, (-0.75, -0.3, 1.38), (0.06, 0.18, 0.12), 0.01)  # nozzle hung on its hook


def propane_tank():
    white = mat("lp_white", (0.85, 0.85, 0.83), 0.4, 0.3, 0.6)
    conc = mat("lp_block", (0.55, 0.54, 0.5), 0.9, 0.0, 0.8)
    brass = mat("lp_brass", (0.55, 0.42, 0.2), 0.4, 1.0, 0.5)
    import bpy
    # A 500-gallon tank (3 m x 0.95 m) on two concrete blocks, the dome lid on top.
    cyl(white, (0, 0, 0.75), 0.475, 2.4, 32, rot=(0, R(90), 0))
    for x in (-1.2, 1.2):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=12, radius=0.475, location=(x, 0, 0.75))
        o = bpy.context.active_object
        o["mat"] = white
        o.scale = (0.6, 1, 1)
    for x in (-0.8, 0.8):
        box(white, (x, 0, 0.3), (0.12, 0.7, 0.18), 0.01)
        box(conc, (x, 0, 0.1), (0.4, 0.4, 0.2), 0.01)
    cyl(white, (0, 0, 1.27), 0.3, 0.12, 24, bevel=0.03)
    cyl(brass, (0.1, 0.05, 1.2), 0.03, 0.12, 8)


PROPS = {
    "round_bale": (round_bale, 256),
    "square_bales": (square_bales, 256),
    "grain_bin": grain_bin,
    "stave_silo": stave_silo,
    "stock_tank": (stock_tank, 256),
    "bale_feeder": (bale_feeder, 256),
    "fuel_tank": (fuel_tank, 256),
    "propane_tank": (propane_tank, 256),
}

if __name__ == "__main__":
    pk.run(PROPS)
