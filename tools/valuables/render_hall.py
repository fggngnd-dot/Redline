"""Renders the Hall of Accounts, the made-up domed treasury hall on the back of the
United Stakes' notes, as a clay model for make_valuables_art.py to engrave.

Every shape here is built from primitives in this script: a raised podium with broad
steps, a portico of eight fluted columns under a pediment, two long wings with
pedimented windows and pilasters, an attic, and a colonnaded drum carrying a ribbed dome
and lantern; lawns, paths, lamp posts and a few round trees in front. It is no real
building.

    python -c "import bpy, sys; sys.argv = ['x', '--', OUT]; exec(open('tools/valuables/render_hall.py').read())"

(with the bpy wheel; or blender -b -P tools/valuables/render_hall.py -- OUT). Writes
OUT_shade.png (light, transparent sky) and OUT_depth.png (near = bright), which go in
tools/valuables/portraits/ as hall_shade.png / hall_depth.png after an 8-bit squeeze
(see render_portraits.py's note in make_valuables_art.py).
"""
import bpy, sys, math, mathutils

out = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene

clay = bpy.data.materials.new("clay")
clay.use_nodes = True
clay.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.78, 0.78, 0.78, 1)
clay.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.7
dark = bpy.data.materials.new("dark")
dark.use_nodes = True
dark.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.05, 0.05, 0.05, 1)
grass = bpy.data.materials.new("grass")
grass.use_nodes = True
grass.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.42, 0.42, 0.42, 1)
leaf = bpy.data.materials.new("leaf")
leaf.use_nodes = True
leaf.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.25, 0.25, 0.25, 1)


