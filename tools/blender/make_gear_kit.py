"""Builds Teo's equipment (game/src/gear) in Blender, headless, as one glTF kit.

    python tools/blender/make_gear_kit.py -- assets/models/gear          (the bpy wheel)
    blender -b -P tools/blender/make_gear_kit.py -- assets/models/gear   (or Blender itself)
    ... -- <out dir> --preview <png>   also renders a lineup of every item

Every tool is Redline's own design, modelled at its real size from bevelled
primitives, lathed profiles and swept tubes. No image textures (the engine's
texture library is nearly full): each part's colour, roughness and metalness
are its glTF material, and Cycles bakes ambient occlusion into a vertex colour
(COLOR_0) so crevices, knurling and seams still read. game/src/gear/GearProps.cpp
reads the file (material rules there).

Conventions (glTF / game): the grip (where the right palm closes) is the
origin; the tool points along +Z (Blender -Y), up is +Y (Blender +Z), +X is the
tool's left. Worn things (masks, headphones, goggles) use the point between
the eyes as the origin, facing +Z. One node per item, named as gear::GearInfo::node;
extra nodes `<item>.<part>` move on their own in game (the snap gun's trigger,
the cut-off wheel, the reel's spool, the drone's rotors).

Committed output: assets/models/gear/gear_kit.gltf + gear_kit.bin, so fresh
clones build without Blender.
"""
import math
import os
import sys

import bpy  # (first: the bpy wheel provides bmesh and mathutils)
import bmesh
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "gear_out"
PREVIEW = argv[argv.index("--preview") + 1] if "--preview" in argv else None
ONLY = set(a for a in argv[1:] if not a.startswith("--") and not a.endswith(".png"))
BAKE = "--nobake" not in argv

TAU = math.tau


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 48
    sc.view_settings.view_transform = "Standard"


# --- Materials ---------------------------------------------------------------
# kind: metal (Material::Metal, roughness kept), glass (lenses, screens behind glass),
# led (glows), anything else = a plain dielectric (plastic, rubber, nylon, cork...).
MATS = {}


def mat(name, color, rough=0.5, metal=0.0, emit=0.0):
    if name in MATS:
        return name
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    srgb = tuple(c for c in color) + (1.0,)
    lin = tuple(((c + 0.055) / 1.055) ** 2.4 if c > 0.04045 else c / 12.92 for c in color) + (1.0,)
    bsdf.inputs["Base Color"].default_value = lin
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if emit > 0:
        bsdf.inputs["Emission Color"].default_value = lin
        bsdf.inputs["Emission Strength"].default_value = emit
    MATS[name] = (srgb, rough, metal, emit)
    return name


# A palette: names say what the part is made of.
def palette():
    P = {}
    P["steel"] = mat("metal_steel", (0.62, 0.63, 0.65), 0.32, 1.0)
    P["darksteel"] = mat("metal_darksteel", (0.22, 0.22, 0.24), 0.45, 1.0)
    P["blued"] = mat("metal_blued", (0.12, 0.13, 0.16), 0.38, 1.0)
    P["chrome"] = mat("metal_chrome", (0.86, 0.86, 0.88), 0.12, 1.0)
    P["alu"] = mat("metal_alu", (0.72, 0.73, 0.75), 0.4, 1.0)
    P["brass"] = mat("metal_brass", (0.78, 0.62, 0.32), 0.35, 1.0)
    P["redbar"] = mat("paint_red_bar", (0.62, 0.06, 0.05), 0.42)
    P["black"] = mat("plastic_black", (0.035, 0.035, 0.04), 0.55)
    P["charcoal"] = mat("plastic_charcoal", (0.11, 0.11, 0.12), 0.6)
    P["grey"] = mat("plastic_grey", (0.36, 0.37, 0.39), 0.6)
    P["rubber"] = mat("rubber_black", (0.03, 0.03, 0.03), 0.85)
    P["red"] = mat("plastic_red", (0.72, 0.07, 0.05), 0.45)
    P["orange"] = mat("plastic_orange", (0.93, 0.38, 0.05), 0.5)
    P["yellow"] = mat("plastic_yellow", (0.95, 0.72, 0.08), 0.5)
    P["olive"] = mat("plastic_olive", (0.25, 0.27, 0.17), 0.7)
    P["green"] = mat("plastic_green", (0.06, 0.42, 0.2), 0.55)
    P["white"] = mat("plastic_white", (0.86, 0.86, 0.84), 0.4)
    P["nylon"] = mat("fabric_nylon_black", (0.04, 0.04, 0.045), 0.8)
    P["webbing"] = mat("fabric_webbing", (0.07, 0.07, 0.075), 0.9)
    P["knit"] = mat("fabric_knit_black", (0.025, 0.025, 0.028), 0.95)
    P["bandana"] = mat("fabric_bandana_red", (0.55, 0.06, 0.06), 0.9)
    P["cork"] = mat("cork", (0.66, 0.5, 0.33), 0.9)
    P["eva"] = mat("foam_eva", (0.05, 0.05, 0.05), 0.95)
    P["glass"] = mat("glass_lens", (0.05, 0.07, 0.09), 0.05)
    P["screen"] = mat("glass_screen", (0.02, 0.03, 0.035), 0.05)
    P["led"] = mat("led_white", (1.0, 0.97, 0.9), 0.2, 0.0, 8.0)
    P["ledred"] = mat("led_red", (1.0, 0.1, 0.06), 0.2, 0.0, 6.0)
    P["ledgreen"] = mat("led_green", (0.2, 1.0, 0.3), 0.2, 0.0, 6.0)
    P["lcd"] = mat("led_lcd", (0.45, 0.62, 0.52), 0.3, 0.0, 1.2)
    P["clown"] = mat("latex_clown", (0.93, 0.9, 0.84), 0.45)
    P["clownred"] = mat("latex_clown_red", (0.8, 0.05, 0.06), 0.4)
    P["clownhair"] = mat("latex_clown_hair", (0.12, 0.35, 0.85), 0.85)
    P["tank"] = mat("paint_tank_yellow", (0.92, 0.7, 0.08), 0.35)
    P["drab"] = mat("plastic_drab", (0.34, 0.31, 0.22), 0.7)
    P["leather"] = mat("leather_brown", (0.28, 0.15, 0.07), 0.6)
    P["rope"] = mat("rope_nylon", (0.12, 0.2, 0.35), 0.9)
    P["teal"] = mat("plastic_teal_rubber", (0.04, 0.3, 0.32), 0.7)
    P["abrasive"] = mat("abrasive_wheel", (0.18, 0.16, 0.14), 0.95)
    return P


P = {}

# --- Building blocks -----------------------------------------------------------


def _finish(o, m, bevel=0.0, segs=2, smooth=True, angle=35):
    o.data.materials.clear()
    o.data.materials.append(bpy.data.materials[m])
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL")
        b.width = bevel
        b.segments = segs
        b.limit_method = "ANGLE"
        b.harden_normals = False
    if smooth:
        for poly in o.data.polygons:
            poly.use_smooth = True
        mod = o.modifiers.new("smooth", "NODES") if False else None
        o["smooth_angle"] = angle
    return o


def _active():
    return bpy.context.active_object


def box(m, center, size, bevel=0.002, segs=2, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=center, rotation=rot)
    o = _active()
    o.scale = size
    bpy.ops.object.transform_apply(scale=True, rotation=False, location=False)
    return _finish(o, m, bevel, segs)


def cyl(m, center, r, depth, verts=32, rot=(0, 0, 0), bevel=0.0, segs=2):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=center, rotation=rot)
    return _finish(_active(), m, bevel, segs)


def along(axis):
    """Rotation that turns a Z-aligned primitive to lie along an axis letter."""
    return {"x": (0, math.pi / 2, 0), "y": (math.pi / 2, 0, 0), "z": (0, 0, 0)}[axis]


def sphere(m, center, r, scale=(1, 1, 1), segs=32, rings=16):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segs, ring_count=rings, radius=r, location=center)
    o = _active()
    o.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    return _finish(o, m)


def torus(m, center, R, r, rot=(0, 0, 0), major=48, minor=12):
    bpy.ops.mesh.primitive_torus_add(major_radius=R, minor_radius=r, major_segments=major, minor_segments=minor,
                                     location=center, rotation=rot)
    return _finish(_active(), m)


