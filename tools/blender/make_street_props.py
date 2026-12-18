"""Builds Redline's own street props in Blender (headless) and bakes them.

    blender -b -P tools/blender/make_street_props.py -- assets/models/redline_props
    (or the bpy wheel: python tools/blender/make_street_props.py -- <out dir>)

Look step 11 (Shy Town set dressing). Every prop is modelled here from
primitives (bevelled so edges catch the light), then Cycles bakes one colour
map per prop (paint colour x ambient occlusion x a little grime) and one
roughness/metal map, so the game gets soft contact shading and wear without
any texture painting. Output: <out>/<name>/<name>.gltf (+ .bin + two PNGs),
committed to the repository so builds never need Blender.
Front of each prop = game +Z (Blender -Y); it stands on y = 0.
"""
import math
import os
import random
import sys

import bpy
import bmesh

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = argv[0] if argv else "redline_props"
only = set(argv[1:])
TEX = 512


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 64
    sc.view_settings.view_transform = "Standard"


# --- Materials: base colour, roughness, metal, grime amount ---
MATS = {}


def mat(name, color, rough=0.6, metal=0.0, grime=0.5):
    MATS[name] = (color, rough, metal, grime)
    return name


def part(op, mname, bevel=0.0, segs=2, **kw):
    """Adds a primitive, gives it a material slot name, bevels its edges."""
    op(**kw)
    o = bpy.context.active_object
    o["mat"] = mname
    if bevel > 0:
        m = o.modifiers.new("bevel", "BEVEL")
        m.width = bevel
        m.segments = segs
        m.limit_method = "ANGLE"
    return o


def box(mname, center, size, bevel=0.01, rot=(0, 0, 0)):
    o = part(bpy.ops.mesh.primitive_cube_add, mname, bevel, size=1.0, location=center, rotation=rot)
    o.scale = size
    bpy.ops.object.transform_apply(scale=True, rotation=False, location=False)
    return o


def cyl(mname, center, r, depth, verts=16, rot=(0, 0, 0), bevel=0.0):
    return part(bpy.ops.mesh.primitive_cylinder_add, mname, bevel, vertices=verts, radius=r, depth=depth,
                location=center, rotation=rot)


def tube(mname, points, r, verts=10):
    """A bent pipe through points (bike racks, handles)."""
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
    o.select_set(True)
    bpy.ops.object.convert(target="MESH")
    o = bpy.context.active_object
    o["mat"] = mname
    return o


def lumpy(mname, center, radius, squash, seed):
    """A tied-off trash bag: a squashed, dented sphere."""
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=radius, location=center)
    o = bpy.context.active_object
    o["mat"] = mname
    rnd = random.Random(seed)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    dents = [(rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(0.05, 0.14)) for _ in range(9)]
    for v in bm.verts:
        x, y, z = v.co
        k = 1.0
        for dx, dy, dz, a in dents:
            d = (x / radius - dx) ** 2 + (y / radius - dy) ** 2 + (z / radius - dz) ** 2
            k -= a * math.exp(-d * 4.0)
        z2 = z * squash
        if z2 < -radius * squash * 0.55:  # flat where it sits
            z2 = -radius * squash * 0.55
        v.co = (x * k, y * k, z2 * k)
        if z > radius * 0.8:  # the tied neck
            v.co.x *= 0.35
            v.co.y *= 0.35
    bm.to_mesh(o.data)
    bm.free()
    bpy.ops.object.shade_smooth()
    return o


