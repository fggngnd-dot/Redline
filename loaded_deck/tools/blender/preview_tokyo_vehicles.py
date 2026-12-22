"""Renders the vehicles for checking: the finished .gltf (as the game reads it), or a draft.

    blender -b -P preview_tokyo_vehicles.py -- <out.png> "<name>@x,z,turn; <name>:b@x,z,turn" [options]

<name>:b wears paint scheme b. Options: --eye x,y,z --look x,y,z --lens 50 --res 1280x720 --spp 64
--draft (shapes from --cache), --cache <folder>, --night (wet street, lamps lit), --only body,wheel
Positions are in the game's frame (metres, +Y up); turn in degrees about Y.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
from tv_art import setup_cycles  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
a = sys.argv[sys.argv.index("--") + 1:]
out, what, a = a[0], a[1], a[2:]
opt = {"eye": "5,1.8,6", "look": "0,0.7,0", "lens": "50", "res": "1280x720", "spp": "64", "only": "", "cache": os.path.join(ROOT, "build", "tokyo_vehicles"),
       "kit": os.path.join(ROOT, "loaded_deck", "assets", "models", "tokyo_vehicles.gltf")}
flags = set()
while a:
    k = a.pop(0)[2:]
    if k in opt:
        opt[k] = a.pop(0)
    else:
        flags.add(k)


def num(s):
    return tuple(float(q) for q in s.split(","))


def B(p):
    return Vector((p[0], -p[2], p[1]))


draft, night = "draft" in flags, "night" in flags
want = [w.strip() for w in what.split(";")]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
src = {}
if draft:
    for nm in {w.split("@")[0].split(":")[0] for w in want}:
        with bpy.data.libraries.load(os.path.join(opt["cache"], nm + "_draft.blend")) as (f, t):
            t.objects = f.objects
        src.update({o.name: o for o in t.objects})
else:
    bpy.ops.import_scene.gltf(filepath=opt["kit"])
    src = {o.name: o for o in sc.objects if o.type == "MESH"}
    for o in src.values():
        o.hide_render = True

FLAT = {"chrome": (.8, .8, .8, .1, 1), "alu": (.7, .7, .7, .3, 1), "tyre": (.02, .02, .02, .8, 0), "tread": (.02, .02, .02, .8, 0), "rubber": (.02, .02, .02, .8, 0), "under": (.02, .02, .02, .9, 0),
        "chassis": (.03, .03, .03, .7, 0), "lace": (.8, .8, .75, .9, 0), "whitewall": (.7, .7, .65, .8, 0), "lamp_head": (.9, .9, .9, .05, .5), "lamp_tail": (.5, .01, .01, .1, 0), "lamp_amber": (.8, .3, .02, .1, 0),
        "black_enamel": (.01, .01, .01, .2, 0), "slotblack": (.005, .005, .005, .8, 0), "steel_dark": (.08, .08, .08, .4, 1), "headlining": (.5, .47, .4, .9, 0), "paint": (.45, .06, .04, .12, 0), "roof_paint": (.7, .65, .5, .12, 0),
        "bed_boards": (.25, .17, .1, .7, 0), "tram_floor": (.2, .12, .07, .6, 0), "varnish_z": (.25, .1, .03, .2, 0), "varnish_x": (.25, .1, .03, .2, 0), "varnish_y": (.25, .1, .03, .2, 0), "deck_teak": (.3, .2, .1, .6, 0)}


def flat_mat(m):
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    c = FLAT.get(m.name.split(".")[0], (.35, .38, .42, .4, 0) if not m.name.startswith("paint") else FLAT["paint"])
    p.inputs["Base Color"].default_value = (*c[:3], 1)
    p.inputs["Roughness"].default_value, p.inputs["Metallic"].default_value = c[3], c[4]


def glass():
    m = bpy.data.materials.new("pane")
    m.use_nodes = True
    nt = m.node_tree
    o = nt.nodes["Material Output"]
    g, t, x, f = nt.nodes.new("ShaderNodeBsdfGlossy"), nt.nodes.new("ShaderNodeBsdfTransparent"), nt.nodes.new("ShaderNodeMixShader"), nt.nodes.new("ShaderNodeFresnel")
    g.inputs["Roughness"].default_value = 0.02
    t.inputs[0].default_value = (0.86, 0.91, 0.90, 1)
    nt.links.new(f.outputs[0], x.inputs[0])
    nt.links.new(t.outputs[0], x.inputs[1])
    nt.links.new(g.outputs[0], x.inputs[2])
    # Each pane has an inner sheet too; the game never draws a sheet's back, so neither does this.
    b, c, y = nt.nodes.new("ShaderNodeNewGeometry"), nt.nodes.new("ShaderNodeBsdfTransparent"), nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(b.outputs["Backfacing"], y.inputs[0])
    nt.links.new(x.outputs[0], y.inputs[1])
    nt.links.new(c.outputs[0], y.inputs[2])
    nt.links.new(y.outputs[0], o.inputs[0])
    return m


PANE = glass()


def glow(base, power):
    m = base.copy()
    nt = m.node_tree
    p = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    lk = p.inputs["Base Color"].links
    if lk:
        nt.links.new(lk[0].from_socket, p.inputs["Emission Color"])
    else:
        p.inputs["Emission Color"].default_value = p.inputs["Base Color"].default_value
    p.inputs["Emission Strength"].default_value = power
    return m


if draft:
    for m in bpy.data.materials:
        if m.name not in ("pane", "glass"):
            flat_mat(m)
lit = {}
only = [q for q in opt["only"].split(",") if q]
for w in want:
    nm, _, pos = w.partition("@")
    nm, _, var = nm.partition(":")
    p = (num(pos) if pos else ()) + (0.0,) * 3
    P = Matrix.Translation(B((p[0], 0, p[1]))) @ Matrix.Rotation(math.radians(p[2]), 4, "Z")
    for k, o in src.items():
        if not k.startswith(nm + "_"):
            continue
        part = k[len(nm) + 1:]
        if part.startswith("body") and part != ("body_" + var if var and not draft else "body"):
            continue
        if only and not any(part.startswith(q) for q in only):
            continue
        c = o.copy()
        c.data = o.data.copy()
        c.hide_render = False
        sc.collection.objects.link(c)
        c.matrix_world = P @ o.matrix_world
        for i, m in enumerate(c.data.materials):
            if part == "glass":
                c.data.materials[i] = PANE
            elif part == "glow" and not draft or (night and m.name.startswith("lamp_") and "amber" not in m.name):
                if m.name not in lit:
                    lit[m.name] = glow(m, (14 if "head" in m.name else 4) if m.name.startswith("lamp_") else (3 if night else 1.0))
                c.data.materials[i] = lit[m.name]

bpy.ops.mesh.primitive_plane_add(size=160)
fl = bpy.data.materials.new("floor")
fl.use_nodes = True
pb = fl.node_tree.nodes["Principled BSDF"]
pb.inputs["Base Color"].default_value = (0.02, 0.02, 0.022, 1) if night else (0.10, 0.10, 0.10, 1)
pb.inputs["Roughness"].default_value = 0.16 if night else 0.6
bpy.context.object.data.materials.append(fl)
wd = bpy.data.worlds.new("w")
sc.world = wd
wd.use_nodes = True
nt = wd.node_tree
env = nt.nodes.new("ShaderNodeTexEnvironment")
env.image = bpy.data.images.load(os.path.join(bpy.utils.resource_path("LOCAL"), "datafiles", "studiolights", "world", "night.exr" if night else "city.exr"))
nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
nt.nodes["Background"].inputs[1].default_value = 0.5 if night else 0.9
eye, look = B(num(opt["eye"])), B(num(opt["look"]))
span = (eye - look).length
rows = [((-0.7, 0.7, 0.6), 0.5, 30, (1, 0.95, 0.88)), ((0.9, 0.5, -0.2), 0.4, 14, (0.8, 0.9, 1))]
if night:
    rows = [((-0.9, 0.55, 0.3), 0.6, 14, (1, 0.25, 0.18)), ((0.9, 0.5, 0.0), 0.5, 12, (0.2, 0.75, 1)), ((0.0, 0.9, -0.7), 0.6, 12, (1, 0.72, 0.4)), ((0.3, 0.7, 0.9), 0.5, 7, (1, 0.8, 0.6))]
for off, size, power, col in rows:
    ld = bpy.data.lights.new("l", "AREA")
    ld.size, ld.energy, ld.color = size * span, power * span * span * 0.35, col
    lo = bpy.data.objects.new("l", ld)
    lo.location = look + B(off) * span * 1.2
    lo.rotation_euler = (look - lo.location).to_track_quat("-Z", "Y").to_euler()
    sc.collection.objects.link(lo)
cam = bpy.data.cameras.new("c")
cam.lens, cam.clip_start = float(opt["lens"]), 0.01
co = bpy.data.objects.new("c", cam)
co.location = eye
co.rotation_euler = (look - eye).to_track_quat("-Z", "Y").to_euler()
sc.collection.objects.link(co)
sc.camera = co
setup_cycles(sc, int(opt["spp"]))
sc.cycles.use_denoising = True
sc.cycles.max_bounces = 8
sc.cycles.transparent_max_bounces = 24
sc.view_settings.view_transform = "AgX"
sc.view_settings.look = "AgX - Medium High Contrast"
W, H = opt["res"].split("x")
sc.render.resolution_x, sc.render.resolution_y, sc.render.resolution_percentage = int(W), int(H), 100
sc.render.image_settings.file_format = "PNG"
sc.render.filepath = os.path.abspath(out)
bpy.ops.render.render(write_still=True)