def lathe(m, profile, center=(0, 0, 0), axis="y", sign=-1, verts=40, cap=True):
    """Spins a profile [(radius, along), ...] around an axis (Blender y by default, `along`
    measured toward sign*axis), from the start to the end."""
    me = bpy.data.meshes.new("lathe")
    bm = bmesh.new()
    rings = []
    for (r, a) in profile:
        ring = []
        for i in range(verts):
            t = TAU * i / verts
            c, s = math.cos(t) * r, math.sin(t) * r
            if axis == "y":
                co = Vector((c, sign * a, s))
            elif axis == "x":
                co = Vector((sign * a, c, s))
            else:
                co = Vector((c, s, sign * a))
            ring.append(bm.verts.new(co + Vector(center)))
        rings.append(ring)
    for k in range(len(rings) - 1):
        a, b = rings[k], rings[k + 1]
        for i in range(verts):
            j = (i + 1) % verts
            try:
                bm.faces.new((a[i], a[j], b[j], b[i]))
            except ValueError:
                pass
    if cap:
        for ring, rev in ((rings[0], True), (rings[-1], False)):
            if ring[0].co != ring[1].co:
                try:
                    bm.faces.new(list(reversed(ring)) if rev else ring)
                except ValueError:
                    pass
    bm.normal_update()
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("lathe", me)
    bpy.context.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    return _finish(o, m)


