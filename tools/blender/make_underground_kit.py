"""Builds the cellars' and bunkers' props (game/src/underground) in Blender, headless, as one glTF kit.

    python tools/blender/make_underground_kit.py -- assets/models/underground          (the bpy wheel)
    blender -b -P tools/blender/make_underground_kit.py -- assets/models/underground   (or Blender itself)
    ... -- <out dir> --preview <png>   also renders one studio shot per item

Our own designs at real sizes, after photographs of the real things (references in
docs/wiki/Underground.md): the 17.5-gallon steel shelter water drums and sealed cracker tins
stocked in 1960s public fallout shelters, a nailed ration crate, a medical carton, #10 cans,
quart canning jars, a cold-blast tubular kerosene lantern, a 1960s standby diesel set, a
fallout shelter sign and a steel door. Markings and names are Kaskaw's own. No image textures:
each part's colour, roughness and metalness are its glTF material (rules in
game/src/gear/GearProps.cpp: "metal" = Metal, "led" = glowing) and Cycles bakes ambient
occlusion into a vertex colour. Glass is drawn opaque: a jar's colour is what's inside it.

Committed output: assets/models/underground/underground_kit.gltf + .bin, so fresh clones
build without Blender. With --kit city, the city cellars' kit instead (city_kit.gltf: kegs, a
sectional boiler, a cash register, an upright piano, bottles), for Kelly's Tap and its speakeasy.
"""
import math
import os
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "underground_out"
PREVIEW = argv[argv.index("--preview") + 1] if "--preview" in argv else None
KIT = argv[argv.index("--kit") + 1] if "--kit" in argv else "underground"
ONLY = set(a for a in argv[1:] if not a.startswith("--") and not a.endswith(".png") and a != KIT)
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


def item(name, kit="underground"):
    def wrap(fn):
        ITEMS.append((name, fn, kit))
        return fn
    return wrap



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




# --- Underground palette --------------------------------------------------------
def palette():
    P = {}
    P["drum"] = mat("paint_drum_khaki", (0.50, 0.46, 0.32), 0.55)
    P["drumworn"] = mat("metal_drum_worn", (0.42, 0.40, 0.36), 0.5, 1.0)
    P["stencil"] = mat("paint_stencil_black", (0.04, 0.04, 0.04), 0.7)
    P["stencilw"] = mat("paint_stencil_white", (0.82, 0.80, 0.72), 0.7)
    P["tin"] = mat("metal_tinplate", (0.70, 0.70, 0.68), 0.32, 1.0)
    P["tindull"] = mat("metal_tin_dull", (0.55, 0.55, 0.52), 0.5, 1.0)
    P["tinolive"] = mat("paint_tin_olive", (0.30, 0.32, 0.22), 0.55)
    P["wood"] = mat("wood_crate", (0.46, 0.36, 0.24), 0.8)
    P["wooddark"] = mat("wood_crate_dark", (0.33, 0.25, 0.16), 0.85)
    P["rope"] = mat("rope_hemp", (0.55, 0.47, 0.32), 0.95)
    P["kraft"] = mat("card_kraft", (0.55, 0.43, 0.29), 0.9)
    P["tape"] = mat("tape_kraft", (0.62, 0.50, 0.33), 0.6)
    P["labelred"] = mat("paper_label_red", (0.62, 0.14, 0.09), 0.75)
    P["labelgreen"] = mat("paper_label_green", (0.25, 0.40, 0.20), 0.75)
    P["labelcream"] = mat("paper_label_cream", (0.84, 0.80, 0.66), 0.75)
    P["labelblue"] = mat("paper_label_blue", (0.20, 0.30, 0.50), 0.75)
    P["jarglass"] = mat("jarglass_clear", (0.40, 0.46, 0.43), 0.04)
    P["lid"] = mat("metal_lid_gold", (0.74, 0.62, 0.36), 0.35, 1.0)
    P["zinc"] = mat("metal_zinc", (0.64, 0.64, 0.62), 0.45, 1.0)
    for k, c in {"tomato": (0.60, 0.12, 0.07), "peach": (0.86, 0.52, 0.16), "bean": (0.34, 0.46, 0.17),
                 "pickle": (0.44, 0.47, 0.20), "jam": (0.36, 0.05, 0.11), "corn": (0.86, 0.70, 0.22),
                 "beet": (0.38, 0.04, 0.12), "pear": (0.80, 0.74, 0.48)}.items():
        P["fill_" + k] = mat("food_" + k, c, 0.3)
    P["lanternred"] = mat("paint_lantern_red", (0.55, 0.07, 0.05), 0.4)
    P["wire"] = mat("metal_wire", (0.30, 0.30, 0.30), 0.5, 1.0)
    P["globe"] = mat("jarglass_globe", (0.86, 0.84, 0.76), 0.05)
    P["globelit"] = mat("led_globe_lit", (1.0, 0.72, 0.38), 0.2, 0.0, 5.0)
    P["flame"] = mat("led_flame", (1.0, 0.62, 0.22), 0.2, 0.0, 9.0)
    P["wick"] = mat("cloth_wick", (0.12, 0.10, 0.08), 0.9)
    P["olive"] = mat("paint_genset_olive", (0.24, 0.29, 0.19), 0.5)
    P["olivedark"] = mat("paint_genset_olive_dark", (0.17, 0.21, 0.14), 0.55)
    P["black"] = mat("paint_black", (0.035, 0.035, 0.035), 0.6)
    P["rubber"] = mat("rubber_black", (0.03, 0.03, 0.03), 0.85)
    P["steel"] = mat("metal_steel", (0.58, 0.59, 0.60), 0.35, 1.0)
    P["darksteel"] = mat("metal_darksteel", (0.22, 0.22, 0.23), 0.5, 1.0)
    P["chrome"] = mat("metal_chrome", (0.84, 0.84, 0.86), 0.15, 1.0)
    P["rust"] = mat("metal_rusty", (0.33, 0.20, 0.13), 0.8, 1.0)
    P["dial"] = mat("enamel_dial_white", (0.90, 0.89, 0.84), 0.3)
    P["red"] = mat("paint_red", (0.62, 0.07, 0.05), 0.45)
    P["yellow"] = mat("paint_sign_yellow", (0.95, 0.74, 0.08), 0.45)
    P["copper"] = mat("metal_copper", (0.72, 0.42, 0.25), 0.4, 1.0)
    P["doorgrey"] = mat("paint_door_grey", (0.17, 0.20, 0.17), 0.55)
    P["batt"] = mat("plastic_battery", (0.08, 0.08, 0.09), 0.5)
    # The city cellars' kit.
    P["oak"] = mat("wood_keg_oak", (0.40, 0.27, 0.16), 0.75)
    P["oakend"] = mat("wood_keg_end", (0.36, 0.24, 0.14), 0.8)
    P["stavegap"] = mat("wood_stave_gap", (0.16, 0.10, 0.06), 0.9)
    P["hoop"] = mat("metal_hoop_iron", (0.20, 0.19, 0.18), 0.6, 1.0)
    P["castiron"] = mat("metal_cast_iron", (0.16, 0.16, 0.16), 0.7, 1.0)
    P["castdark"] = mat("paint_stove_black", (0.07, 0.07, 0.07), 0.55)
    P["brass"] = mat("metal_brass", (0.78, 0.60, 0.30), 0.3, 1.0)
    P["nickel"] = mat("metal_nickel", (0.78, 0.77, 0.74), 0.25, 1.0)
    P["ivory"] = mat("key_ivory", (0.88, 0.85, 0.76), 0.35)
    P["ebony"] = mat("key_ebony", (0.04, 0.035, 0.03), 0.3)
    P["mahogany"] = mat("wood_mahogany", (0.26, 0.11, 0.07), 0.35)
    P["felt"] = mat("cloth_felt_red", (0.45, 0.06, 0.06), 0.95)
    P["amber"] = mat("glass_amber", (0.42, 0.20, 0.06), 0.08)
    P["darkamber"] = mat("glass_dark_amber", (0.20, 0.08, 0.03), 0.08)
    P["flint"] = mat("glass_flint", (0.62, 0.66, 0.62), 0.05)
    P["bgreen"] = mat("glass_bottle_green", (0.10, 0.24, 0.12), 0.08)
    P["aqua"] = mat("glass_aqua", (0.42, 0.58, 0.54), 0.06)
    P["cork"] = mat("cork", (0.55, 0.42, 0.28), 0.9)
    P["foilred"] = mat("foil_red", (0.55, 0.08, 0.06), 0.35, 1.0)
    P["foilgold"] = mat("foil_gold", (0.72, 0.58, 0.28), 0.3, 1.0)
    P["glasscase"] = mat("glass_case_window", (0.30, 0.33, 0.33), 0.05)
    return P


