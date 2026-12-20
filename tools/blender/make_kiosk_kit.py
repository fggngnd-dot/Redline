"""Builds the gas station kiosk's interior kit (shops S2b) in Blender, headless, as one glTF.

    python tools/blender/make_kiosk_kit.py -- assets/models/kiosk          (the bpy wheel)
    blender -b -P tools/blender/make_kiosk_kit.py -- assets/models/kiosk   (or Blender itself)
    ... -- <out dir> --preview <png>   also renders each piece

Redline's own designs, at real US convenience-store sizes (from the reference
board in the shops plan doc, studied for proportions only):
  counter      3.0 m sales counter, 0.95 m high: laminate front, speckled top,
               POS register with its cash drawer, pin pad, scratch-off ticket
               case (8 bins), lottery terminal, impulse rack.
  tobacco      2.4 m back-counter rack behind the clerk: packs in rows, a lit header.
  gondola_a/b/c  1.2 m double-sided shelf runs (1.37 m tall, 4 shelves a side):
               snacks, grocery, auto and household; seeded so no two look alike.
  gondola_end  the 0.9 m end cap at an aisle's end.
  cooler       a 3-door reach-in cooler (0.76 m doors): black frame, glass doors,
               LED strips, drinks in facings.
  coffee       1.8 m coffee bar: two brewers with pots, a cappuccino machine,
               cups and lids, and a roller grill with hot dogs turning.
  atm          a free-standing ATM.
  ice_chest    the outdoor ice merchandiser by the door.
  door         one glass door leaf in its aluminium stile, with a push bar.

No image textures (the texture library is shared and nearly full): every part's
colour, roughness and metalness is its glTF material, and Cycles bakes ambient
occlusion into a vertex colour (COLOR_0). game/src/shops/Kiosk.cpp reads the file
through gear::GearProps::loadKit (material rules: metal > 0.5 = Metal, names
starting glass = glass, led/emissive = lit).

Conventions: one node per piece; origin on the floor at the middle of its
footprint; its front (where a customer stands) faces game +Z (Blender -Y); up +Z.

Committed output: assets/models/kiosk/kiosk_kit.gltf + .bin, so fresh clones
build without Blender.
"""
import math
import os
import random
import sys

import bpy  # (first: the bpy wheel provides bmesh and mathutils)
import bmesh
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "kiosk_out"
PREVIEW = argv[argv.index("--preview") + 1] if "--preview" in argv else None
ONLY = set(a for a in argv[1:] if not a.startswith("--") and not a.endswith(".png"))
BAKE = "--nobake" not in argv

MATS = {}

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




