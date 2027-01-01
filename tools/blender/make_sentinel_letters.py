"""Builds the Skydeck museum's SHY TOWN letters (Sentinel Tower, LL2) in Blender, headless:

    python -c "import bpy, sys; sys.argv = ['x', '--', 'assets/models/sentinel']; exec(open('tools/blender/make_sentinel_letters.py').read())"
    (or blender -b -P tools/blender/make_sentinel_letters.py -- assets/models/sentinel)

Writes shy_town_letters.gltf + .bin with two nodes. `shy_town`: the words set in Blender's own
built-in font, emboldened and condensed (tall and narrow, packed close), 2.4 m cap height,
0.6 m deep with rounded (bevelled) edges, standing on y = 0, reading along +x, the lit faces
looking along +z (glTF axes). Materials: `face0`..`face6`, one per letter, left to right (emissive,
told apart by the red of their colour: the game puts a photograph of the city on each face),
`led_rim` (a white line of light round each face, inset from its edge) and `frame` (the black
sides and back). `shy_town_frame`: the black box the letters stand in, rounded corners, with a
red-orange line of light (`led_edge`) round its front edge.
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
DEPTH = 0.6    # front to back: thick, as the real letters
RIM = 0.07     # the lit band round each letter's face
FRAME_PAD = 0.38, 0.32  # the box frame round the word: sides, top and bottom
FRAME_R = 0.32  # its rounded corners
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
# The font's faces come as triangles that can meet in T-junctions (the T's stem stops on the
# middle of its bar's bottom edge without a vertex there). Split such edges at the vertex and
# merge each letter's front and back into one face, or the rim inset below tears the bar's
# front away (it went to the black "frame" material: the T had no picture on its top). Done
# letter by letter: the letters are packed close and must not be joined to each other.
def pieces_of(bm):
    bm.faces.ensure_lookup_table()
    seen, out = set(), []
    for f0 in bm.faces:
        if f0.index in seen:
            continue
        stack, faces = [f0], []
        seen.add(f0.index)
        while stack:
            f = stack.pop()
            faces.append(f)
            for e in f.edges:
                for o in e.link_faces:
                    if o.index not in seen:
                        seen.add(o.index)
                        stack.append(o)
        out.append(faces)
    return out


def heal_t_junctions(bm, faces):
    flat = [f for f in faces if abs(f.normal.y) > 0.95]
    verts = {v for f in flat for v in f.verts}
    for v in verts:
        for e in list({e for f in flat if f.is_valid for e in f.edges}):
            if not e.is_valid or v in e.verts:
                continue
            a, b = e.verts[0].co, e.verts[1].co
            ab = b - a
            t = (v.co - a).dot(ab) / max(ab.length_squared, 1e-12)
            if 1e-4 < t < 1 - 1e-4 and (a + ab * t - v.co).length < 1e-5:
                _, nv = bmesh.utils.edge_split(e, e.verts[0], t)
                nv.co = v.co.copy()
                bmesh.ops.remove_doubles(bm, verts=[nv, v], dist=1e-5)
                break


bm.normal_update()
for piece in pieces_of(bm):
    heal_t_junctions(bm, piece)
bm.normal_update()
for piece in pieces_of(bm):
    for side in (-1, 1):
        ys = [v.co.y for f in piece if f.is_valid for v in f.verts]
        plane = min(ys) if side < 0 else max(ys)
        sel = [f for f in piece if f.is_valid and f.normal.y * side > 0.95 and all(abs(v.co.y - plane) < 1e-4 for v in f.verts)]
        if len(sel) > 1:
            bmesh.ops.dissolve_faces(bm, faces=sel)
bm.normal_update()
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
print("letters", LETTERS, [(round(x, 2), len(fs)) for x, fs in pieces])

# The white rim: a band just inside each letter's front edge, lit (the real letters' edge light).
xmax = max(v.co.x for v in bm.verts)
front = [f for f in bm.faces if f.normal.y < -0.95]
ring = bmesh.ops.inset_region(bm, faces=front, thickness=RIM, depth=0.0, use_even_offset=True)["faces"]
for f in ring:
    f.material_index = LETTERS + 1
bmesh.ops.triangulate(bm, faces=bm.faces)
bm.normal_update()

for i in range(LETTERS):
    face = bpy.data.materials.new("face%d" % i)
    face.use_nodes = True
    bsdf = face.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (0.9 - 0.1 * i, 1, 1, 1)
    bsdf.inputs["Emission Color"].default_value = (1, 1, 1, 1)
    bsdf.inputs["Emission Strength"].default_value = 1.0
    me.materials.append(face)
frame = bpy.data.materials.new("frame")
frame.use_nodes = True
frame.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.004, 0.004, 0.005, 1)
frame.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.6
me.materials.append(frame)
rim = bpy.data.materials.new("led_rim")
rim.use_nodes = True
rim.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (1, 1, 1, 1)
rim.node_tree.nodes["Principled BSDF"].inputs["Emission Color"].default_value = (1, 1, 1, 1)
rim.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 1.0
me.materials.append(rim)
for f in bm.faces:
    if f.normal.y >= -0.95:
        f.material_index = LETTERS
bm.to_mesh(me)
bm.free()
me.shade_flat()

# The frame: a black box with rounded corners standing behind the word, a line of warm light
# just inside its front edge.
def rounded_rect(x0, z0, x1, z1, r, seg=8):
    pts = []
    for cx, cz, a0 in ((x1 - r, z1 - r, 0.0), (x0 + r, z1 - r, 90.0), (x0 + r, z0 + r, 180.0), (x1 - r, z0 + r, 270.0)):
        for k in range(seg + 1):
            a = math.radians(a0 + 90.0 * k / seg)
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    return pts

fx0, fx1 = -FRAME_PAD[0], xmax + FRAME_PAD[0]
fz0, fz1 = -FRAME_PAD[1], CAP + FRAME_PAD[1]
fy0, fy1 = DEPTH * 0.5 + 0.01, DEPTH * 0.5 + 0.36
fm = bpy.data.meshes.new("shy_town_frame")
fb = bmesh.new()
outline = rounded_rect(fx0, fz0, fx1, fz1, FRAME_R)
front_v = [fb.verts.new((x, fy0, z)) for x, z in outline]
back_v = [fb.verts.new((x, fy1, z)) for x, z in outline]
fb.faces.new(list(reversed(front_v)))
fb.faces.new(back_v)
n = len(outline)
for k in range(n):
    a, b = k, (k + 1) % n
    fb.faces.new((front_v[a], front_v[b], back_v[b], back_v[a]))
# The light line: a ring 5 cm wide, 6 cm in from the edge, 1 cm proud of the face.
outer = rounded_rect(fx0 + 0.06, fz0 + 0.06, fx1 - 0.06, fz1 - 0.06, FRAME_R - 0.06)
inner = rounded_rect(fx0 + 0.11, fz0 + 0.11, fx1 - 0.11, fz1 - 0.11, FRAME_R - 0.11)
ov = [fb.verts.new((x, fy0 - 0.01, z)) for x, z in outer]
iv = [fb.verts.new((x, fy0 - 0.01, z)) for x, z in inner]
for k in range(n):
    a, b = k, (k + 1) % n
    f = fb.faces.new((ov[a], iv[a], iv[b], ov[b]))
    f.material_index = 1
bmesh.ops.recalc_face_normals(fb, faces=fb.faces)
bmesh.ops.triangulate(fb, faces=fb.faces)
fb.to_mesh(fm)
fb.free()
fm.materials.append(frame)
edge = bpy.data.materials.new("led_edge")
edge.use_nodes = True
edge.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (1.0, 0.18, 0.04, 1)
edge.node_tree.nodes["Principled BSDF"].inputs["Emission Color"].default_value = (1.0, 0.18, 0.04, 1)
edge.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 1.0
fm.materials.append(edge)
fobj = bpy.data.objects.new("shy_town_frame", fm)
bpy.context.scene.collection.objects.link(fobj)

path = os.path.join(out_dir, "shy_town_letters.gltf")
bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", use_selection=False,
                          export_apply=True, export_yup=True, export_normals=True,
                          export_materials="EXPORT", export_texcoords=False)
print("wrote", path, len(me.polygons), "triangles", "width %.2f m" % xmax)
