"""Grey pictures of the draped clothes on the body: blender -b -P drapeview.py -- game.npz clothes.npz out.png size"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Vector

from gamemesh import make

a = sys.argv[sys.argv.index("--") + 1:]
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
P = lambda v: np.column_stack([v[:, 0], -v[:, 2], v[:, 1]]) * 0.01                   # noqa: E731
G = np.load(a[0]); C = np.load(a[1])
K = np.load(a[6]) if len(a) > 6 else None
for n, v, f, c in ([] if K is None else [("s%d" % k, K[q + "_v"] * [m, 1, 1], K[q + "_f"][:, ::m], (0.75, 0.75, 0.73)) for k, (q, m) in enumerate((("shoe", 1), ("shoe", -1), ("lace", 1), ("lace", -1)))]) + [("body", G["v"], G["t"], (0.55, 0.36, 0.27))] + [(k, C[k + "_v"], C[k + "_f"], q) for k, q in (("tee", (0.7, 0.7, 0.68)), ("jeans", (0.10, 0.16, 0.28)), ("bomber", (0.09, 0.11, 0.08)), ("shoes", (0.7, 0.7, 0.7))) if k + "_v" in C]:
    o = make(n, P(v), f.astype(np.int32)); o.data.polygons.foreach_set("use_smooth", np.ones(len(f), bool)); m = bpy.data.materials.new(n); m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*c, 1); m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.6; o.data.materials.append(m)
s = bpy.context.scene; s.render.engine = "CYCLES"; s.cycles.samples = 32; s.cycles.use_denoising = True
p = bpy.context.preferences.addons["cycles"].preferences; p.compute_device_type = "OPTIX"; p.get_devices()
for d in p.devices: d.use = d.type == "OPTIX"
s.cycles.device = "GPU"; w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.55, 0.6, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 0.5
L = bpy.data.objects.new("k", bpy.data.lights.new("k", "AREA")); L.data.energy = 5000; L.data.size = 5; s.collection.objects.link(L)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); s.collection.objects.link(cam); s.camera = cam; cam.data.type = "ORTHO"; cam.data.ortho_scale = float(a[5]) if len(a) > 5 else 17
size = int(a[3]); s.render.resolution_x, s.render.resolution_y = int(size * 0.8), size; mid = float(a[4]) if len(a) > 4 else 8.0
for k, ang in enumerate((15, 90, 180)):
    r = math.radians(ang); d = Vector((math.sin(r), -math.cos(r), 0.05)); c = Vector((0, 0, mid)); cam.location = c + d * 40; cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    q = r - 0.9; L.location = c + Vector((math.sin(q) * 14, -math.cos(q) * 14, 9)); L.rotation_euler = (c - L.location).to_track_quat("-Z", "Y").to_euler()
    s.render.filepath = a[2].replace(".png", "-%d.png" % k); bpy.ops.render.render(write_still=True)