def text(m, s, size, center, rot=(math.pi / 2, 0, 0), depth=0.0006, align="CENTER", bold=0.0):
    """Flat lettering (Blender's own built-in font) as a thin mesh; faces -Y by default."""
    curve = bpy.data.curves.new("txt", "FONT")
    curve.body = s
    curve.size = size
    curve.extrude = depth
    curve.offset = 0.0  # (emboldening the outlines folds the small letters over themselves)
    curve.resolution_u = 3
    curve.align_x = align
    curve.align_y = "CENTER"
    o = bpy.data.objects.new("txt", curve)
    bpy.context.collection.objects.link(o)
    o.location = center
    o.rotation_euler = rot
    for s_ in bpy.context.selected_objects:
        s_.select_set(False)
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.convert(target="MESH")
    o = _active()
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    return _finish(o, m, smooth=False)


def wrap_onto(o, target, offset=0.0006):
    """Sticks a label onto a curved surface (shrinkwrap, then applied by join())."""
    sw = o.modifiers.new("wrap", "SHRINKWRAP")
    sw.target = target
    sw.wrap_method = "PROJECT"
    sw.use_project_y = True
    sw.use_negative_direction = True
    sw.use_positive_direction = True
    sw.offset = offset
    return o


def subdivide_for_wrap(o, cuts=6):
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(o.data)
    bm.free()
    return o


# Frame: up = +Z, the prop's front (labels, dials) looks along -Y (the game's +z), origin on the floor
# at the middle of its footprint.

def drum_shell(r, h, hoops=(0.33, 0.67), m="drum"):
    prof = [(0.0, 0.0), (r - 0.01, 0.0), (r + 0.004, 0.004), (r + 0.004, 0.014), (r, 0.018)]
    for f in hoops:
        z = h * f
        prof += [(r, z - 0.016), (r + 0.007, z - 0.008), (r + 0.007, z + 0.008), (r, z + 0.016)]
    prof += [(r, h - 0.02), (r + 0.006, h - 0.014), (r + 0.006, h - 0.002), (r - 0.006, h), (r - 0.012, h - 0.008), (0.0, h - 0.008)]
    return lathe(P[m], prof, axis="z", sign=1, verts=48)


@item("water_drum")
def water_drum():
    """A 17.5-gallon steel shelter water drum (Cold War civil defence pattern, our own markings):
    rolling hoops, a lever-lock lid with two bungs, stencilled front."""
    r, h = 0.19, 0.58
    body = drum_shell(r, h)
    parts = [body]
    parts.append(torus(P["drum"], (0, 0, h - 0.004), r - 0.002, 0.007, major=48, minor=8))  # the lid's locking ring
    parts.append(box(P["drum"], (r - 0.01, 0, h - 0.004), (0.06, 0.03, 0.018), bevel=0.003))  # the ring's lever
    for (x, y, rr) in ((0.09, 0.05, 0.03), (-0.1, -0.06, 0.016)):
        parts.append(cyl(P["tindull"], (x, y, h - 0.004), rr, 0.012, verts=6, bevel=0.002))
        parts.append(cyl(P["tindull"], (x, y, h - 0.01), rr * 1.3, 0.006, verts=24))
    # Stencilled lettering on the front, wrapped round the drum.
    lines = [("KASKAW CIVIL DEFENSE", 0.019, 0.43), ("DRINKING WATER", 0.032, 0.30), ("17 1/2 GAL", 0.024, 0.24),
             ("REPLACE EVERY 5 YEARS", 0.014, 0.12)]
    for (s, size, z) in lines:
        t = text(P["stencil"], s, size, (0, -r - 0.02, z), bold=0.02)
        subdivide_for_wrap(t)
        wrap_onto(t, body, 0.0008)
        parts.append(t)
    return [join(parts, "water_drum")]


@item("cracker_tin")
def cracker_tin():
    """A round sealed tin of shelter crackers: ribbed sides, rolled seams, a key-strip lid."""
    r, h = 0.15, 0.36
    prof = [(0.0, 0.0), (r - 0.004, 0.0), (r + 0.003, 0.004), (r + 0.003, 0.012), (r, 0.015)]
    for k in range(1, 7):
        z = 0.03 + k * (h - 0.06) / 7.0
        prof += [(r, z - 0.006), (r - 0.004, z - 0.002), (r - 0.004, z + 0.002), (r, z + 0.006)]
    prof += [(r, h - 0.015), (r + 0.003, h - 0.012), (r + 0.003, h - 0.003), (r - 0.006, h), (0.0, h - 0.005)]
    body = lathe(P["tinolive"], prof, axis="z", sign=1, verts=40)
    parts = [body]
    parts.append(torus(P["tindull"], (0, 0, h - 0.02), r + 0.001, 0.0035, major=40, minor=6))  # tear strip
    parts.append(box(P["tindull"], (r + 0.004, 0, h - 0.02), (0.012, 0.03, 0.01), bevel=0.002))
    for (s, size, z) in (("SURVIVAL CRACKERS", 0.019, 0.24), ("10,000 CAL", 0.017, 0.19), ("PACKED 1962", 0.013, 0.14)):
        t = text(P["stencil"], s, size, (0, -r - 0.02, z), bold=0.015)
        subdivide_for_wrap(t)
        wrap_onto(t, body, 0.0008)
        parts.append(t)
    return [join(parts, "cracker_tin")]


@item("ration_crate")
def ration_crate():
    """A nailed pine crate of tinned rations: slat sides, corner cleats, a battened lid, rope beckets."""
    L, W, H = 0.62, 0.40, 0.34
    parts = []
    gap = 0.006
    n = 3
    ph = (H - 0.04 - gap * (n - 1)) / n
    for k in range(n):
        z = 0.02 + ph / 2 + k * (ph + gap)
        for sy in (-1, 1):
            parts.append(box(P["wood"], (0, sy * (W / 2 - 0.008), z), (L - 0.03, 0.016, ph), bevel=0.003))
        for sx in (-1, 1):
            parts.append(box(P["wood"], (sx * (L / 2 - 0.008), 0, z), (0.016, W - 0.03, ph), bevel=0.003))
    parts.append(box(P["wooddark"], (0, 0, 0.012), (L - 0.03, W - 0.03, 0.02), bevel=0.002))
    # The lid: three boards and two cleats across them.
    for k in range(3):
        y = -W / 2 + 0.015 + (W - 0.03) * (k + 0.5) / 3
        parts.append(box(P["wood"], (0, y, H - 0.01), (L - 0.01, (W - 0.03) / 3 - 0.006, 0.018), bevel=0.003))
    for sx in (-1, 1):
        parts.append(box(P["wooddark"], (sx * (L / 2 - 0.06), 0, H + 0.008), (0.06, W - 0.02, 0.018), bevel=0.003))
    # Corner cleats.
    for sx in (-1, 1):
        for sy in (-1, 1):
            parts.append(box(P["wooddark"], (sx * (L / 2 - 0.012), sy * (W / 2 + 0.004), H / 2), (0.05, 0.012, H - 0.01), bevel=0.003))
    # Rope beckets at the ends.
    for sx in (-1, 1):
        parts.append(tube(P["rope"], [(sx * (L / 2 + 0.002), -0.07, H * 0.62), (sx * (L / 2 + 0.03), -0.05, H * 0.55),
                                      (sx * (L / 2 + 0.035), 0.0, H * 0.53), (sx * (L / 2 + 0.03), 0.05, H * 0.55),
                                      (sx * (L / 2 + 0.002), 0.07, H * 0.62)], 0.007, smooth_curve=True))
    # Nail heads along the slats.
    for k in range(n):
        z = 0.02 + ph / 2 + k * (ph + gap)
        for sx in (-1, 1):
            parts.append(cyl(P["darksteel"], (sx * (L / 2 - 0.04), -W / 2 - 0.0005, z), 0.004, 0.002, verts=6, rot=along("y")))
    for (s, size, z) in (("EMERGENCY RATIONS", 0.034, 0.17), ("24 CANS  -  SHELTER STORES", 0.02, 0.068)):
        parts.append(text(P["stencil"], s, size, (0, -W / 2 - 0.0012, z), bold=0.02))
    return [join(parts, "ration_crate")]


@item("med_carton")
def med_carton():
    """A corrugated carton of shelter medical supplies, taped shut (no red cross: it's protected)."""
    L, W, H = 0.46, 0.31, 0.30
    parts = [box(P["kraft"], (0, 0, H / 2), (L, W, H), bevel=0.006, segs=2)]
    parts.append(box(P["kraft"], (0, 0, H - 0.0005), (L - 0.01, 0.004, 0.002), bevel=0.0))  # the flaps' seam
    parts.append(box(P["tape"], (0, 0, H + 0.0008), (L + 0.004, 0.06, 0.0015), bevel=0.0))
    for sx in (-1, 1):
        parts.append(box(P["tape"], (sx * (L / 2 + 0.0008), 0, H - 0.04), (0.0015, 0.06, 0.08), bevel=0.0))
    parts.append(box(P["labelblue"], (0, -W / 2 - 0.0008, H * 0.52), (L * 0.8, 0.0015, 0.05), bevel=0.0))
    for (s, size, z) in (("MEDICAL KIT", 0.04, 0.2), ("SHELTER SUPPLY  -  50 PERSONS", 0.016, 0.098)):
        parts.append(text(P["stencil"], s, size, (0, -W / 2 - 0.002, z), bold=0.02))
    parts.append(text(P["stencilw"], "KEEP DRY", 0.02, (0, -W / 2 - 0.0025, H * 0.52), bold=0.02))
    return [join(parts, "med_carton")]


