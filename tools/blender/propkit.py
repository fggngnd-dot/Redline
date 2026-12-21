"""Shared kit template for Redline's Blender prop kits (headless).

Every kit script (make_roof_kit.py, ...) builds its props from these
primitives, then bake_and_export() bakes one colour map (paint x ambient
occlusion x grime) and one roughness/metal map per prop and writes
<out>/<name>/<name>.gltf (+ .bin + two PNGs). Outputs are committed, so
builds never need Blender. Front of each prop = game +Z (Blender -Y); it
stands on y = 0. Sizes are real-world metres.

run(PROPS, argv): builds every prop in PROPS (or only those named after the
out dir) into the out dir given after "--".
"""
import math
import os
import random
import sys

import bpy
import bmesh

OUT = "redline_kit"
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


def bake_and_export(name, tex=None):
    tex = tex or TEX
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

    color_img = bpy.data.images.new(name + "_color", tex, tex)
    arm_img = bpy.data.images.new(name + "_arm", tex, tex)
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




def run(props, argv=None, tex=None):
    """props: name -> builder (or (builder, texture size)). argv: [out dir, names...]."""
    global OUT
    if argv is None:
        argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    OUT = argv[0] if argv else OUT
    only = set(argv[1:])
    for name, build in props.items():
        if only and name not in only:
            continue
        size = tex
        if isinstance(build, tuple):
            build, size = build
        reset()
        MATS.clear()
        build()
        bake_and_export(name, size)