def tube(m, points, r, res=3, verts=10, smooth_curve=False):
    curve = bpy.data.curves.new("tube", "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = r
    curve.bevel_resolution = res
    curve.use_fill_caps = True
    if smooth_curve:
        sp = curve.splines.new("BEZIER")
        sp.bezier_points.add(len(points) - 1)
        for p, co in zip(sp.bezier_points, points):
            p.co = co
            p.handle_left_type = p.handle_right_type = "AUTO"
        curve.resolution_u = 10
    else:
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
    o = _active()
    return _finish(o, m)


def ribbon(m, points, width, thick, up=(0, 0, 1)):
    """A flat strap/strip through points (slim jim, straps, zip ties): width across `up`."""
    curve = bpy.data.curves.new("rib", "CURVE")
    curve.dimensions = "3D"
    curve.extrude = width * 0.5
    curve.bevel_depth = 0.0
    sp = curve.splines.new("POLY")
    sp.points.add(len(points) - 1)
    for p, co in zip(sp.points, points):
        p.co = (*co, 1.0)
    o = bpy.data.objects.new("rib", curve)
    bpy.context.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    for s in bpy.context.selected_objects:
        s.select_set(False)
    o.select_set(True)
    bpy.ops.object.convert(target="MESH")
    o = _active()
    sol = o.modifiers.new("solid", "SOLIDIFY")
    sol.thickness = thick
    sol.offset = 0
    return _finish(o, m, smooth=False)


def knurl(m, center, r, length, axis="y", ridges=36, depth=0.0008):
    """A knurled grip band: a lathed cylinder with ridges running along it."""
    me = bpy.data.meshes.new("knurl")
    bm = bmesh.new()
    n = ridges * 2
    rings = []
    for a in (-length / 2, length / 2):
        ring = []
        for i in range(n):
            t = TAU * i / n
            rr = r + (depth if i % 2 == 0 else -depth)
            c, s = math.cos(t) * rr, math.sin(t) * rr
            co = Vector((c, a, s)) if axis == "y" else Vector((a, c, s)) if axis == "x" else Vector((c, s, a))
            ring.append(bm.verts.new(co + Vector(center)))
        rings.append(ring)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((rings[0][i], rings[0][j], rings[1][j], rings[1][i]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("knurl", me)
    bpy.context.collection.objects.link(o)
    return _finish(o, m, smooth=False)


def profile_extrude(m, pts, thick, center=(0, 0, 0), plane="yz", bevel=0.0015, segs=2):
    """A flat outline (2D points) extruded `thick` across the plane's normal, centred."""
    me = bpy.data.meshes.new("prof")
    bm = bmesh.new()
    def co(p, d):
        u, v = p
        if plane == "yz":
            return Vector((d, u, v))
        if plane == "xy":
            return Vector((u, v, d))
        return Vector((u, d, v))  # xz
    lo = [bm.verts.new(co(p, -thick / 2) + Vector(center)) for p in pts]
    hi = [bm.verts.new(co(p, thick / 2) + Vector(center)) for p in pts]
    bm.faces.new(lo)
    bm.faces.new(list(reversed(hi)))
    n = len(pts)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("prof", me)
    bpy.context.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    _finish(o, m, bevel, segs, smooth=False)
    return o


def arc(cx, cy, r, a0, a1, n=12):
    return [(cx + r * math.cos(a0 + (a1 - a0) * i / n), cy + r * math.sin(a0 + (a1 - a0) * i / n)) for i in range(n + 1)]


def head_shell(m, rx, ry, rz, front_cut=None, holes=(), center=(0, 0, 0), thick=0.004, back=True, z0=-1.0):
    """A shell round a head (masks, balaclava): an ellipsoid, optional face holes
    [(x, z, rx, rz)] on its front (-Y), cut below `z0` (fraction of rz)."""
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=32, radius=1.0, location=(0, 0, 0))
    o = _active()
    bm = bmesh.new()
    bm.from_mesh(o.data)
    kill = []
    for f in bm.faces:
        c = f.calc_center_median()
        x, y, z = c.x * rx, c.y * ry, c.z * rz
        if c.z < z0:
            kill.append(f)
            continue
        if not back and c.y > 0.25:
            kill.append(f)
            continue
        if front_cut is not None and c.y < 0 and front_cut(c):
            kill.append(f)
            continue
        for (hx, hz, hrx, hrz) in holes:
            if c.y < -0.2 and ((x - hx) / hrx) ** 2 + ((z - hz) / hrz) ** 2 < 1.0:
                kill.append(f)
                break
    bmesh.ops.delete(bm, geom=list(set(kill)), context="FACES")
    for v in bm.verts:
        v.co = Vector((v.co.x * rx, v.co.y * ry, v.co.z * rz)) + Vector(center)
    bm.to_mesh(o.data)
    bm.free()
    sol = o.modifiers.new("solid", "SOLIDIFY")
    sol.thickness = thick
    sol.offset = 1.0
    return _finish(o, m)


def join(objs, name):
    for s in bpy.context.selected_objects:
        s.select_set(False)
    objs = [o for o in objs if o is not None]
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    # Apply every modifier first (bevels, solidify).
    for o in objs:
        bpy.context.view_layer.objects.active = o
        for mod in list(o.modifiers):
            try:
                bpy.ops.object.modifier_apply(modifier=mod.name)
            except RuntimeError:
                o.modifiers.remove(mod)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    o = _active()
    o.name = name
    o.data.name = name
    # Smooth by angle so hard edges stay crisp.
    try:
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(38))
    except Exception:
        bpy.ops.object.shade_smooth()
    return o


ITEMS = []


def item(name):
    def wrap(fn):
        ITEMS.append((name, fn))
        return fn
    return wrap


# Blender frame for every tool: forward = -Y, up = +Z, left = +X; grip at the origin.

@item("binoculars")
def binoculars():
    # Hawkeye 10x42 LRF: two roof-prism barrels on a hinge, 150 mm long, armoured in rubber,
    # a laser rangefinder window between the objectives. The origin sits where the right hand
    # wraps the right barrel.
    parts = []
    for side in (+1, -1):
        x = side * 0.034
        # Rubber armour barrel (lathe, eyepiece end at +Y back toward the face).
        prof = [(0.0, -0.075), (0.0238, -0.075), (0.0262, -0.07), (0.0262, -0.02), (0.0245, 0.0), (0.0225, 0.035),
                (0.0225, 0.055), (0.0205, 0.06), (0.0, 0.06)]
        parts.append(lathe(P["rubber"], prof, center=(x, -0.012, 0), sign=-1))
        # Objective ring + glass (front, -Y).
        parts.append(lathe(P["black"], [(0.0215, 0.0), (0.0266, 0.0), (0.0266, 0.006), (0.0215, 0.006)],
                           center=(x, -0.012 - 0.081, 0), sign=1, cap=False))
        parts.append(cyl(P["glass"], (x, -0.012 - 0.078, 0), 0.0212, 0.002, rot=along("y")))
        # Twist-up eyecups (back).
        parts.append(lathe(P["rubber"], [(0.0, 0.0), (0.0165, 0.0), (0.0175, 0.012), (0.0172, 0.022), (0.0128, 0.023),
                                         (0.0122, 0.008), (0.0, 0.008)], center=(x, -0.012 + 0.06, 0), sign=-1))
        parts.append(cyl(P["glass"], (x, -0.012 + 0.069, 0), 0.0105, 0.001, rot=along("y")))
        # Thumb indents on the underside.
        parts.append(sphere(P["rubber"], (x, -0.012 + 0.005, -0.021), 0.009, scale=(1.0, 1.6, 0.5)))
    # Hinge bridge + focus wheel + rangefinder housing between the barrels.
    parts.append(box(P["charcoal"], (0, -0.012 - 0.005, 0.004), (0.03, 0.09, 0.022), bevel=0.004, segs=3))
    parts.append(knurl(P["rubber"], (0, -0.012 + 0.03, 0.017), 0.009, 0.016, axis="x", ridges=28))
    parts.append(cyl(P["glass"], (0, -0.012 - 0.051, 0.007), 0.0065, 0.002, rot=along("y")))  # laser window
    parts.append(box(P["black"], (0, -0.012 - 0.02, 0.0158), (0.012, 0.014, 0.003), bevel=0.0012))  # range button
    parts.append(cyl(P["alu"], (0.034, -0.012 + 0.045, 0.024), 0.003, 0.002))  # diopter dot
    o = join(parts, "binoculars")
    o.location = (-0.034, 0, 0)  # the right barrel (x = -0.034) sits on the grip
    bpy.ops.object.transform_apply(location=True)
    return [o]


@item("flashlight")
def flashlight():
    # Lumenator 1200: 145 mm aircraft aluminium, crenellated bezel, knurled body,
    # clicky tail cap, a pocket clip. The grip is mid-body; the beam leaves along -Y.
    parts = []
    prof = [(0.0, 0.07), (0.0118, 0.07), (0.0126, 0.064), (0.0126, 0.05), (0.0124, 0.0), (0.0124, -0.03),
            (0.0132, -0.036), (0.0172, -0.05), (0.0182, -0.065), (0.0182, -0.075), (0.0, -0.075)]
    parts.append(lathe(P["blued"], prof, center=(0, 0, 0), sign=1))
    parts.append(knurl(P["darksteel"], (0, 0.012, 0), 0.0129, 0.07, ridges=40, depth=0.0006))
    # Crenellated (strike) bezel.
    for i in range(6):
        t = TAU * i / 6
        parts.append(box(P["darksteel"], (math.cos(t) * 0.0175, -0.0778, math.sin(t) * 0.0175), (0.006, 0.006, 0.006),
                         bevel=0.0012, rot=(0, -t, 0)))
    parts.append(cyl(P["glass"], (0, -0.0752, 0), 0.0165, 0.0015, rot=along("y")))
    # Reflector cone behind the lens and the LED die.
    parts.append(lathe(P["chrome"], [(0.003, 0.0), (0.0158, 0.012)], center=(0, -0.061, 0), sign=-1, cap=False))
    parts.append(box(P["led"], (0, -0.0735, 0), (0.004, 0.0015, 0.004), bevel=0.0))
    # Tail cap switch (rubber boot).
    parts.append(lathe(P["rubber"], [(0.0, 0.0), (0.0085, 0.0), (0.0082, 0.004), (0.0, 0.0055)], center=(0, 0.07, 0),
                       sign=1))
    # Pocket clip.
    parts.append(ribbon(P["steel"], [(0, 0.062, 0.0138), (0, 0.06, 0.0148), (0, 0.0, 0.0148), (0, -0.004, 0.0142)],
                        0.007, 0.0012, up=(1, 0, 0)))
    o = join(parts, "flashlight")
    return [o]


@item("duffel")
def duffel():
    # Haulmark 90 L: 70 x 34 x 34 cm, heavy black nylon, U-zip with two pulls,
    # end pockets, webbing handles that wrap under the bag, a shoulder strap clipped
    # to D-rings. Origin = the handles' grip; the bag hangs below it, long axis along X.
    parts = []
    L, R = 0.70, 0.17
    prof = []
    for i in range(25):
        a = -L / 2 + L * i / 24
        k = abs(a) / (L / 2)
        r = R * (1.0 - 0.18 * k ** 6) * (0.985 + 0.015 * math.cos(a * 40))
        prof.append((r, a))
    prof = [(0.0, -L / 2 - 0.004)] + prof + [(0.0, L / 2 + 0.004)]
    body = lathe(P["nylon"], prof, center=(0, 0, -0.205), axis="x", sign=1, verts=48)
    parts.append(body)
    # Squash it so it sits a little flat (loaded bag), then the top zip track.
    body.scale = (1.0, 1.0, 0.92)
    parts.append(ribbon(P["black"], [(x, 0, -0.205 + R * 0.92 + 0.001) for x in (-0.3, -0.1, 0.1, 0.3)], 0.022, 0.003,
                        up=(0, 1, 0)))
    for x in (-0.02, 0.04):  # zip pulls
        parts.append(box(P["alu"], (x, 0.012, -0.205 + R * 0.92 + 0.005), (0.008, 0.018, 0.003), bevel=0.001))
    # End pockets.
    for s in (+1, -1):
        parts.append(box(P["nylon"], (s * (L / 2 - 0.005), 0, -0.21), (0.03, 0.2, 0.17), bevel=0.02, segs=3))
        parts.append(torus(P["steel"], (s * 0.27, 0, -0.205 + R * 0.6), 0.012, 0.0025, rot=(0, math.pi / 2, 0),
                           major=16, minor=6))  # D-ring
    # Webbing handles: wrap round the bag, loop up to the grip at the origin.
    for s in (+1, -1):
        pts = [(s * 0.12, 0.0, -0.205 - R * 0.95), (s * 0.12, -0.17, -0.205), (s * 0.12, -0.11, -0.205 + 0.15),
               (s * 0.06, -0.02, -0.012), (0.0, 0.0, 0.0)]
        pts2 = [(x, -y, z) for (x, y, z) in pts]
        parts.append(ribbon(P["webbing"], pts, 0.038, 0.003, up=(1, 0, 0)))
        parts.append(ribbon(P["webbing"], pts2, 0.038, 0.003, up=(1, 0, 0)))
    parts.append(cyl(P["webbing"], (0, 0, 0), 0.016, 0.12, rot=along("x"), verts=16))  # handle wrap
    o = join(parts, "duffel")
    return [o]


@item("headphones")
def headphones():
    # Boze QuietRiot over-ears. Origin = between the eyes (worn); band over the crown.
    parts = []
    for s in (+1, -1):
        x = s * 0.083
        cup = lathe(P["charcoal"], [(0.0, -0.012), (0.036, -0.012), (0.041, -0.004), (0.041, 0.006), (0.034, 0.016),
                                   (0.0, 0.018)], center=(x, 0.075, -0.03), axis="x", sign=s, verts=40)
        cup.scale = (1, 0.82, 1.18)
        parts.append(cup)
        pad = torus(P["leather"], (x - s * 0.014, 0.075, -0.03), 0.031, 0.011, rot=(0, math.pi / 2, 0), major=40)
        pad.scale = (1, 0.82, 1.18)
        parts.append(pad)
        parts.append(tube(P["alu"], [(x + s * 0.004, 0.075, 0.02), (x + s * 0.006, 0.075, 0.05)], 0.003))  # slider
        parts.append(cyl(P["alu"], (x + s * 0.022, 0.075, -0.03), 0.012, 0.002, rot=along("x")))  # badge
    pts = [(0.09 * math.cos(a), 0.075, 0.05 + 0.098 * math.sin(a)) for a in [math.pi * i / 16 for i in range(17)]]
    parts.append(ribbon(P["black"], pts, 0.028, 0.006, up=(0, 1, 0)))
    pts2 = [(0.084 * math.cos(a), 0.075, 0.05 + 0.092 * math.sin(a)) for a in [math.pi * (0.2 + 0.6 * i / 12) for i in range(13)]]
    parts.append(ribbon(P["leather"], pts2, 0.022, 0.006, up=(0, 1, 0)))  # cushion
    parts.append(box(P["ledgreen"], (0.106, 0.06, -0.045), (0.002, 0.003, 0.003), bevel=0.0))
    o = join(parts, "headphones")
    return [o]


@item("prybar")
def prybar():
    # Standoff 36" wrecking bar: 914 mm of 3/4" hex steel, painted red, a wide
    # chisel at the front, a goose-neck claw at the back. Grip a third of the way from the claw.
    parts = []
    hexbar = cyl(P["redbar"], (0, -0.2, 0), 0.0105, 0.62, verts=6, rot=along("y"), bevel=0.0015)
    parts.append(hexbar)
    # Chisel end: flattened taper with a slight bend.
    parts.append(profile_extrude(P["darksteel"], [(-0.51, -0.009), (-0.59, -0.004), (-0.6, 0.012), (-0.51, 0.011)],
                                 0.028, plane="yz"))
    # Goose neck: tube sweep, then the flattened claw.
    neck = [(0, 0.11, 0), (0, 0.17, 0.0), (0, 0.21, 0.03), (0, 0.22, 0.08), (0, 0.19, 0.115), (0, 0.15, 0.12)]
    parts.append(tube(P["redbar"], neck, 0.0105, smooth_curve=True))
    claw = profile_extrude(P["darksteel"], [(0.15, 0.108), (0.09, 0.115), (0.085, 0.13), (0.15, 0.134)], 0.03, plane="yz")
    parts.append(claw)
    parts.append(box(P["black"], (0, 0.115, 0.122), (0.005, 0.05, 0.03), bevel=0.0))  # nail slot shadow
    o = join(parts, "prybar")
    return [o]


@item("mask_balaclava")
def mask_balaclava():
    # A black knit ski balaclava: eye slot and mouth hole. Origin between the eyes.
    holes = [(0.0, 0.0, 0.052, 0.017), (0.0, -0.075, 0.022, 0.012)]
    o = head_shell(P["knit"], 0.083, 0.102, 0.125, holes=holes, center=(0, 0.075, -0.012), thick=0.004, z0=-0.95)
    # A rolled neck.
    t = torus(P["knit"], (0, 0.075, -0.13), 0.062, 0.012)
    t.scale = (1.0, 1.2, 1.0)
    return [join([o, t], "mask_balaclava")]


@item("mask_hockey")
def mask_hockey():
    # A goalie-style white face shell with breathing holes and straps.
    def front(c):
        return False
    holes = [(0.032, 0.0, 0.02, 0.014), (-0.032, 0.0, 0.02, 0.014)]
    for i in range(5):
        for j in range(3):
            holes.append((-0.04 + i * 0.02, -0.05 - j * 0.016, 0.0045, 0.0045))
    o = head_shell(P["white"], 0.08, 0.098, 0.115, holes=holes, center=(0, 0.082, -0.01), thick=0.004, back=False, z0=-0.82)
    straps = [ribbon(P["webbing"], [(s * 0.075, 0.06, z), (s * 0.085, 0.12, z), (s * 0.05, 0.17, z), (0, 0.18, z)], 0.012,
                     0.002, up=(0, 0, 1)) for s in (1, -1) for z in (0.03, -0.03)]
    return [join([o] + straps, "mask_hockey")]


@item("mask_bandana")
def mask_bandana():
    # A red bandana tied over the nose and mouth: a band of cloth across the lower face
    # from the bridge of the nose to under the chin, knotted at the back of the head.
    def keep_out(c):
        return False
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=32, radius=1.0, location=(0, 0, 0))
    o = _active()
    bm = bmesh.new()
    bm.from_mesh(o.data)
    kill = []
    for f in bm.faces:
        c = f.calc_center_median()
        # Front: from the nose (z -0.08) down past the chin, sagging to a point; back: a narrow band.
        front = c.y < 0.1
        lo = -0.95 + 0.25 * abs(c.x) if front else -0.55
        hi = -0.05 if front else -0.2
        if not (lo < c.z < hi):
            kill.append(f)
    bmesh.ops.delete(bm, geom=kill, context="FACES")
    for v in bm.verts:
        v.co = Vector((v.co.x * 0.088, v.co.y * 0.108, v.co.z * 0.125)) + Vector((0, 0.075, -0.012))
    bm.to_mesh(o.data)
    bm.free()
    sol = o.modifiers.new("solid", "SOLIDIFY")
    sol.thickness = 0.0025
    sol.offset = 1.0
    _finish(o, P["bandana"])
    knot = sphere(P["bandana"], (0, 0.185, -0.055), 0.014, scale=(1.4, 1, 1))
    tails = [ribbon(P["bandana"], [(s * 0.01, 0.19, -0.055), (s * 0.02, 0.2, -0.1), (s * 0.015, 0.205, -0.14)], 0.03,
                    0.002, up=(1, 0, 0)) for s in (1, -1)]
    return [join([o, knot] + tails, "mask_bandana")]


