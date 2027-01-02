"""Builds a plain cabinet that uses every feature of the furniture format, to
check the loader with (not for the catalogue).

    blender -b -P tools/furniture/make_test_cabinet.py -- <furniture folder> <shared set>

Three detail levels, two hinged doors, a sliding drawer, a glass top, a
glowing knob, occlusion in the vertex colour, a shared wood set used by path,
and two variants. Writes <folder>/test/test_cabinet/.
"""
import json
import os
import sys

import bpy

argv = sys.argv[sys.argv.index("--") + 1:]
ROOT, SET = argv[0], argv[1]
NAME = "test_cabinet"
OUT = os.path.join(ROOT, "test", NAME)
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)

wood = bpy.data.materials.new("wood")
wood.use_nodes = True
paint = bpy.data.materials.new("paint")
paint.use_nodes = True
paint.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.05, 0.12, 0.2, 1)


def board(name, centre, size, mat, bevel=0.004, segments=3, dark=1.0):
    """A bevelled board with UVs in metres and its shade in the colour attribute."""
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=centre)
    o = bpy.context.active_object
    o.name = o.data.name = name
    o.scale = size
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if bevel:
        m = o.modifiers.new("b", "BEVEL")
        m.width, m.segments = bevel, segments
        bpy.ops.object.modifier_apply(modifier="b")
    o.data.materials.append(mat)
    uv = o.data.uv_layers.active or o.data.uv_layers.new()
    for p in o.data.polygons:
        axis = max(range(3), key=lambda k: abs(p.normal[k]))
        a, b = [(1, 2), (0, 2), (0, 1)][axis]
        for li in p.loop_indices:
            v = o.data.vertices[o.data.loops[li].vertex_index].co
            uv.data[li].uv = (v[a], v[b])
    col = o.data.color_attributes.new("ao", "FLOAT_COLOR", "POINT")
    for i, v in enumerate(o.data.vertices):
        shade = dark * (0.35 + 0.65 * min(max(v.co.z / 0.25, 0), 1))
        col.data[i].color = (shade, shade, shade, 1)
    return o


def join(name, parts):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1:
        bpy.ops.object.join()
    parts[0].name = parts[0].data.name = name


W, D, H = 1.0, 0.45, 0.8
for lod, (bevel, seg) in enumerate([(0.004, 8), (0.004, 1), (0, 0)]):
    t = 0.02
    join(f"{NAME}_LOD{lod}", [
        board("a", (-W / 2 + t / 2, 0, H / 2), (t, D, H), wood, bevel, seg),
        board("b", (W / 2 - t / 2, 0, H / 2), (t, D, H), wood, bevel, seg),
        board("c", (0, 0, H - t / 2), (W, D, t), wood, bevel, seg),
        board("d", (0, 0, 0.08), (W - 2 * t, D, t), wood, bevel, seg),
        board("e", (0, D / 2 - 0.005, H / 2), (W - 2 * t, 0.01, H), wood, 0, 0, 0.6),
        board("f", (0, 0, 0.58), (W - 2 * t, D - 0.03, t), wood, bevel, seg, 0.6),
    ])
front = -D / 2
join("door_l", [board("a", (-0.24, front - 0.01, 0.33), (0.475, 0.02, 0.46), paint)])
join("door_r", [board("a", (0.24, front - 0.01, 0.33), (0.475, 0.02, 0.46), paint)])
join("drawer_1", [board("a", (0, front - 0.01, 0.68), (0.955, 0.02, 0.17), wood),
                  board("b", (0, front + 0.18, 0.62), (0.9, 0.36, 0.01), wood),
                  board("c", (-0.45, front + 0.18, 0.67), (0.01, 0.36, 0.1), wood),
                  board("d", (0.45, front + 0.18, 0.67), (0.01, 0.36, 0.1), wood)])
board("glass_top", (0, 0, H + 0.004), (W, D, 0.008), paint, 0)
board("glow_knob", (0, 0, H + 0.05), (0.04, 0.04, 0.04), paint, 0.01)

bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, NAME + ".gltf"), export_format="GLTF_SEPARATE", export_yup=True,
                          export_apply=True, export_vertex_color="ACTIVE", export_all_vertex_colors=False)
# Point the wood at the shared set by path (what every piece in the catalogue does).
path = os.path.join(OUT, NAME + ".gltf")
g = json.load(open(path))
base = f"../../_shared/{SET}/{SET}"
g["images"] = [{"uri": base + s, "mimeType": "image/png"} for s in ("_color.png", "_normal.png", "_arm.png")]
g["textures"] = [{"source": i} for i in range(3)]
for m in g["materials"]:
    if m["name"] == "wood":
        m["pbrMetallicRoughness"] = {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 2}}
        m["normalTexture"] = {"index": 1}
json.dump(g, open(path, "w"), indent=1)
open(os.path.join(OUT, NAME + ".parts.txt"), "w").write("""# test cabinet, game axes (x right, y up, z front), metres
hinge door_l  -0.4775 0.33 0.225   0 1 0   0 -100
hinge door_r   0.4775 0.33 0.225   0 1 0   0 100
slide drawer_1  0 0 1  0.3
box 0 0.4 0  0.5 0.4 0.225
seat 0 0.8 0  0
variant red    paint=0.4,0.02,0.02
variant light  wood=oak_natural paint=0.6,0.6,0.55
""")
print("wrote", OUT)