def can(name, label, words, r=0.0785, h=0.178):
    prof = [(0.0, 0.003), (r - 0.006, 0.003), (r - 0.002, 0.0), (r + 0.002, 0.003), (r + 0.002, 0.01), (r, 0.012)]
    for z in (0.03, 0.148):
        prof += [(r, z - 0.004), (r - 0.002, z), (r, z + 0.004)]
    prof += [(r, h - 0.012), (r + 0.002, h - 0.01), (r + 0.002, h - 0.003), (r - 0.002, h), (r - 0.006, h - 0.004), (0.0, h - 0.004)]
    body = lathe(P["tin"], prof, axis="z", sign=1, verts=32)
    lab = lathe(P[label], [(r + 0.0008, 0.036), (r + 0.0008, 0.142)], axis="z", sign=1, verts=32, cap=False)
    parts = [body, lab]
    t = text(P["stencil"] if label == "labelcream" else P["stencilw"], words, 0.0125, (0, -r - 0.02, 0.09), bold=0.02)
    subdivide_for_wrap(t)
    wrap_onto(t, lab, 0.0006)
    parts.append(t)
    return [join(parts, name)]


@item("can_tomato")
def can_tomato():
    return can("can_tomato", "labelred", "TOMATOES")


@item("can_beans")
def can_beans():
    return can("can_beans", "labelgreen", "GREEN BEANS")


@item("can_milk")
def can_milk():
    return can("can_milk", "labelcream", "DRY MILK")


@item("can_meat")
def can_meat():
    return can("can_meat", "labelblue", "BEEF STEW")


def jar(name, fill, level):
    """A quart canning jar: clear glass (its colour is what's in it), the headspace,
    a two-piece lid (ring band and flat)."""
    r = 0.0455
    # The contents, seen through the glass, shape the body; the glass above them is pale.
    body = [(0.0, 0.0), (r - 0.006, 0.0), (r - 0.001, 0.003), (r, 0.01), (r, level)]
    contents = lathe(P["fill_" + fill], body + [(0.0, level)], axis="z", sign=1, verts=20)
    glass = [(r, level), (r, 0.122), (r - 0.004, 0.138), (0.040, 0.148), (0.0385, 0.152)]
    glass_part = lathe(P["jarglass"], glass, axis="z", sign=1, verts=20, cap=False)
    # A meniscus/top of the contents.
    top = lathe(P["fill_" + fill], [(0.0, level - 0.002), (r - 0.001, level)], axis="z", sign=1, verts=20, cap=False)
    band = lathe(P["lid"], [(0.0395, 0.150), (0.0405, 0.151), (0.0405, 0.166), (0.038, 0.168), (0.033, 0.168)], axis="z",
                 sign=1, verts=20, cap=False)
    flat = cyl(P["lid"], (0, 0, 0.1665), 0.033, 0.003, verts=20)
    # Embossed ribs on the glass (the maker's panels).
    return [join([contents, glass_part, top, band, flat], name)]


for _n, _f, _lv in (("tomato", "tomato", 0.11), ("peach", "peach", 0.115), ("bean", "bean", 0.118),
                    ("pickle", "pickle", 0.112), ("jam", "jam", 0.12), ("corn", "corn", 0.116),
                    ("beet", "beet", 0.11), ("pear", "pear", 0.114)):
    def _mk(n=_n, f=_f, lv=_lv):
        return jar("jar_" + n, f, lv)
    ITEMS.append(("jar_" + _n, _mk, "underground"))


@item("lantern")
def lantern():
    """A cold-blast tubular kerosene lantern (the farm kind): fount, two side tubes up to the
    top's air chamber, a wire guard round the globe, the bail. Globe and flame are their own nodes
    (lantern.globe, lantern.globe_lit, lantern.flame) so the game can light it."""
    parts = []
    # The fount: a squat drum with a rolled base, the filler cap and the wick raiser.
    parts.append(lathe(P["lanternred"], [(0.0, 0.0), (0.072, 0.0), (0.078, 0.006), (0.078, 0.04), (0.07, 0.058), (0.05, 0.066),
                                         (0.0, 0.066)], axis="z", sign=1, verts=32))
    parts.append(cyl(P["zinc"], (0.055, 0.0, 0.064), 0.012, 0.012, verts=12))
    parts.append(cyl(P["zinc"], (0.0, -0.05, 0.08), 0.009, 0.006, verts=12, rot=along("y")))
    # The burner and its deflector.
    parts.append(lathe(P["zinc"], [(0.03, 0.066), (0.03, 0.08), (0.04, 0.09), (0.036, 0.094)], axis="z", sign=1, verts=24, cap=False))
    parts.append(box(P["wick"], (0, 0, 0.094), (0.018, 0.003, 0.008), bevel=0.0))
    # Side tubes from the fount up to the top's air chamber.
    for sx in (-1, 1):
        parts.append(tube(P["lanternred"], [(sx * 0.066, 0, 0.05), (sx * 0.072, 0, 0.12), (sx * 0.072, 0, 0.24),
                                            (sx * 0.05, 0, 0.275)], 0.008, smooth_curve=True))
    # The top: an air chamber, a vented cap.
    parts.append(lathe(P["lanternred"], [(0.0, 0.25), (0.052, 0.25), (0.06, 0.262), (0.055, 0.28), (0.03, 0.292), (0.0, 0.292)],
                       axis="z", sign=1, verts=28))
    parts.append(lathe(P["zinc"], [(0.022, 0.292), (0.022, 0.302), (0.03, 0.305), (0.0, 0.312)], axis="z", sign=1, verts=16))
    # The globe holder ring and the guard: three rings and four uprights.
    for z, rr in ((0.098, 0.05), (0.17, 0.055), (0.235, 0.046)):
        parts.append(torus(P["wire"], (0, 0, z), rr, 0.0018, major=32, minor=5))
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        pts = [(math.cos(a) * 0.05, math.sin(a) * 0.05, 0.098), (math.cos(a) * 0.056, math.sin(a) * 0.056, 0.17),
               (math.cos(a) * 0.046, math.sin(a) * 0.046, 0.235)]
        parts.append(tube(P["wire"], pts, 0.0018, verts=5, smooth_curve=True))
    # The bail: a wire arc over the top with a rolled grip.
    pts = [(-0.072, 0, 0.24)] + [(-0.075 * math.cos(t), 0, 0.30 + 0.07 * math.sin(t)) for t in [i * math.pi / 10 for i in range(1, 10)]] + [(0.072, 0, 0.24)]
    parts.append(tube(P["wire"], pts, 0.0022, verts=6, smooth_curve=True))
    parts.append(cyl(P["zinc"], (0, 0, 0.371), 0.007, 0.05, verts=10, rot=along("x")))
    out = [join(parts, "lantern")]
    globe = [(0.03, 0.095), (0.045, 0.11), (0.052, 0.15), (0.05, 0.19), (0.04, 0.23), (0.034, 0.248)]
    out.append(join([lathe(P["globe"], globe, axis="z", sign=1, verts=24, cap=False)], "lantern.globe"))
    out.append(join([lathe(P["globelit"], [(r + 0.0006, z) for (r, z) in globe], axis="z", sign=1, verts=24, cap=False)],
                    "lantern.globe_lit"))
    out.append(join([sphere(P["flame"], (0, 0, 0.112), 0.011, scale=(1.0, 0.5, 1.9), segs=10, rings=6)], "lantern.flame"))
    return out


@item("weather_radio")
def weather_radio():
    """A battery portable radio of the early 1960s (our own design): leatherette case, a chrome
    grille, the tuning dial with its stations, two knobs, a fold-down handle and a whip aerial.
    0.28 x 0.10 x 0.18 m, front toward -Y."""
    W, D, H = 0.28, 0.10, 0.18
    parts = [box(P["batt"], (0, 0, H / 2), (W, D, H), bevel=0.012, segs=3)]
    parts.append(box(P["labelcream"], (0, -D / 2 - 0.001, H / 2), (W - 0.02, 0.003, H - 0.02), bevel=0.004))
    # The grille: horizontal chrome bars over the speaker, left side.
    for k in range(9):
        parts.append(box(P["chrome"], (-0.045, -D / 2 - 0.004, 0.035 + k * 0.012), (0.15, 0.003, 0.004), bevel=0.0))
    # The dial: a window with numbers and a red needle, right side.
    parts.append(box(P["dial"], (0.075, -D / 2 - 0.004, 0.12), (0.09, 0.003, 0.05), bevel=0.002))
    for k in range(7):
        parts.append(box(P["stencil"], (0.038 + k * 0.012, -D / 2 - 0.0058, 0.128), (0.001, 0.001, 0.012), bevel=0.0))
    parts.append(text(P["stencil"], "55  70  90  110  140  160", 0.0065, (0.075, -D / 2 - 0.006, 0.108), bold=0.0))
    parts.append(box(P["red"], (0.07, -D / 2 - 0.0062, 0.12), (0.0015, 0.001, 0.04), bevel=0.0))
    for x in (0.05, 0.1):
        parts.append(cyl(P["chrome"], (x, -D / 2 - 0.008, 0.05), 0.014, 0.012, verts=20, rot=along("y")))
        parts.append(cyl(P["batt"], (x, -D / 2 - 0.0145, 0.05), 0.01, 0.002, verts=16, rot=along("y")))
    parts.append(text(P["stencil"], "STORMCALL", 0.012, (-0.045, -D / 2 - 0.006, 0.152), bold=0.0))
    # The handle, folded up, and the aerial.
    parts.append(tube(P["chrome"], [(-0.1, 0, H), (-0.1, 0, H + 0.04), (0.1, 0, H + 0.04), (0.1, 0, H)], 0.004, verts=6))
    parts.append(tube(P["chrome"], [(0.125, 0.03, H), (0.13, 0.04, H + 0.35)], 0.0025, verts=6))
    parts.append(sphere(P["chrome"], (0.13, 0.04, H + 0.352), 0.004, segs=8, rings=4))
    return [join(parts, "weather_radio")]


