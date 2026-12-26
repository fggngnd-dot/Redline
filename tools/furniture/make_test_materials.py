"""A row of balls and tiles, one per shared texture set, to judge the room light and the sets with
(not for the catalogue).

    blender -b -P tools/furniture/make_test_materials.py -- <furniture folder>
"""
import json
import math
import os
import sys

import bpy

ROOT = sys.argv[sys.argv.index("--") + 1]
OUT = os.path.join(ROOT, "test", "test_materials")
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
sets = sorted(d for d in os.listdir(os.path.join(ROOT, "_shared")) if os.path.isdir(os.path.join(ROOT, "_shared", d)))
cols = 6
for i, s in enumerate(sets):
    mat = bpy.data.materials.new(s)
    mat.use_nodes = True
    x, y = (i % cols - (min(cols, len(sets)) - 1) / 2) * 0.36, (i // cols) * 0.5
    z = 0.12 + (i // cols) * 0.22
    info = os.path.join(ROOT, "_shared", s, s + ".json")
    tile = float(json.load(open(info)).get("tile_m", 1.0)) if os.path.exists(info) else 1.0
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=0.12, location=(x, y, z + 0.14))
    ball = bpy.context.active_object
    uv = ball.data.uv_layers.active.data
    for l in uv:
        l.uv = (l.uv[0] * 2 * math.pi * 0.12 / tile, l.uv[1] * math.pi * 0.12 / tile)
    for p in ball.data.polygons:
        p.use_smooth = True
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z / 2))
    block = bpy.context.active_object
    block.scale = (0.3, 0.3, z)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    m = block.modifiers.new("b", "BEVEL")
    m.width, m.segments = 0.006, 3
    bpy.ops.object.modifier_apply(modifier="b")
    uv = block.data.uv_layers.active.data
    for p in block.data.polygons:
        k = max(range(3), key=lambda a: abs(p.normal[a]))
        a, b = [(1, 2), (0, 2), (0, 1)][k]
        for li in p.loop_indices:
            v = block.data.vertices[block.data.loops[li].vertex_index].co
            uv[li].uv = ((v[a] + i * 0.13) / tile, v[b] / tile)
    for o in (ball, block):
        o.data.materials.append(mat)
        o.name = f"{s}_{o.name}"
bb = [o.location.y for o in bpy.data.objects]
for o in bpy.data.objects:
    o.location.y -= (min(bb) + max(bb)) / 2
path = os.path.join(OUT, "test_materials.gltf")
bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", export_yup=True, export_apply=True)
g = json.load(open(path))
g["images"], g["textures"] = [], []
for m in g["materials"]:
    n = len(g["images"])
    s = m["name"]
    for part in ("color", "normal", "arm"):
        g["images"].append({"uri": f"../../_shared/{s}/{s}_{part}.png", "mimeType": "image/png"})
        g["textures"].append({"source": len(g["images"]) - 1})
    m["pbrMetallicRoughness"] = {"baseColorTexture": {"index": n}, "metallicRoughnessTexture": {"index": n + 2}}
    m["normalTexture"] = {"index": n + 1}
json.dump(g, open(path, "w"))
print("wrote", len(sets), "sets:", ", ".join(sets))