# --- Palette -------------------------------------------------------------------
def palette():
    P = {}
    P["steel"] = mat("metal_steel", (0.62, 0.63, 0.65), 0.35, 1.0)
    P["chrome"] = mat("metal_chrome", (0.86, 0.86, 0.88), 0.14, 1.0)
    P["alu"] = mat("metal_alu", (0.74, 0.75, 0.77), 0.38, 1.0)
    P["darkalu"] = mat("metal_dark_alu", (0.18, 0.18, 0.2), 0.42, 1.0)
    P["shelf"] = mat("paint_shelf_white", (0.88, 0.88, 0.86), 0.45)
    P["shelfgrey"] = mat("paint_shelf_grey", (0.55, 0.56, 0.57), 0.5)
    P["black"] = mat("plastic_black", (0.035, 0.035, 0.04), 0.55)
    P["charcoal"] = mat("plastic_charcoal", (0.11, 0.11, 0.12), 0.6)
    P["grey"] = mat("plastic_grey", (0.36, 0.37, 0.39), 0.6)
    P["white"] = mat("plastic_white", (0.9, 0.9, 0.88), 0.4)
    P["laminate"] = mat("laminate_walnut", (0.36, 0.22, 0.13), 0.45)
    P["top"] = mat("laminate_top_speckle", (0.62, 0.6, 0.56), 0.35)
    P["kick"] = mat("metal_kickplate", (0.5, 0.5, 0.52), 0.3, 1.0)
    P["acrylic"] = mat("glass_acrylic", (0.6, 0.65, 0.68), 0.05)
    P["glass"] = mat("glass_door", (0.08, 0.1, 0.11), 0.03)
    P["screen"] = mat("led_screen", (0.25, 0.45, 0.7), 0.2, 0.0, 1.5)
    P["led"] = mat("led_white", (1.0, 0.97, 0.9), 0.2, 0.0, 6.0)
    P["header"] = mat("led_header", (0.95, 0.95, 0.92), 0.3, 0.0, 2.5)
    P["coffee"] = mat("liquid_coffee", (0.09, 0.05, 0.03), 0.1)
    P["hotdog"] = mat("food_hotdog", (0.62, 0.25, 0.16), 0.4)
    P["paper"] = mat("paper_cup", (0.93, 0.91, 0.86), 0.7)
    P["red"] = mat("paint_red", (0.72, 0.07, 0.05), 0.45)
    P["blue"] = mat("paint_blue", (0.08, 0.22, 0.62), 0.45)
    P["icebag"] = mat("plastic_icebag", (0.8, 0.88, 0.95), 0.3)
    P["rubber"] = mat("rubber_black", (0.03, 0.03, 0.03), 0.85)
    P["tag"] = mat("paper_tag_white", (0.95, 0.95, 0.93), 0.6)
    P["saletag"] = mat("paper_tag_yellow", (0.98, 0.88, 0.1), 0.6)
    # Product packaging: a spread of real shelf colours (named by colour).
    PK = []
    for i, c in enumerate([(0.85, 0.12, 0.1), (0.95, 0.62, 0.05), (0.98, 0.85, 0.12), (0.15, 0.55, 0.2), (0.1, 0.35, 0.75),
                           (0.45, 0.15, 0.55), (0.92, 0.92, 0.9), (0.1, 0.1, 0.1), (0.95, 0.4, 0.55), (0.2, 0.7, 0.75),
                           (0.55, 0.35, 0.18), (0.75, 0.78, 0.8), (0.9, 0.3, 0.05), (0.05, 0.2, 0.45), (0.5, 0.75, 0.15)]):
        PK.append(mat(f"pack_{i:02d}", c, 0.35 + 0.05 * (i % 4)))
    P["packs"] = PK
    return P


P = {}


# --- Fast geometry: many small parts into one bmesh per piece --------------------
class Piece:
    """Collects boxes and cylinders (by material) into one object, fast enough for
    thousands of packs. `bevel_mats` get a small bevel (frames, counters)."""

    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.mats = []

    def _slot(self, m):
        if m not in self.mats:
            self.mats.append(m)
        return self.mats.index(m)

    def box(self, m, center, size):
        s = self._slot(m)
        M = Matrix.Translation(Vector(center)) @ Matrix.Diagonal(Vector((size[0], size[1], size[2], 1.0)))
        r = bmesh.ops.create_cube(self.bm, size=1.0, matrix=M)
        for v in r["verts"]:
            for f in v.link_faces:
                f.material_index = s
        return r

    def cyl(self, m, center, r, depth, axis="z", verts=16):
        s = self._slot(m)
        rot = {"x": Matrix.Rotation(math.pi / 2, 4, "Y"), "y": Matrix.Rotation(math.pi / 2, 4, "X"), "z": Matrix.Identity(4)}[axis]
        M = Matrix.Translation(Vector(center)) @ rot
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, cap_tris=False, segments=verts, radius1=r, radius2=r, depth=depth, matrix=M)
        for v in res["verts"]:
            for f in v.link_faces:
                f.material_index = s

    def done(self):
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        self.bm.free()
        o = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(o)
        for m in self.mats:
            o.data.materials.append(bpy.data.materials[m])
        for p in o.data.polygons:
            p.use_smooth = False
        return o


