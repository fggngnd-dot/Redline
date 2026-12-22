"""Builds the Skydeck museum's SHY TOWN letters (Sentinel Tower, LL2) in Blender, headless:

    python -c "import bpy, sys; sys.argv = ['x', '--', 'assets/models/sentinel']; exec(open('tools/blender/make_sentinel_letters.py').read())"
    (or blender -b -P tools/blender/make_sentinel_letters.py -- assets/models/sentinel)

Writes shy_town_letters.gltf + .bin: one node, `shy_town`, the words set in Blender's own
built-in font, emboldened and condensed (tall and narrow, packed close), 2.4 m cap height,
0.5 m deep with rounded (bevelled) edges, standing on y = 0, reading along +x, the lit faces
looking along +z (glTF axes). Materials: `face0`..`face6`, one per letter, left to right (emissive,
told apart by the red of their colour: the game paints a photograph of the city on each letter
per vertex, so the front is cut into an 8 cm grid to carry the picture) and `frame` (the black
sides and back).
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
CONDENSE = 0.66  # tall, narrow letters packed close, as the real sign's

curve = bpy.data.curves.new("shy_town", "FONT")
curve.body = "SHY TOWN"
curve.align_x = "LEFT"
curve.offset = 0.05      # embolden the strokes (in font units, before scaling)
curve.extrude = 0.08
curve.bevel_depth = 0.022
curve.bevel_resolution = 3
curve.resolution_u = 6
curve.space_character = 1.0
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
    v.co = Vector(((x - min(xs)) * s * CONDENSE, -(z - min(zs)) * (DEPTH / d) + DEPTH * 0.5, (y - min(ys)) * s))
# After the swap: x along the word, z up, front face at y = -DEPTH/2 looking -Y.

bm = bmesh.new()
bm.from_mesh(me)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
bm.verts.index_update()
# Number the letters left to right (each is one connected piece of mesh) and give each its
# own face material, "face0".."face6", told apart by the red of its colour (1.0, 0.9, 0.8...):
# the game fits one photo to each letter by it. Cutting the grid below keeps the numbers.
bm.faces.ensure_lookup_table()
seen = {}
pieces = []
for f0 in bm.faces:
    if f0.index in seen:
        continue
    stack, faces = [f0], []
    seen[f0.index] = True
    while stack:
        f = stack.pop()
        faces.append(f)
        for e in f.edges:
            for o in e.link_faces:
                if o.index not in seen:
                    seen[o.index] = True
                    stack.append(o)
    pieces.append((min(v.co.x for f in faces for v in f.verts), faces))
pieces.sort(key=lambda p: p[0])
for i, (_, faces) in enumerate(pieces):
    for f in faces:
        f.material_index = i
LETTERS = len(pieces)
print("letters", LETTERS)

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

for i in range(LETTERS):
    face = bpy.data.materials.new("face%d" % i)
    face.use_nodes = True
    bsdf = face.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (1.0 - 0.1 * i, 1, 1, 1)
    bsdf.inputs["Emission Color"].default_value = (1, 1, 1, 1)
    bsdf.inputs["Emission Strength"].default_value = 1.0
    me.materials.append(face)
frame = bpy.data.materials.new("frame")
frame.use_nodes = True
frame.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.004, 0.004, 0.005, 1)
frame.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.6
me.materials.append(frame)
for f in bm.faces:
    if f.normal.y >= -0.95:
        f.material_index = LETTERS
bm.to_mesh(me)
bm.free()
me.shade_flat()

path = os.path.join(out_dir, "shy_town_letters.gltf")
bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", use_selection=False,
                          export_apply=True, export_yup=True, export_normals=True,
                          export_materials="EXPORT", export_texcoords=False)
print("wrote", path, len(me.polygons), "triangles", "width %.2f m" % xmax)