@item("mask_clown")
def mask_clown():
    # A full latex clown head: pale face, red nose and grin, blue frizz of hair.
    holes = [(0.032, 0.0, 0.014, 0.01), (-0.032, 0.0, 0.014, 0.01)]
    o = head_shell(P["clown"], 0.092, 0.11, 0.14, holes=holes, center=(0, 0.075, 0.0), thick=0.005, z0=-0.9)
    parts = [o, sphere(P["clownred"], (0, -0.04, -0.035), 0.017)]
    grin = [(x, -0.022 - 0.01 * (1 - (x / 0.05) ** 2), -0.075 + 0.025 * (x / 0.05) ** 2) for x in [-0.05 + i * 0.01 for i in range(11)]]
    parts.append(tube(P["clownred"], grin, 0.006))
    for s in (1, -1):
        for k in range(5):
            parts.append(sphere(P["clownhair"], (s * (0.085 + 0.01 * (k % 2)), 0.08 + 0.02 * (k - 2), 0.06 - 0.02 * abs(k - 2)),
                                0.035, segs=12, rings=8))
    return [join(parts, "mask_clown")]


@item("metaldetector")
def metaldetector():
    # Garrot DeepDiver: an S-shaft with arm cuff, a pistol grip under a sealed control
    # box (display, buttons), a 28 x 18 cm elliptical double-D coil on a yoke, the cable
    # spiralling down the shaft. Grip at the origin; the coil leads (-Y) and down.
    parts = []
    shaft_top = Vector((0, 0.16, 0.03))
    shaft_end = Vector((0, -0.92, -0.62))
    parts.append(tube(P["darksteel"], [shaft_top, (0, 0.02, 0.02), (0, -0.2, -0.08), shaft_end], 0.0125))
    # Arm cuff behind the grip.
    cuff = lathe(P["black"], [(0.04, 0.0), (0.045, 0.06)], center=(0, 0.2, 0.065), sign=1, cap=False, verts=24)
    cuff.scale = (1.0, 1.0, 0.75)
    parts.append(cuff)
    parts.append(tube(P["webbing"], [(0.045, 0.23, 0.07), (0, 0.23, 0.12), (-0.045, 0.23, 0.07)], 0.004))
    # Grip (rubber over-mould) and control box with LCD.
    parts.append(tube(P["rubber"], [(0, 0.01, -0.06), (0, -0.005, 0.01)], 0.017))
    parts.append(box(P["olive"], (0, -0.06, 0.035), (0.08, 0.14, 0.045), bevel=0.008, segs=3))
    parts.append(box(P["screen"], (0, -0.065, 0.0585), (0.055, 0.06, 0.002), bevel=0.0))
    parts.append(box(P["lcd"], (0, -0.065, 0.0596), (0.048, 0.05, 0.0004), bevel=0.0))
    for i in range(4):
        parts.append(cyl(P["black"], (-0.024 + i * 0.016, -0.115, 0.058), 0.0045, 0.004, verts=16))
    # Yoke + coil (elliptical, open centre like a DD).
    coil_c = shaft_end + Vector((0, -0.08, -0.1))
    ring = torus(P["black"], coil_c, 0.115, 0.012, major=48)
    ring.scale = (0.66, 1.0, 1.0)
    parts.append(ring)
    parts.append(box(P["olive"], coil_c + Vector((0, 0, -0.004)), (0.03, 0.2, 0.012), bevel=0.004))
    parts.append(box(P["olive"], coil_c + Vector((0, 0.0, 0.012)), (0.03, 0.05, 0.03), bevel=0.004))
    # Cable spiralling down the shaft.
    pts = []
    for i in range(40):
        t = i / 39
        p = Vector((0, 0.02, 0.0)).lerp(shaft_end, t)
        a = t * TAU * 5
        pts.append(p + Vector((math.cos(a) * 0.017, 0, math.sin(a) * 0.017)))
    pts.append(coil_c + Vector((0, 0.03, 0.02)))
    parts.append(tube(P["black"], pts, 0.0025, smooth_curve=True))
    o = join(parts, "metaldetector")
    return [o]