def stock_shelf(pc, rng, x0, x1, y_front, y_back, z, height, kinds):
    """Fills a shelf from x0 to x1 with product facings: boxes, bags, bottles, cans."""
    x = x0 + 0.01
    depth = abs(y_back - y_front)
    sgn = 1 if y_back > y_front else -1
    while x < x1 - 0.04:
        kind = rng.choice(kinds)
        col = rng.choice(P["packs"])
        if kind == "box":
            w, h, d = rng.uniform(0.07, 0.16), rng.uniform(0.12, min(0.3, height - 0.04)), rng.uniform(0.04, 0.08)
        elif kind == "bag":
            w, h, d = rng.uniform(0.14, 0.22), rng.uniform(0.18, min(0.3, height - 0.03)), 0.05
        elif kind == "bottle":
            w = h = 0.0
        elif kind == "can":
            w = h = 0.0
        else:  # small packs (gum, candy)
            w, h, d = rng.uniform(0.04, 0.07), rng.uniform(0.06, 0.1), 0.02
        if kind in ("bottle", "can"):
            r = 0.033 if kind == "bottle" else 0.033
            hh = min(0.24 if kind == "bottle" else 0.12, height - 0.03)
            w = 2 * r + 0.006
            if x + w > x1:
                break
            rows = max(1, int(depth / (2 * r + 0.005)))
            for k in range(min(rows, 4)):
                yc = y_front + sgn * (r + 0.01 + k * (2 * r + 0.005))
                pc.cyl(col, (x + w / 2, yc, z + hh / 2), r, hh, verts=10)
                if k == 0:
                    pc.cyl(rng.choice(P["packs"]), (x + w / 2, yc, z + hh * 0.5), r + 0.0015, hh * 0.35, verts=10)
                if kind == "bottle":
                    pc.cyl(col, (x + w / 2, yc, z + hh + 0.025), 0.013, 0.05, verts=8)
            x += w
            continue
        if x + w > x1:
            break
        rows = max(1, min(5, int(depth * 0.85 / d)))
        yc = y_front + sgn * (rows * d / 2 + 0.01)
        if kind == "bag":
            # A pillow bag: fuller in the middle, crimped seals top and bottom.
            pc.box(col, (x + w / 2, yc, z + h / 2), (w - 0.01, rows * d, h - 0.03))
            pc.box(col, (x + w / 2, yc, z + h / 2), (w - 0.03, rows * d + 0.012, h - 0.07))
            seal = rng.choice(P["packs"])
            pc.box(seal, (x + w / 2, yc, z + h - 0.012), (w - 0.006, rows * d * 0.4, 0.022))
        else:
            pc.box(col, (x + w / 2, yc, z + h / 2), (w - 0.004, rows * d, h))
        # The facing's printed front: a contrasting label band and a logo patch.
        fy = y_front + sgn * 0.01 - sgn * 0.003  # just proud of the box's face
        label = rng.choice(P["packs"])
        pc.box(label, (x + w / 2, fy, z + h * rng.uniform(0.4, 0.6)), (w - 0.014, 0.004, h * rng.uniform(0.18, 0.35)))
        if w > 0.06:
            pc.box(rng.choice(P["packs"]), (x + w * rng.uniform(0.35, 0.65), fy - sgn * 0.001, z + h * 0.8), (w * 0.35, 0.004, h * 0.1))
        x += w + 0.003
    # Shelf-edge price tags under the facings (yellow sale tags now and then).
    tx = x0 + 0.08
    while tx < x1 - 0.05:
        pc.box(P["tag"] if rng.random() < 0.8 else P["saletag"], (tx, y_front - sgn * 0.02, z - 0.012), (0.035, 0.003, 0.025))
        tx += rng.uniform(0.14, 0.3)


# --- Pieces ---------------------------------------------------------------------
PIECES = []


def piece(name):
    def wrap(fn):
        PIECES.append((name, fn))
        return fn
    return wrap


