"""Renders the two made-up founders on the United Stakes' notes (Ambrose Quill on the
$100, Horace Dunmore on the $20) as clay busts in period dress, for make_valuables_art.py
to engrave line by line.

The head is the MakeHuman / MPFB base human (CC0) that vvslov exported from GemProject as
Assets/Heist/DealerHuman/Dealer.fbx; only its CC0 parts are used (body, eyebrows, the
short02 hair); its CC-BY clothes are deleted. The stock and coat are made here. Dunmore
is the same head made broader and bald, seen from the other side.

    python -c "import bpy, sys; sys.argv = ['x', '--', 'quill', OUT, DEALER_FBX]; exec(open('tools/valuables/render_portraits.py').read())"

Writes OUT_shade.png and OUT_depth.png; squeezed to 8-bit LA / L they are
tools/valuables/portraits/<name>_shade.png / _depth.png (committed, so the notes rebuild
without Blender or GemProject).
"""
import bpy, sys, math, mathutils
which = sys.argv[sys.argv.index("--")+1]
out = sys.argv[sys.argv.index("--")+2]
fbx = sys.argv[sys.argv.index("--")+3]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=fbx)
keep = {"Dealer.body", "Dealer.eyebrow001", "Dealer.short02"}
for o in list(bpy.data.objects):
    if o.type == 'MESH' and o.name not in keep:
        bpy.data.objects.remove(o)
    elif o.type == 'ARMATURE':
        pass
body = bpy.data.objects["Dealer.body"]
mat = bpy.data.materials.new("clay"); mat.use_nodes = True
mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.8, 0.8, 0.8, 1)
mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.55
hairm = bpy.data.materials.new("hair"); hairm.use_nodes = True
hairm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.12, 0.12, 0.12, 1)
for o in bpy.data.objects:
    if o.type == 'MESH':
        o.data.materials.clear()
        o.data.materials.append(hairm if o.name != "Dealer.body" else mat)
        o.modifiers.new("sub", "SUBSURF").levels = 2 if o.name == "Dealer.body" else 1
        for p in o.data.polygons: p.use_smooth = True
# period clothes: a stock (cravat) round the neck, a coat over the shoulders
def add(op, **kw):
    op(**kw); o = bpy.context.active_object; return o
import bmesh
bm = bmesh.new(); bm.from_mesh(body.data)
mw = body.matrix_world
gone = [v for v in bm.verts if (mw @ v.co).z < 1.28]
bmesh.ops.delete(bm, geom=gone, context='VERTS'); bm.to_mesh(body.data); bm.free()
neck_z = 1.575
cr = add(bpy.ops.mesh.primitive_uv_sphere_add, radius=0.07, location=(0.005, -0.05, neck_z), segments=48, ring_count=24)
cr.scale = (0.97, 0.97, 0.7)
stockm = bpy.data.materials.new('stock'); stockm.use_nodes = True
stockm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.85, 0.85, 0.85, 1)
cr.data.materials.append(stockm); bpy.ops.object.shade_smooth()
coatm = bpy.data.materials.new("coat"); coatm.use_nodes = True
coatm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.07, 0.07, 0.08, 1)
coatm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.8
# the shoulders become a coat, with a V of shirt front under the stock: a signed field per
# vertex (>0 coat) read by the shader with a hard step, so the edge follows the field smoothly
import numpy as np
coat_attr = body.data.attributes.new("coat", 'FLOAT', 'POINT')
mw = body.matrix_world
for v in body.data.vertices:
    c = mw @ v.co
    below = 1.562 - c.z                       # under the neckline
    vee = abs(c.x - 0.005) - max(0.0, (c.z - 1.43) * 0.55)  # lapels close to a button below the stock
    front = c.y < -0.04
    f = below if not front else min(below, vee)
    coat_attr.data[v.index].value = float(np.clip(f * 60.0, -1, 1))
