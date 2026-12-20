"""Builds the interiors' fixture kit in Blender (headless) and bakes it into ONE atlas.

    blender -b -P tools/blender/make_interior_kit.py -- assets/models/redline_interior
    (or the bpy wheel: python tools/blender/make_interior_kit.py -- <out dir>)

Interiors I3. Everything built into a room that a furniture catalogue
wouldn't sell you: kitchen cabinet modules (two styles), sink base, range,
fridge, dishwasher, wall cabinets and hood; toilet, vanity, pedestal sink,
alcove tub with shower, clawfoot tub, medicine cabinet; washer and dryer;
ceiling lights; a flat TV. Real sizes (NKBA kitchen modules: 60 cm bases,
87 cm to the worktop, 60 cm deep; 30 in ranges; 36 in fridges; 5 ft tubs).

All of them share ONE material and one 2048 px atlas (colour x AO x a
little wear, and a metal/roughness map), so the whole kit costs the engine a
single texture set (TextureLibrary has 256). The game loads each fixture by
its node name from interior_kit.gltf.

Each fixture: its back against the wall at Blender +Y, front toward -Y (game
+Z), standing on z = 0, centred in x. Wall-hung pieces (wall cabinets, hood,
medicine cabinet, lights) are modelled from z = 0 too: the game hangs them.
"""
import math
import os
import random
import sys

import bpy
import bmesh

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "redline_interior"
TEX = 2048
SPACING = 4.0  # fixtures are baked apart so their AO doesn't touch


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 48
    sc.view_settings.view_transform = "Standard"


# --- Materials: base colour, roughness, metal, wear ---
MATS = {}


GRAINED = {"cab_oak", "walnut"}


def mat(name, color, rough=0.6, metal=0.0, wear=0.15, glow=0.0):
    MATS[name] = (color, rough, metal, wear, glow)
    return name


PORCELAIN = mat("porcelain", (0.86, 0.86, 0.84), 0.12, 0.0, 0.08)
ENAMEL = mat("enamel", (0.9, 0.9, 0.88), 0.18, 0.0, 0.1)
CHROME = mat("chrome", (0.82, 0.83, 0.86), 0.12, 1.0, 0.05)
STAINLESS = mat("stainless", (0.62, 0.62, 0.63), 0.32, 1.0, 0.08)
BLACK_GLASS = mat("black_glass", (0.015, 0.015, 0.018), 0.06, 0.0, 0.02)
BLACK = mat("black_plastic", (0.03, 0.03, 0.032), 0.5, 0.0, 0.05)
CAST_IRON = mat("cast_iron", (0.035, 0.035, 0.035), 0.55, 0.6, 0.1)
WHITE_PAINT = mat("cab_white", (0.82, 0.81, 0.77), 0.38, 0.0, 0.18)
SAGE = mat("cab_sage", (0.36, 0.42, 0.34), 0.4, 0.0, 0.18)
OAK = mat("cab_oak", (0.52, 0.36, 0.2), 0.5, 0.0, 0.2)
WALNUT = mat("walnut", (0.22, 0.13, 0.07), 0.45, 0.0, 0.15)
TOE = mat("toe_kick", (0.06, 0.055, 0.05), 0.7, 0.0, 0.3)
GRANITE = mat("granite", (0.16, 0.15, 0.15), 0.22, 0.0, 0.05)
LAMINATE = mat("laminate", (0.62, 0.6, 0.56), 0.4, 0.0, 0.12)
BRASS = mat("brass", (0.8, 0.6, 0.3), 0.25, 1.0, 0.1)
MIRROR = mat("mirror", (0.62, 0.68, 0.72), 0.02, 1.0, 0.0)
GLOW = mat("glow", (1.0, 0.94, 0.82), 0.3, 0.0, 0.0, glow=1.0)
OPAL = mat("opal_glass", (0.95, 0.93, 0.88), 0.2, 0.0, 0.0, glow=0.6)
RUBBER = mat("rubber", (0.02, 0.02, 0.02), 0.85, 0.0, 0.05)
APPLIANCE_WHITE = mat("appliance_white", (0.88, 0.88, 0.87), 0.28, 0.0, 0.08)
SCREEN = mat("screen", (0.01, 0.012, 0.016), 0.05, 0.0, 0.0)
GROUT = mat("grout", (0.55, 0.55, 0.53), 0.8, 0.0, 0.2)


def part(op, mname, bevel=0.0, segs=2, **kw):
    op(**kw)
    o = bpy.context.active_object
    o["mat"] = mname
    if bevel > 0:
        m = o.modifiers.new("bevel", "BEVEL")
        m.width = bevel
        m.segments = segs
        m.limit_method = "ANGLE"
    return o


def box(mname, center, size, bevel=0.004, rot=(0, 0, 0), segs=2):
    o = part(bpy.ops.mesh.primitive_cube_add, mname, bevel, segs, size=1.0, location=center, rotation=rot)
    o.scale = size
    bpy.ops.object.transform_apply(scale=True, rotation=False, location=False)
    return o