def gondola(name, seed, kinds, end=False):
    rng = random.Random(seed)
    pc = Piece(name)
    L = 0.9 if end else 1.2
    D = 0.9 if not end else 0.45
    H = 1.37
    # Upright back panel (pegboard look: a dark centre strip), base deck and kick.
    if not end:
        pc.box(P["shelfgrey"], (0, 0, H / 2 + 0.05), (L, 0.05, H - 0.1))
        for side in (-1, 1):
            pc.box(P["shelf"], (0, side * D / 4, 0.06), (L, D / 2 - 0.03, 0.12))  # base deck
            pc.box(P["charcoal"], (0, side * (D / 2 - 0.01), 0.06), (L, 0.02, 0.12))  # kick plate
            for i, z in enumerate((0.12, 0.45, 0.78, 1.08)):
                if i > 0:
                    pc.box(P["shelf"], (0, side * (D / 4 + 0.01), z), (L - 0.02, D / 2 - 0.06, 0.025))
                    pc.box(P["white"], (0, side * (D / 2 - 0.035), z + 0.005), (L - 0.02, 0.008, 0.04))  # price channel
                top = (0.45, 0.78, 1.08, H)[i]
                stock_shelf(pc, rng, -L / 2, L / 2, side * (D / 2 - 0.06), side * 0.04, z + 0.013, top - z - 0.02, kinds)
        pc.box(P["shelfgrey"], (0, 0, H + 0.01), (L, 0.06, 0.02))
        for x in (-L / 2 + 0.015, L / 2 - 0.015):
            pc.box(P["shelfgrey"], (x, 0, H / 2), (0.03, 0.06, H))
    else:
        # The end cap: one face toward -Y, its back against the run's end.
        pc.box(P["shelfgrey"], (0, D / 2 - 0.025, H / 2 + 0.05), (L, 0.05, H - 0.1))
        pc.box(P["shelf"], (0, 0, 0.06), (L, D - 0.05, 0.12))
        pc.box(P["charcoal"], (0, -D / 2 + 0.01, 0.06), (L, 0.02, 0.12))
        for i, z in enumerate((0.12, 0.45, 0.78, 1.08)):
            if i > 0:
                pc.box(P["shelf"], (0, 0.0, z), (L - 0.02, D - 0.08, 0.025))
                pc.box(P["white"], (0, -D / 2 + 0.035, z + 0.005), (L - 0.02, 0.008, 0.04))
            top = (0.45, 0.78, 1.08, H)[i]
            stock_shelf(pc, rng, -L / 2, L / 2, -D / 2 + 0.06, D / 2 - 0.06, z + 0.013, top - z - 0.02, kinds)
        # A header card on top (lit).
        pc.box(P["header"], (0, D / 2 - 0.03, H + 0.16), (L - 0.1, 0.02, 0.26))
    return [pc.done()]


@piece("gondola_a")
def gondola_a():
    return gondola("gondola_a", 11, ["bag", "bag", "box", "small"])


@piece("gondola_b")
def gondola_b():
    return gondola("gondola_b", 23, ["box", "box", "can", "bottle", "small"])


@piece("gondola_c")
def gondola_c():
    return gondola("gondola_c", 37, ["box", "bottle", "bottle", "box"])


@piece("gondola_end")
def gondola_end():
    return gondola("gondola_end", 51, ["bag", "box", "small"], end=True)


