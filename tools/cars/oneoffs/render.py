"""Blender scene, materials and Cycles renders for the one-offs (from tools/cars/aeon)."""
import bpy, math
import numpy as np
from mathutils import Vector, Matrix
from kit import *

TO_BL = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], float)   # car (x, y, z) -> Blender (x, -z, y)


def fresh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"; s.cycles.device = "CPU"
    s.view_settings.view_transform = "AgX"; s.view_settings.look = "AgX - Medium High Contrast"
    return s


PAINT_COL = (.80, .81, .82)


def material(mid):
    name = {0: "Plain", 6: "Emissive", 11: "Paint", 12: "Metal", 13: "Glass", 14: "Lamp"}[mid]
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes.get("Principled BSDF")
    c = nt.nodes.new("ShaderNodeVertexColor"); c.layer_name = "Col"
    p = nt.nodes.new("ShaderNodeVertexColor"); p.layer_name = "Prm"
    sp = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(p.outputs[0], sp.inputs[0])
    L = nt.links.new
    if mid == 0:
        L(c.outputs[0], b.inputs["Base Color"]); mr = nt.nodes.new("ShaderNodeMapRange"); mr.inputs[3].default_value = .52; mr.inputs[4].default_value = .10; L(sp.outputs[0], mr.inputs[0]); L(mr.outputs[0], b.inputs["Roughness"])
    elif mid == 11:
        mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = "RGBA"; mx.blend_type = "MULTIPLY"; mx.inputs[0].default_value = 1
        mx.inputs[7].default_value = (*[x ** 2.2 for x in PAINT_COL], 1); L(c.outputs[0], mx.inputs[6]); L(mx.outputs[2], b.inputs["Base Color"])
        b.inputs["Roughness"].default_value = .38; b.inputs["Metallic"].default_value = .15
        b.inputs["Coat Weight"].default_value = 1; b.inputs["Coat Roughness"].default_value = .03
    elif mid == 12:
        L(c.outputs[0], b.inputs["Base Color"]); b.inputs["Metallic"].default_value = 1; L(sp.outputs[0], b.inputs["Roughness"])
    elif mid == 13:
        nt.nodes.remove(b); o = nt.nodes["Material Output"]
        t = nt.nodes.new("ShaderNodeBsdfTransparent"); t.inputs[0].default_value = (.62, .65, .67, 1)
        g = nt.nodes.new("ShaderNodeBsdfGlossy"); g.inputs["Roughness"].default_value = .01
        fr = nt.nodes.new("ShaderNodeFresnel"); fr.inputs[0].default_value = 1.5
        geo = nt.nodes.new("ShaderNodeNewGeometry"); fm = nt.nodes.new("ShaderNodeMix"); fm.inputs[3].default_value = 0   # reflect once, off the outer face
        L(geo.outputs["Backfacing"], fm.inputs[0]); L(fr.outputs[0], fm.inputs[2]); fr = fm
        mx = nt.nodes.new("ShaderNodeMixShader"); L(fr.outputs[0], mx.inputs[0]); L(t.outputs[0], mx.inputs[1]); L(g.outputs[0], mx.inputs[2])
        L(mx.outputs[0], o.inputs[0])
    elif mid == 6:
        L(c.outputs[0], b.inputs["Base Color"]); L(c.outputs[0], b.inputs["Emission Color"]); b.inputs["Emission Strength"].default_value = 4
    elif mid == 14:
        r = nt.nodes.new("ShaderNodeValToRGB"); r.color_ramp.interpolation = "CONSTANT"
        e = r.color_ramp.elements; e[0].color = (1, .93, .82, 1); e[1].position = .17; e[1].color = (1, .02, .01, 1)
        k = e.new(.5); k.color = (.8, .85, .9, 1); k = e.new(.65); k.color = (1, .25, .01, 1)
        L(sp.outputs[2], r.inputs[0]); L(r.outputs[0], b.inputs["Emission Color"]); b.inputs["Emission Strength"].default_value = .10; b.inputs["Roughness"].default_value = .06; b.inputs["Coat Weight"].default_value = 1
        L(r.outputs[0], b.inputs["Base Color"])
    return m


def srgb_lin(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)