@item("slimjim")
def slimjim():
    # A 60 cm x 3 cm strip of spring steel, notched and hooked at the working end, a
    # taped handle at the other. Held by the handle, the strip points forward and down.
    parts = []
    outline = [(-0.02, -0.014), (-0.58, -0.014), (-0.6, -0.004), (-0.6, 0.012), (-0.585, 0.016), (-0.575, 0.004),
               (-0.555, 0.004), (-0.55, 0.016), (-0.5, 0.016), (-0.495, 0.006), (-0.48, 0.006), (-0.475, 0.016),
               (-0.02, 0.016), (0.08, 0.016), (0.09, 0.0), (0.08, -0.014)]
    parts.append(profile_extrude(P["steel"], outline, 0.0015, plane="yz", bevel=0.0))
    parts.append(box(P["black"], (0, 0.035, 0.001), (0.006, 0.11, 0.034), bevel=0.002))  # tape wrap
    o = join(parts, "slimjim")
    return [o]


@item("snapgun")
def snapgun():
    # Klikmaster SG-7: a brushed-alloy pistol frame with ribbed grip panels, a long
    # trigger lever, a brass tension thumbwheel on top, a knurled needle clamp and a
    # thin pick needle. The trigger is its own node so it can snap.
    parts = []
    frame = [(0.03, -0.075), (0.04, -0.07), (0.035, -0.02), (0.0, 0.015), (-0.055, 0.02), (-0.07, 0.012),
             (-0.07, -0.002), (-0.02, -0.005), (-0.005, -0.03), (0.005, -0.07), (0.01, -0.078)]
    parts.append(profile_extrude(P["alu"], frame, 0.018, plane="yz", bevel=0.002))
    for s in (1, -1):  # ribbed grip panels
        for k in range(6):
            parts.append(box(P["charcoal"], (s * 0.0095, 0.02 - 0.004 * k, -0.02 - 0.009 * k), (0.002, 0.028, 0.004),
                             bevel=0.0007, rot=(0.35, 0, 0)))
    parts.append(cyl(P["brass"], (0, -0.005, 0.024), 0.008, 0.006, rot=along("x"), bevel=0.0008))  # tension wheel
    parts.append(knurl(P["steel"], (0, -0.075, 0.006), 0.0055, 0.012, axis="y", ridges=18))  # needle clamp
    parts.append(box(P["steel"], (0, -0.122, 0.006), (0.0008, 0.085, 0.0025), bevel=0.0))  # needle
    parts.append(cyl(P["steel"], (0, 0.0, 0.0), 0.003, 0.022, rot=along("x")))  # pivot pin
    o = join(parts, "snapgun")
    trig = profile_extrude(P["darksteel"], [(-0.008, -0.004), (-0.02, -0.06), (-0.01, -0.075), (0.0, -0.068), (0.004, -0.006)],
                           0.008, plane="yz", bevel=0.0015)
    t = join([trig], "snapgun.trigger")
    return [o, t]


@item("cutoff")
def cutoff():
    # Milwaukeen Fuelish 3": an inline compact cut-off tool. Motor housing up front
    # under a 76 mm abrasive wheel at a right angle with its guard, a rubber-gripped
    # body with paddle trigger, the slide-on 12 V pack at the tail. The wheel is its own node.
    parts = []
    body = lathe(P["red"], [(0.0, -0.11), (0.021, -0.11), (0.024, -0.09), (0.023, -0.04), (0.019, 0.0), (0.019, 0.06),
                            (0.022, 0.08), (0.022, 0.095), (0.0, 0.095)], sign=-1, verts=36)
    body.scale = (1.0, 1.0, 1.12)
    parts.append(body)
    parts.append(knurl(P["rubber"], (0, 0.03, 0), 0.0205, 0.06, ridges=20, depth=0.0009))
    parts.append(box(P["black"], (0, 0.15, -0.004), (0.05, 0.11, 0.05), bevel=0.008, segs=3))  # battery
    parts.append(box(P["red"], (0, 0.1, -0.004), (0.046, 0.012, 0.048), bevel=0.003))
    parts.append(box(P["black"], (0, -0.005, -0.024), (0.014, 0.05, 0.01), bevel=0.003))  # paddle trigger
    parts.append(box(P["black"], (0, -0.062, -0.003), (0.04, 0.05, 0.042), bevel=0.01, segs=3))  # vents block
    for k in range(5):
        parts.append(box(P["charcoal"], (0.0205, -0.08 + 0.008 * k, 0.0), (0.002, 0.003, 0.026), bevel=0.0))
        parts.append(box(P["charcoal"], (-0.0205, -0.08 + 0.008 * k, 0.0), (0.002, 0.003, 0.026), bevel=0.0))
    # Gear head at the nose, spindle to the left (+X), guard over the back half of the wheel.
    parts.append(cyl(P["darksteel"], (0.012, -0.118, 0), 0.018, 0.034, rot=along("x"), bevel=0.003))
    guard = lathe(P["darksteel"], [(0.0, 0.0), (0.043, 0.0), (0.043, 0.012), (0.04, 0.014)], center=(0.03, -0.118, 0),
                  axis="x", sign=1, cap=False, verts=40)
    bm = bmesh.new()
    bm.from_mesh(guard.data)
    kill = [f for f in bm.faces if (f.calc_center_median().y < -0.118 + 0.005 and f.calc_center_median().z < 0.02)]
    bmesh.ops.delete(bm, geom=kill, context="FACES")
    bm.to_mesh(guard.data)
    bm.free()
    parts.append(guard)
    parts.append(box(P["led"], (0, -0.1, -0.022), (0.006, 0.004, 0.002), bevel=0.0))  # work light
    o = join(parts, "cutoff")
    wheel = [cyl(P["abrasive"], (0.036, 0, 0), 0.038, 0.0016, rot=along("x"), verts=48),
             cyl(P["steel"], (0.0375, 0, 0), 0.008, 0.002, rot=along("x"), verts=6)]
    w = join(wheel, "cutoff.wheel")
    w.location = (0, -0.118, 0)
    bpy.ops.object.transform_apply(location=False)
    return [o, w]


@item("keycloner")
def keycloner():
    # Kopykat Pro: a phone-sized black reader with a stubby antenna, a small colour
    # screen and a fob cradle. Origin mid-body; the antenna points forward.
    parts = [box(P["black"], (0, 0, 0), (0.06, 0.12, 0.022), bevel=0.006, segs=3),
             box(P["screen"], (0, 0.012, 0.0112), (0.046, 0.05, 0.001), bevel=0.0),
             box(P["lcd"], (0, 0.012, 0.0118), (0.04, 0.042, 0.0004), bevel=0.0),
             cyl(P["rubber"], (0.018, -0.075, 0.0), 0.005, 0.04, rot=along("y"), bevel=0.002),
             box(P["charcoal"], (0, -0.035, 0.0112), (0.03, 0.022, 0.003), bevel=0.003),
             box(P["ledred"], (-0.02, -0.05, 0.0112), (0.004, 0.004, 0.0015), bevel=0.0)]
    for i in range(3):
        parts.append(cyl(P["grey"], (-0.014 + i * 0.014, 0.048, 0.0115), 0.004, 0.002, verts=16))
    return [join(parts, "keycloner")]


