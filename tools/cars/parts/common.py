"""Shared helpers for the parts library (Blender, Z up: X across the car, Y back to front, Z up)."""
import bpy, bmesh, math
from mathutils import Vector, Matrix
def mat(name, rgb, metal=0.0, rough=.5):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (*rgb, 1); b.inputs['Metallic'].default_value = metal; b.inputs['Roughness'].default_value = rough
    m.diffuse_color = (*rgb, 1); m.metallic = metal; m.roughness = rough
    return m
def box(bm, c, s):
    r = bmesh.ops.create_cube(bm, size=1)['verts']
    for v in r: v.co = Vector((c[0] + v.co.x * s[0], c[1] + v.co.y * s[1], c[2] + v.co.z * s[2]))
def rbox(bm, c, s, r=.01, seg=3):
    """A box with rounded edges (moulded plastic, cast metal): radius r, seg segments."""
    res = bmesh.ops.create_cube(bm, size=1)
    vs = res['verts']
    for v in vs: v.co = Vector((c[0] + v.co.x * s[0], c[1] + v.co.y * s[1], c[2] + v.co.z * s[2]))
    es = list({e for v in vs for e in v.link_edges})
    bmesh.ops.bevel(bm, geom=es, offset=min(r, min(s) * .45), segments=seg, affect='EDGES', profile=.5)
def cyl(bm, a, b, r, seg=16):
    a, b = Vector(a), Vector(b); d = b - a
    res = bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=d.length)
    rot = d.normalized().to_track_quat('Z', 'Y').to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation((a + b) / 2) @ rot, verts=res['verts'])
def sphere(bm, c, r):
    res = bmesh.ops.create_uvsphere(bm, u_segments=12, v_segments=8, radius=r)
    bmesh.ops.translate(bm, vec=Vector(c), verts=res['verts'])
def part(name, build, m):
    bm = bmesh.new(); build(bm); me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    me.shade_smooth()
    try: me.set_sharpness_by_angle(angle=math.radians(35))
    except AttributeError: pass
    ob = bpy.data.objects.new(name, me); ob.data.materials.append(m); bpy.context.scene.collection.objects.link(ob); return ob

def shoot(path, at=(0, 0, 0), eye=(.55, -.85, .30), size=(900, 600)):
    sc = bpy.context.scene; sc.render.engine = 'BLENDER_WORKBENCH'; sh = sc.display.shading
    sh.light = 'STUDIO'; sh.color_type = 'MATERIAL'; sh.show_cavity = True; sh.show_specular_highlight = True
    sc.render.resolution_x, sc.render.resolution_y = size
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); sc.collection.objects.link(cam); sc.camera = cam
    aim = bpy.data.objects.new('aim', None); aim.location = at; sc.collection.objects.link(aim)
    cam.location = [a + e for a, e in zip(at, eye)]
    t = cam.constraints.new('TRACK_TO'); t.target = aim; t.track_axis = 'TRACK_NEGATIVE_Z'; t.up_axis = 'UP_Y'
    sc.render.filepath = path; bpy.ops.render.render(write_still=True)
def clear():
    for ob in list(bpy.data.objects): bpy.data.objects.remove(ob)