# --- The props ---
def dumpster():
    green = mat("paint_green", (0.05, 0.16, 0.08), 0.55, 0.3, 0.9)
    lid = mat("lid_black", (0.02, 0.02, 0.02), 0.45, 0.0, 0.6)
    steel = mat("steel_dark", (0.08, 0.08, 0.08), 0.6, 0.8, 0.8)
    rubber = mat("rubber", (0.015, 0.015, 0.015), 0.9, 0.0, 0.3)
    # Body: wider at the top, the front sloping out.
    bpy.ops.mesh.primitive_cube_add(size=1.0)
    o = bpy.context.active_object
    o["mat"] = green
    bm = bmesh.new()
    bm.from_mesh(o.data)
    for v in bm.verts:
        x, y, z = v.co
        w = 0.88 if z < 0 else 0.95
        front = -0.5 if z < 0 else -0.62
        v.co = (x * 2 * w, 0.55 if y > 0 else front, 0.18 + (z + 0.5) * 1.02)
    bm.to_mesh(o.data)
    bm.free()
    m = o.modifiers.new("bevel", "BEVEL"); m.width = 0.025; m.segments = 2
    # Top rim, ribs, fork pockets, lids, casters, lid handles.
    box(steel, (0, -0.04, 1.22), (1.96, 1.22, 0.05), 0.01)
    for x in (-0.62, 0.0, 0.62):
        box(green, (x, -0.58, 0.7), (0.06, 0.06, 0.9), 0.01, rot=(math.radians(-7), 0, 0))
    for x in (-0.98, 0.98):
        box(steel, (x, 0.0, 0.62), (0.08, 0.32, 0.16), 0.01)
    for x in (-0.49, 0.49):
        o = box(lid, (x, -0.04, 1.27), (0.95, 1.2, 0.06), 0.02, rot=(math.radians(-3), 0, 0))
        box(lid, (x, -0.66, 1.25), (0.3, 0.05, 0.04), 0.01)
    for x in (-0.75, 0.75):
        for y in (-0.35, 0.4):
            cyl(steel, (x, y, 0.14), 0.035, 0.08)
            cyl(rubber, (x, y, 0.07), 0.07, 0.05, rot=(0, math.radians(90), 0))


def newsboxes():
    reds = [mat("box_red", (0.42, 0.04, 0.03), 0.5, 0.2), mat("box_blue", (0.04, 0.1, 0.3), 0.5, 0.2),
            mat("box_yellow", (0.6, 0.45, 0.05), 0.5, 0.2)]
    glass = mat("window", (0.05, 0.06, 0.07), 0.08, 0.0, 0.2)
    paper = mat("paper", (0.7, 0.68, 0.62), 0.8, 0.0, 0.2)
    steel = mat("steel", (0.2, 0.2, 0.21), 0.5, 0.9, 0.5)
    for i, x in enumerate((-0.52, 0.0, 0.52)):
        h = (0.98, 1.05, 0.92)[i]
        box(reds[i], (x, 0.0, 0.34 + h * 0.5 * 0.7), (0.46, 0.4, h * 0.7), 0.015)
        box(glass, (x, -0.2, 0.34 + h * 0.48), (0.36, 0.01, h * 0.28), 0.0)
        box(paper, (x, -0.17, 0.34 + h * 0.45), (0.32, 0.01, h * 0.2), 0.0)
        box(steel, (x + 0.12, -0.205, 0.34 + h * 0.22), (0.08, 0.02, 0.1), 0.005)
        for dx in (-0.18, 0.18):
            box(steel, (x + dx, 0.0, 0.17), (0.03, 0.34, 0.34), 0.0)
        box(steel, (x, 0.0, 0.33), (0.44, 0.38, 0.02), 0.0)


def parking_meter():
    grey = mat("meter_grey", (0.18, 0.19, 0.2), 0.45, 0.7, 0.7)
    dark = mat("meter_dark", (0.03, 0.03, 0.03), 0.4, 0.2, 0.4)
    glass = mat("meter_glass", (0.08, 0.09, 0.1), 0.1, 0.0, 0.3)
    cyl(grey, (0, 0, 0.55), 0.035, 1.1, 12)
    cyl(grey, (0, 0, 0.02), 0.09, 0.04, 16)
    box(grey, (0, 0, 1.25), (0.2, 0.15, 0.34), 0.03)
    cyl(glass, (0, -0.02, 1.36), 0.085, 0.14, 20, rot=(math.radians(90), 0, 0))
    box(dark, (0, -0.08, 1.16), (0.07, 0.01, 0.05), 0.005)
    cyl(grey, (0, 0, 1.42), 0.1, 0.04, 20)


def bike_rack():
    galv = mat("galvanised", (0.45, 0.46, 0.47), 0.35, 0.9, 0.6)
    for x in (-0.9, 0.0, 0.9):
        pts = [(x - 0.3, 0, 0.0)]
        for k in range(9):
            a = math.pi * k / 8
            pts.append((x - 0.3 * math.cos(a), 0, 0.62 + 0.3 * math.sin(a)))
        pts.append((x + 0.3, 0, 0.0))
        tube(galv, pts, 0.03)
    box(galv, (0, 0, 0.02), (2.5, 0.08, 0.04), 0.005)


