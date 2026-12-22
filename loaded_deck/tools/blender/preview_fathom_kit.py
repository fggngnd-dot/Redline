"""Renders the finished kit (the .gltf itself, as the game reads it) for checking.

    blender -b -P preview_fathom_kit.py -- <kit.gltf> <out.png> "<node>@x,y,z,turn; <node>..." [camera x,y,z] [look at x,y,z] [lens mm] [width] [height] [samples]

Positions are in the game's frame (metres, +Y up, +Z toward the player), turn in degrees about Y
(two more numbers tilt it about X, then Z).
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

a = sys.argv[sys.argv.index("--") + 1:]
kit, out, what = a[0], a[1], a[2]
num = lambda s: tuple(float(q) for q in s.split(","))
eye, look = num(a[3]), num(a[4])
lens = float(a[5]) if len(a) > 5 else 50
W, H = int(a[6]) if len(a) > 6 else 1280, int(a[7]) if len(a) > 7 else 800
spp = int(a[8]) if len(a) > 8 else 96
B = lambda p: Vector((p[0], -p[2], p[1]))

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=kit)
src = {o.name: o for o in bpy.context.scene.objects if o.type == "MESH"}
for o in src.values():
    o.hide_render = True


def special(kind, base):
    nm = kind + "_" + base.name
    if nm in bpy.data.materials:
        return bpy.data.materials[nm]
    m = base.copy()
    m.name = nm
    nt = m.node_tree
    out_ = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
    pr = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    if kind == "glow":
        e = nt.nodes.new("ShaderNodeEmission")
        e.inputs[1].default_value = 2.5
        nt.links.new(pr.inputs["Base Color"].links[0].from_socket, e.inputs[0])
        nt.links.new(e.outputs[0], out_.inputs[0])
    else:
        g, t, mx = nt.nodes.new("ShaderNodeBsdfGlossy"), nt.nodes.new("ShaderNodeBsdfTransparent"), nt.nodes.new("ShaderNodeMixShader")
        f = nt.nodes.new("ShaderNodeFresnel")
        g.inputs["Roughness"].default_value = 0.03
        t.inputs[0].default_value = (0.93, 0.96, 0.95, 1)
        nt.links.new(f.outputs[0], mx.inputs[0])
        nt.links.new(t.outputs[0], mx.inputs[1])
        nt.links.new(g.outputs[0], mx.inputs[2])
        nt.links.new(mx.outputs[0], out_.inputs[0])
    return m


for item in what.split(";"):
    nm, _, pos = item.strip().partition("@")
    p = num(pos) if pos else (0, 0, 0, 0)
    p = tuple(p) + (0.0,) * (6 - len(p))
    o = src[nm].copy()
    o.data = o.data.copy()
    o.hide_render = False
    bpy.context.scene.collection.objects.link(o)
    o.matrix_world = Matrix.Translation(B(p)) @ Matrix.Rotation(math.radians(p[3]), 4, "Z") @ Matrix.Rotation(math.radians(p[4]), 4, "X") @ Matrix.Rotation(math.radians(-p[5]), 4, "Y") @ src[nm].matrix_world
    for i, m in enumerate(o.data.materials):
        if ".glow" in nm or nm.endswith(".glass") or nm.endswith(".water") or nm == "whisky_glass":
            o.data.materials[i] = special("glow" if ".glow" in nm else "glass", m)

sc = bpy.context.scene
with open(os.path.splitext(kit)[0] + ".json", encoding="utf-8") as fh:
    facts = json.load(fh)["nodes"]
for item in what.split(";"):  # lamps a prop asks the game to place
    nm, _, pos = item.strip().partition("@")
    for q in [v for k, v in facts.get(nm, {}).items() if k.endswith("_lamp")]:
        p = tuple(num(pos)) if pos else (0, 0, 0, 0)
        l = bpy.data.lights.new("jar", "AREA")
        l.shape, l.size, l.size_y, l.energy, l.color = "RECTANGLE", *q["size"], q["watts"], q["colour"]
        lo = bpy.data.objects.new("jar", l)
        lo.matrix_world = Matrix.Translation(B(p)) @ Matrix.Rotation(math.radians(p[3]), 4, "Z") @ Matrix.Translation(B(q["at"])) @ Matrix.Rotation(math.radians(q["back"]), 4, "X")
        lo.visible_camera = lo.visible_glossy = False
        sc.collection.objects.link(lo)
bpy.ops.mesh.primitive_plane_add(size=60)
fl = bpy.data.materials.new("floor")
fl.use_nodes = True
fl.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.035, 0.03, 0.03, 1)
fl.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.4
bpy.context.object.data.materials.append(fl)
hdr = os.path.join(bpy.utils.resource_path("LOCAL"), "datafiles", "studiolights", "world", "interior.exr")
w = bpy.data.worlds.new("w")
sc.world = w
w.use_nodes = True
env = w.node_tree.nodes.new("ShaderNodeTexEnvironment")
env.image = bpy.data.images.load(hdr)
w.node_tree.links.new(env.outputs[0], w.node_tree.nodes["Background"].inputs[0])
w.node_tree.nodes["Background"].inputs[1].default_value = 0.55
tgt = B(look)
span = (B(eye) - tgt).length
for off, size, power, col in (((-0.6, 0.9, 0.5), 0.5, 26, (1, 0.86, 0.68)), ((0.8, 0.7, -0.3), 0.35, 14, (0.7, 0.86, 1))):
    l = bpy.data.lights.new("l", "AREA")
    l.size = size * span
    l.energy = power * span * span
    l.color = col
    lo = bpy.data.objects.new("l", l)
    lo.location = tgt + B(off) * span * 1.3
    lo.rotation_euler = (tgt - lo.location).to_track_quat("-Z", "Y").to_euler()
    sc.collection.objects.link(lo)
cam = bpy.data.cameras.new("c")
cam.lens = lens
cam.clip_start = 0.005
co = bpy.data.objects.new("c", cam)
co.location = B(eye)
co.rotation_euler = (tgt - co.location).to_track_quat("-Z", "Y").to_euler()
sc.collection.objects.link(co)
sc.camera = co
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
from fk_art import setup_cycles  # noqa: E402
setup_cycles(sc, spp)
sc.cycles.use_denoising = True
sc.cycles.max_bounces = 8
sc.cycles.transparent_max_bounces = 16
sc.view_settings.view_transform = "AgX"
sc.view_settings.look = "AgX - Medium High Contrast"
sc.render.resolution_x, sc.render.resolution_y, sc.render.resolution_percentage = W, H, 100
sc.render.image_settings.file_format = "PNG"
sc.render.filepath = os.path.abspath(out)
bpy.ops.render.render(write_still=True)