@item("genset")
def genset():
    """A 1960s standby diesel set on its skid (our own design on the model of the era's 4-cylinder
    sets): radiator with a guard and a pusher fan, the engine, a round generator end with its
    louvred bell, the control panel with gauges, belts, hoses, the battery and its cables.
    Length along X (radiator at -X), front (panel) toward -Y. Exhaust outlet top at (0.05, 0.3, 1.18)."""
    parts = []
    # Skid: two channels and cross members on four isolators.
    for sy in (-1, 1):
        parts.append(box(P["black"], (0, sy * 0.38, 0.075), (2.5, 0.08, 0.15), bevel=0.004))
        parts.append(box(P["black"], (0, sy * 0.34, 0.145), (2.5, 0.16, 0.012), bevel=0.002))
        for x in (-1.0, 1.0):
            parts.append(cyl(P["rubber"], (x, sy * 0.38, 0.165), 0.05, 0.03, verts=16))
            parts.append(cyl(P["darksteel"], (x, sy * 0.38, 0.185), 0.03, 0.012, verts=6))
    for x in (-1.1, 0.0, 1.1):
        parts.append(box(P["black"], (x, 0, 0.12), (0.08, 0.7, 0.06), bevel=0.003))
    # Engine: sump, block, head, rocker cover.
    parts.append(box(P["olivedark"], (-0.25, 0, 0.32), (1.0, 0.42, 0.22), bevel=0.02))
    parts.append(box(P["olive"], (-0.25, 0, 0.62), (1.05, 0.5, 0.4), bevel=0.03, segs=3))
    parts.append(box(P["olive"], (-0.25, 0, 0.88), (0.98, 0.44, 0.12), bevel=0.02))
    parts.append(box(P["olivedark"], (-0.25, 0.02, 0.985), (0.92, 0.32, 0.09), bevel=0.035, segs=4))
    for k in range(5):
        parts.append(cyl(P["chrome"], (-0.65 + k * 0.2, 0.02, 1.035), 0.012, 0.012, verts=8))
    # Water jackets' freeze plugs on the front side.
    for k in range(4):
        parts.append(cyl(P["steel"], (-0.62 + k * 0.25, -0.252, 0.6), 0.02, 0.006, verts=16, rot=along("y")))
    # Intake manifold (back) and exhaust manifold (front, rusty) with its outlet riser.
    parts.append(box(P["olivedark"], (-0.25, 0.27, 0.78), (0.85, 0.06, 0.08), bevel=0.02))
    for k in range(4):
        x = -0.6 + k * 0.23
        parts.append(tube(P["rust"], [(x, -0.25, 0.8), (x, -0.3, 0.8), (x, -0.32, 0.86)], 0.025, verts=10))
    parts.append(tube(P["rust"], [(-0.62, -0.33, 0.87), (0.05, -0.33, 0.87)], 0.04, verts=14))
    parts.append(tube(P["rust"], [(0.05, -0.33, 0.87), (0.05, -0.33, 1.0), (0.05, -0.3, 1.18)], 0.05, verts=14, smooth_curve=True))
    parts.append(torus(P["darksteel"], (0.05, -0.3, 1.16), 0.055, 0.008, major=24, minor=6))
    # Injection pump, injector lines, fuel and oil filters (back side).
    parts.append(box(P["darksteel"], (-0.2, 0.32, 0.5), (0.36, 0.12, 0.16), bevel=0.02))
    for k in range(4):
        x = -0.6 + k * 0.23
        parts.append(tube(P["steel"], [(-0.32 + k * 0.08, 0.32, 0.58), (x, 0.31, 0.75), (x, 0.2, 0.96)], 0.004, verts=6, smooth_curve=True))
    parts.append(cyl(P["steel"], (0.15, 0.34, 0.45), 0.045, 0.16, verts=20))
    parts.append(cyl(P["red"], (0.15, 0.34, 0.54), 0.03, 0.02, verts=12))
    parts.append(cyl(P["olivedark"], (-0.55, 0.3, 0.38), 0.05, 0.14, verts=20))
    # The oil-bath air cleaner on top.
    parts.append(lathe(P["olive"], [(0.0, 1.03), (0.11, 1.03), (0.12, 1.06), (0.12, 1.2), (0.1, 1.23), (0.0, 1.24)], center=(-0.2, 0.22, 0),
                       axis="z", sign=1, verts=28))
    parts.append(cyl(P["chrome"], (-0.2, 0.22, 1.25), 0.02, 0.03, verts=8))
    parts.append(tube(P["olivedark"], [(-0.2, 0.22, 1.05), (-0.2, 0.28, 0.85)], 0.04, verts=12))
    # Radiator: tanks, core (fins as thin slats), filler cap, guard of bars, fan and shroud.
    rx = -1.12
    parts.append(box(P["black"], (rx, 0, 0.27), (0.12, 0.7, 0.08), bevel=0.01))
    parts.append(box(P["black"], (rx, 0, 1.08), (0.12, 0.7, 0.1), bevel=0.012))
    parts.append(box(P["darksteel"], (rx, 0, 0.67), (0.08, 0.66, 0.72), bevel=0.0))
    for k in range(34):
        parts.append(box(P["black"], (rx - 0.045, -0.32 + k * 0.0194, 0.67), (0.012, 0.004, 0.72), bevel=0.0))
    for sy in (-1, 1):
        parts.append(box(P["black"], (rx, sy * 0.36, 0.67), (0.12, 0.03, 0.9), bevel=0.006))
    parts.append(cyl(P["chrome"], (rx, 0.15, 1.15), 0.035, 0.03, verts=16))
    for k in range(9):  # the guard: horizontal bars across the front
        parts.append(tube(P["steel"], [(rx - 0.09, -0.34, 0.33 + k * 0.085), (rx - 0.09, 0.34, 0.33 + k * 0.085)], 0.005, verts=6))
    for y in (-0.22, 0.0, 0.22):
        parts.append(tube(P["steel"], [(rx - 0.085, y, 0.3), (rx - 0.085, y, 1.03)], 0.006, verts=6))
    parts.append(lathe(P["black"], [(0.3, 0.0), (0.32, 0.02), (0.32, 0.12), (0.28, 0.16)], center=(rx + 0.06, 0, 0.67), axis="x", sign=1,
                       verts=32, cap=False))
    for k in range(6):
        a = k * TAU / 6
        parts.append(box(P["olivedark"], (rx + 0.15, math.cos(a) * 0.14, 0.67 + math.sin(a) * 0.14), (0.02, 0.09, 0.2),
                         rot=(a, 0.3, 0), bevel=0.004))
    parts.append(cyl(P["darksteel"], (rx + 0.17, 0, 0.67), 0.06, 0.04, verts=16, rot=along("x")))
    # Pulleys and the V-belts: crank, fan, charging dynamo.
    px = -0.8
    crank, fan, dyn = (px, -0.0, 0.36), (px, 0.0, 0.67), (px, -0.22, 0.78)
    for c, rr in ((crank, 0.1), (fan, 0.08), (dyn, 0.05)):
        parts.append(cyl(P["darksteel"], c, rr, 0.03, verts=28, rot=along("x")))
    belt = []
    for (a, b) in ((crank, fan), (fan, dyn), (dyn, crank)):
        belt += [a, b]
    parts.append(tube(P["rubber"], [(px - 0.0, crank[1] + 0.1, crank[2]), (px, fan[1] + 0.08, fan[2]), (px, fan[1], fan[2] + 0.08),
                                    (px, dyn[1] - 0.02, dyn[2] + 0.05), (px, dyn[1] - 0.05, dyn[2]), (px, crank[1] - 0.1, crank[2]),
                                    (px, crank[1], crank[2] - 0.1), (px, crank[1] + 0.1, crank[2])], 0.008, verts=6, smooth_curve=True))
    parts.append(cyl(P["olive"], (px + 0.12, dyn[1], dyn[2]), 0.075, 0.24, verts=24, rot=along("x")))  # the dynamo
    # Radiator hoses (upper from the thermostat housing, lower to the water pump).
    parts.append(tube(P["rubber"], [(-0.75, 0.05, 0.96), (-0.88, 0.05, 1.02), (-1.02, 0.08, 1.06)], 0.025, verts=12, smooth_curve=True))
    parts.append(tube(P["rubber"], [(-0.78, 0.12, 0.45), (-0.9, 0.18, 0.36), (-1.04, 0.2, 0.3)], 0.025, verts=12, smooth_curve=True))
    for (x, y, z) in ((-0.76, 0.05, 0.96), (-1.0, 0.08, 1.06), (-0.79, 0.12, 0.45), (-1.02, 0.2, 0.3)):
        parts.append(torus(P["steel"], (x, y, z), 0.028, 0.004, rot=(0, math.pi / 2, 0), major=16, minor=4))
    # Flywheel housing and the round generator end with its louvred bell and terminal box.
    parts.append(lathe(P["olivedark"], [(0.0, 0.27), (0.36, 0.27), (0.38, 0.36), (0.33, 0.44)], center=(0, 0, 0.6), axis="x", sign=1,
                       verts=40))
    parts.append(lathe(P["olive"], [(0.0, 0.44), (0.31, 0.44), (0.33, 0.47), (0.33, 0.98), (0.31, 1.02), (0.28, 1.12), (0.0, 1.14)],
                       center=(0, 0, 0.6), axis="x", sign=1, verts=48))
    for k in range(16):
        a = k * TAU / 16
        parts.append(box(P["black"], (1.07, math.cos(a) * 0.24, 0.6 + math.sin(a) * 0.24), (0.06, 0.012, 0.07), rot=(a, 0, 0), bevel=0.0))
    for k in range(4):
        parts.append(box(P["black"], (0.72 + k * 0.08, -0.333, 0.6), (0.03, 0.004, 0.3), bevel=0.0))
    parts.append(torus(P["darksteel"], (0.73, 0, 0.94), 0.04, 0.01, rot=(math.pi / 2, 0, 0), major=16, minor=6))  # lifting eye
    parts.append(box(P["olivedark"], (0.75, 0, 0.98), (0.3, 0.3, 0.14), bevel=0.015))
    # The control panel: on the terminal box, gauges facing the front.
    panel_c = (0.75, -0.02, 1.25)
    parts.append(box(P["olive"], panel_c, (0.46, 0.12, 0.38), bevel=0.012))
    parts.append(box(P["black"], (0.75, -0.081, 1.25), (0.42, 0.004, 0.34), bevel=0.0))
    gauges = [((0.62, 1.34), 0.055, "VOLTS"), ((0.75, 1.34), 0.055, "AMPS"), ((0.88, 1.34), 0.055, "CYCLES")]
    for (gx, gz), gr, label in gauges:
        parts.append(cyl(P["chrome"], (gx, -0.088, gz), gr + 0.008, 0.01, verts=32, rot=along("y")))
        parts.append(cyl(P["dial"], (gx, -0.094, gz), gr, 0.003, verts=32, rot=along("y")))
        for t in range(11):
            a = math.radians(-135 + 27 * t)
            rr0, rr1 = gr * (0.72 if t % 5 == 0 else 0.8), gr * 0.9
            parts.append(box(P["stencil"], (gx + math.sin(a) * (rr0 + rr1) / 2, -0.0965, gz + math.cos(a) * (rr0 + rr1) / 2),
                             (0.0022, 0.0008, rr1 - rr0), rot=(0, a, 0), bevel=0.0))
        parts.append(box(P["red"], (gx + 0.012, -0.0975, gz + 0.012), (0.002, 0.0008, gr * 0.85), rot=(0, math.radians(40), 0), bevel=0.0))
        parts.append(cyl(P["stencil"], (gx, -0.098, gz), 0.005, 0.002, verts=10, rot=along("y")))
        parts.append(text(P["stencil"], label, 0.011, (gx, -0.0975, gz - gr * 0.45), bold=0.01))
    # Hour meter, run/stop switch, start button, a brass name plate.
    parts.append(box(P["stencil"], (0.62, -0.09, 1.18), (0.07, 0.012, 0.03), bevel=0.003))
    parts.append(box(P["dial"], (0.62, -0.097, 1.18), (0.05, 0.002, 0.016), bevel=0.0))
    parts.append(text(P["stencil"], "0 4 1 2 7", 0.011, (0.62, -0.099, 1.18), bold=0.01))
    parts.append(cyl(P["chrome"], (0.75, -0.09, 1.17), 0.02, 0.015, verts=16, rot=along("y")))
    parts.append(box(P["chrome"], (0.75, -0.105, 1.18), (0.008, 0.03, 0.006), rot=(0.4, 0, 0), bevel=0.002))
    parts.append(text(P["dial"], "RUN   STOP", 0.009, (0.75, -0.0975, 1.135), bold=0.01))
    parts.append(cyl(P["red"], (0.88, -0.092, 1.17), 0.018, 0.02, verts=16, rot=along("y")))
    parts.append(text(P["dial"], "START", 0.009, (0.88, -0.0975, 1.14), bold=0.01))
    parts.append(box(P["chrome"], (0.75, -0.084, 1.4), (0.2, 0.002, 0.03), bevel=0.0))
    parts.append(text(P["stencil"], "HALLOWAY HILL  30 KW", 0.01, (0.75, -0.0865, 1.4), bold=0.01))
    # Engine gauges (oil pressure, water temperature) on a small plate by the head.
    for k, label in enumerate(("OIL", "WATER")):
        gx = -0.45 + k * 0.13
        parts.append(cyl(P["chrome"], (gx, -0.27, 0.9), 0.035, 0.01, verts=24, rot=along("y")))
        parts.append(cyl(P["dial"], (gx, -0.276, 0.9), 0.029, 0.003, verts=24, rot=along("y")))
        parts.append(box(P["stencil"], (gx + 0.006, -0.279, 0.904), (0.0018, 0.0008, 0.024), rot=(0, math.radians(-30 + 60 * k), 0), bevel=0.0))
        parts.append(text(P["stencil"], label, 0.007, (gx, -0.2795, 0.888), bold=0.01))
    parts.append(box(P["olivedark"], (-0.39, -0.262, 0.9), (0.3, 0.01, 0.1), bevel=0.003))
    # The battery on the skid, its cables to the starter and the frame.
    parts.append(box(P["batt"], (0.3, -0.3, 0.27), (0.3, 0.18, 0.22), bevel=0.01))
    for k in range(6):
        parts.append(cyl(P["batt"], (0.18 + k * 0.045, -0.3, 0.385), 0.012, 0.012, verts=10))
    parts.append(cyl(P["copper"], (0.17, -0.34, 0.39), 0.012, 0.02, verts=10))
    parts.append(cyl(P["darksteel"], (0.43, -0.34, 0.39), 0.012, 0.02, verts=10))
    parts.append(tube(P["red"], [(0.17, -0.34, 0.4), (0.1, -0.36, 0.48), (-0.05, -0.3, 0.45), (-0.1, -0.26, 0.4)], 0.009, verts=8,
                      smooth_curve=True))
    parts.append(tube(P["black"], [(0.43, -0.34, 0.4), (0.5, -0.36, 0.36), (0.55, -0.36, 0.2), (0.6, -0.34, 0.16)], 0.009, verts=8,
                      smooth_curve=True))
    parts.append(cyl(P["darksteel"], (-0.15, -0.25, 0.4), 0.05, 0.2, verts=16, rot=along("x")))  # the starter motor
    # Power out: armoured cable from the terminal box down the back to the floor, off toward +X.
    parts.append(tube(P["black"], [(0.85, 0.15, 0.95), (0.95, 0.3, 0.9), (1.05, 0.38, 0.6), (1.1, 0.42, 0.25), (1.2, 0.45, 0.05),
                                   (1.35, 0.45, 0.03)], 0.022, verts=10, smooth_curve=True))
    parts.append(tube(P["black"], [(0.65, 0.15, 0.95), (0.62, 0.3, 0.92), (0.62, 0.42, 0.5), (0.7, 0.46, 0.06), (1.35, 0.5, 0.03)],
                      0.014, verts=8, smooth_curve=True))
    # Stencil on the generator end.
    t = text(P["stencil"], "STANDBY POWER", 0.035, (0.78, -0.36, 0.6), bold=0.02)
    parts.append(t)
    return [join(parts, "genset")]