@item("jammer")
def jammer():
    # A matt olive box with three stubby antennas, a toggle and a status LED.
    parts = [box(P["drab"], (0, 0, 0), (0.06, 0.09, 0.026), bevel=0.004, segs=3)]
    for i in range(3):
        parts.append(cyl(P["rubber"], (-0.02 + i * 0.02, -0.055, 0.0), 0.0045, 0.04, rot=along("y"), bevel=0.002))
    parts.append(cyl(P["steel"], (0.018, 0.04, 0.016), 0.002, 0.012))
    parts.append(box(P["ledred"], (-0.018, 0.035, 0.0132), (0.004, 0.004, 0.001), bevel=0.0))
    for k in range(4):
        parts.append(box(P["olive"], (0, 0.0 - 0.012 * k + 0.02, 0.0132), (0.05, 0.004, 0.001), bevel=0.0))
    return [join(parts, "jammer")]


@item("camera")
def camera():
    # Canin EOZ R: a mirrorless body, a deep right-hand grip, the viewfinder hump,
    # top dials, and a 24-105 mm zoom with ribbed zoom and focus rings and a hood.
    # Origin = the grip; the lens points forward (-Y).
    parts = []
    parts.append(box(P["black"], (0.045, 0.0, 0.0), (0.135, 0.045, 0.085), bevel=0.006, segs=3))
    parts.append(box(P["rubber"], (-0.008, -0.016, -0.004), (0.035, 0.035, 0.084), bevel=0.012, segs=4))  # grip
    parts.append(box(P["black"], (0.05, 0.005, 0.052), (0.05, 0.05, 0.03), bevel=0.008, segs=3))  # EVF hump
    parts.append(box(P["rubber"], (0.05, 0.034, 0.05), (0.03, 0.012, 0.022), bevel=0.005, segs=3))  # eyecup
    parts.append(box(P["screen"], (0.06, 0.0232, -0.005), (0.075, 0.002, 0.05), bevel=0.0))  # rear screen
    for x in (-0.005, 0.085):
        parts.append(cyl(P["charcoal"], (x, -0.002, 0.047), 0.011, 0.008, verts=24))  # dials
        parts.append(knurl(P["charcoal"], (x, -0.002, 0.047), 0.0112, 0.007, axis="z", ridges=24))
    parts.append(cyl(P["red"], (0.0, -0.03, 0.045), 0.0035, 0.004, verts=16))  # shutter
    lens = [(0.03, -0.0225), (0.033, -0.03), (0.036, -0.04), (0.038, -0.07), (0.039, -0.11), (0.041, -0.125),
            (0.04, -0.135), (0.0, -0.135)]
    parts.append(lathe(P["black"], [(0.0, -0.0225)] + lens, center=(0.05, 0, 0), sign=1))
    parts.append(knurl(P["rubber"], (0.05, -0.05, 0), 0.0385, 0.022, ridges=48))  # zoom ring
    parts.append(knurl(P["rubber"], (0.05, -0.1, 0), 0.0395, 0.012, ridges=48))  # focus ring
    parts.append(cyl(P["glass"], (0.05, -0.133, 0), 0.031, 0.003, rot=along("y")))
    parts.append(torus(P["red"], (0.05, -0.122, 0), 0.0405, 0.0007, rot=(math.pi / 2, 0, 0), major=48, minor=4))
    for x in (-0.02, 0.112):
        parts.append(torus(P["steel"], (x, 0.0, 0.036), 0.005, 0.0012, rot=(0, math.pi / 2, 0), major=12, minor=4))
    o = join(parts, "camera")
    return [o]


@item("fishingrod")
def fishingrod():
    # Shakesfear Ugly Stik: a 2.1 m two-piece spinning rod, clear-tipped, EVA and cork
    # handle, a 3000-size spinning reel under the rod, guides that shrink toward the tip.
    # Origin = the hand round the reel seat; the rod runs forward (-Y).
    parts = []
    L = 2.1
    parts.append(lathe(P["black"], [(0.0, 0.0), (0.0065, 0.0), (0.0045, L * 0.5), (0.0024, L * 0.85), (0.0015, L * 0.97),
                                    (0.0, L * 0.97)], center=(0, -0.25, 0), sign=-1, verts=12))
    parts.append(lathe(P["white"], [(0.0015, 0.0), (0.0011, 0.06), (0.0, 0.062)], center=(0, -0.25 - L * 0.97, 0), sign=-1,
                       verts=10))
    parts.append(lathe(P["eva"], [(0.0, 0.0), (0.012, 0.0), (0.014, 0.02), (0.012, 0.22), (0.0, 0.23)],
                       center=(0, 0.33, 0), sign=-1, verts=24))
    parts.append(lathe(P["cork"], [(0.0, 0.0), (0.011, 0.0), (0.012, 0.09), (0.0095, 0.13), (0.0, 0.13)],
                       center=(0, -0.08, 0), sign=-1, verts=24))
    parts.append(lathe(P["charcoal"], [(0.011, -0.08), (0.011, 0.1)], center=(0, 0, 0), sign=1, cap=False, verts=24))
    # Guides.
    for i, f in enumerate((0.18, 0.34, 0.48, 0.6, 0.71, 0.8, 0.88, 0.95)):
        y = -0.25 - L * f
        r = 0.016 * (1.0 - f * 0.75)
        parts.append(torus(P["chrome"], (0, y, -0.006 - r * 1.6), r, 0.0012, rot=(math.pi / 2, 0, 0), major=16, minor=4))
        parts.append(box(P["chrome"], (0, y, -0.004 - r * 0.7), (0.002, 0.004, r * 1.6), bevel=0.0))
    # Reel: foot, stem, body, rotor with bail, crank.
    parts.append(box(P["charcoal"], (0, 0.0, -0.016), (0.008, 0.05, 0.008), bevel=0.002))
    parts.append(box(P["charcoal"], (0, 0.0, -0.045), (0.01, 0.014, 0.05), bevel=0.003))
    parts.append(lathe(P["charcoal"], [(0.0, 0.0), (0.024, 0.0), (0.028, 0.02), (0.026, 0.04), (0.0, 0.045)],
                       center=(0, 0.02, -0.08), sign=-1, verts=32))
    parts.append(tube(P["chrome"], [(0.026, -0.03, -0.08), (0.02, -0.04, -0.06), (0, -0.045, -0.054), (-0.02, -0.04, -0.06),
                                    (-0.026, -0.03, -0.08)], 0.0012, smooth_curve=True))
    parts.append(tube(P["charcoal"], [(0.0, 0.02, -0.08), (0.04, 0.02, -0.08), (0.042, 0.02, -0.12)], 0.0025))
    parts.append(cyl(P["cork"], (0.05, 0.02, -0.12), 0.006, 0.02, rot=along("x")))
    o = join(parts, "fishingrod")
    spool = [lathe(P["alu"], [(0.0, 0.0), (0.022, 0.0), (0.02, 0.004), (0.016, 0.006), (0.016, 0.022), (0.021, 0.025),
                              (0.0, 0.026)], center=(0, -0.032, -0.08), sign=-1, verts=32),
             lathe(P["white"], [(0.0161, 0.007), (0.0185, 0.008), (0.0185, 0.02), (0.0161, 0.021)],
                   center=(0, -0.032, -0.08), sign=-1, cap=False, verts=32)]
    s = join(spool, "fishingrod.spool")
    return [o, s]


@item("lockpicks")
def lockpicks():
    # A short hook pick and an L tension wrench in the hand, the zip wallet folded behind.
    parts = [box(P["steel"], (0, -0.06, 0.004), (0.0007, 0.1, 0.0025), bevel=0.0),
             box(P["steel"], (0, -0.112, 0.0065), (0.0007, 0.004, 0.006), bevel=0.0),
             box(P["black"], (0, 0.0, 0.004), (0.004, 0.035, 0.01), bevel=0.002),
             box(P["steel"], (0.004, -0.04, -0.006), (0.0015, 0.08, 0.003), bevel=0.0),
             box(P["steel"], (0.004, -0.08, -0.012), (0.0015, 0.003, 0.014), bevel=0.0),
             box(P["leather"], (0.0, 0.05, 0.0), (0.012, 0.08, 0.045), bevel=0.004, segs=3)]
    return [join(parts, "lockpicks")]


