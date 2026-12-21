"""Redline's wall lights (prop kit PK3), built in Blender (headless) and baked.

    python tools/blender/make_light_kit.py -- assets/models/redline_kits/lights [names...]

Modelled from real-world reference (makers' cut sheets and street photos of
Chicago-style alleys, loading docks and two-flat porches): an LED wall pack
(about 0.36 m wide, die-cast, a prismatic lens facing down and out), a
gooseneck barn light with a 14-inch RLM shade over shop fronts, a cast
bulkhead with its cage over back doors, a caged "jelly jar" on a box, a black
coach lantern beside front doors and a twin flood for loading yards. Each one
stands against a wall at Blender +Y (game -Z): its front faces game +Z. The
lens or bulb is left a flat pale colour: the game lays a glowing face over
it and puts a real light there at night (props/PropKit kitPropGlow).
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import propkit as pk  # noqa: E402
from propkit import box, cyl, mat, tube  # noqa: E402

R = math.radians


def wall_plate(m, w, h, z, d=0.02):
    box(m, (0, -d / 2, z), (w, d, h), 0.004)


def wall_pack():
    bronze = mat("bronze", (0.06, 0.05, 0.04), 0.5, 0.6, 0.6)
    lens = mat("lens", (0.75, 0.75, 0.72), 0.15, 0.0, 0.2)
    fins = mat("fins", (0.05, 0.045, 0.04), 0.55, 0.6, 0.7)
    wall_plate(bronze, 0.3, 0.2, 0.0)
    # Housing: a box that leans forward, deeper at the bottom.
    import bpy
    import bmesh
    bpy.ops.mesh.primitive_cube_add(size=1.0)
    o = bpy.context.active_object
    o["mat"] = bronze
    bm = bmesh.new()
    bm.from_mesh(o.data)
    for v in bm.verts:
        x, y, z = v.co
        top = z > 0
        v.co = (x * (0.32 if top else 0.36), -0.02 - (0.0 if y > 0 else (0.13 if top else 0.2)), (0.11 if top else -0.11))
    bm.to_mesh(o.data)
    bm.free()
    m = o.modifiers.new("bevel", "BEVEL"); m.width = 0.012; m.segments = 2
    # Prismatic lens on the sloping front, a shield over it, cooling fins on top.
    box(lens, (0, -0.19, -0.03), (0.3, 0.01, 0.14), 0.0, rot=(R(-20), 0, 0))
    box(bronze, (0, -0.2, 0.06), (0.34, 0.05, 0.02), 0.004, rot=(R(-20), 0, 0))
    for x in (-0.12, -0.06, 0.0, 0.06, 0.12):
        box(fins, (x, -0.1, 0.12), (0.012, 0.14, 0.02), 0.0)
    cyl(bronze, (0.14, -0.06, -0.12), 0.012, 0.03, 8)  # photocell


def gooseneck():
    """A barn light: RLM shade on a curved arm (shop fronts, over signs)."""
    green = mat("rlm_green", (0.04, 0.12, 0.08), 0.45, 0.3, 0.7)
    white = mat("rlm_white", (0.78, 0.78, 0.74), 0.4, 0.0, 0.5)
    lens = mat("lens", (0.85, 0.82, 0.7), 0.2, 0.0, 0.2)
    cyl(green, (0, -0.02, 0), 0.07, 0.04, 20, rot=(R(90), 0, 0))
    pts = [(0, -0.03, 0.0), (0, -0.2, 0.02), (0, -0.4, 0.1), (0, -0.55, 0.18), (0, -0.62, 0.15), (0, -0.62, 0.08)]
    tube(green, pts, 0.016, 10)
    import bpy
    import bmesh
    # The RLM shade: a shallow cone with a rolled rim, white inside.
    bpy.ops.mesh.primitive_cone_add(vertices=32, radius1=0.18, radius2=0.04, depth=0.12, location=(0, -0.62, 0.02))
    o = bpy.context.active_object
    o["mat"] = green
    m = o.modifiers.new("thick", "SOLIDIFY"); m.thickness = 0.006
    cyl(white, (0, -0.62, -0.035), 0.17, 0.006, 32)
    cyl(green, (0, -0.62, -0.04), 0.185, 0.012, 32)
    cyl(green, (0, -0.62, 0.09), 0.04, 0.05, 16)
    import bpy as _b
    _b.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8, radius=0.045, location=(0, -0.62, -0.02))
    bulb = _b.context.active_object
    bulb["mat"] = lens


def bulkhead():
    """A cast oval bulkhead with its cage: over back doors and in passages."""
    iron = mat("cast_black", (0.03, 0.03, 0.03), 0.6, 0.5, 0.8)
    lens = mat("lens", (0.8, 0.78, 0.68), 0.25, 0.0, 0.3)
    import bpy
    bpy.ops.mesh.primitive_cylinder_add(vertices=32, radius=0.1, depth=0.07, location=(0, -0.035, 0), rotation=(R(90), 0, 0))
    o = bpy.context.active_object
    o.scale = (1.5, 1.0, 1.0)
    bpy.ops.object.transform_apply(scale=True)
    o["mat"] = iron
    bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=10, radius=0.085, location=(0, -0.075, 0))
    o = bpy.context.active_object
    o.scale = (1.5, 0.45, 1.0)
    bpy.ops.object.transform_apply(scale=True)
    o["mat"] = lens
    for x in (-0.07, 0.0, 0.07):
        pts = [(x, -0.035, -0.09), (x, -0.12, -0.05), (x, -0.13, 0.0), (x, -0.12, 0.05), (x, -0.035, 0.09)]
        tube(iron, pts, 0.006, 6)
    tube(iron, [(-0.13, -0.11, 0.0), (0.13, -0.11, 0.0)], 0.006, 6)


def jelly_jar():
    """A caged glass jar on a cast box: alleys, garages, porches."""
    iron = mat("cast_grey", (0.2, 0.2, 0.2), 0.55, 0.6, 0.8)
    lens = mat("lens", (0.82, 0.8, 0.7), 0.15, 0.0, 0.2)
    box(iron, (0, -0.03, 0), (0.11, 0.06, 0.11), 0.008)
    cyl(iron, (0, -0.06, -0.06), 0.05, 0.03, 16)
    cyl(lens, (0, -0.06, -0.14), 0.045, 0.13, 20)
    for a in range(4):
        aa = a * math.pi / 2
        tube(iron, [(0.05 * math.cos(aa), -0.06 + 0.05 * math.sin(aa), -0.075),
                    (0.055 * math.cos(aa), -0.06 + 0.055 * math.sin(aa), -0.2)], 0.004, 4)
    cyl(iron, (0, -0.06, -0.205), 0.055, 0.01, 16)
    cyl(iron, (0, -0.06, -0.14), 0.057, 0.008, 16)
    # Conduit up the wall from the box.
    tube(iron, [(0, -0.012, 0.05), (0, -0.012, 0.6)], 0.011, 8)


def sconce():
    """A black coach lantern beside a front door: four glass panes, a cap."""
    black = mat("lantern_black", (0.02, 0.02, 0.02), 0.45, 0.4, 0.6)
    lens = mat("lens", (0.86, 0.8, 0.62), 0.1, 0.0, 0.2)
    box(black, (0, -0.012, 0.0), (0.12, 0.024, 0.32), 0.006)
    tube(black, [(0, -0.02, -0.02), (0, -0.12, -0.02), (0, -0.16, 0.02)], 0.01, 8)
    c = (0, -0.18)
    box(lens, (c[0], c[1], -0.04), (0.13, 0.13, 0.2), 0.0)
    for x in (-0.068, 0.068):
        for y in (-0.068, 0.068):
            box(black, (c[0] + x, c[1] + y, -0.04), (0.014, 0.014, 0.21), 0.0)
    box(black, (c[0], c[1], -0.15), (0.15, 0.15, 0.025), 0.004)
    import bpy
    bpy.ops.mesh.primitive_cone_add(vertices=4, radius1=0.12, radius2=0.02, depth=0.08, location=(c[0], c[1], 0.1),
                                    rotation=(0, 0, R(45)))
    o = bpy.context.active_object
    o["mat"] = black
    cyl(black, (c[0], c[1], 0.15), 0.012, 0.04, 8)


def floodlight():
    """Twin LED floods on a bracket: loading docks, yards, car parks."""
    grey = mat("flood_grey", (0.12, 0.12, 0.12), 0.5, 0.6, 0.7)
    lens = mat("lens", (0.8, 0.8, 0.78), 0.15, 0.0, 0.2)
    box(grey, (0, -0.02, 0), (0.12, 0.04, 0.2), 0.006)
    box(grey, (0, -0.12, 0), (0.5, 0.03, 0.03), 0.004)
    for x in (-0.22, 0.22):
        tube(grey, [(0, -0.04, 0), (x * 0.6, -0.12, 0)], 0.012, 6)
        box(grey, (x, -0.2, -0.02), (0.24, 0.07, 0.18), 0.008, rot=(R(35), 0, 0))
        box(lens, (x, -0.245, -0.04), (0.2, 0.005, 0.14), 0.0, rot=(R(35), 0, 0))
        box(grey, (x, -0.165, 0.005), (0.2, 0.03, 0.14), 0.006, rot=(R(35), 0, 0))  # heat-sink back


PROPS = {
    "wall_pack": (wall_pack, 256),
    "gooseneck": (gooseneck, 256),
    "bulkhead": (bulkhead, 256),
    "jelly_jar": (jelly_jar, 256),
    "sconce": (sconce, 256),
    "floodlight": (floodlight, 256),
}

if __name__ == "__main__":
    pk.run(PROPS)