@item("shelter_sign")
def shelter_sign():
    """A fallout shelter sign: yellow enamelled steel, the black disc with three yellow triangles,
    our own lettering. 0.5 x 0.36 m, front toward -Y, its back at y = 0, middle at the origin."""
    W, H = 0.5, 0.36
    parts = [box(P["yellow"], (0, 0.004, 0), (W, 0.008, H), bevel=0.003)]
    parts.append(box(P["stencil"], (0, -0.0003, 0), (W - 0.02, 0.001, H - 0.02), bevel=0.0))
    parts.append(box(P["yellow"], (0, -0.0008, 0), (W - 0.034, 0.001, H - 0.034), bevel=0.0))
    c = (0, -0.0018, 0.045)
    parts.append(cyl(P["stencil"], c, 0.105, 0.001, verts=40, rot=along("y")))
    for k in range(3):
        a = math.pi / 2 + k * TAU / 3
        tip = (c[0] + math.cos(a) * 0.015, c[2] + math.sin(a) * 0.015)
        d = (math.cos(a), math.sin(a))
        t = (-d[1], d[0])
        pts = [tip, (tip[0] + d[0] * 0.085 + t[0] * 0.05, tip[1] + d[1] * 0.085 + t[1] * 0.05),
               (tip[0] + d[0] * 0.085 - t[0] * 0.05, tip[1] + d[1] * 0.085 - t[1] * 0.05)]
        parts.append(profile_extrude(P["yellow"], pts, 0.001, center=(0, -0.0026, 0), plane="xz", bevel=0.0))
    parts.append(text(P["stencil"], "FALLOUT SHELTER", 0.04, (0, -0.0024, -0.115), bold=0.03))
    for sx in (-1, 1):
        for sz in (-1, 1):
            parts.append(cyl(P["steel"], (sx * (W / 2 - 0.012), -0.002, sz * (H / 2 - 0.012)), 0.005, 0.003, verts=8, rot=along("y")))
    return [join(parts, "shelter_sign")]