def to_object(part, name=None, pivot=(0, 0, 0)):
    P, N, C, M, U, T = part.arrays()
    me = bpy.data.meshes.new(name or part.name)
    pv = np.asarray(pivot, float)
    Q = (P - pv) @ TO_BL.T
    me.vertices.add(len(Q)); me.vertices.foreach_set("co", Q.astype(np.float32).ravel())
    me.loops.add(len(T) * 3); me.loops.foreach_set("vertex_index", T.astype(np.int32).ravel())
    me.polygons.add(len(T)); me.polygons.foreach_set("loop_start", np.arange(0, 3 * len(T), 3, dtype=np.int32))
    mids = sorted(set(M.tolist())); lut = {m: i for i, m in enumerate(mids)}
    for m in mids:
        me.materials.append(material(m))
    me.polygons.foreach_set("material_index", np.array([lut[m] for m in M[T[:, 0]]], np.int32))
    me.update(calc_edges=True)
    a = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    a.data.foreach_set("color", np.c_[srgb_lin(C), np.ones(len(C))].astype(np.float32).ravel())
    r = np.where((M == 12) & (U[:, 0] == 0), .25, U[:, 0])
    a = me.color_attributes.new("Prm", "FLOAT_COLOR", "POINT")
    a.data.foreach_set("color", np.c_[r, U[:, 1], U[:, 0] / 4 + .02, np.ones(len(C))].astype(np.float32).ravel())
    me.polygons.foreach_set("use_smooth", np.ones(len(T), bool))
    me.normals_split_custom_set_from_vertices((N @ TO_BL.T).tolist())
    ob = bpy.data.objects.new(name or part.name, me); bpy.context.scene.collection.objects.link(ob)
    ob.location = TO_BL @ pv
    return ob


def studio(floor=(.20, .21, .23), power=1.0, dark=False):
    s = bpy.context.scene
    w = bpy.data.worlds.new("W"); s.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (.02, .025, .035, 1) if dark else (.42, .47, .55, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = .5 if dark else .55
    me = bpy.data.meshes.new("floor"); r = 30
    me.from_pydata([(-r, -r, 0), (r, -r, 0), (r, r, 0), (-r, r, 0)], [], [(0, 1, 2, 3)])
    ob = bpy.data.objects.new("floor", me); s.collection.objects.link(ob)
    m = bpy.data.materials.new("floor"); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*floor, 1); b.inputs["Roughness"].default_value = .35; me.materials.append(m)

    def area(loc, tgt, size, e, col=(1, 1, 1)):
        l = bpy.data.lights.new("a", "AREA"); l.shape = "RECTANGLE"; l.size, l.size_y = size; l.energy = e * power; l.color = col
        o = bpy.data.objects.new("a", l); o.location = loc; s.collection.objects.link(o)
        o.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    area((0, 0, 5), (0, 0, 0), (2.2, 6), 260)
    area((-5, -3, 2.6), (0, 0, .4), (5, 1.4), 240, (1, .97, .92))
    area((5, 2, 3), (0, 0, .4), (5, 1.6), 160, (.88, .94, 1))
    area((0, 7, 2.5), (0, 0, .5), (6, 1.5), 140)


def shot(path, eye, tgt, lens=50, res=(1100, 640), samples=24, ortho=None):
    """eye and target in car space."""
    s = bpy.context.scene
    c = bpy.data.cameras.new("c"); c.lens = lens; c.clip_start = .01
    if ortho:
        c.type = "ORTHO"; c.ortho_scale = ortho
    o = bpy.data.objects.new("c", c); s.collection.objects.link(o); s.camera = o
    e, t = Vector(TO_BL @ np.array(eye, float)), Vector(TO_BL @ np.array(tgt, float))
    o.location = e; o.rotation_euler = (t - e).to_track_quat("-Z", "Y").to_euler()
    s.render.resolution_x, s.render.resolution_y = res; s.cycles.samples = samples
    s.cycles.use_denoising = True; s.cycles.max_bounces = 6; s.cycles.transparent_max_bounces = 16
    s.render.image_settings.file_format = "JPEG" if path.endswith("jpg") else "PNG"
    s.render.filepath = path; bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(o)