nt = mat.node_tree
bsdf = nt.nodes["Principled BSDF"]
at = nt.nodes.new("ShaderNodeAttribute"); at.attribute_name = "coat"
cmp = nt.nodes.new("ShaderNodeMath"); cmp.operation = 'GREATER_THAN'; cmp.inputs[1].default_value = 0.0
mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = 'RGBA'
mix.inputs[6].default_value = (0.8, 0.8, 0.8, 1); mix.inputs[7].default_value = (0.07, 0.07, 0.08, 1)
nt.links.new(at.outputs["Fac"], cmp.inputs[0]); nt.links.new(cmp.outputs[0], mix.inputs[0])
nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
if which == "dunmore":
    # a different man: broader, heavier face, fuller swept-back hair, seen from the other side
    me = body.data
    for v in me.vertices:
        w = body.matrix_world @ v.co
        if w.z > 1.58:
            f = min(1.0, (w.z - 1.58) / 0.08)
            s = (1.0 + 0.08 * f) * (1.05 if w.z < 1.7 else 1.0)
            v.co.x = (v.co.x - 0.008) * s + 0.008
    # and bald: the founder on the twenty kept nothing on top
    bpy.data.objects.remove(bpy.data.objects["Dealer.short02"])
    yaw = math.radians(35)
else:
    yaw = math.radians(-62)  # Quill: nearly in profile
# camera
sc = bpy.context.scene
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = 'ORTHO'; cam.data.ortho_scale = 0.43
target = mathutils.Vector((0.008, -0.06, 1.655))
d = 2.0
cam.location = target + mathutils.Vector((math.sin(yaw) * d, -math.cos(yaw) * d, 0.08))
cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
# lights: key from upper left of the subject, soft fill
key = bpy.data.objects.new("key", bpy.data.lights.new("key", 'SUN')); sc.collection.objects.link(key)
key.data.energy = 4.0; key.data.angle = 0.3
key.rotation_euler = (math.radians(50), 0, yaw + math.radians(-55))
fill = bpy.data.objects.new("fill", bpy.data.lights.new("fill", 'SUN')); sc.collection.objects.link(fill)
fill.data.energy = 0.8; fill.rotation_euler = (math.radians(70), 0, yaw + math.radians(90))
w = bpy.data.worlds.new("w"); sc.world = w; w.color = (0.05, 0.05, 0.05)
sc.render.engine = 'CYCLES'; sc.cycles.samples = 24; sc.cycles.device = 'CPU'
sc.render.resolution_x = 600; sc.render.resolution_y = 740
sc.view_settings.view_transform = 'Standard'
sc.render.film_transparent = True
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_depth = '16'
sc.render.image_settings.color_mode = 'RGBA'
sc.render.filepath = out + "_shade.png"
bpy.ops.render.render(write_still=True)
# depth: every surface an emission of its distance from the camera (near = bright)
dm = bpy.data.materials.new("depth"); dm.use_nodes = True
nt = dm.node_tree; nt.nodes.clear()
cd = nt.nodes.new("ShaderNodeCameraData"); mr = nt.nodes.new("ShaderNodeMapRange")
em = nt.nodes.new("ShaderNodeEmission"); outn = nt.nodes.new("ShaderNodeOutputMaterial")
mr.inputs[1].default_value = d - 0.35; mr.inputs[2].default_value = d + 0.35
mr.inputs[3].default_value = 1.0; mr.inputs[4].default_value = 0.0
nt.links.new(cd.outputs["View Z Depth"], mr.inputs[0]); nt.links.new(mr.outputs[0], em.inputs["Color"])
nt.links.new(em.outputs[0], outn.inputs[0])
for o in bpy.data.objects:
    if o.type == 'MESH':
        o.data.materials.clear(); o.data.materials.append(dm)
for l in (key, fill): l.data.energy = 0
sc.cycles.samples = 4
sc.render.filepath = out + "_depth.png"
bpy.ops.render.render(write_still=True)
print("rendered", out)