def span(mname, x0, x1, y0, y1, z0, z1, bevel=0.004, segs=2):
    return box(mname, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, z1 - z0), bevel, segs=segs)


def cyl(mname, center, r, depth, verts=20, rot=(0, 0, 0), bevel=0.0):
    return part(bpy.ops.mesh.primitive_cylinder_add, mname, bevel, vertices=verts, radius=r, depth=depth,
                location=center, rotation=rot)


def sphere(mname, center, r, scale=(1, 1, 1), segs=24):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segs, ring_count=segs // 2, radius=r, location=center)
    o = bpy.context.active_object
    o["mat"] = mname
    o.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    bpy.ops.object.shade_smooth()
    return o


def torus(mname, center, R, r, rot=(0, 0, 0), scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_torus_add(major_radius=R, minor_radius=r, major_segments=32, minor_segments=10,
                                     location=center, rotation=rot)
    o = bpy.context.active_object
    o["mat"] = mname
    o.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    bpy.ops.object.shade_smooth()
    return o


def tube(mname, points, r, verts=10):
    curve = bpy.data.curves.new("tube", "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = r
    curve.bevel_resolution = 3
    sp = curve.splines.new("POLY")
    sp.points.add(len(points) - 1)
    for p, co in zip(sp.points, points):
        p.co = (*co, 1.0)
    o = bpy.data.objects.new("tube", curve)
    bpy.context.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    for s in bpy.context.selected_objects:
        s.select_set(False)
    o.select_set(True)
    bpy.ops.object.convert(target="MESH")
    o = bpy.context.active_object
    o["mat"] = mname
    return o


def lathe(mname, profile, center=(0, 0, 0), verts=32, scale=(1, 1, 1)):
    """A turned shape from (radius, z) pairs (bowls, globes, knobs)."""
    bm = bmesh.new()
    rings = []
    for (r, z) in profile:
        ring = []
        for k in range(verts):
            a = 2 * math.pi * k / verts
            ring.append(bm.verts.new((r * math.cos(a), r * math.sin(a), z)))
        rings.append(ring)
    for i in range(len(rings) - 1):
        for k in range(verts):
            a, b = rings[i][k], rings[i][(k + 1) % verts]
            c, d = rings[i + 1][(k + 1) % verts], rings[i + 1][k]
            bm.faces.new((a, b, c, d))
    me = bpy.data.meshes.new("lathe")
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("lathe", me)
    bpy.context.collection.objects.link(o)
    o.location = center
    o.scale = scale
    bpy.context.view_layer.objects.active = o
    for s in bpy.context.selected_objects:
        s.select_set(False)
    o.select_set(True)
    bpy.ops.object.transform_apply(scale=True)
    bpy.ops.object.shade_smooth()
    o["mat"] = mname
    return o


def knob(mname, x, y, z, r=0.018, along="y"):
    rot = (math.radians(90), 0, 0) if along == "y" else (0, 0, 0)
    cyl(mname, (x, y, z), r, 0.022, 16, rot=rot, bevel=0.003)


def bar_handle(mname, x, y, z, length, vertical=False):
    """A cabinet bar pull standing 3 cm off a door face at y."""
    if vertical:
        tube(mname, [(x, y, z - length / 2), (x, y - 0.03, z - length / 2 + 0.01), (x, y - 0.03, z + length / 2 - 0.01),
                     (x, y, z + length / 2)], 0.006)
    else:
        tube(mname, [(x - length / 2, y, z), (x - length / 2 + 0.01, y - 0.03, z), (x + length / 2 - 0.01, y - 0.03, z),
                     (x + length / 2, y, z)], 0.006)


def shaker_door(face, x0, x1, z0, z1, y, rail=0.06):
    """A shaker door: a flat panel in a raised frame."""
    span(face, x0, x1, y - 0.02, y, z0, z1, 0.003)
    span(face, x0, x1, y - 0.03, y - 0.02, z1 - rail, z1, 0.004)
    span(face, x0, x1, y - 0.03, y - 0.02, z0, z0 + rail, 0.004)
    span(face, x0, x0 + rail, y - 0.03, y - 0.02, z0, z1, 0.004)
    span(face, x1 - rail, x1, y - 0.03, y - 0.02, z0, z1, 0.004)


# --- Kitchen (front face of the carcass at y = -0.3; worktop 0.87-0.91) ---
def base_carcass(face, w, shaker, top=GRANITE):
    span(TOE, -w / 2 + 0.01, w / 2 - 0.01, -0.22, 0.29, 0.0, 0.1, 0.002)
    span(face, -w / 2, w / 2, -0.28, 0.3, 0.1, 0.87, 0.002)
    span(top, -w / 2, w / 2, -0.325, 0.3, 0.87, 0.91, 0.006, segs=3)
    return -0.28


def base_cabinet(name, face, shaker, w=0.6):
    y = base_carcass(face, w, shaker)
    # A drawer over a door.
    gap = 0.003
    if shaker:
        shaker_door(face, -w / 2 + gap, w / 2 - gap, 0.69, 0.865, y, 0.05)
        shaker_door(face, -w / 2 + gap, w / 2 - gap, 0.105, 0.685, y)
    else:
        span(face, -w / 2 + gap, w / 2 - gap, y - 0.02, y, 0.69, 0.865, 0.003)
        span(face, -w / 2 + gap, w / 2 - gap, y - 0.02, y, 0.105, 0.685, 0.003)
    bar_handle(CHROME if shaker else BLACK, 0, y - 0.025, 0.79, 0.16)
    bar_handle(CHROME if shaker else BLACK, w / 2 - 0.06, y - 0.025, 0.58, 0.14, vertical=True)


def sink_base(name, face, shaker, w=0.8):
    y = base_carcass(face, w, shaker)
    gap = 0.003
    for (a, b) in ((-w / 2 + gap, -gap), (gap, w / 2 - gap)):
        if shaker:
            shaker_door(face, a, b, 0.105, 0.865, y)
        else:
            span(face, a, b, y - 0.02, y, 0.105, 0.865, 0.003)
    for x in (-0.05, 0.05):
        bar_handle(CHROME if shaker else BLACK, x, y - 0.025, 0.7, 0.14, vertical=True)
    # The basin dropped into the worktop, the tap behind it.
    span(STAINLESS, -0.3, 0.3, -0.24, 0.18, 0.906, 0.912, 0.004)
    span(STAINLESS, -0.27, 0.27, -0.21, 0.15, 0.89, 0.909, 0.004)  # basin floor seen from above
    cyl(CHROME, (0, 0.22, 0.95), 0.022, 0.08, 16)
    tube(CHROME, [(0, 0.22, 0.98), (0, 0.22, 1.2), (0, 0.16, 1.26), (0, 0.06, 1.24), (0, 0.04, 1.16)], 0.012)
    cyl(CHROME, (0.08, 0.22, 0.95), 0.012, 0.06, 12)
    box(CHROME, (0.08, 0.2, 0.99), (0.012, 0.06, 0.012), 0.002)


def dishwasher():
    w = 0.6
    span(TOE, -w / 2 + 0.01, w / 2 - 0.01, -0.22, 0.29, 0.0, 0.1, 0.002)
    span(STAINLESS, -w / 2 + 0.003, w / 2 - 0.003, -0.3, 0.3, 0.1, 0.865, 0.004, segs=3)
    span(BLACK, -w / 2 + 0.003, w / 2 - 0.003, -0.305, -0.29, 0.79, 0.865, 0.002)
    bar_handle(STAINLESS, 0, -0.31, 0.75, 0.42)
    span(GRANITE, -w / 2, w / 2, -0.325, 0.3, 0.87, 0.91, 0.006, segs=3)
    for k in range(5):
        cyl(BLACK_GLASS, (-0.2 + k * 0.05, -0.306, 0.83), 0.006, 0.004, 10, rot=(math.radians(90), 0, 0))


def range_76():
    w = 0.76
    span(TOE, -w / 2 + 0.01, w / 2 - 0.01, -0.22, 0.29, 0.0, 0.08, 0.002)
    span(STAINLESS, -w / 2, w / 2, -0.32, 0.3, 0.08, 0.91, 0.006, segs=3)
    # Oven door: black glass in a steel frame, a long bar handle.
    span(STAINLESS, -w / 2 + 0.01, w / 2 - 0.01, -0.335, -0.32, 0.12, 0.72, 0.006)
    span(BLACK_GLASS, -w / 2 + 0.07, w / 2 - 0.07, -0.338, -0.334, 0.22, 0.62, 0.002)
    bar_handle(STAINLESS, 0, -0.34, 0.68, 0.62)
    span(STAINLESS, -w / 2 + 0.01, w / 2 - 0.01, -0.335, -0.32, 0.09, 0.115, 0.003)  # drawer
    # Control panel with knobs, the cooktop with four cast-iron grates.
    span(STAINLESS, -w / 2, w / 2, -0.36, -0.32, 0.76, 0.86, 0.004)
    for k in range(5):
        knob(BLACK, -0.28 + k * 0.14, -0.37, 0.81, 0.02)
    span(BLACK_GLASS, -w / 2 + 0.02, w / 2 - 0.02, -0.3, 0.27, 0.91, 0.915, 0.002)
    for (x, y) in ((-0.19, -0.15), (0.19, -0.15), (-0.19, 0.13), (0.19, 0.13)):
        cyl(CAST_IRON, (x, y, 0.925), 0.055, 0.02, 20)
        cyl(BLACK, (x, y, 0.93), 0.03, 0.02, 16)
        for a in (0, 90):
            box(CAST_IRON, (x, y, 0.94), (0.3, 0.012, 0.012) if a == 0 else (0.012, 0.26, 0.012), 0.002)
    span(STAINLESS, -w / 2, w / 2, 0.26, 0.3, 0.91, 1.02, 0.004)  # back guard


def fridge(name, finish):
    w, h = 0.9, 1.78
    span(BLACK, -w / 2 + 0.01, w / 2 - 0.01, -0.3, 0.38, 0.0, 0.08, 0.003)
    span(finish, -w / 2, w / 2, -0.32, 0.38, 0.08, h, 0.012, segs=3)
    # French doors over a freezer drawer.
    gap = 0.004
    span(finish, -w / 2 + 0.005, -gap, -0.36, -0.32, 0.86, h - 0.01, 0.012, segs=3)
    span(finish, gap, w / 2 - 0.005, -0.36, -0.32, 0.86, h - 0.01, 0.012, segs=3)
    span(finish, -w / 2 + 0.005, w / 2 - 0.005, -0.36, -0.32, 0.1, 0.85, 0.012, segs=3)
    handle = STAINLESS if finish != STAINLESS else CHROME
    for x in (-0.035, 0.035):
        bar_handle(handle, x, -0.37, 1.32, 0.62, vertical=True)
    bar_handle(handle, 0, -0.37, 0.78, 0.55)
    span(BLACK_GLASS, -0.33, -0.18, -0.362, -0.358, 1.3, 1.5, 0.004)  # water/ice panel


def wall_cabinet(name, face, shaker, w=0.6, h=0.72):
    d = 0.33
    span(face, -w / 2, w / 2, 0.3 - d + 0.02, 0.3, 0.0, h, 0.002)
    y = 0.3 - d + 0.02
    gap = 0.003
    if shaker:
        shaker_door(face, -w / 2 + gap, w / 2 - gap, gap, h - gap, y)
    else:
        span(face, -w / 2 + gap, w / 2 - gap, y - 0.02, y, gap, h - gap, 0.003)
    bar_handle(CHROME if shaker else BLACK, w / 2 - 0.06, y - 0.025, 0.12, 0.14, vertical=True)
    span(face, -w / 2, w / 2, y - 0.02, 0.3, -0.01, 0.0, 0.002)  # light rail
    cyl(GLOW, (0, 0.05, -0.012), 0.03, 0.006, 16)  # an under-cabinet puck light


def hood():
    # A chimney hood: a sloped canopy and a flue up to the ceiling line.
    w = 0.76
    bpy.ops.mesh.primitive_cube_add(size=1.0)
    o = bpy.context.active_object
    o["mat"] = STAINLESS
    bm = bmesh.new()
    bm.from_mesh(o.data)
    for v in bm.verts:
        x, y, z = v.co
        top = z > 0
        v.co = (x * (0.3 if top else w), 0.3 - (0.25 if top else 0.5) * (0.5 - y), 0.0 + (0.28 if top else 0.0))
    bm.to_mesh(o.data)
    bm.free()
    m = o.modifiers.new("bevel", "BEVEL"); m.width = 0.004; m.segments = 2
    span(STAINLESS, -0.15, 0.15, 0.05, 0.3, 0.28, 0.95, 0.004)
    span(BLACK, -w / 2 + 0.03, w / 2 - 0.03, -0.18, 0.26, -0.004, 0.002, 0.001)  # the filters
    for x in (-0.2, 0.2):
        cyl(GLOW, (x, -0.1, -0.006), 0.025, 0.004, 14)


# --- Bathroom ---
def toilet():
    # Bowl: a turned, slightly oval shape on a pedestal.
    lathe(PORCELAIN, [(0.11, 0.0), (0.12, 0.02), (0.1, 0.12), (0.12, 0.24), (0.18, 0.34), (0.19, 0.38), (0.185, 0.395),
                      (0.15, 0.39), (0.12, 0.3)], center=(0, -0.05, 0), scale=(0.92, 1.18, 1.0))
    # Seat and lid (raised a touch), tank with lid and a chrome lever.
    torus(ENAMEL, (0, -0.06, 0.405), 0.15, 0.025, scale=(0.95, 1.2, 0.5))
    lathe(ENAMEL, [(0.0, 0.43), (0.17, 0.43), (0.178, 0.425), (0.17, 0.418), (0.0, 0.418)], center=(0, -0.06, 0),
          scale=(0.95, 1.2, 1.0))
    span(PORCELAIN, -0.2, 0.2, 0.12, 0.3, 0.39, 0.76, 0.02, segs=3)
    span(PORCELAIN, -0.215, 0.215, 0.11, 0.31, 0.76, 0.79, 0.012, segs=3)
    box(CHROME, (-0.16, 0.105, 0.71), (0.05, 0.03, 0.015), 0.004)
    tube(CHROME, [(0.12, 0.3, 0.05), (0.12, 0.25, 0.05), (0.12, 0.25, 0.4)], 0.006)  # supply line


def vanity(name, face, w=0.6):
    d = 0.48
    span(TOE, -w / 2 + 0.01, w / 2 - 0.01, 0.3 - d + 0.06, 0.29, 0.0, 0.08, 0.002)
    span(face, -w / 2, w / 2, 0.3 - d, 0.3, 0.08, 0.83, 0.003)
    y = 0.3 - d
    shaker_door(face, -w / 2 + 0.003, -0.002, 0.085, 0.8, y)
    shaker_door(face, 0.002, w / 2 - 0.003, 0.085, 0.8, y)
    for x in (-0.04, 0.04):
        knob(CHROME, x, y - 0.035, 0.7, 0.012)
    # A one-piece basin top with a rolled front.
    span(PORCELAIN, -w / 2 - 0.01, w / 2 + 0.01, 0.3 - d - 0.02, 0.3, 0.83, 0.87, 0.015, segs=3)
    lathe(PORCELAIN, [(0.19, 0.871), (0.17, 0.85), (0.12, 0.8), (0.0, 0.79)], center=(0, -0.01, 0),
          scale=(1.0, 0.7, 1.0))
    span(PORCELAIN, -w / 2 - 0.01, w / 2 + 0.01, 0.28, 0.3, 0.87, 0.97, 0.006)  # backsplash
    cyl(CHROME, (0, 0.2, 0.9), 0.018, 0.06, 16)
    tube(CHROME, [(0, 0.2, 0.92), (0, 0.2, 0.99), (0, 0.14, 1.0), (0, 0.11, 0.97)], 0.01)
    for x in (-0.09, 0.09):
        cyl(CHROME, (x, 0.2, 0.9), 0.014, 0.05, 12)
        box(CHROME, (x, 0.19, 0.93), (0.05, 0.012, 0.01), 0.002)


def pedestal_sink():
    lathe(PORCELAIN, [(0.07, 0.0), (0.1, 0.02), (0.065, 0.1), (0.055, 0.5), (0.07, 0.62), (0.12, 0.7)], center=(0, 0.12, 0))
    span(PORCELAIN, -0.28, 0.28, -0.16, 0.3, 0.74, 0.84, 0.03, segs=4)
    lathe(PORCELAIN, [(0.19, 0.841), (0.17, 0.82), (0.11, 0.77), (0.0, 0.76)], center=(0, 0.0, 0), scale=(1.0, 0.65, 1.0))
    for x in (-0.12, 0.12):
        cyl(CHROME, (x, 0.24, 0.87), 0.015, 0.06, 12)
        cyl(PORCELAIN, (x, 0.24, 0.905), 0.02, 0.012, 12)
    tube(CHROME, [(0, 0.24, 0.84), (0, 0.24, 0.92), (0, 0.18, 0.93), (0, 0.15, 0.9)], 0.01)


def tub_alcove():
    L, W, H = 1.52, 0.76, 0.5
    # Apron front and rim; a soaking well inside; tiled shower wall pieces left to the room.
    span(ENAMEL, -L / 2, L / 2, -W / 2 + 0.3, 0.3 + 0.0, 0.0, H, 0.012, segs=3)
    y0 = 0.3 - W
    lathe(ENAMEL, [(0.0, 0.08), (0.55, 0.08), (0.62, 0.2), (0.66, H - 0.01)], center=(0, y0 + W / 2, 0),
          scale=(1.0, 0.48, 1.0))
    span(CHROME, -L / 2 + 0.09, -L / 2 + 0.13, y0 + W / 2 - 0.02, y0 + W / 2 + 0.02, 0.079, 0.084, 0.002)  # drain
    # Spout, valve and a riser to the shower head on the end wall (-x end).
    ex = -L / 2 + 0.02
    tube(CHROME, [(ex - 0.02, y0 + W / 2, 0.62), (ex + 0.12, y0 + W / 2, 0.62), (ex + 0.14, y0 + W / 2, 0.59)], 0.016)
    cyl(CHROME, (ex, y0 + W / 2, 0.95), 0.06, 0.02, 24, rot=(0, math.radians(90), 0))
    knob(CHROME, ex + 0.03, y0 + W / 2, 0.95, 0.025, along="x")
    tube(CHROME, [(ex - 0.01, y0 + W / 2, 1.0), (ex - 0.01, y0 + W / 2, 1.85), (ex + 0.14, y0 + W / 2, 1.88)], 0.01)
    cyl(CHROME, (ex + 0.16, y0 + W / 2, 1.86), 0.06, 0.02, 24, rot=(0, math.radians(-20), 0))
    # A curtain rod across the front (the curtain stays in the room's mesh).
    tube(CHROME, [(-L / 2, y0 - 0.02, 1.95), (L / 2, y0 - 0.02, 1.95)], 0.012)


def tub_clawfoot():
    L, W = 1.5, 0.76
    lathe(ENAMEL, [(0.0, 0.18), (0.45, 0.17), (0.58, 0.24), (0.66, 0.45), (0.7, 0.62), (0.72, 0.64), (0.71, 0.66),
                   (0.66, 0.64), (0.6, 0.45), (0.5, 0.28), (0.0, 0.27)], center=(0, -0.08, 0), verts=40,
          scale=(1.0, 0.5, 1.0))
    for (x, y) in ((-0.5, -0.25), (0.5, -0.25), (-0.5, 0.09), (0.5, 0.09)):
        sphere(BRASS, (x, y, 0.06), 0.06, (1.0, 1.0, 1.1), 14)
        cyl(BRASS, (x * 0.96, y * 0.96 + 0.0, 0.14), 0.03, 0.1, 12)
    # A gooseneck tub filler from the floor at the tap end.
    tube(BRASS, [(-0.78, -0.08, 0.0), (-0.78, -0.08, 0.82), (-0.72, -0.08, 0.92), (-0.62, -0.08, 0.86)], 0.015)
    for dy in (-0.07, 0.07):
        cyl(BRASS, (-0.78, -0.08 + dy, 0.74), 0.02, 0.04, 12, rot=(math.radians(90), 0, 0))


def medicine_cabinet():
    span(WHITE_PAINT, -0.3, 0.3, 0.18, 0.3, 0.0, 0.7, 0.006)
    span(MIRROR, -0.28, 0.28, 0.175, 0.18, 0.02, 0.68, 0.002)
    span(CHROME, -0.3, 0.3, 0.14, 0.3, 0.72, 0.76, 0.004)  # light bar
    for x in (-0.18, 0.0, 0.18):
        sphere(OPAL, (x, 0.18, 0.74), 0.035, (1, 1, 1), 14)


# --- Laundry ---
def washer(name, dryer=False):
    w, d, h = 0.6, 0.62, 0.85
    span(APPLIANCE_WHITE, -w / 2, w / 2, 0.3 - d, 0.3, 0.02, h, 0.015, segs=3)
    y = 0.3 - d
    span(APPLIANCE_WHITE, -w / 2 + 0.01, w / 2 - 0.01, y - 0.01, y, 0.72, 0.84, 0.006)
    span(BLACK_GLASS, 0.02, 0.2, y - 0.012, y - 0.009, 0.75, 0.81, 0.002)
    knob(CHROME, -0.15, y - 0.02, 0.78, 0.03)
    # The round door: a chrome ring round smoked glass.
    torus(CHROME, (0, y - 0.02, 0.4), 0.2, 0.025, rot=(math.radians(90), 0, 0))
    cyl(BLACK_GLASS if not dryer else APPLIANCE_WHITE, (0, y - 0.015, 0.4), 0.19, 0.02, 32,
        rot=(math.radians(90), 0, 0))
    span(APPLIANCE_WHITE, -0.28, -0.16, y - 0.008, y, 0.75, 0.82, 0.003)  # detergent drawer
    for x in (-0.25, 0.25):
        cyl(RUBBER, (x, 0.0, 0.01), 0.03, 0.02, 12)


# --- Lights (mounted at their top, z up from 0) ---
def light_dome():
    cyl(BRASS, (0, 0, 0.115), 0.08, 0.012, 24)
    lathe(OPAL, [(0.17, 0.11), (0.165, 0.08), (0.13, 0.04), (0.06, 0.01), (0.0, 0.0)], verts=32)
    sphere(BRASS, (0, 0, -0.005), 0.012, (1, 1, 1), 10)


def light_pendant():
    cyl(BRASS, (0, 0, 0.6), 0.06, 0.02, 20)
    cyl(BRASS, (0, 0, 0.36), 0.006, 0.48, 8)
    cyl(BRASS, (0, 0, 0.11), 0.045, 0.04, 20)
    lathe(OPAL, [(0.04, 0.09), (0.09, 0.07), (0.13, 0.0), (0.11, -0.09), (0.06, -0.11)], verts=32)


def light_troffer():
    span(WHITE_PAINT, -0.3, 0.3, -0.6, 0.6, 0.0, 0.08, 0.004)
    span(GLOW, -0.27, 0.27, -0.57, 0.57, -0.002, 0.004, 0.001)
    for x in (-0.135, 0.135):
        span(WHITE_PAINT, x - 0.006, x + 0.006, -0.57, 0.57, -0.01, 0.0, 0.001)


def light_shop():
    # A caged warehouse high-bay / alley bulkhead: an enamel shade.
    cyl(CAST_IRON, (0, 0, 0.3), 0.01, 0.4, 8)
    lathe(ENAMEL, [(0.03, 0.12), (0.08, 0.1), (0.22, 0.0), (0.23, -0.01)], verts=32)
    sphere(GLOW, (0, 0, 0.03), 0.05, (1, 1, 1.2), 14)


def flat_tv():
    # 55 in: 1.23 x 0.71 m, 3 cm thin, on two feet.
    span(BLACK, -0.615, 0.615, -0.03, 0.0, 0.08, 0.79, 0.004)
    span(SCREEN, -0.605, 0.605, -0.032, -0.03, 0.09, 0.78, 0.001)
    for x in (-0.5, 0.5):
        span(BLACK, x - 0.012, x + 0.012, -0.06, 0.04, 0.0, 0.1, 0.003)
        span(BLACK, x - 0.03, x + 0.03, -0.12, 0.1, 0.0, 0.012, 0.002)


FIXTURES = {
    "base_white": lambda: base_cabinet("base_white", WHITE_PAINT, True),
    "base_sage": lambda: base_cabinet("base_sage", SAGE, True),
    "base_oak": lambda: base_cabinet("base_oak", OAK, False),
    "sink_white": lambda: sink_base("sink_white", WHITE_PAINT, True),
    "sink_sage": lambda: sink_base("sink_sage", SAGE, True),
    "sink_oak": lambda: sink_base("sink_oak", OAK, False),
    "wall_white": lambda: wall_cabinet("wall_white", WHITE_PAINT, True),
    "wall_sage": lambda: wall_cabinet("wall_sage", SAGE, True),
    "wall_oak": lambda: wall_cabinet("wall_oak", OAK, False),
    "dishwasher": dishwasher,
    "range": range_76,
    "hood": hood,
    "fridge_steel": lambda: fridge("fridge_steel", STAINLESS),
    "fridge_white": lambda: fridge("fridge_white", APPLIANCE_WHITE),
    "toilet": toilet,
    "vanity_white": lambda: vanity("vanity_white", WHITE_PAINT),
    "vanity_walnut": lambda: vanity("vanity_walnut", WALNUT),
    "pedestal_sink": pedestal_sink,
    "tub_alcove": tub_alcove,
    "tub_clawfoot": tub_clawfoot,
    "medicine_cabinet": medicine_cabinet,
    "washer": lambda: washer("washer"),
    "dryer": lambda: washer("dryer", True),
    "light_dome": light_dome,
    "light_pendant": light_pendant,
    "light_troffer": light_troffer,
    "light_shop": light_shop,
    "tv": flat_tv,
}


def build_all(fixtures=None, cols=7, spacing=SPACING):
    """Each fixture joined into one object named after it, laid out on a grid."""
    made = []
    for i, (name, build) in enumerate((fixtures or FIXTURES).items()):
        before = set(bpy.context.scene.objects)
        build()
        parts = [o for o in bpy.context.scene.objects if o not in before]
        # Apply modifiers, give each part its material, join.
        for o in parts:
            bpy.context.view_layer.objects.active = o
            for m in list(o.modifiers):
                bpy.ops.object.modifier_apply(modifier=m.name)
            mn = o["mat"]
            m = bpy.data.materials.get(mn) or bpy.data.materials.new(mn)
            m.use_nodes = True
            o.data.materials.clear()
            o.data.materials.append(m)
        # The parts that give light (bulbs, diffusers, puck lights) become their own
        # object, <name>_glow: the game draws them emissive.
        glow = [o for o in parts if MATS[o["mat"]][4] > 0]
        body = [o for o in parts if MATS[o["mat"]][4] <= 0]
        gx, gy = i % cols, i // cols
        for group, gname in ((body, name), (glow, name + "_glow")):
            if not group:
                continue
            bpy.ops.object.select_all(action="DESELECT")
            for o in group:
                o.select_set(True)
            bpy.context.view_layer.objects.active = group[0]
            bpy.ops.object.join()
            obj = bpy.context.active_object
            # The first part's turn would stay on the node: bake it into the mesh.
            bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
            obj.name = gname
            obj.data.name = gname
            # Both keep their parts where they are; shift them together.
            bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
            obj.location = (gx * spacing, gy * spacing, 0.0)
            made.append(obj)
    return made


def bake(objs, name="interior_kit", walls=True, tex=TEX):
    sc = bpy.context.scene
    # One UV space for all of them (multi-object unwrap packs them together).
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.004)
    bpy.ops.uv.pack_islands(margin=0.002)
    bpy.ops.object.mode_set(mode="OBJECT")
    # A floor and, behind each fixture, a wall: they shade the backs and bottoms.
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, 0))
    occluders = [bpy.context.active_object]
    for o in objs if walls else []:
        if o.name.startswith("light") or o.name.endswith("_glow"):
            continue  # ceiling lights have no wall behind them
        bpy.ops.mesh.primitive_plane_add(size=3, location=(o.location.x, o.location.y + 0.305, 1.5),
                                         rotation=(math.radians(90), 0, 0))
        occluders.append(bpy.context.active_object)
    color_img = bpy.data.images.new(name + "_color", tex, tex)
    arm_img = bpy.data.images.new(name + "_arm", tex, tex)
    arm_img.colorspace_settings.name = "Non-Color"

    def setup(which):
        for m in list(bpy.data.materials):
            if m.name not in MATS:
                continue
            color, rough, metal, wear, glow = MATS[m.name]
            nt = m.node_tree
            nt.nodes.clear()
            out = nt.nodes.new("ShaderNodeOutputMaterial")
            emit = nt.nodes.new("ShaderNodeEmission")
            nt.links.new(emit.outputs[0], out.inputs["Surface"])
            img = nt.nodes.new("ShaderNodeTexImage")
            img.image = color_img if which == "color" else arm_img
            nt.nodes.active = img
            if which == "color":
                if glow > 0:
                    emit.inputs["Color"].default_value = (*color, 1.0)
                    continue
                ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
                ao.inputs["Distance"].default_value = 0.25
                ao.samples = 16
                noise = nt.nodes.new("ShaderNodeTexNoise")
                noise.inputs["Scale"].default_value = 14.0
                noise.inputs["Detail"].default_value = 8.0
                crease = nt.nodes.new("ShaderNodeMath"); crease.operation = "SUBTRACT"
                crease.inputs[0].default_value = 1.0
                nt.links.new(ao.outputs["AO"], crease.inputs[1])
                dn = nt.nodes.new("ShaderNodeMath"); dn.operation = "MULTIPLY"
                nt.links.new(crease.outputs[0], dn.inputs[0])
                nt.links.new(noise.outputs["Fac"], dn.inputs[1])
                amt = nt.nodes.new("ShaderNodeMath"); amt.operation = "MULTIPLY"; amt.use_clamp = True
                nt.links.new(dn.outputs[0], amt.inputs[0])
                amt.inputs[1].default_value = wear * 2.0
                mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"
                mix.inputs["A"].default_value = (*color, 1.0)
                if m.name in GRAINED:
                    # Grain: stretched rings, a little darker in the late wood.
                    tc = nt.nodes.new("ShaderNodeTexCoord")
                    mp = nt.nodes.new("ShaderNodeMapping")
                    mp.inputs["Scale"].default_value = (1.0, 1.0, 18.0)
                    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
                    wave = nt.nodes.new("ShaderNodeTexWave")
                    wave.wave_type = "RINGS"
                    wave.inputs["Scale"].default_value = 6.0
                    wave.inputs["Distortion"].default_value = 6.0
                    wave.inputs["Detail"].default_value = 3.0
                    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])
                    grain = nt.nodes.new("ShaderNodeMix"); grain.data_type = "RGBA"
                    grain.inputs["A"].default_value = (*color, 1.0)
                    grain.inputs["B"].default_value = (color[0] * 0.62, color[1] * 0.58, color[2] * 0.55, 1.0)
                    nt.links.new(wave.outputs["Fac"], grain.inputs["Factor"])
                    nt.links.new(grain.outputs["Result"], mix.inputs["A"])
                mix.inputs["B"].default_value = (0.12, 0.1, 0.08, 1.0)
                nt.links.new(amt.outputs[0], mix.inputs["Factor"])
                # Soft AO: indoor light comes from everywhere.
                soft = nt.nodes.new("ShaderNodeMapRange")
                nt.links.new(ao.outputs["AO"], soft.inputs["Value"])
                soft.inputs["To Min"].default_value = 0.35
                shade = nt.nodes.new("ShaderNodeMix"); shade.data_type = "RGBA"; shade.blend_type = "MULTIPLY"
                shade.inputs["Factor"].default_value = 1.0
                nt.links.new(mix.outputs["Result"], shade.inputs["A"])
                nt.links.new(soft.outputs["Result"], shade.inputs["B"])
                nt.links.new(shade.outputs["Result"], emit.inputs["Color"])
            else:
                # G roughness, B metal (0: the interior shader has no reflection to
                # show a true metal with, so chrome and steel are baked as bright,
                # glossy greys), R = 1 (AO already in the colour).
                emit.inputs["Color"].default_value = (1.0, max(rough, 0.12) if metal > 0 else rough, 0.0, 1.0)
        for oc in occluders:
            gm = bpy.data.materials.get("occluder") or bpy.data.materials.new("occluder")
            oc.data.materials.clear()
            oc.data.materials.append(gm)

    for which in ("color", "arm"):
        setup(which)
        bpy.ops.object.select_all(action="DESELECT")
        for o in objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        sc.render.bake.margin = 3
        sc.cycles.samples = 48 if which == "color" else 1
        bpy.ops.object.bake(type="EMIT")
    for oc in occluders:
        bpy.data.objects.remove(oc)
    return color_img, arm_img


def export(objs, color_img, arm_img, name="interior_kit"):
    final = bpy.data.materials.new(name)
    final.use_nodes = True
    nt = final.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    ci = nt.nodes.new("ShaderNodeTexImage"); ci.image = color_img
    ai = nt.nodes.new("ShaderNodeTexImage"); ai.image = arm_img
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(ci.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(ai.outputs["Color"], sep.inputs[0])
    nt.links.new(sep.outputs[1], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs[2], bsdf.inputs["Metallic"])
    for o in objs:
        o.data.materials.clear()
        o.data.materials.append(final)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.ops.object.shade_auto_smooth(angle=math.radians(35))
    os.makedirs(OUT, exist_ok=True)
    for img in (color_img, arm_img):
        img.filepath_raw = os.path.join(OUT, img.name + ".png")
        img.file_format = "PNG"
        img.save()
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".gltf"), export_format="GLTF_SEPARATE",
                              use_selection=True, export_keep_originals=True, export_yup=True)
    for o in objs:
        tris = sum(len(p.vertices) - 2 for p in o.data.polygons)
        print("fixture", o.name, "triangles", tris)


if __name__ == "__main__":
    reset()
    objs = build_all()
    color_img, arm_img = bake(objs)
    export(objs, color_img, arm_img)