@piece("cooler")
def cooler():
    rng = random.Random(5)
    pc = Piece("cooler")
    W, H, D = 2.32, 2.1, 0.9
    doors = 3
    dw = W / doors
    # Cabinet: back, sides, top, the frame round the doors.
    pc.box(P["black"], (0, D / 2 - 0.03, H / 2), (W, 0.06, H))
    for x in (-W / 2 + 0.03, W / 2 - 0.03):
        pc.box(P["black"], (x, 0, H / 2), (0.06, D, H))
    pc.box(P["black"], (0, 0, H - 0.08), (W, D, 0.16))
    pc.box(P["black"], (0, 0, 0.1), (W, D, 0.2))
    pc.box(P["darkalu"], (0, -D / 2 + 0.02, H - 0.2), (W, 0.04, 0.1))
    for i in range(doors + 1):
        pc.box(P["darkalu"], (-W / 2 + i * dw, -D / 2 + 0.02, H / 2 + 0.05), (0.05, 0.04, H - 0.3))
    # Shelves with drinks: 5 levels, bottles and cans in facings.
    for i in range(doors):
        x0, x1 = -W / 2 + i * dw + 0.05, -W / 2 + (i + 1) * dw - 0.05
        pc.box(P["led"], (x0 - 0.02 + (0.02 if i == 0 else 0), -D / 2 + 0.07, H / 2 + 0.05), (0.015, 0.015, H - 0.5))
        for k, z in enumerate((0.22, 0.56, 0.9, 1.24, 1.56)):
            pc.box(P["steel"], ((x0 + x1) / 2, 0.0, z), (x1 - x0, D - 0.2, 0.02))
            stock_shelf(pc, rng, x0, x1, -D / 2 + 0.12, D / 2 - 0.1, z + 0.01, 0.3, ["bottle", "bottle", "can"] if k != 4 else ["can"])
        # The door: glass in an aluminium stile, a long handle.
        pc.box(P["glass"], ((x0 + x1) / 2, -D / 2 + 0.005, H / 2 + 0.05), (dw - 0.06, 0.012, H - 0.32))
        pc.box(P["chrome"], (x1 - 0.06 if i % 2 == 0 else x0 + 0.06, -D / 2 - 0.04, H / 2 + 0.05), (0.025, 0.03, 1.1))
    # A lit header panel over the doors.
    pc.box(P["header"], (0, -D / 2 - 0.005, H - 0.08), (W - 0.1, 0.01, 0.12))
    return [pc.done()]


@piece("counter")
def counter():
    rng = random.Random(9)
    pc = Piece("counter")
    W, H, D = 3.0, 0.95, 0.75
    # Body: laminate front (customer side, -Y), speckled top with a bullnose, kick plate.
    pc.box(P["laminate"], (0, 0, H / 2), (W, D - 0.06, H - 0.04))
    pc.box(P["top"], (0, -0.02, H - 0.015), (W + 0.04, D + 0.04, 0.035))
    pc.box(P["kick"], (0, -D / 2 + 0.025, 0.06), (W, 0.01, 0.12))
    for x in (-W / 2 + 0.5, 0.0, W / 2 - 0.5):  # panel seams
        pc.box(P["charcoal"], (x, -D / 2 + 0.028, H / 2 + 0.05), (0.012, 0.006, H - 0.2))
    # Under the top on the clerk's side (+Y): shelves and the drawer well.
    pc.box(P["charcoal"], (0, D / 2 - 0.02, H / 2), (W - 0.1, 0.02, H - 0.1))
    # The register: a touch screen on a stand, the cash drawer, receipt printer, pin pad.
    rx = 0.55
    pc.box(P["black"], (rx, 0.12, H + 0.06), (0.42, 0.4, 0.09))      # cash drawer
    pc.box(P["charcoal"], (rx, 0.18, H + 0.2), (0.06, 0.06, 0.2))   # screen post
    pc.box(P["black"], (rx, 0.14, H + 0.36), (0.38, 0.04, 0.28))    # screen bezel (facing the clerk: +Y)
    pc.box(P["screen"], (rx, 0.16, H + 0.36), (0.33, 0.005, 0.23))
    pc.box(P["black"], (rx, 0.04, H + 0.33), (0.2, 0.03, 0.12))     # customer display (facing -Y)
    pc.box(P["screen"], (rx, 0.025, H + 0.33), (0.17, 0.005, 0.09))
    pc.box(P["charcoal"], (rx + 0.32, 0.18, H + 0.07), (0.16, 0.2, 0.12))  # receipt printer
    pc.box(P["black"], (rx - 0.35, -0.22, H + 0.06), (0.09, 0.16, 0.06))  # pin pad
    pc.box(P["screen"], (rx - 0.35, -0.24, H + 0.095), (0.06, 0.06, 0.004))
    pc.box(P["grey"], (rx - 0.6, 0.15, H + 0.03), (0.12, 0.14, 0.04))     # scanner
    # Scratch-off ticket case: 8 acrylic bins on a riser, tickets fanned inside.
    sx = -0.75
    pc.box(P["black"], (sx, 0.0, H + 0.05), (0.85, 0.36, 0.08))
    for i in range(8):
        bx = sx - 0.37 + i * 0.105
        pc.box(P["acrylic"], (bx, 0.0, H + 0.24), (0.095, 0.3, 0.3))
        pc.box(rng.choice(P["packs"]), (bx, 0.0, H + 0.2), (0.08, 0.18, 0.2))
    # The lottery terminal at the end, an impulse rack on the front (gum, mints, lighters).
    pc.box(P["grey"], (-1.3, 0.12, H + 0.15), (0.3, 0.28, 0.28))
    pc.box(P["screen"], (-1.3, -0.02, H + 0.2), (0.22, 0.005, 0.15))
    pc.box(P["steel"], (0.0, -D / 2 - 0.12, 0.75), (1.1, 0.2, 0.02))
    pc.box(P["steel"], (0.0, -D / 2 - 0.12, 0.45), (1.1, 0.2, 0.02))
    for z in (0.47, 0.77):
        x = -0.53
        while x < 0.53:
            w = rng.uniform(0.04, 0.08)
            pc.box(rng.choice(P["packs"]), (x + w / 2, -D / 2 - 0.12, z + 0.05), (w - 0.005, 0.15, rng.uniform(0.06, 0.12)))
            x += w
    return [pc.done()]