def trash_bags():
    black = mat("bag_black", (0.012, 0.012, 0.014), 0.25, 0.0, 0.4)
    white = mat("bag_white", (0.55, 0.55, 0.52), 0.35, 0.0, 0.6)
    rnd = random.Random(5)
    spots = [(-0.5, 0.05), (0.05, -0.1), (0.55, 0.1), (-0.15, 0.45), (0.35, 0.5), (0.1, 0.2)]
    for i, (x, y) in enumerate(spots):
        r = rnd.uniform(0.3, 0.38)
        z = r * 0.55 * 0.8 + (0.32 if i == 5 else 0.0)
        lumpy(white if i == 2 else black, (x, y, z), r, 0.8, i)


def mailbox():
    blue = mat("mail_blue", (0.03, 0.08, 0.24), 0.45, 0.2, 0.7)
    dark = mat("mail_dark", (0.02, 0.02, 0.025), 0.5, 0.3, 0.5)
    box(blue, (0, 0, 0.72), (0.5, 0.5, 0.82), 0.015)
    cyl(blue, (0, 0, 1.13), 0.25, 0.5, 24, rot=(math.radians(90), 0, 0))
    box(dark, (0, -0.25, 1.0), (0.32, 0.03, 0.08), 0.01)   # the chute
    box(dark, (0, -0.26, 0.55), (0.28, 0.01, 0.16), 0.0)   # info plate
    for x in (-0.22, 0.22):
        for y in (-0.22, 0.22):
            box(blue, (x, y, 0.16), (0.05, 0.05, 0.32), 0.005)


def pallets():
    wood = mat("pallet_wood", (0.36, 0.26, 0.16), 0.85, 0.0, 0.9)
    card = mat("cardboard", (0.42, 0.3, 0.17), 0.9, 0.0, 0.6)
    tape = mat("tape", (0.55, 0.45, 0.28), 0.4, 0.0, 0.2)
    for level in range(2):
        z0 = level * 0.145
        for y in (-0.5, 0.0, 0.5):
            box(wood, (0, y, z0 + 0.045), (1.2, 0.09, 0.09), 0.004)
        for x in (-0.55, -0.32, -0.1, 0.1, 0.32, 0.55):
            box(wood, (x, 0, z0 + 0.12), (0.11, 1.0, 0.022), 0.003)
    rnd = random.Random(3)
    for (x, y, sx, sy, sz) in [(-0.3, -0.2, 0.55, 0.5, 0.42), (0.28, -0.22, 0.5, 0.48, 0.38),
                               (-0.25, 0.27, 0.6, 0.45, 0.45), (0.0, -0.05, 0.5, 0.42, 0.35)]:
        z = 0.3 + sz * 0.5 + (0.42 if (x, y) == (0.0, -0.05) else 0.0)
        r = math.radians(rnd.uniform(-8, 8))
        box(card, (x, y, z), (sx, sy, sz), 0.006, rot=(0, 0, r))
        box(tape, (x, y, z + sz * 0.5), (0.06, sy * 1.01, 0.004), 0.0, rot=(0, 0, r))


PROPS = {"dumpster": dumpster, "newsboxes": newsboxes, "parking_meter": parking_meter, "bike_rack": bike_rack,
         "trash_bags": trash_bags, "mailbox": mailbox, "pallets": pallets}


