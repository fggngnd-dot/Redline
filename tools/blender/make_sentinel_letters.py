"""Builds the Skydeck museum's SHY TOWN letters (Sentinel Tower, LL2) in Blender, headless:

    python -c "import bpy, sys; sys.argv = ['x', '--', 'assets/models/sentinel']; exec(open('tools/blender/make_sentinel_letters.py').read())"
    (or blender -b -P tools/blender/make_sentinel_letters.py -- assets/models/sentinel)

Writes shy_town_letters.gltf + .bin: one node, `shy_town`, the words set in Blender's own
built-in font, emboldened, 2.4 m cap height, 0.5 m deep with rounded (bevelled) edges, standing
on y = 0, reading along +x, the lit faces looking along +z (glTF axes). Two materials:
`face` (emissive: the game paints a photograph of the city on it per vertex, so the front is
cut into an 8 cm grid to carry the picture) and `frame` (the black sides and back).
Our own type and geometry; no real sign is copied.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
out_dir = argv[0] if argv else "assets/models/sentinel"
os.makedirs(out_dir, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)

CAP = 2.4      # metres, the H's height
DEPTH = 0.5    # front to back
GRID = 0.08    # the face's picture grid

curve = bpy.data.curves.new("shy_town", "FONT")
curve.body = "SHY TOWN"
curve.align_x = "LEFT"
curve.offset = 0.035     # embolden the strokes (in font units, before scaling)
curve.extrude = 0.08
curve.bevel_depth = 0.022
curve.bevel_resolution = 3
curve.resolution_u = 6
curve.space_character = 1.12
obj = bpy.data.objects.new("shy_town", curve)
bpy.context.scene.collection.objects.link(obj)
bpy.context.view_layer.objects.active = obj
obj.select_set(True)
bpy.ops.object.convert(target="MESH")
obj = bpy.context.view_layer.objects.active

# Scale so the cap height is CAP, depth DEPTH; stand it up (Blender: text in XY facing +Z ->
# letters in XZ facing -Y, which glTF export turns into facing +Z).
me = obj.data
xs = [v.co.x for v in me.vertices]
ys = [v.co.y for v in me.vertices]
zs = [v.co.z for v in me.vertices]
h = max(ys) - min(ys)
d = max(zs) - min(zs)
s = CAP / h
for v in me.vertices:
    x, y, z = v.co
    v.co = Vector(((x - min(xs)) * s, -(z - min(zs)) * (DEPTH / d) + DEPTH * 0.5, (y - min(ys)) * s))
# After the swap: x along the word, z up, front face at y = -DEPTH/2 looking -Y.

bm = bmesh.new()
bm.from_mesh(me)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
# Cut the whole word into a GRID lattice (vertical and horizontal planes) so the front face
# has vertices to carry the picture.
xmax = max(v.co.x for v in bm.verts)
zmax = max(v.co.z for v in bm.verts)
k = GRID
while k < xmax:
    geom = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=(k, 0, 0), plane_no=(1, 0, 0))
    k += GRID
k = GRID
while k < zmax:
    geom = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=(0, 0, k), plane_no=(0, 0, 1))
    k += GRID
bmesh.ops.triangulate(bm, faces=bm.faces)
bm.normal_update()

face = bpy.data.materials.new("face")
face.use_nodes = True
bsdf = face.node_tree.nodes["Principled BSDF"]
bsdf.inputs["Base Color"].default_value = (1, 1, 1, 1)
bsdf.inputs["Emission Color"].default_value = (1, 1, 1, 1)
bsdf.inputs["Emission Strength"].default_value = 1.0
frame = bpy.data.materials.new("frame")
frame.use_nodes = True
frame.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.004, 0.004, 0.005, 1)
frame.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.6
me.materials.append(face)
me.materials.append(frame)
for f in bm.faces:
    f.material_index = 0 if f.normal.y < -0.95 else 1
bm.to_mesh(me)
bm.free()
me.shade_flat()

path = os.path.join(out_dir, "shy_town_letters.gltf")
bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", use_selection=False,
                          export_apply=True, export_yup=True, export_normals=True,
                          export_materials="EXPORT", export_texcoords=False)
print("wrote", path, len(me.polygons), "triangles", "width %.2f m" % xmax)