def box(cx, cy, z0, sx, sy, sz, mat=clay):
    """An axis box: centre x, y; bottom z0; full sizes."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=(cx, cy, z0 + sz / 2))
    o = bpy.context.active_object
    o.scale = (sx, sy, sz)
    o.data.materials.append(mat)
    return o


def cyl(cx, cy, z0, r, h, verts=32, mat=clay, r2=None):
    if r2 is None:
        bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=h, location=(cx, cy, z0 + h / 2))
    else:
        bpy.ops.mesh.primitive_cone_add(vertices=verts, radius1=r, radius2=r2, depth=h, location=(cx, cy, z0 + h / 2))
    o = bpy.context.active_object
    o.data.materials.append(mat)
    return o


def column(cx, cy, z0, h, r):
    """A fluted column: base torus-ish rings, a slightly tapering fluted shaft, a capital."""
    box(cx, cy, z0, r * 2.6, r * 2.6, r * 0.35)                      # plinth
    cyl(cx, cy, z0 + r * 0.35, r * 1.18, r * 0.3, 32)                # torus stand-in
    shaft = cyl(cx, cy, z0 + r * 0.65, r, h - r * 1.6, 48, r2=r * 0.86)
    # 24 flutes: push every other vertex ring column in
    me = shaft.data
    for v in me.vertices:
        a = math.atan2(v.co.y, v.co.x)
        k = round(a / (2 * math.pi / 48))
        if k % 2:
            v.co.x *= 0.93
            v.co.y *= 0.93
    cyl(cx, cy, z0 + h - r * 0.95, r * 1.05, r * 0.25, 32)           # necking
    box(cx, cy, z0 + h - r * 0.7, r * 2.5, r * 2.5, r * 0.25)        # echinus stand-in
    box(cx, cy, z0 + h - r * 0.45, r * 2.8, r * 2.8, r * 0.45)       # abacus


def pediment(cx, cy, z0, w, depth, rise, mat=clay):
    bm_verts = [(-w / 2, -depth / 2, 0), (w / 2, -depth / 2, 0), (0, -depth / 2, rise),
                (-w / 2, depth / 2, 0), (w / 2, depth / 2, 0), (0, depth / 2, rise)]
    faces = [(0, 1, 2), (3, 5, 4), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)]
    me = bpy.data.meshes.new("ped")
    me.from_pydata(bm_verts, [], faces)
    o = bpy.data.objects.new("ped", me)
    sc.collection.objects.link(o)
    o.location = (cx, cy, z0)
    o.data.materials.append(mat)
    return o


# ---- ground: lawn, a broad path to the steps, a forecourt
box(0, -30, -0.5, 260, 120, 0.5, grass)
box(0, -26, -0.02, 22, 52, 0.06)                     # the walk
box(0, -4, -0.02, 150, 10, 0.05)                     # the forecourt

# ---- podium and steps
W, D = 120.0, 34.0         # the whole front, depth
podium = 3.0
box(0, 16, 0, W, D, podium)
box(0, -3.0, 0, 44, 8.0, podium)                     # the podium runs out under the portico
for i in range(10):         # broad steps down from the portico's podium to the walk
    f = -7.0 - (10 - i) * 0.45
    box(0, (f + -6.0) / 2, 0, 36 - i * 0.3, -6.0 - f, podium * (i + 1) / 10)

# ---- wings: two storeys of pedimented windows between pilasters, cornice, attic, balustrade
wing_h = 17.0
box(0, 16, podium, W, D - 2, wing_h)
box(0, 16, podium + wing_h, W + 1.2, D - 0.8, 1.1)                   # cornice
box(0, 16, podium + wing_h + 1.1, W - 1, D - 3, 2.6)                 # attic
for i in range(40):                                                    # balustrade posts
    x = -W / 2 + 1.5 + i * (W - 3) / 39
    if abs(x) < 23:
        continue
    box(x, 1.4, podium + wing_h + 3.7, 0.35, 0.35, 1.0)
box(-W / 2 + 18.5, 1.4, podium + wing_h + 4.7, 35, 0.6, 0.25)
box(W / 2 - 18.5, 1.4, podium + wing_h + 4.7, 35, 0.6, 0.25)
front = 16 - (D - 2) / 2
for side in (-1, 1):
    for i in range(7):
        x = side * (25 + i * 4.9)
        for storey, zb in enumerate((podium + 2.4, podium + 10.2)):
            box(x, front - 0.05, zb, 2.0, 0.6, 4.2, dark)               # the window, recessed dark
            box(x, front - 0.3, zb - 0.35, 2.8, 0.6, 0.35)              # sill
            if storey == 0:
                pediment(x, front - 0.35, zb + 4.4, 3.3, 0.7, 0.9)      # little pediment over it
            else:
                box(x, front - 0.35, zb + 4.3, 3.0, 0.7, 0.45)          # straight cap
        box(x + 2.45, front - 0.25, podium, 0.9, 0.5, wing_h)           # pilaster between bays
    box(side * (W / 2 - 1.5), front - 0.6, podium, 3.0, 1.2, wing_h)   # corner pier
    box(side * 23.0, front - 0.6, podium, 3.0, 1.2, wing_h)            # where the wing meets the portico
box(0, front - 0.1, podium + 8.6, W - 2, 0.4, 0.5)                    # string course

# ---- portico: eight columns, entablature, pediment
pr = 0.95
col_h = 15.0
xs = [(-17.5 + i * 5.0) for i in range(8)]
for x in xs:
    column(x, front - 6.0, podium, col_h, pr)
box(0, front - 3.0, podium, 40, 6.5, 0.4)                              # stylobate
ent_z = podium + col_h
box(0, front - 3.2, ent_z, 41, 7.4, 1.2)                               # architrave
box(0, front - 3.3, ent_z + 1.2, 41.4, 7.6, 1.3)                       # frieze
box(0, front - 3.5, ent_z + 2.5, 42.6, 8.2, 0.6)                       # cornice
pediment(0, front - 3.5, ent_z + 3.1, 42.6, 8.2, 6.2)
box(0, front + 0.5, podium, 36, 1.0, col_h, clay)                      # the wall behind
box(0, front - 0.2, podium, 5.0, 0.4, 8.5, dark)                       # great door
box(-10, front - 0.2, podium + 2.5, 2.2, 0.4, 4.5, dark)
box(10, front - 0.2, podium + 2.5, 2.2, 0.4, 4.5, dark)

# ---- drum, colonnade, dome, lantern
dz = podium + wing_h + 3.7
cy_d = 18.0
cyl(0, cy_d, dz, 15.5, 3.0, 96)                                        # base of the drum
cyl(0, cy_d, dz + 3.0, 13.0, 9.0, 96)                                  # drum wall
for i in range(28):
    a = i / 28 * 2 * math.pi
    column(math.cos(a) * 14.2, cy_d + math.sin(a) * 14.2, dz + 3.0, 9.0, 0.45)
cyl(0, cy_d, dz + 12.0, 15.2, 1.0, 96)                                 # drum cornice
cyl(0, cy_d, dz + 13.0, 13.4, 2.2, 96)                                 # attic of the drum
bpy.ops.mesh.primitive_uv_sphere_add(segments=96, ring_count=48, radius=13.0, location=(0, cy_d, dz + 15.2))
dome = bpy.context.active_object
dome.scale = (1, 1, 1.08)
dome.data.materials.append(clay)
bm_cut = [v for v in dome.data.vertices if v.co.z < -0.01]
import bmesh
bm = bmesh.new()
bm.from_mesh(dome.data)
bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < -0.01], context='VERTS')
bm.to_mesh(dome.data)
bm.free()
for i in range(24):                                                    # ribs
    a = i / 24 * 2 * math.pi
    for k in range(26):
        t = (k + 0.5) / 26 * math.pi / 2 * 0.92
        r = 13.0 * math.cos(t) + 0.15
        z = dz + 15.2 + 13.0 * 1.08 * math.sin(t)
        b = box(math.cos(a) * r, cy_d + math.sin(a) * r, z - 0.45, 0.4, 0.4, 0.9)
        b.rotation_euler = (0, 0, a)
lz = dz + 15.2 + 13.0 * 1.08 - 0.3
cyl(0, cy_d, lz, 2.6, 0.8, 48)
for i in range(8):
    a = i / 8 * 2 * math.pi
    cyl(math.cos(a) * 2.0, cy_d + math.sin(a) * 2.0, lz + 0.8, 0.22, 3.2, 12)
cyl(0, cy_d, lz + 4.0, 2.6, 0.5, 48)
cyl(0, cy_d, lz + 4.5, 2.3, 2.2, 48, r2=0.2)
bpy.ops.mesh.primitive_uv_sphere_add(radius=0.5, location=(0, cy_d, lz + 6.9))
bpy.context.active_object.data.materials.append(clay)

# ---- in front: lamp posts along the walk, round trees on the lawns, a flagpole
for side in (-1, 1):
    for k in range(4):
        y = -10 - k * 9
        cyl(side * 12.5, y, 0, 0.15, 4.5, 12)
        bpy.ops.mesh.primitive_uv_sphere_add(radius=0.45, location=(side * 12.5, y, 4.8))
        bpy.context.active_object.data.materials.append(clay)
    for k, (x, y, r) in enumerate(((52, -14, 5.5), (70, -22, 6.5), (38, -30, 5.0), (88, -12, 6.0))):
        cyl(side * x, y, 0, 0.5, r * 0.8, 12, leaf)
        for j in range(5):
            off = mathutils.Vector((math.cos(j * 1.3) * r * 0.4, math.sin(j * 2.1) * r * 0.3, math.sin(j * 0.9) * r * 0.25))
            bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=r * (0.65 + 0.07 * j),
                                                  location=(side * x + off.x, y + off.y, r * 1.5 + off.z))
            o = bpy.context.active_object
            o.data.materials.append(leaf)
cyl(-30, -8, 0, 0.18, 22, 12)

for o in sc.objects:
    if o.type == 'MESH':
        for p in o.data.polygons:
            p.use_smooth = o.name.startswith(("Sphere", "Icosphere", "Cylinder", "Cone"))
        if o.name.startswith(("Sphere", "Icosphere")) or o.name.startswith("Cylinder") and len(o.data.vertices) > 100:
            pass

# ---- camera: a little from the left and above, long lens, as an engraver's view
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
sc.collection.objects.link(cam)
sc.camera = cam
cam.data.lens = 52
target = mathutils.Vector((0, 10, 24))
yaw = math.radians(-9)
dist = 230.0
cam.location = target + mathutils.Vector((math.sin(yaw) * dist, -math.cos(yaw) * dist, 26))
cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()

key = bpy.data.objects.new("key", bpy.data.lights.new("key", 'SUN'))
sc.collection.objects.link(key)
key.data.energy = 4.0
key.data.angle = 0.05
key.rotation_euler = (math.radians(55), 0, math.radians(-40))
fill = bpy.data.objects.new("fill", bpy.data.lights.new("fill", 'SUN'))
sc.collection.objects.link(fill)
fill.data.energy = 1.6
fill.rotation_euler = (math.radians(70), 0, math.radians(120))
w = bpy.data.worlds.new("w")
sc.world = w
w.color = (0.55, 0.55, 0.55)
sc.render.engine = 'CYCLES'
sc.cycles.samples = 24
sc.cycles.device = 'CPU'
sc.render.resolution_x = 1064
sc.render.resolution_y = 486
sc.view_settings.view_transform = 'Standard'
sc.render.film_transparent = True
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_depth = '16'
sc.render.image_settings.color_mode = 'RGBA'
sc.render.filepath = out + "_shade.png"
bpy.ops.render.render(write_still=True)

dm = bpy.data.materials.new("depth")
dm.use_nodes = True
nt = dm.node_tree
nt.nodes.clear()
cd = nt.nodes.new("ShaderNodeCameraData")
mr = nt.nodes.new("ShaderNodeMapRange")
em = nt.nodes.new("ShaderNodeEmission")
on = nt.nodes.new("ShaderNodeOutputMaterial")
mr.inputs[1].default_value = dist - 60
mr.inputs[2].default_value = dist + 60
mr.inputs[3].default_value = 1.0
mr.inputs[4].default_value = 0.0
nt.links.new(cd.outputs["View Z Depth"], mr.inputs[0])
nt.links.new(mr.outputs[0], em.inputs["Color"])
nt.links.new(em.outputs[0], on.inputs[0])
for o in sc.objects:
    if o.type == 'MESH':
        o.data.materials.clear()
        o.data.materials.append(dm)
key.data.energy = 0
fill.data.energy = 0
sc.cycles.samples = 4
sc.render.filepath = out + "_depth.png"
bpy.ops.render.render(write_still=True)
print("rendered", out)
