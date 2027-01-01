"""Draws an outfit on the dress form with Cycles, to look at (and for docs)."""

import math

import bpy
import numpy as np
from mathutils import Matrix, Vector

VIEWS = {"front": (20, 1.0, 3.4, 62), "rear": (200, 1.0, 3.4, 62), "side": (95, 1.0, 3.4, 62), "chest": (14, 1.0, 1.55, 85),
         "collar": (25, 1.0, 0.9, 85), "feet": (40, 0.0, 1.3, 70), "head": (35, 1.0, 1.2, 85), "waist": (10, 1.0, 1.2, 75), "back": (195, 1.0, 1.7, 80)}


def mesh(name, P, T, N=None, uv=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(p) for p in P], [], [tuple(int(i) for i in t) for t in T])
    if uv is not None:
        l = me.uv_layers.new()
        idx = np.zeros(len(me.loops), np.int32)
        me.loops.foreach_get("vertex_index", idx)
        l.data.foreach_set("uv", uv[idx].reshape(-1))
    if N is not None:
        me.normals_split_custom_set_from_vertices([tuple(n) for n in N])
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def material(name, colour, folder=None, atlas=None, rough=0.55):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = rough
    if not atlas:
        b.inputs["Base Color"].default_value = (*colour, 1)
        return m

    def image(kind, data):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load("%s/wardrobe_%s_%s.jpg" % (folder, atlas, kind))
        if data:
            t.image.colorspace_settings.name = "Non-Color"
        return t
    a, n, r = image("albedo", False), image("normal", True), image("arm", True)
    lin = [c / 12.92 if c < 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in colour]
    mul = nt.nodes.new("ShaderNodeVectorMath")
    mul.operation = "MULTIPLY"
    mul.inputs[1].default_value = lin
    nt.links.new(a.outputs[0], mul.inputs[0])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(r.outputs[0], sep.inputs[0])
    ao = nt.nodes.new("ShaderNodeVectorMath")
    ao.operation = "SCALE"
    nt.links.new(mul.outputs[0], ao.inputs[0])
    nt.links.new(sep.outputs[0], ao.inputs["Scale"])
    nt.links.new(ao.outputs[0], b.inputs["Base Color"])
    nt.links.new(sep.outputs[1], b.inputs["Roughness"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(n.outputs[0], nm.inputs["Color"])
    nt.links.new(nm.outputs[0], b.inputs["Normal"])
    return m


def draw(f, gs, dyes, folder, path, views):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    hide = set().union(*[set(g.hides) for g in gs])
    T = [(v[0], v[k], v[k + 1]) for i, v in f.faces if i not in hide for k in range(1, len(v) - 1)]
    body = mesh("body", f.P, T)
    body.data.materials.append(material("skin", (0.55, 0.36, 0.26)))
    for p in body.data.polygons:
        p.use_smooth = True
    worn = 0
    for g in gs:
        worn |= 1 << g.bit
    for g in gs:
        keep = (g.mask & np.uint32(worn)) == 0
        ob = mesh(g.name, g.P, g.T[keep], g.N, g.uv)
        ob.data.materials.append(material(g.name, dyes[g.name], folder, g.atlas))
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.75, 0.80, 0.88, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    sun = bpy.data.lights.new("sun", "SUN")
    sun.energy, sun.angle = 3.2, 0.03
    so = bpy.data.objects.new("sun", sun)
    so.matrix_world = Vector((0.5, 0.75, 0.65)).to_track_quat("Z", "Y").to_matrix().to_4x4()
    sc.collection.objects.link(so)
    floor = mesh("floor", [(-9, -0.022, -9), (9, -0.022, -9), (9, -0.022, 9), (-9, -0.022, 9)], [(0, 2, 1), (0, 3, 2)])
    floor.data.materials.append(material("floor", (0.32, 0.32, 0.33), rough=0.9))
    cam = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("c", cam)
    sc.collection.objects.link(co)
    sc.camera = co
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 40
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = "AgX"
    sc.render.image_settings.file_format = "JPEG"
    for v in views:
        yaw, _u, dist, lens = VIEWS[v]
        whole = v in ("front", "rear", "side")
        ty = {"chest": f.neck - 0.20, "collar": f.neck, "feet": 0.12, "head": f.height - 0.12, "waist": f.waist, "back": f.neck - 0.25}.get(v, 0.5 * f.height)
        eye = np.array([math.sin(math.radians(yaw)) * dist, ty + (0.15 if whole else 0.12 * dist), math.cos(math.radians(yaw)) * dist])
        if v == "feet":
            eye[1] = 0.55
        back = Vector(eye - [0, ty, 0]).normalized()
        right = Vector((0, 1, 0)).cross(back).normalized()
        co.matrix_world = Matrix.Translation(Vector(eye)) @ Matrix((right, back.cross(right), back)).transposed().to_4x4()
        cam.lens = lens
        sc.render.resolution_x, sc.render.resolution_y = (620, 1000) if whole else (900, 900)
        sc.render.filepath = path.replace(".jpg", "-%s.jpg" % v)
        bpy.ops.render.render(write_still=True)