@piece("tobacco")
def tobacco():
    rng = random.Random(17)
    pc = Piece("tobacco")
    W, H, D = 2.4, 2.2, 0.35
    pc.box(P["black"], (0, D / 2 - 0.02, H / 2 + 0.2), (W, 0.04, H - 0.4))
    for x in (-W / 2 + 0.02, W / 2 - 0.02):
        pc.box(P["black"], (x, 0, H / 2 + 0.2), (0.04, D, H - 0.4))
    pc.box(P["charcoal"], (0, 0, 0.45), (W, D, 0.9))  # the base cabinet (drawers)
    for x in (-0.6, 0.0, 0.6):
        pc.box(P["steel"], (x, -D / 2 - 0.005, 0.7), (0.2, 0.01, 0.02))
    # Pusher rows of packs: 7 shelves of facings.
    for k in range(7):
        z = 0.95 + k * 0.17
        pc.box(P["black"], (0, 0, z), (W - 0.08, D - 0.04, 0.012))
        x = -W / 2 + 0.06
        while x < W / 2 - 0.1:
            col = rng.choice(P["packs"][:9])
            pc.box(col, (x + 0.028, -0.02, z + 0.05), (0.052, D - 0.1, 0.085))
            x += 0.058
    pc.box(P["header"], (0, -D / 2 - 0.01, H + 0.05), (W - 0.04, 0.02, 0.3))
    return [pc.done()]


