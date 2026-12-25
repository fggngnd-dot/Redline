"""Plain grey renders of a sculpt, no colour or hair, to judge shape alone.

    blender -b --factory-startup -P clay.py -- sculpt.npz out.png [view,view..] [size]
Views: front, three, side, low, back, eye, mouth, ear, nose, full... (below).
"""
import math
import sys

import bpy
import numpy as np
from mathutils import Vector

VIEWS = {  # angle round the head, height, look-at (mm), frame height (mm)
    "front": (0, 0, (0, -5, 40), 290), "three": (38, 2, (0, -5, 30), 290), "side": (90, 0, (0, -5, 5), 290),
    "low": (25, -28, (0, -15, 40), 260), "back": (150, 5, (0, -5, 0), 290), "high": (30, 35, (0, 5, 40), 270),
    "bfront": (0, 0, (0, -780, 0), 1900), "bthree": (40, 3, (0, -780, 0), 1900), "bside": (90, 0, (0, -780, 0), 1900), "bback": (180, 0, (0, -780, 0), 1900),
    "torso": (20, 0, (0, -420, 0), 720), "tback": (155, 5, (0, -420, 0), 720), "arm": (35, 0, (370, -440, 0), 520),
    "handback": (75, 5, (590, -765, 10), 260), "handpalm": (-75, -15, (590, -765, 10), 260), "handfront": (0, 0, (590, -765, 10), 260),
    "foot": (45, 25, (110, -1640, 60), 330), "footin": (-80, 12, (100, -1640, 60), 330), "legs": (25, 0, (60, -1230, 0), 950),
    "eye": (12, 0, (31, 2, 80), 62), "eyeside": (60, 0, (34, 0, 80), 62), "mouth": (0, 0, (0, -62, 100), 80),
    "mouth3": (45, 0, (8, -62, 98), 80), "nose": (30, -10, (0, -25, 105), 75), "ear": (80, 0, (75, -5, -8), 90),
}


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    data = np.load(a[0])
    views = a[2].split(",") if len(a) > 2 else ["front", "three", "side"]
    size = int(a[3]) if len(a) > 3 else 700
    s = bpy.context.scene
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    mat = bpy.data.materials.new("clay")
    mat.use_nodes = True
    b = mat.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.42, 0.36, 0.33, 1)
    b.inputs["Roughness"].default_value = 0.5
    for key in [k[:-2] for k in data.files if k.endswith("_v")]:
        V, F = data[key + "_v"] / 100.0, data[key + "_f"]
        me = bpy.data.meshes.new(key)
        me.vertices.add(len(V)); me.vertices.foreach_set("co", np.column_stack([V[:, 0], -V[:, 2], V[:, 1]]).ravel().astype(np.float32))
        k = F.shape[1]
        me.loops.add(F.size); me.loops.foreach_set("vertex_index", F.ravel().astype(np.int32))
        me.polygons.add(len(F)); me.polygons.foreach_set("loop_start", np.arange(0, F.size, k, dtype=np.int32))
        me.update(calc_edges=True)
        me.polygons.foreach_set("use_smooth", np.ones(len(F), bool))
        me.materials.append(mat)
        s.collection.objects.link(bpy.data.objects.new(key, me))
    s.render.engine = "CYCLES"
    s.cycles.samples = 48
    s.cycles.use_denoising = True
    p = bpy.context.preferences.addons["cycles"].preferences
    try:
        p.compute_device_type = "OPTIX"; p.get_devices()
        for d in p.devices: d.use = d.type == "OPTIX"
        s.cycles.device = "GPU"
    except Exception as e:
        print("no GPU:", e)
    w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.55, 0.62, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.35
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); s.collection.objects.link(cam); s.camera = cam
    key = bpy.data.objects.new("key", bpy.data.lights.new("key", "AREA")); key.data.size = 3; key.data.energy = 900
    rim = bpy.data.objects.new("rim", bpy.data.lights.new("rim", "AREA")); rim.data.size = 2; rim.data.energy = 500
    s.collection.objects.link(key); s.collection.objects.link(rim)
    s.view_settings.view_transform = "AgX"
    s.render.resolution_x = int(size * 0.86); s.render.resolution_y = size
    out = []
    for v in views:
        ang, el, at, tall = VIEWS[v]
        at = Vector((at[0], -at[2], at[1])) / 100
        A, E = math.radians(ang), math.radians(el)
        d = Vector((math.sin(A) * math.cos(E), -math.cos(A) * math.cos(E), math.sin(E)))
        dist = 14.0 if tall < 400 else 45.0
        cam.location = at + d * dist
        cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        cam.data.sensor_fit = "VERTICAL"; cam.data.sensor_height = 24
        cam.data.lens = 24 * dist / (tall / 100)
        for L, off, up in ((key, -50, 5.5), (rim, 140, 4)):
            B = A + math.radians(off)
            far = 1 if tall < 400 else tall / 330
            L.data.energy = (900 if L is key else 500) * far ** 2; L.data.size = 3 * far
            L.location = at * (far > 1) + Vector((math.sin(B) * 8, -math.cos(B) * 8, up)) * far
            L.rotation_euler = (at * (far > 1) - L.location).to_track_quat("-Z", "Y").to_euler()
        s.render.filepath = a[1] + "." + v + ".png"
        bpy.ops.render.render(write_still=True)
        im = bpy.data.images.load(s.render.filepath)
        px = np.empty(im.size[0] * im.size[1] * 4, np.float32); im.pixels.foreach_get(px)
        out.append(px.reshape(im.size[1], im.size[0], 4))
    out += [np.zeros_like(out[0])] * (-len(out) % 3 if len(out) > 3 else 0)
    sheet = np.concatenate([np.concatenate(out[i:i + 3], 1) for i in range(0, len(out), 3)][::-1], 0) if len(out) > 3 else np.concatenate(out, 1)
    im = bpy.data.images.new("sheet", sheet.shape[1], sheet.shape[0])
    im.pixels.foreach_set(sheet.ravel()); im.filepath_raw = a[1]; im.file_format = "PNG"; im.save()
    import os
    for v in views: os.remove(a[1] + "." + v + ".png")


main()