def bake_and_export(name):
    sc = bpy.context.scene
    objs = [o for o in sc.objects if o.type == "MESH"]
    for o in objs:
        bpy.context.view_layer.objects.active = o
        for m in list(o.modifiers):
            bpy.ops.object.modifier_apply(modifier=m.name)
    # One material per part, from its recipe: colour x AO x grime as emission.
    for o in objs:
        name_ = o["mat"]
        color, rough, metal, grime = MATS[name_]
        m = bpy.data.materials.get(name_)
        if m is None:
            m = bpy.data.materials.new(name_)
            m.use_nodes = True
        o.data.materials.clear()
        o.data.materials.append(m)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.join()
    prop = bpy.context.active_object
    prop.name = name
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")
    # A ground plane, so the bottoms darken where they meet the pavement.
    bpy.ops.mesh.primitive_plane_add(size=8, location=(0, 0, 0))
    ground = bpy.context.active_object

    color_img = bpy.data.images.new(name + "_color", TEX, TEX)
    arm_img = bpy.data.images.new(name + "_arm", TEX, TEX)
    arm_img.colorspace_settings.name = "Non-Color"

    def setup(which):
        for m in prop.data.materials:
            color, rough, metal, grime = MATS[m.name]
            nt = m.node_tree
            nt.nodes.clear()
            out = nt.nodes.new("ShaderNodeOutputMaterial")
            emit = nt.nodes.new("ShaderNodeEmission")
            nt.links.new(emit.outputs[0], out.inputs["Surface"])
            img = nt.nodes.new("ShaderNodeTexImage")
            img.image = color_img if which == "color" else arm_img
            nt.nodes.active = img
            if which == "color":
                ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
                ao.inputs["Distance"].default_value = 0.35
                ao.samples = 16
                noise = nt.nodes.new("ShaderNodeTexNoise")
                noise.inputs["Scale"].default_value = 9.0
                noise.inputs["Detail"].default_value = 6.0
                geo = nt.nodes.new("ShaderNodeNewGeometry")
                sep = nt.nodes.new("ShaderNodeSeparateXYZ")
                nt.links.new(geo.outputs["Position"], sep.inputs[0])
                # Dirt: more near the ground and in the creases, broken up by noise.
                low = nt.nodes.new("ShaderNodeMapRange")
                nt.links.new(sep.outputs[2], low.inputs["Value"])
                low.inputs["From Min"].default_value = 0.6
                low.inputs["From Max"].default_value = 0.0
                crease = nt.nodes.new("ShaderNodeMath"); crease.operation = "SUBTRACT"
                crease.inputs[0].default_value = 1.0
                nt.links.new(ao.outputs["AO"], crease.inputs[1])
                dirt = nt.nodes.new("ShaderNodeMath"); dirt.operation = "ADD"
                nt.links.new(low.outputs[0], dirt.inputs[0])
                nt.links.new(crease.outputs[0], dirt.inputs[1])
                dn = nt.nodes.new("ShaderNodeMath"); dn.operation = "MULTIPLY"
                nt.links.new(dirt.outputs[0], dn.inputs[0])
                nt.links.new(noise.outputs["Fac"], dn.inputs[1])
                amt = nt.nodes.new("ShaderNodeMath"); amt.operation = "MULTIPLY"; amt.use_clamp = True
                nt.links.new(dn.outputs[0], amt.inputs[0])
                amt.inputs[1].default_value = grime * 1.4
                mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"
                mix.inputs["A"].default_value = (*color, 1.0)
                mix.inputs["B"].default_value = (0.09, 0.075, 0.055, 1.0)
                nt.links.new(amt.outputs[0], mix.inputs["Factor"])
                shade = nt.nodes.new("ShaderNodeMix"); shade.data_type = "RGBA"; shade.blend_type = "MULTIPLY"
                shade.inputs["Factor"].default_value = 1.0
                nt.links.new(mix.outputs["Result"], shade.inputs["A"])
                nt.links.new(ao.outputs["AO"], shade.inputs["B"])
                nt.links.new(shade.outputs["Result"], emit.inputs["Color"])
            else:
                # glTF metal/roughness map: G roughness, B metal (R left white: the game reads it as AO).
                emit.inputs["Color"].default_value = (1.0, rough, metal, 1.0)
        gm = bpy.data.materials.new("ground_" + which)
        gm.use_nodes = True
        ground.data.materials.clear()
        ground.data.materials.append(gm)

    for which, img in (("color", color_img), ("arm", arm_img)):
        setup(which)
        bpy.ops.object.select_all(action="DESELECT")
        prop.select_set(True)
        bpy.context.view_layer.objects.active = prop
        sc.render.bake.margin = 4
        sc.cycles.samples = 64 if which == "color" else 1
        bpy.ops.object.bake(type="EMIT")
    bpy.data.objects.remove(ground)

    # The exported material: the two baked maps.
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
    prop.data.materials.clear()
    prop.data.materials.append(final)
    bpy.ops.object.shade_auto_smooth(angle=math.radians(40))

    d = os.path.join(OUT, name)
    os.makedirs(d, exist_ok=True)
    for img in (color_img, arm_img):
        img.filepath_raw = os.path.join(d, img.name + ".png")
        img.file_format = "PNG"
        img.save()
    bpy.ops.object.select_all(action="DESELECT")
    prop.select_set(True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(d, name + ".gltf"), export_format="GLTF_SEPARATE",
                              use_selection=True, export_image_format="NONE" if False else "AUTO",
                              export_keep_originals=True, export_yup=True)
    tris = sum(len(p.vertices) - 2 for p in prop.data.polygons)
    print("prop", name, "triangles", tris)


for name, build in PROPS.items():
    if only and name not in only:
        continue
    reset()
    MATS.clear()
    build()
    bake_and_export(name)