@item("thermaldrill")
def thermaldrill():
    # A magnetic-base drill rig: base block, column, the drill head with a hot bit.
    parts = [box(P["yellow"], (0, 0, 0.03), (0.12, 0.18, 0.06), bevel=0.006, segs=3),
             cyl(P["steel"], (0, 0.06, 0.2), 0.018, 0.3),
             box(P["yellow"], (0, 0.0, 0.25), (0.11, 0.12, 0.14), bevel=0.01, segs=3),
             cyl(P["darksteel"], (0, -0.08, 0.22), 0.012, 0.06, rot=along("y")),
             cyl(P["led"], (0, -0.11, 0.22), 0.006, 0.01, rot=along("y")),
             cyl(P["black"], (0.07, 0.0, 0.25), 0.016, 0.08, rot=along("x"))]
    return [join(parts, "thermaldrill")]


@item("glasscutter")
def glasscutter():
    parts = [lathe(P["brass"], [(0.0, 0.0), (0.006, 0.0), (0.006, 0.11), (0.004, 0.13), (0.0, 0.13)], center=(0, 0.06, 0)),
             box(P["steel"], (0, -0.075, 0), (0.003, 0.02, 0.01), bevel=0.001),
             cyl(P["steel"], (0, -0.086, 0), 0.003, 0.002, rot=along("x")),
             lathe(P["grey"], [(0.0, 0.0), (0.04, 0.0), (0.042, 0.008), (0.012, 0.016), (0.0, 0.03)], center=(0.06, 0.0, -0.02),
                   axis="z", sign=1)]
    return [join(parts, "glasscutter")]


@item("zipties")
def zipties():
    parts = []
    for k in range(5):
        a = k * 0.25
        pts = [(0.03 * math.cos(t + a), 0.03 * math.sin(t + a) * 0.6 - 0.04, 0.0015 * k) for t in [TAU * i / 20 for i in range(21)]]
        parts.append(ribbon(P["black"], pts, 0.0045, 0.0012, up=(0, 0, 1)))
    return [join(parts, "zipties")]


@item("nightvision")
def nightvision():
    # Worn: twin tubes on a hinge mount above the eyes. Origin between the eyes.
    parts = []
    for s in (1, -1):
        parts.append(lathe(P["olive"], [(0.0, 0.0), (0.018, 0.0), (0.02, 0.01), (0.02, 0.07), (0.0, 0.07)],
                           center=(s * 0.032, -0.02, 0.0), sign=-1))
        parts.append(cyl(P["glass"], (s * 0.032, -0.091, 0.0), 0.016, 0.002, rot=along("y")))
        parts.append(cyl(P["ledgreen"], (s * 0.032, -0.019, 0.0), 0.012, 0.001, rot=along("y")))
    parts.append(box(P["black"], (0, -0.05, 0.03), (0.04, 0.04, 0.03), bevel=0.004))
    parts.append(box(P["black"], (0, -0.01, 0.09), (0.03, 0.03, 0.08), bevel=0.005))
    parts.append(ribbon(P["webbing"], [(0.09 * math.cos(a), 0.075 + 0.1 * math.sin(a), 0.09) for a in [math.pi * i / 12 for i in range(13)]],
                        0.02, 0.002, up=(0, 0, 1)))
    return [join(parts, "nightvision")]


