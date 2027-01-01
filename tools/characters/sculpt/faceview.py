"""Grey pictures of expressions: python faceview.py -> run in Blender:

    blender -b --factory-startup --python-use-system-env -P faceview.py -- head.npz out.png "mouth-open=1;eye-left-closure=1,eye-right-closure=1" size [frame width: closer, on the mouth]
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Vector

import face
import head
from gamemesh import make

a = sys.argv[sys.argv.index("--") + 1:]; H = np.load(a[0]); size = int(a[3])
P2 = lambda v: np.column_stack([v[:, 0], -v[:, 2], v[:, 1]]) * 0.01                   # noqa: E731
s = bpy.context.scene; s.render.engine = "CYCLES"; s.cycles.samples = 24; s.cycles.use_denoising = True
p = bpy.context.preferences.addons["cycles"].preferences; p.compute_device_type = "OPTIX"; p.get_devices()
for d in p.devices: d.use = d.type == "OPTIX"
s.cycles.device = "GPU"; w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.55, 0.6, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 0.45
L = bpy.data.objects.new("k", bpy.data.lights.new("k", "AREA")); L.data.energy = 420; L.data.size = 2.5; s.collection.objects.link(L)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); s.collection.objects.link(cam); s.camera = cam; cam.data.type = "ORTHO"; cam.data.ortho_scale = float(a[4]) if len(a) > 4 else 2.5
s.render.resolution_x = s.render.resolution_y = size


def shade(o, c, rough=0.45):
    o.data.polygons.foreach_set("use_smooth", np.ones(len(o.data.polygons), bool)); m = bpy.data.materials.new("m"); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*c, 1); b.inputs["Roughness"].default_value = rough; o.data.materials.append(m)


R = H["rest"]; bend = H["head_v"] - R; keep = (R[:, 1] > -160)[H["head_f"]].all(1); F = H["head_f"][keep]; tv, tn, tt, tc, tj = face.teeth()
for n, spec in enumerate(a[2].split(";")):
    for o in [o for o in bpy.data.objects if o.type == "MESH"]: bpy.data.objects.remove(o)
    V = R.copy(); T = tv.copy()
    for part in spec.split(","):
        if "=" not in part: continue
        u, k = part.split("="); V += face.move(u, R) * float(k)
        T += face.inner(u, tv, tj) * float(k)
    shade(make("skin", P2(V + bend), F.astype(np.int32)), (0.55, 0.40, 0.33)); shade(make("teeth", P2(head.warp(T)), tt.astype(np.int32)), (0.8, 0.76, 0.68), 0.2)
    for e in ("eyel", "eyer"): shade(make(e, P2(H[e + "_v"]), H[e + "_f"].astype(np.int32)), (0.8, 0.8, 0.8), 0.1)
    r = math.radians(24); d = Vector((math.sin(r), -math.cos(r), 0.02)); c = Vector((0.1, 0, -0.25) if len(a) < 5 else (0, -0.9, -0.64)); cam.location = c + d * 9; cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    L.location = c + Vector((-3, -4, 2.4)); L.rotation_euler = (c - L.location).to_track_quat("-Z", "Y").to_euler(); s.render.filepath = a[1].replace(".png", "-%d.png" % n); bpy.ops.render.render(write_still=True)