@piece("coffee")
def coffee():
    pc = Piece("coffee")
    W, H, D = 1.8, 0.9, 0.65
    pc.box(P["laminate"], (0, 0, H / 2), (W, D - 0.04, H))
    pc.box(P["top"], (0, 0, H + 0.015), (W + 0.02, D + 0.02, 0.03))
    top = H + 0.03
    # Two pour-over brewers, each with a glass pot on its warmer.
    for bx in (-0.6, -0.15):
        pc.box(P["steel"], (bx, 0.15, top + 0.3), (0.38, 0.3, 0.6))
        pc.box(P["black"], (bx, 0.02, top + 0.5), (0.36, 0.06, 0.12))
        pc.box(P["black"], (bx, -0.08, top + 0.02), (0.36, 0.2, 0.04))
        pc.cyl(P["acrylic"], (bx, -0.08, top + 0.12), 0.08, 0.17)
        pc.cyl(P["coffee"], (bx, -0.08, top + 0.09), 0.075, 0.1)
        pc.cyl(P["black"], (bx, -0.08, top + 0.22), 0.06, 0.04)
    # The cappuccino machine (three spouts, lit buttons).
    pc.box(P["black"], (0.3, 0.12, top + 0.35), (0.35, 0.4, 0.7))
    pc.box(P["led"], (0.3, -0.085, top + 0.55), (0.25, 0.01, 0.04))
    for sx in (0.2, 0.3, 0.4):
        pc.box(P["steel"], (sx, -0.06, top + 0.28), (0.03, 0.04, 0.06))
    # The roller grill: ten rollers, hot dogs on most, a sneeze guard.
    gx = 0.68
    pc.box(P["steel"], (gx, 0.05, top + 0.06), (0.44, 0.5, 0.12))
    for i in range(10):
        y = -0.15 + i * 0.04
        pc.cyl(P["chrome"], (gx, y, top + 0.13), 0.011, 0.4, axis="x", verts=10)
        if i % 3 != 2:
            pc.cyl(P["hotdog"], (gx, y, top + 0.15), 0.012, 0.17, axis="x", verts=10)
    pc.box(P["acrylic"], (gx, -0.2, top + 0.3), (0.44, 0.01, 0.3))
    # Cups (three sizes) and lids in stacks at the back.
    for i, (r, h) in enumerate(((0.04, 0.35), (0.045, 0.4), (0.05, 0.45))):
        pc.cyl(P["paper"], (-0.85 + i * 0.11, 0.2, top + h / 2), r, h, verts=14)
    pc.box(P["white"], (-0.83, -0.15, top + 0.05), (0.2, 0.12, 0.1))
    return [pc.done()]


@piece("atm")
def atm():
    pc = Piece("atm")
    pc.box(P["darkalu"], (0, 0.05, 0.55), (0.58, 0.62, 1.1))
    pc.box(P["charcoal"], (0, -0.1, 1.25), (0.58, 0.32, 0.3))
    pc.box(P["screen"], (0, -0.245, 1.32), (0.32, 0.01, 0.2))
    pc.box(P["steel"], (0, -0.25, 1.12), (0.22, 0.02, 0.1))   # keypad
    pc.box(P["black"], (0.16, -0.255, 1.18), (0.08, 0.01, 0.02))  # card slot
    pc.box(P["blue"], (0, -0.1, 1.5), (0.58, 0.32, 0.1))
    pc.box(P["header"], (0, -0.265, 1.5), (0.5, 0.01, 0.06))
    return [pc.done()]


@piece("ice_chest")
def ice_chest():
    rng = random.Random(3)
    pc = Piece("ice_chest")
    W, H, D = 1.5, 1.2, 0.8
    pc.box(P["white"], (0, 0, H / 2 + 0.05), (W, D, H - 0.1))
    pc.box(P["charcoal"], (0, 0, 0.05), (W - 0.05, D - 0.05, 0.1))
    pc.box(P["blue"], (0, -D / 2 - 0.005, H * 0.62), (W - 0.1, 0.01, 0.32))
    for x in (-0.36, 0.36):  # two doors' handles
        pc.box(P["chrome"], (x, -D / 2 - 0.025, H * 0.85), (0.2, 0.03, 0.03))
    pc.box(P["grey"], (0, 0, H + 0.01), (W + 0.02, D + 0.02, 0.03))
    # "ICE" in white block letters on the blue band.
    y = -D / 2 - 0.012
    zc, lh, t = H * 0.62, 0.22, 0.035
    def bar(x, z, w, h):
        pc.box(P["white"], (x, y - (0.001 if w > h else 0.0), z), (w, 0.006, h))
    bar(-0.25, zc, t, lh)                                   # I
    bar(-0.05, zc, t, lh); bar(0.02, zc + lh / 2 - t / 2, 0.14, t); bar(0.02, zc - lh / 2 + t / 2, 0.14, t)  # C
    bar(0.2, zc, t, lh); bar(0.27, zc + lh / 2 - t / 2, 0.14, t); bar(0.25, zc, 0.1, t); bar(0.27, zc - lh / 2 + t / 2, 0.14, t)  # E
    return [pc.done()]