@item("scanner")
def scanner():
    parts = [box(P["black"], (0, 0.02, 0), (0.06, 0.13, 0.03), bevel=0.006, segs=3),
             box(P["screen"], (0, -0.01, 0.0152), (0.044, 0.03, 0.001), bevel=0.0),
             box(P["lcd"], (0, -0.01, 0.0158), (0.04, 0.026, 0.0004), bevel=0.0),
             cyl(P["rubber"], (0.018, -0.12, 0.0), 0.004, 0.16, rot=along("y"), bevel=0.0015),
             cyl(P["grey"], (-0.018, -0.05, 0.0), 0.006, 0.008, rot=along("y"))]
    for i in range(12):
        parts.append(box(P["charcoal"], (-0.014 + (i % 3) * 0.014, 0.03 + (i // 3) * 0.012, 0.0152), (0.009, 0.007, 0.002),
                         bevel=0.001))
    return [join(parts, "scanner")]


@item("drone")
def drone():
    # A folding mini quad (about 250 g): body, four arms, motors; rotors are their own node.
    parts = [box(P["grey"], (0, 0, 0), (0.06, 0.13, 0.05), bevel=0.012, segs=3),
             sphere(P["black"], (0, -0.07, -0.012), 0.014),
             cyl(P["glass"], (0, -0.083, -0.012), 0.007, 0.002, rot=along("y"))]
    for sx in (1, -1):
        for sy in (1, -1):
            parts.append(box(P["grey"], (sx * 0.065, sy * 0.07, 0.006), (0.08, 0.014, 0.01), bevel=0.004,
                             rot=(0, 0, sx * sy * 0.6)))
            parts.append(cyl(P["charcoal"], (sx * 0.1, sy * 0.095, 0.015), 0.012, 0.016))
    o = join(parts, "drone")
    rotors = []
    for sx in (1, -1):
        for sy in (1, -1):
            rotors.append(box(P["black"], (sx * 0.1, sy * 0.095, 0.026), (0.13, 0.012, 0.0015), bevel=0.0005))
    return [o, join(rotors, "drone.rotors")]


@item("gpstracker")
def gpstracker():
    parts = [cyl(P["black"], (0, 0, 0), 0.028, 0.018, bevel=0.004, segs=3),
             cyl(P["darksteel"], (0, 0, -0.011), 0.024, 0.004),
             box(P["ledgreen"], (0.012, 0, 0.0092), (0.003, 0.003, 0.0006), bevel=0.0)]
    return [join(parts, "gpstracker")]


@item("laptop")
def laptop():
    # A rugged laptop held open on the left forearm: base and lid at ~110 degrees.
    parts = [box(P["drab"], (0, 0, 0), (0.33, 0.24, 0.03), bevel=0.01, segs=3),
             box(P["black"], (0, 0.01, 0.0152), (0.28, 0.12, 0.002), bevel=0.0),
             box(P["charcoal"], (0, 0.09, 0.0152), (0.08, 0.05, 0.001), bevel=0.0)]
    lid = box(P["drab"], (0, -0.12 - 0.0, 0.12), (0.33, 0.012, 0.24), bevel=0.008, rot=(-0.35, 0, 0))
    screen = box(P["screen"], (0, -0.113, 0.12), (0.29, 0.002, 0.19), bevel=0.0, rot=(-0.35, 0, 0))
    glow = box(P["lcd"], (0, -0.1123, 0.12), (0.27, 0.0006, 0.17), bevel=0.0, rot=(-0.35, 0, 0))
    o = join(parts + [lid, screen, glow], "laptop")
    return [o]


@item("grapple")
def grapple():
    parts = [cyl(P["darksteel"], (0, -0.08, 0), 0.01, 0.16, rot=along("y"), bevel=0.002)]
    for k in range(3):
        a = TAU * k / 3
        c, s = math.cos(a), math.sin(a)
        parts.append(tube(P["darksteel"], [(0, -0.15, 0), (c * 0.05, -0.17, s * 0.05), (c * 0.07, -0.13, s * 0.07)], 0.006,
                          smooth_curve=True))
    parts.append(torus(P["darksteel"], (0, 0.01, 0), 0.012, 0.004, rot=(0, 0, 0), major=16, minor=6))
    coil = []
    for i in range(160):
        t = i / 159
        a = t * TAU * 8
        coil.append((math.cos(a) * 0.1, 0.12 + 0.03 * math.sin(a * 0.5), -0.1 + math.sin(a) * 0.1 + t * 0.04))
    parts.append(tube(P["rope"], coil, 0.005, smooth_curve=False))
    return [join(parts, "grapple")]


@item("firstaid")
def firstaid():
    # Green pouch with a white cross (first aid, not the protected red-cross emblem).
    parts = [box(P["green"], (0, 0, 0), (0.18, 0.12, 0.07), bevel=0.02, segs=4),
             box(P["white"], (0, -0.0605, 0), (0.05, 0.002, 0.016), bevel=0.0),
             box(P["white"], (0, -0.0612, 0), (0.016, 0.002, 0.05), bevel=0.0),
             tube(P["webbing"], [(-0.06, 0, 0.035), (0, 0, 0.06), (0.06, 0, 0.035)], 0.006)]
    return [join(parts, "firstaid")]


@item("jerrycan")
def jerrycan():
    # A 20 L steel jerry can (345 x 165 x 470 mm), three handles, spout cap. Grip = the
    # middle handle; the can hangs below.
    parts = [box(P["red"], (0, 0, -0.26), (0.165, 0.345, 0.43), bevel=0.02, segs=3)]
    for s in (1, -1):
        parts.append(box(P["red"], (s * 0.083, 0, -0.26), (0.004, 0.25, 0.3), bevel=0.01))  # X stamping
    for y in (-0.06, 0.0, 0.06):
        parts.append(tube(P["red"], [(0, y, -0.045), (0, y, 0.0), (0, y + 0.0001, 0.005)], 0.009))
    parts.append(box(P["red"], (0, 0.0, -0.03), (0.04, 0.16, 0.012), bevel=0.003))
    parts.append(cyl(P["darksteel"], (0, -0.15, -0.035), 0.022, 0.03, rot=(0.6, 0, 0), bevel=0.003))
    return [join(parts, "jerrycan")]


@item("lighter")
def lighter():
    parts = [box(P["chrome"], (0, 0, 0), (0.038, 0.012, 0.04), bevel=0.003, segs=3),
             box(P["chrome"], (0, 0, 0.03), (0.038, 0.012, 0.016), bevel=0.003, segs=3),
             cyl(P["darksteel"], (0.006, 0, 0.026), 0.004, 0.008, rot=along("y"))]
    return [join(parts, "lighter")]


@item("boltcutters")
def boltcutters():
    # 24" bolt cutters: steel jaws, pivots, long arms with rubber grips (shown closed).
    parts = []
    for s in (1, -1):
        parts.append(tube(P["darksteel"], [(s * 0.008, 0.0, 0), (s * 0.018, -0.25, 0), (s * 0.012, -0.44, 0)], 0.008))
        parts.append(lathe(P["red"], [(0.0, 0.0), (0.014, 0.0), (0.015, 0.16), (0.0, 0.17)], center=(s * 0.008, 0.08, 0),
                           sign=-1, verts=20))
        parts.append(profile_extrude(P["darksteel"], [(-0.44, 0.0), (-0.52, s * 0.002), (-0.54, s * 0.012), (-0.47, s * 0.03)],
                                     0.012, plane="xy" if False else "yz", center=(0, 0, 0)))
    parts.append(box(P["darksteel"], (0, -0.46, 0), (0.06, 0.05, 0.018), bevel=0.004))
    for y in (-0.45, -0.48):
        parts.append(cyl(P["steel"], (0, y, 0), 0.005, 0.024))
    return [join(parts, "boltcutters")]


@item("scuba")
def scuba():
    # Worn on the back: an 11 L aluminium tank, BCD harness, first stage and hoses.
    # Origin = between the eyes; the tank sits on the back, below.
    parts = [lathe(P["tank"], [(0.0, 0.0), (0.06, 0.02), (0.091, 0.08), (0.091, 0.58), (0.085, 0.62), (0.0, 0.64)],
                   center=(0, 0.2, -0.75), axis="z", sign=1, verts=32),
             cyl(P["chrome"], (0, 0.2, -0.09), 0.018, 0.05),
             box(P["black"], (0, 0.15, -0.4), (0.3, 0.06, 0.5), bevel=0.02, segs=3)]
    parts.append(tube(P["black"], [(0.02, 0.2, -0.08), (0.12, 0.1, -0.04), (0.1, 0.0, -0.1), (0.04, -0.1, -0.08)], 0.008,
                      smooth_curve=True))
    mask = head_shell(P["black"], 0.07, 0.04, 0.045, center=(0, -0.05, 0.0), back=False, thick=0.006, z0=-1.0)
    lens = cyl(P["glass"], (0, -0.093, 0.0), 0.045, 0.002, rot=along("y"))
    lens.scale = (1.3, 1.0, 0.85)
    parts += [mask, lens]
    return [join(parts, "scuba")]


# --- Bake + export -------------------------------------------------------------

def bake_ao(objs):
    """Ambient occlusion into a vertex colour (COLOR_0) per object."""
    sc = bpy.context.scene
    sc.cycles.bake_type = "AO"
    sc.render.bake.target = "VERTEX_COLORS"
    sc.render.bake.margin = 0
    sc.world = bpy.data.worlds.new("w") if sc.world is None else sc.world
    for o in objs:
        for s in bpy.context.selected_objects:
            s.select_set(False)
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        if not o.data.color_attributes:
            o.data.color_attributes.new("ao", "BYTE_COLOR", "CORNER")
        o.data.color_attributes.active_color = o.data.color_attributes[0]
        try:
            bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
        except RuntimeError as e:
            print("bake failed for", o.name, e)


def main():
    global P
    reset()
    P = palette()
    built = []
    for name, fn in ITEMS:
        if ONLY and name not in ONLY:
            continue
        objs = fn()
        for o in objs:
            # Subdivide nothing; weld coincident points so normals are smooth.
            for s in bpy.context.selected_objects:
                s.select_set(False)
        built += objs
        tris = sum(len(p.vertices) - 2 for o in objs for p in o.data.polygons)
        print(f"{name}: {len(objs)} node(s), {tris} triangles")
    # Bake AO with every item alone (the others hidden), so items don't shade each other.
    if BAKE:
        for o in built:
            for other in built:
                other.hide_render = other is not o and not (other.name.split(".")[0] == o.name.split(".")[0])
            bake_ao([o])
        for o in built:
            o.hide_render = False
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, "gear_kit.gltf")
    for s in bpy.context.selected_objects:
        s.select_set(False)
    for o in built:
        o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", use_selection=True, export_apply=True,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=False,
                              export_materials="EXPORT", export_image_format="NONE", export_texcoords=False,
                              export_normals=True, export_yup=True)
    print("wrote", path)
    if PREVIEW:
        render_preview(built)


def render_preview(built):
    """One studio shot per item (camera fitted to it), tiled into a contact sheet."""
    groups = {}
    for o in built:
        groups.setdefault(o.name.split(".")[0], []).append(o)
    sc = bpy.context.scene
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = 60
    key = bpy.data.objects.new("key", bpy.data.lights.new("key", "AREA"))
    fill = bpy.data.objects.new("fill", bpy.data.lights.new("fill", "AREA"))
    for L in (key, fill):
        sc.collection.objects.link(L)
    if sc.world is None:
        sc.world = bpy.data.worlds.new("studio")
    w = sc.world
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.4, 0.45, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    sc.render.resolution_x = sc.render.resolution_y = 420
    sc.cycles.samples = 24
    tiles = []
    base = os.path.splitext(PREVIEW)[0]
    for n, objs in groups.items():
        for o in built:
            o.hide_render = o not in objs
        lo = Vector((1e9, 1e9, 1e9))
        hi = -lo
        for o in objs:
            for c in o.bound_box:
                wc = o.matrix_world @ Vector(c)
                lo = Vector(map(min, lo, wc))
                hi = Vector(map(max, hi, wc))
        mid = (lo + hi) / 2
        size = max((hi - lo).length, 0.05)
        d = Vector((0.75, -1.0, 0.55)).normalized()
        cam.location = mid + d * size * 1.25
        cam.rotation_euler = (mid - cam.location).to_track_quat("-Z", "Y").to_euler()
        cam.data.clip_start = size * 0.01
        for L, off, e in ((key, Vector((-1.0, -1.2, 1.4)), 60), (fill, Vector((1.4, 0.2, 0.4)), 25)):
            L.location = mid + off * size * 1.5
            L.rotation_euler = (mid - L.location).to_track_quat("-Z", "Y").to_euler()
            L.data.size = size * 1.5
            L.data.energy = e * size * size * 4
        path = f"{base}_{n}.png"
        sc.render.filepath = path
        bpy.ops.render.render(write_still=True)
        tiles.append((n, path))
    print("tiles", len(tiles))


main()
