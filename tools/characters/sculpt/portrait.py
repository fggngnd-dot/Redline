"""A studio picture of a finished pack (.char, .body and its textures), to judge a person before the game is built.

    blender -b --factory-startup --python-use-system-env -P portrait.py -- packfolder out.png [view,view..] [height px]
"""
import math
import os
import struct
import sys

import bpy
import numpy as np
from mathutils import Vector

VIEWS = {"chest": (14, 3, (0, 1330, 60), 560), "belt": (20, 6, (0, 980, 40), 500), "beltr": (-75, 6, (0, 960, 0), 500), "beltl": (75, 6, (0, 960, 0), 500), "beltb": (165, 6, (0, 960, 0), 500), "neckb": (150, 12, (0, 1480, 0), 480), "arm": (80, 4, (100, 1380, 0), 520), "feet": (25, 8, (0, 130, 40), 520), "front": (0, 2, (0, 1668, 30), 330), "three": (38, 2, (0, 1668, 15), 330), "left": (-38, 2, (0, 1668, 15), 330), "side": (88, 0, (0, 1668, -10), 330), "back": (160, 4, (0, 1650, -10), 360), "body": (24, 2, (0, 900, 0), 1960), "bfront": (0, 2, (0, 950, 0), 2060), "bback": (195, 2, (0, 900, 0), 1960), "bside": (90, 2, (0, 900, 0), 1960), "bleft": (-60, 2, (0, 900, 0), 1960)}
a = sys.argv[sys.argv.index("--") + 1:]; folder = os.path.abspath(a[0]); views = a[2].split(",") if len(a) > 2 else ["front", "three"]; size = int(a[3]) if len(a) > 3 else 1000
name = os.path.basename(os.path.normpath(folder)); f = open(os.path.join(folder, name + ".body"), "rb"); assert f.read(4) == b"RLB2"
nb, nv, nt, npart, nh = struct.unpack("<5I", f.read(20)); bind = np.frombuffer(f.read(nb * 48), "<f4").reshape(nb, 3, 4); parts = []
for _ in range(npart): n = f.read(32).rstrip(b"\0").decode(); parts.append((n, *struct.unpack("<4I", f.read(16))))
VT = np.frombuffer(f.read(68 * nv), np.dtype([("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("c", "<f4", 3), ("loose", "<f4"), ("b", "u1", 4), ("w", "<f4", 4)])); TR = np.frombuffer(f.read(12 * nt), "<u4").reshape(-1, 3)
POSE = os.environ.get("POSE"); foot = 0.0
if POSE:                                                                                      # posing.py
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import posing
    AP = posing.matrices(bind, POSE); VT = VT.copy(); VT["p"], VT["n"] = posing.skin(VT["p"].astype(float), VT["n"].astype(float), VT["b"].astype(int), VT["w"].astype(float), AP); foot = VT["p"][:, 1].min() - 2; VT["p"][:, 1] -= foot; VIEWS.update({"bfront": (28, 4, (0, 900, 60), 1960), "bside": (80, 3, (0, 900, 60), 1960), "bback": (-140, 6, (0, 900, 0), 1960), "bleft": (-60, 4, (0, 900, 60), 1960)})
tex = {}
for line in open(os.path.join(folder, name + ".char")):
    q = line.split()
    if q and q[0] in ("skin", "cloth"): tex[q[0] + ":" + q[1]] = q[2:]
    if q and q[0] == "eye": tex["eye"] = q[1:]
s = bpy.context.scene
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
P2 = lambda v: np.column_stack([v[:, 0], -v[:, 2], v[:, 1]]) * 0.001                                                       # noqa: E731


def material(key, kind):
    m = bpy.data.materials.new(key); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]; col = nt.nodes.new("ShaderNodeVertexColor"); col.layer_name = "col"; mul = nt.nodes.new("ShaderNodeMix"); mul.data_type = "RGBA"; mul.blend_type = "MULTIPLY"; mul.inputs[0].default_value = 1; mul.clamp_result = False
    nt.links.new(col.outputs[0], mul.inputs[7]); mul.inputs[6].default_value = (1, 1, 1, 1); nt.links.new(mul.outputs[2], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = 0.6
    if key in tex:
        im = [bpy.data.images.load(os.path.normpath(os.path.join(folder, q))) for q in tex[key]]
        for q in im[1:]: q.colorspace_settings.name = "Non-Color"
        T = [nt.nodes.new("ShaderNodeTexImage") for _ in im]
        for t, q in zip(T, im): t.image = q
        nt.links.new(T[0].outputs[0], mul.inputs[6]); nm = nt.nodes.new("ShaderNodeNormalMap"); nt.links.new(T[1].outputs[0], nm.inputs["Color"]); kind != "eye" and nt.links.new(nm.outputs[0], b.inputs["Normal"])
        sp = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(T[2].outputs[0], sp.inputs[0]); nt.links.new(sp.outputs[1], b.inputs["Roughness"])
    if kind == "skin": b.inputs["Subsurface Weight"].default_value = 0.22; b.inputs["Subsurface Radius"].default_value = (0.0040, 0.0014, 0.0007); b.inputs["Subsurface Scale"].default_value = 1; b.inputs["Specular IOR Level"].default_value = 0.42
    if key == "lens": b.inputs["Alpha"].default_value = 0.10; b.inputs["Roughness"].default_value = 0.04
    if kind == "eye": b.inputs["Roughness"].default_value = 0.06
    return m


for n, v0, vn, t0, tn in parts:
    q = VT[v0:v0 + vn]; T = TR[t0:t0 + tn].astype(np.int64) - v0; key = n.split("/")[0]; kind = "eye" if key == "eye" else key.split(":")[0]
    if key == "mouth": q = q.copy(); q["c"] = q["c"] * q["uv"][:, 1:2]
    me = bpy.data.meshes.new(n); me.vertices.add(vn); me.vertices.foreach_set("co", P2(q["p"]).astype(np.float32).ravel()); me.loops.add(T.size); me.loops.foreach_set("vertex_index", T.astype(np.int32).ravel())
    me.polygons.add(len(T)); me.polygons.foreach_set("loop_start", np.arange(0, T.size, 3, dtype=np.int32)); uv = q["uv"][T.ravel()] * ([0.5, 0.5] if kind == "eye" else [1, -1]) + ([0.5, 0.5] if kind == "eye" else [0, 1])
    me.uv_layers.new(name="uv").data.foreach_set("uv", uv.astype(np.float32).ravel()); c = np.maximum(q["c"][T.ravel()], 0) ** 2.2 if kind != "eye" else np.ones((T.size, 3)); lay = me.color_attributes.new("col", "FLOAT_COLOR", "CORNER"); lay.data.foreach_set("color", np.column_stack([c, np.ones(len(c))]).astype(np.float32).ravel())
    me.update(calc_edges=True); me.polygons.foreach_set("use_smooth", np.ones(len(T), bool)); nn = np.column_stack([q["n"][:, 0], -q["n"][:, 2], q["n"][:, 1]]); me.normals_split_custom_set_from_vertices(nn.tolist())
    me.materials.append(material(key, kind)); s.collection.objects.link(bpy.data.objects.new(n, me))
for _ in range(nh):
    n = f.read(32).rstrip(b"\0").decode(); k, m, rad = struct.unpack("<2If", f.read(12)); lo, hi = np.frombuffer(f.read(24), "<f4").reshape(2, 3); P = np.frombuffer(f.read(k * m * 6), "<u2").reshape(-1, 3) / 65535.0 * (hi - lo) + lo; C = np.frombuffer(f.read(k * 3), "u1").reshape(-1, 3) / 255.0; hb = np.frombuffer(f.read(k * 4), "u1").reshape(-1, 4); hw = np.frombuffer(f.read(k * 16), "<f4").reshape(-1, 4)
    if POSE: P = posing.skin(P, None, np.repeat(hb.astype(int), m, 0), np.repeat(hw, m, 0), AP)[0] - [0, foot, 0]
    cu = bpy.data.hair_curves.new(n); cu.add_curves([m] * k); cu.points.foreach_set("position", P2(P).astype(np.float32).ravel()); r = np.tile(rad * 0.001 * np.linspace(1, 0.45, m), k); cu.points.foreach_set("radius", r.astype(np.float32))
    at = cu.attributes.new("tone", "FLOAT_COLOR", "CURVE"); at.data.foreach_set("color", np.column_stack([C ** 1.0, np.ones(k)]).astype(np.float32).ravel()); mt = bpy.data.materials.new(n); mt.use_nodes = True; nt = mt.node_tree; b = nt.nodes["Principled BSDF"]
    A = nt.nodes.new("ShaderNodeAttribute"); A.attribute_name = "tone"; nt.links.new(A.outputs["Color"], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = 0.42; b.inputs["Specular IOR Level"].default_value = 0.35; cu.materials.append(mt); s.collection.objects.link(bpy.data.objects.new(n, cu))
s.render.engine = "CYCLES"; s.cycles.samples = 64; s.cycles.use_denoising = True; p = bpy.context.preferences.addons["cycles"].preferences; p.compute_device_type = "OPTIX"; p.get_devices()
for d in p.devices: d.use = d.type == "OPTIX"
s.cycles.device = "GPU"; w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.70, 0.82, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 0.75; s.view_settings.view_transform = "AgX"; s.view_settings.look = "AgX - Medium High Contrast"
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); s.collection.objects.link(cam); s.camera = cam; key = bpy.data.objects.new("key", bpy.data.lights.new("key", "AREA")); s.collection.objects.link(key); key.data.color = (1, 0.94, 0.86); ims = []
for v in views:
    ang, el, at, tall = VIEWS[v]; at = Vector((at[0], -at[2], at[1])) * 0.001; A, E = math.radians(ang), math.radians(el); d = Vector((math.sin(A) * math.cos(E), -math.cos(A) * math.cos(E), math.sin(E))); dist = 1.5 if tall < 600 else 5.5
    cam.location = at + d * dist; cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler(); cam.data.sensor_fit = "VERTICAL"; cam.data.sensor_height = 24; cam.data.lens = 24 * dist / (tall * 0.001); cam.data.clip_start = 0.05
    k = 1 if tall < 600 else 4; L = Vector((-0.75, -1.15, 0.85)) * k; key.location = at + L; key.rotation_euler = (-L).to_track_quat("-Z", "Y").to_euler(); key.data.size = 0.7 * k; key.data.energy = 34 * k * k
    s.render.resolution_y = size; s.render.resolution_x = int(size * (0.80 if tall < 600 else 0.62 if POSE else 0.42)); s.render.filepath = a[1] + ".%s.png" % v; bpy.ops.render.render(write_still=True); ims.append(s.render.filepath)
from PIL import Image
I = [Image.open(q).convert("RGB") for q in ims]; W = Image.new("RGB", (sum(i.width for i in I), size)); x = 0
for i in I: W.paste(i, (x, 0)); x += i.width
W.save(a[1], quality=93); I.clear()
for q in ims: os.remove(q)