@item("steel_door")
def steel_door():
    """The headhouse's steel door leaf, 1.0 x 2.1 m, 60 mm: pressed panels, a stiffener frame,
    rivets, three strap hinges on the hinge side (x = 0), a lever handle, a stencil.
    Origin at the hinge's foot; across +X, up +Z, the outside face toward -Y."""
    W, H, T = 1.0, 2.1, 0.06
    parts = [box(P["doorgrey"], (W / 2, T / 2, H / 2), (W, T, H), bevel=0.004)]
    # Pressed panels on the outside face.
    for (z0, z1) in ((0.15, 0.95), (1.1, 1.95)):
        parts.append(box(P["doorgrey"], (W / 2, -0.004, (z0 + z1) / 2), (W - 0.24, 0.008, z1 - z0), bevel=0.006, segs=3))
    # A border of flat bar and rivets.
    for (cx, cz, sx, sz) in ((W / 2, 0.03, W, 0.06), (W / 2, H - 0.03, W, 0.06), (0.03, H / 2, 0.06, H), (W - 0.03, H / 2, 0.06, H)):
        parts.append(box(P["doorgrey"], (cx, -0.003, cz), (sx, 0.006, sz), bevel=0.002))
    for k in range(15):
        z = 0.06 + k * (H - 0.12) / 14
        for x in (0.03, W - 0.03):
            parts.append(sphere(P["doorgrey"], (x, -0.006, z), 0.007, scale=(1, 0.5, 1), segs=8, rings=4))
    # Strap hinges.
    for z in (0.25, H / 2, H - 0.25):
        parts.append(box(P["darksteel"], (0.2, -0.008, z), (0.4, 0.006, 0.06), bevel=0.002))
        parts.append(cyl(P["darksteel"], (-0.01, 0.0, z), 0.022, 0.16, verts=12))
    # The lever handle on its rose, a keyhole plate.
    parts.append(cyl(P["chrome"], (W - 0.12, -0.012, 1.02), 0.035, 0.012, verts=20, rot=along("y")))
    parts.append(tube(P["chrome"], [(W - 0.12, -0.02, 1.02), (W - 0.12, -0.065, 1.02), (W - 0.26, -0.07, 1.01)], 0.011, verts=8,
                      smooth_curve=True))
    parts.append(box(P["chrome"], (W - 0.12, -0.009, 0.9), (0.05, 0.004, 0.12), bevel=0.002))
    parts.append(cyl(P["stencil"], (W - 0.12, -0.0115, 0.88), 0.006, 0.002, verts=8, rot=along("y")))
    parts.append(text(P["stencil"], "SHELTER", 0.075, (W / 2, -0.0085, 1.55), bold=0.03))
    parts.append(text(P["stencil"], "KEEP CLOSED", 0.035, (W / 2, -0.0085, 1.45), bold=0.03))
    # Scuffs: a darker kick plate.
    parts.append(box(P["darksteel"], (W / 2, -0.005, 0.12), (W - 0.12, 0.004, 0.2), bevel=0.002))
    return [join(parts, "steel_door")]


# --- The city cellars' kit (--kit city): Kelly's Tap and its speakeasy ----------------------


def keg_body(axis):
    """A wooden quarter-barrel of beer (0.58 m long, 0.48 m across the bilge): oak staves with dark
    joints, six iron hoops, chimes at each end, the bung on the belly, the tap hole in one head."""
    L, rb, re = 0.58, 0.245, 0.215
    prof = []
    n = 14
    for i in range(n + 1):
        t = i / n
        r = re + (rb - re) * math.sin(math.pi * t)
        prof.append((r, L * t))
    parts = []
    if axis == "z":
        body = lathe(P["oak"], [(0.0, 0.0), (re - 0.012, 0.0)] + prof + [(re - 0.012, L), (0.0, L)], axis="z", sign=1, verts=28)
        parts.append(body)
        def ring_at(t, w, dr, m):
            r = re + (rb - re) * math.sin(math.pi * t) + dr
            return lathe(P[m], [(r - 0.003, L * t - w / 2), (r, L * t - w / 2), (r, L * t + w / 2), (r - 0.003, L * t + w / 2)],
                         axis="z", sign=1, verts=28, cap=False)
        for t in (0.03, 0.14, 0.33, 0.67, 0.86, 0.97):
            parts.append(ring_at(t, 0.028 if t in (0.03, 0.97) else 0.022, 0.004, "hoop"))
        # Stave joints: thin dark lines down the belly.
        for k in range(16):
            a = TAU * k / 16
            pts = []
            for i in range(n + 1):
                t = i / n
                r = re + (rb - re) * math.sin(math.pi * t) + 0.0008
                pts.append((math.cos(a) * r, math.sin(a) * r, L * t))
            parts.append(ribbon(P["stavegap"], pts, 0.004, 0.0006, up=(math.cos(a), math.sin(a), 0)))
        # The heads: set in below the chimes, the tap hole bush in the top one.
        parts.append(cyl(P["oakend"], (0, 0, 0.012), re - 0.012, 0.004, verts=28))
        parts.append(cyl(P["oakend"], (0, 0, L - 0.012), re - 0.012, 0.004, verts=28))
        parts.append(cyl(P["brass"], (0.06, 0.0, L - 0.008), 0.022, 0.01, verts=14))
        parts.append(cyl(P["cork"], (0.06, 0.0, L - 0.003), 0.014, 0.004, verts=12))
        # The bung, on the belly.
        parts.append(cyl(P["cork"], (0, -rb - 0.002, L / 2), 0.022, 0.012, verts=14, rot=along("y")))
        return parts
    return parts


@item("keg_upright", kit="city")
def keg_upright():
    """A quarter-barrel stood on end, as delivered."""
    return [join(keg_body("z"), "keg_upright")]


@item("keg", kit="city")
def keg():
    """A quarter-barrel on its side in the rack: its head toward the front (-Y), the bung on top."""
    parts = keg_body("z")
    o = join(parts, "keg")
    # Lay it down: its axis from Blender z to -y (the tap head facing front), bung up, foot on the floor.
    o.rotation_euler = (math.pi / 2, 0, 0)
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(rotation=True)
    me = o.data
    lo_z = min(v.co.z for v in me.vertices)
    mid_y = (min(v.co.y for v in me.vertices) + max(v.co.y for v in me.vertices)) / 2
    for v in me.vertices:
        v.co.z -= lo_z
        v.co.y -= mid_y
    return [o]