@piece("door")
def door():
    pc = Piece("door")
    W, H = 0.91, 2.13
    # Hinge side at x = -W/2 (the origin's at the leaf's middle, on the floor).
    st = 0.11
    pc.box(P["alu"], (-W / 2 + st / 2, 0, H / 2), (st, 0.045, H))
    pc.box(P["alu"], (W / 2 - st / 2, 0, H / 2), (st, 0.045, H))
    pc.box(P["alu"], (0, 0, H - 0.06), (W, 0.045, 0.12))
    pc.box(P["alu"], (0, 0, 0.12), (W, 0.045, 0.24))
    pc.box(P["glass"], (0, 0, H / 2 + 0.06), (W - 2 * st + 0.02, 0.01, H - 0.36))
    for s in (-1, 1):  # push bar / pull handle
        pc.box(P["chrome"], (0.05, s * 0.06, 1.0), (W - 0.3, 0.03, 0.035))
        pc.box(P["chrome"], (-W / 2 + 0.2, s * 0.04, 1.0), (0.03, 0.05, 0.035))
        pc.box(P["chrome"], (W / 2 - 0.2, s * 0.04, 1.0), (0.03, 0.05, 0.035))
    return [pc.done()]


def main():
    global P
    reset()
    P = palette()
    built = []
    for name, fn in PIECES:
        if ONLY and name not in ONLY:
            continue
        objs = fn()
        built += objs
        tris = sum(len(p.vertices) - 2 for o in objs for p in o.data.polygons)
        print(f"{name}: {len(objs)} node(s), {tris} triangles")
    if BAKE:
        for o in built:
            for other in built:
                other.hide_render = other is not o
            bake_ao([o])
        for o in built:
            o.hide_render = False
    # Blender -Y forward = game +Z: the glTF exporter's +Y up keeps that.
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, "kiosk_kit.gltf")
    for s in bpy.context.selected_objects:
        s.select_set(False)
    for o in built:
        o.select_set(True)
    bpy.context.view_layer.objects.active = built[0]
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", use_selection=True, export_apply=True,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=False,
                              export_materials="EXPORT", export_image_format="NONE", export_texcoords=False,
                              export_normals=True, export_yup=True)
    print("wrote", path)
    if PREVIEW:
        render_preview(built)


def render_preview(built):
    sc = bpy.context.scene
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = 40
    key = bpy.data.objects.new("key", bpy.data.lights.new("key", "AREA"))
    sc.collection.objects.link(key)
    if sc.world is None:
        sc.world = bpy.data.worlds.new("studio")
    w = sc.world
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.5, 0.52, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.9
    sc.render.resolution_x, sc.render.resolution_y = 640, 480
    sc.cycles.samples = 24
    base = os.path.splitext(PREVIEW)[0]
    for o in built:
        for other in built:
            other.hide_render = other is not o
        lo = Vector((1e9, 1e9, 1e9))
        hi = -lo
        for c in o.bound_box:
            wc = o.matrix_world @ Vector(c)
            lo = Vector(map(min, lo, wc))
            hi = Vector(map(max, hi, wc))
        mid = (lo + hi) / 2
        size = max((hi - lo).length, 0.05)
        d = Vector((0.55, -1.0, 0.45)).normalized()
        cam.location = mid + d * size * 1.15
        cam.rotation_euler = (mid - cam.location).to_track_quat("-Z", "Y").to_euler()
        key.location = mid + Vector((-1.0, -1.5, 1.6)) * size
        key.rotation_euler = (mid - key.location).to_track_quat("-Z", "Y").to_euler()
        key.data.size = size * 2
        key.data.energy = 120 * size * size
        sc.render.filepath = f"{base}_{o.name}.png"
        bpy.ops.render.render(write_still=True)


main()