@item("boiler", kit="city")
def boiler():
    """A 1910s round-top sectional cast-iron boiler (our own design on the pattern of the era's
    house and saloon boilers): seven sections on a brick-lined ash pit base, the front section with
    an arched firing door and a draught door below, a water gauge glass, a steam gauge, try cocks,
    the smoke hood at the back, and the steam header across the top. 1.05 x 1.75 x 1.45 m, front -Y."""
    W, D, H = 1.05, 1.75, 1.45
    parts = []
    # The base: a plinth with its ash-pit front.
    parts.append(box(P["castiron"], (0, 0, 0.11), (W + 0.06, D + 0.04, 0.22), bevel=0.01))
    # The sections: round-topped slabs with gaps between, each with a rib round its edge.
    def outline(w, h, z0):
        pts = [(-w / 2, z0), (w / 2, z0), (w / 2, z0 + h - w / 2)]
        pts += arc(0, z0 + h - w / 2, w / 2, 0, math.pi, 16)[1:-1]
        pts += [(-w / 2, z0 + h - w / 2)]
        return pts
    nsec = 7
    pitch = (D - 0.06) / nsec
    for k in range(nsec):
        y = -D / 2 + 0.03 + pitch * (k + 0.5)
        parts.append(profile_extrude(P["castiron"], outline(W, H - 0.22, 0.22), pitch - 0.018, center=(0, y, 0), plane="xz",
                                     bevel=0.008))
        parts.append(profile_extrude(P["castiron"], outline(W + 0.03, H - 0.21, 0.215), 0.03, center=(0, y + pitch / 2 - 0.02, 0),
                                     plane="xz", bevel=0.006))
    # The front section: a heavier plate, the doors.
    fy = -D / 2 - 0.01
    parts.append(profile_extrude(P["castdark"], outline(W + 0.05, H - 0.2, 0.2), 0.05, center=(0, fy, 0), plane="xz", bevel=0.01))
    door = [(-0.2, 0.62), (0.2, 0.62), (0.2, 0.86)] + arc(0, 0.86, 0.2, 0, math.pi, 12)[1:-1] + [(-0.2, 0.86)]
    parts.append(profile_extrude(P["castiron"], door, 0.04, center=(0, fy - 0.04, 0), plane="xz", bevel=0.006))
    parts.append(profile_extrude(P["castdark"], [(x * 0.82, 0.62 + (z - 0.62) * 0.82) for (x, z) in door], 0.01,
                                 center=(0, fy - 0.062, 0.02), plane="xz", bevel=0.002))
    # Its latch and hinge knuckles, the spin damper (a disc with slots).
    parts.append(box(P["nickel"], (0.17, fy - 0.075, 0.82), (0.12, 0.02, 0.025), bevel=0.004))
    for z in (0.68, 0.94):
        parts.append(cyl(P["castiron"], (-0.215, fy - 0.05, z), 0.018, 0.07, verts=10))
    parts.append(cyl(P["castiron"], (0, fy - 0.06, 0.82), 0.07, 0.02, verts=20, rot=along("y")))
    for k in range(6):
        a = TAU * k / 6
        parts.append(box(P["castdark"], (math.cos(a) * 0.04, fy - 0.072, 0.82 + math.sin(a) * 0.04), (0.015, 0.004, 0.03),
                         rot=(0, -a, 0), bevel=0.0))
    # The ash-pit (draught) door, with its chain-worked flap.
    parts.append(box(P["castiron"], (0, fy - 0.04, 0.33), (0.42, 0.04, 0.2), bevel=0.006))
    parts.append(box(P["castdark"], (0, fy - 0.065, 0.33), (0.3, 0.01, 0.1), bevel=0.002))
    parts.append(box(P["nickel"], (0.16, fy - 0.07, 0.33), (0.06, 0.02, 0.02), bevel=0.003))
    # The water column: gauge glass between brass cocks, three try cocks, on the right of the front.
    gx = W / 2 - 0.08
    parts.append(cyl(P["castiron"], (gx, fy - 0.07, 1.05), 0.025, 0.42, verts=12))
    parts.append(cyl(P["aqua"], (gx + 0.06, fy - 0.07, 1.08), 0.009, 0.22, verts=10))
    for z in (0.96, 1.2):
        parts.append(box(P["brass"], (gx + 0.035, fy - 0.07, z), (0.06, 0.02, 0.02), bevel=0.003))
        parts.append(cyl(P["brass"], (gx + 0.06, fy - 0.07, z), 0.014, 0.03, verts=10))
    for z in (0.95, 1.05, 1.15):
        parts.append(cyl(P["brass"], (gx - 0.04, fy - 0.08, z), 0.008, 0.05, verts=8, rot=along("y")))
    # The steam gauge on its pigtail, at the top of the front.
    parts.append(tube(P["brass"], [(0.0, fy + 0.02, H - 0.02), (0.0, fy - 0.03, H + 0.04), (0.0, fy - 0.06, H + 0.1)], 0.006,
                      smooth_curve=True))
    parts.append(cyl(P["brass"], (0.0, fy - 0.08, H + 0.16), 0.07, 0.03, verts=24, rot=along("y")))
    parts.append(cyl(P["dial"], (0.0, fy - 0.096, H + 0.16), 0.06, 0.004, verts=24, rot=along("y")))
    parts.append(box(P["black"], (0.02, fy - 0.1, H + 0.17), (0.045, 0.002, 0.003), rot=(0, 0.5, 0), bevel=0.0))
    # The steam header along the top, two risers to the mains; the safety valve.
    parts.append(cyl(P["castiron"], (0, 0, H + 0.08), 0.06, D - 0.2, verts=16, rot=along("y")))
    for y in (-0.45, 0.45):
        parts.append(cyl(P["castiron"], (0, y, H + 0.03), 0.045, 0.1, verts=14))
    parts.append(cyl(P["brass"], (0.18, -0.2, H + 0.08), 0.025, 0.16, verts=12))
    parts.append(cyl(P["brass"], (0.18, -0.2, H + 0.18), 0.04, 0.04, verts=14))
    # The smoke hood at the back and its collar for the flue.
    parts.append(box(P["castiron"], (0, D / 2 + 0.06, H - 0.25), (0.6, 0.14, 0.4), bevel=0.02))
    parts.append(cyl(P["castiron"], (0, D / 2 + 0.06, H - 0.02), 0.17, 0.12, verts=24))
    # Clean-out plugs down the side.
    for k in range(nsec):
        y = -D / 2 + 0.03 + pitch * (k + 0.5)
        for sx in (-1, 1):
            parts.append(cyl(P["castdark"], (sx * (W / 2 + 0.012), y, 0.45), 0.035, 0.02, verts=8, rot=along("x")))
    o = join(parts, "boiler")
    return [o]


@item("cash_register", kit="city")
def cash_register():
    """A 1910s brass cash register (our own design on the era's pattern): an embossed brass case on a
    mahogany cash drawer, four rows of keys with white tops, the crank on the right, and the glass
    window on top where the sale's tabs pop up for the customer. 0.42 x 0.44 x 0.55 m. Its keys face
    the bartender (-Y)."""
    parts = []
    # The drawer and its base.
    parts.append(box(P["mahogany"], (0, 0, 0.07), (0.42, 0.44, 0.14), bevel=0.006))
    parts.append(box(P["brass"], (0, -0.222, 0.07), (0.1, 0.008, 0.03), bevel=0.003))
    # The case: a sloped keyboard front, the body, a curved top with the window.
    body = [(-0.2, 0.0), (0.2, 0.0), (0.2, 0.3), (0.12, 0.36), (-0.06, 0.36), (-0.2, 0.18)]
    parts.append(profile_extrude(P["brass"], body, 0.4, center=(0, 0, 0.14), plane="yz", bevel=0.008))
    # Scrollwork panels (raised) on the sides.
    for sx in (-1, 1):
        parts.append(profile_extrude(P["brass"], [(y * 0.8, 0.02 + z * 0.75) for (y, z) in body], 0.006, center=(sx * 0.203, 0.01, 0.16),
                                     plane="yz", bevel=0.002))
        for k in range(5):
            parts.append(torus(P["brass"], (sx * 0.207, -0.06 + 0.05 * k, 0.28), 0.018, 0.0025, rot=along("x"), major=16, minor=4))
    # The keys: four rows up the slope.
    for row in range(4):
        y = -0.18 + row * 0.035
        z = 0.14 + 0.18 * (1 - (y + 0.2) / 0.14) * 0.0 + 0.19 + row * 0.03
        for k in range(7):
            x = -0.15 + k * 0.05
            parts.append(cyl(P["nickel"], (x, y, z), 0.004, 0.04, verts=8))
            parts.append(cyl(P["ivory"], (x, y, z + 0.022), 0.014, 0.006, verts=14))
    # The window on top and its tabs.
    parts.append(box(P["glasscase"], (0, 0.03, 0.56), (0.28, 0.12, 0.09), bevel=0.004))
    parts.append(box(P["brass"], (0, 0.03, 0.61), (0.32, 0.14, 0.02), bevel=0.006))
    for k, x in enumerate((-0.08, 0.0, 0.08)):
        parts.append(box(P["dial"], (x, 0.03, 0.56 if k != 1 else 0.58), (0.05, 0.004, 0.035), bevel=0.0))
    # The crank on the right side.
    parts.append(cyl(P["nickel"], (0.215, 0.05, 0.3), 0.02, 0.03, verts=12, rot=along("x")))
    parts.append(tube(P["nickel"], [(0.23, 0.05, 0.3), (0.24, 0.05, 0.22), (0.24, -0.04, 0.18)], 0.007, smooth_curve=True))
    parts.append(cyl(P["mahogany"], (0.265, -0.04, 0.18), 0.012, 0.05, verts=10, rot=along("x")))
    return [join(parts, "cash_register")]


@item("piano", kit="city")
def piano():
    """An upright piano of about 1905 (our own design on the pattern of the era's uprights): a
    mahogany case with a fallboard, the keys (52 ivory, 36 ebony), the music desk, fluted pilasters on
    the key bed's ends, carved legs on toe blocks, two brass pedals, candle brackets. 1.5 x 0.62 x
    1.32 m, keyboard toward the front (-Y), origin at its foot in the middle."""
    W, D, H = 1.5, 0.62, 1.32
    parts = []
    back = D / 2
    parts.append(box(P["mahogany"], (0, back - 0.17, H / 2), (W, 0.34, H), bevel=0.008))                     # the case
    parts.append(box(P["mahogany"], (0, back - 0.17, H + 0.02), (W + 0.04, 0.38, 0.04), bevel=0.01))          # the lid
    parts.append(box(P["mahogany"], (0, back - 0.17, 0.05), (W, 0.36, 0.1), bevel=0.004))                    # the bottom board's plinth
    # The upper front panel: two raised panels and a carved centre.
    for x in (-0.38, 0.38):
        parts.append(box(P["mahogany"], (x, back - 0.345, 1.05), (0.6, 0.02, 0.36), bevel=0.01))
    parts.append(box(P["felt"], (0, back - 0.345, 1.05), (0.12, 0.01, 0.3), bevel=0.003))
    # The key bed, the keys, the fallboard (open, standing back against the case).
    kz = 0.72
    parts.append(box(P["mahogany"], (0, -D / 2 + 0.16, kz - 0.04), (W, 0.3, 0.08), bevel=0.005))
    white_w = (W - 0.2) / 52
    for k in range(52):
        x = -(W - 0.2) / 2 + white_w * (k + 0.5)
        parts.append(box(P["ivory"], (x, -D / 2 + 0.1, kz + 0.012), (white_w - 0.0015, 0.15, 0.022), bevel=0.0008, segs=1))
    pattern = [1, 1, 0, 1, 1, 1, 0]  # black keys after each white in an octave (A0 starts: A, B, C...)
    start = 5  # A sits at index 5 in C-based pattern [C D E F G A B]
    cpat = [1, 1, 0, 1, 1, 1, 0]
    for k in range(51):
        note = (start + k) % 7
        if cpat[note]:
            x = -(W - 0.2) / 2 + white_w * (k + 1)
            parts.append(box(P["ebony"], (x, -D / 2 + 0.13, kz + 0.032), (white_w * 0.55, 0.095, 0.02), bevel=0.001, segs=1))
    parts.append(box(P["mahogany"], (0, -D / 2 + 0.235, kz + 0.07), (W - 0.18, 0.025, 0.12), bevel=0.006))   # the fallboard, open
    parts.append(box(P["felt"], (0, -D / 2 + 0.17, kz + 0.03), (W - 0.2, 0.012, 0.012), bevel=0.0))
    # The cheeks either side of the keys.
    for sx in (-1, 1):
        parts.append(box(P["mahogany"], (sx * (W / 2 - 0.05), -D / 2 + 0.16, kz + 0.04), (0.1, 0.3, 0.12), bevel=0.012))
    # The music desk: a ledge and a fretwork board.
    parts.append(box(P["mahogany"], (0, back - 0.37, 0.86), (0.7, 0.06, 0.02), bevel=0.004))
    parts.append(box(P["mahogany"], (0, back - 0.355, 0.95), (0.7, 0.012, 0.2), bevel=0.003))
    # The legs: turned columns from the key bed down to toe blocks, the lower panel and the pedals.
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.07)
        parts.append(lathe(P["mahogany"], [(0.0, 0.08), (0.04, 0.08), (0.035, 0.2), (0.045, 0.32), (0.03, 0.5), (0.04, 0.62),
                                            (0.04, kz - 0.08), (0.0, kz - 0.08)], center=(x, -D / 2 + 0.1, 0), axis="z", sign=1, verts=14))
        parts.append(box(P["mahogany"], (x, -D / 2 + 0.16, 0.04), (0.09, 0.32, 0.08), bevel=0.01))
    parts.append(box(P["mahogany"], (0, back - 0.34, 0.36), (W - 0.24, 0.02, 0.48), bevel=0.008))
    for x in (-0.07, 0.07):
        parts.append(tube(P["brass"], [(x, back - 0.34, 0.1), (x, back - 0.43, 0.1), (x * 1.3, back - 0.52, 0.11)], 0.009, verts=8))
    # Candle brackets on the upper panel (unlit: brass cups).
    for sx in (-1, 1):
        parts.append(tube(P["brass"], [(sx * 0.62, back - 0.35, 1.05), (sx * 0.66, back - 0.45, 1.06), (sx * 0.68, back - 0.5, 1.1)],
                          0.005, verts=6, smooth_curve=True))
        parts.append(cyl(P["brass"], (sx * 0.68, back - 0.5, 1.12), 0.02, 0.03, verts=12))
    o = join(parts, "piano")
    return [o]


def bottle(name, profile, glass, label=None, cap="cork", square=False, label_h=(0.05, 0.12)):
    """A bottle from its outline [(radius, height)], plain paper labels (no names, no marks)."""
    parts = []
    if square:
        w = profile[1][0] * 2
        h = profile[-3][1]
        parts.append(box(P[glass], (0, 0, h / 2), (w, w, h), bevel=0.008, segs=2))
        parts.append(lathe(P[glass], [(0.0, h), (w * 0.4, h), (0.012, h + 0.04), (0.012, profile[-1][1])], axis="z", sign=1, verts=14))
    else:
        parts.append(lathe(P[glass], [(0.0, 0.0)] + profile + [(0.0, profile[-1][1])], axis="z", sign=1, verts=20))
    top = profile[-1][1]
    if cap == "cork":
        parts.append(cyl(P["cork"], (0, 0, top + 0.008), 0.0115, 0.018, verts=12))
    elif cap == "foil":
        parts.append(cyl(P["foilred"], (0, 0, top - 0.015), 0.0135, 0.04, verts=12))
    else:
        parts.append(cyl(P["foilgold"], (0, 0, top - 0.012), 0.0135, 0.034, verts=12))
    if label:
        z0, z1 = label_h
        if square:
            w = profile[1][0] * 2
            parts.append(box(P[label], (0, -w / 2 - 0.0008, (z0 + z1) / 2), (w * 0.8, 0.0012, z1 - z0), bevel=0.0))
        else:
            r = max(rr for (rr, zz) in profile if zz <= z1 + 0.06) + 0.0008
            seg = []
            for i in range(9):
                a = -math.pi / 2 - 0.9 + 1.8 * i / 8
                seg.append((math.cos(a) * r, math.sin(a) * r))
            me_pts = [(x, y) for (x, y) in seg]
            # A curved strip: a ribbon round the front at mid-height.
            pts = [(x, y, (z0 + z1) / 2) for (x, y) in me_pts]
            parts.append(ribbon(P[label], pts, z1 - z0, 0.0008, up=(0, 0, 1)))
    return [join(parts, name)]


@item("bottle_rye", kit="city")
def bottle_rye():
    prof = [(0.036, 0.0), (0.038, 0.004), (0.038, 0.19), (0.034, 0.215), (0.016, 0.245), (0.0125, 0.255), (0.0125, 0.3),
            (0.0145, 0.305), (0.0145, 0.315)]
    return bottle("bottle_rye", prof, "amber", "labelcream", "cork", label_h=(0.07, 0.15))


@item("bottle_gin", kit="city")
def bottle_gin():
    prof = [(0.0, 0.0), (0.033, 0.0), (0.033, 0.21), (0.013, 0.26), (0.013, 0.285)]
    return bottle("bottle_gin", prof, "flint", "labelgreen", "gold", square=True, label_h=(0.08, 0.15))


@item("bottle_brandy", kit="city")
def bottle_brandy():
    prof = [(0.04, 0.0), (0.043, 0.006), (0.045, 0.09), (0.04, 0.135), (0.017, 0.17), (0.0125, 0.18), (0.0125, 0.225),
            (0.0145, 0.23)]
    return bottle("bottle_brandy", prof, "darkamber", "labelred", "foil", label_h=(0.04, 0.1))


@item("bottle_square", kit="city")
def bottle_square():
    prof = [(0.0, 0.0), (0.028, 0.0), (0.028, 0.18), (0.012, 0.21), (0.012, 0.235)]
    return bottle("bottle_square", prof, "aqua", "labelcream", "cork", square=True, label_h=(0.06, 0.13))


@item("bottle_green", kit="city")
def bottle_green():
    prof = [(0.036, 0.0), (0.037, 0.005), (0.037, 0.2), (0.03, 0.23), (0.014, 0.26), (0.012, 0.3), (0.013, 0.305)]
    return bottle("bottle_green", prof, "bgreen", "labelcream", "foil", label_h=(0.06, 0.13))


@item("bottle_clear", kit="city")
def bottle_clear():
    prof = [(0.03, 0.0), (0.031, 0.004), (0.031, 0.15), (0.024, 0.18), (0.011, 0.21), (0.011, 0.24), (0.0125, 0.245)]
    return bottle("bottle_clear", prof, "flint", "labelblue", "cork", label_h=(0.04, 0.1))


def main():
    global P
    reset()
    P = palette()
    built = []
    for name, fn, kit in ITEMS:
        if kit != KIT or (ONLY and name not in ONLY):
            continue
        objs = fn()
        built += objs
        tris = sum(len(p.vertices) - 2 for o in objs for p in o.data.polygons)
        print(f"{name}: {len(objs)} node(s), {tris} triangles")
    if BAKE:
        for o in built:
            for other in built:
                other.hide_render = other is not o and not (other.name.split(".")[0] == o.name.split(".")[0])
            bake_ao([o])
        for o in built:
            o.hide_render = False
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, KIT + "_kit.gltf")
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


main()
