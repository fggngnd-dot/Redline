"""Quick, honest pictures of meshes in Cycles (Y up)."""
import os

import numpy as np
import bpy
import mathutils


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = "Standard"
    return sc


def mesh(name, V, F, colour=(0.6, 0.6, 0.6), rough=0.8, uv=None, images=None, normals=None, two_sided=True, metal=0.0):
    me = bpy.data.meshes.new(name)
    F = np.asarray(F)
    me.vertices.add(len(V)); me.vertices.foreach_set("co", np.asarray(V, np.float32).ravel())
    k = F.shape[1]
    me.loops.add(len(F) * k); me.loops.foreach_set("vertex_index", F.astype(np.int32).ravel())
    me.polygons.add(len(F)); me.polygons.foreach_set("loop_start", np.arange(0, len(F) * k, k, dtype=np.int32))
    me.update(calc_edges=True)
    me.polygons.foreach_set("use_smooth", np.ones(len(F), bool))
    if uv is not None:
        l = me.uv_layers.new(name="uv")
        l.data.foreach_set("uv", np.asarray(uv, np.float32)[F].ravel())
    if normals is not None:
        me.normals_split_custom_set_from_vertices(np.asarray(normals, np.float32).tolist())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = not two_sided
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if images:
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(images[0], check_existing=True)
        mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = "RGBA"; mx.blend_type = "MULTIPLY"
        mx.inputs[0].default_value = 1.0
        nt.links.new(t.outputs["Color"], mx.inputs[6]); mx.inputs[7].default_value = (*colour, 1)
        nt.links.new(mx.outputs[2], b.inputs["Base Color"])
        n = nt.nodes.new("ShaderNodeTexImage"); n.image = bpy.data.images.load(images[1], check_existing=True)
        n.image.colorspace_settings.name = "Non-Color"
        nm = nt.nodes.new("ShaderNodeNormalMap"); nt.links.new(n.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
        a = nt.nodes.new("ShaderNodeTexImage"); a.image = bpy.data.images.load(images[2], check_existing=True)
        a.image.colorspace_settings.name = "Non-Color"
        sp = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(a.outputs["Color"], sp.inputs[0])
        nt.links.new(sp.outputs[1], b.inputs["Roughness"]); nt.links.new(sp.outputs[2], b.inputs["Metallic"])
    if not two_sided:  # what the game's backface culling would leave
        out = nt.nodes["Material Output"]
        geo = nt.nodes.new("ShaderNodeNewGeometry"); tr = nt.nodes.new("ShaderNodeBsdfTransparent"); mix = nt.nodes.new("ShaderNodeMixShader")
        nt.links.new(geo.outputs["Backfacing"], mix.inputs[0]); nt.links.new(b.outputs[0], mix.inputs[1])
        nt.links.new(tr.outputs[0], mix.inputs[2]); nt.links.new(mix.outputs[0], out.inputs["Surface"])
    me.materials.append(m)
    return ob


def shoot(path, target=(0, 0.95, 0), yaw=0.0, pitch=4.0, dist=4.2, lens=70, size=(500, 1000), samples=32, floor=True, sun=3.0):
    sc = bpy.context.scene
    for o in list(sc.objects):
        if o.type in ("CAMERA", "LIGHT") or o.name.startswith("_floor"):
            bpy.data.objects.remove(o)
    cam = bpy.data.cameras.new("c"); cam.lens = lens; cam.sensor_fit = "VERTICAL"; cam.sensor_height = 36
    c = bpy.data.objects.new("c", cam); sc.collection.objects.link(c)
    a, p = np.radians(yaw), np.radians(pitch)
    t = mathutils.Vector(target)
    back = mathutils.Vector((np.sin(a) * np.cos(p), np.sin(p), np.cos(a) * np.cos(p)))
    right = mathutils.Vector((0, 1, 0)).cross(back).normalized()
    up = back.cross(right)
    R = mathutils.Matrix((right, up, back)).transposed().to_4x4()
    c.matrix_world = mathutils.Matrix.Translation(t + back * dist) @ R
    sc.camera = c
    for off, e, s in (((-1.6, 1.6, 2.2), 60, 1.2), ((2.4, 0.8, 1.2), 20, 1.6), ((0.8, 1.8, -2.4), 40, 1.0)):
        l = bpy.data.lights.new("l", "AREA"); l.energy = e; l.size = s
        lo = bpy.data.objects.new("l", l); sc.collection.objects.link(lo)
        w = right * off[0] + mathutils.Vector((0, 1, 0)) * off[1] + mathutils.Vector((back.x, 0, back.z)).normalized() * off[2]
        d = w.normalized()
        rr = mathutils.Vector((0, 1, 0.001)).cross(d).normalized(); uu = d.cross(rr)
        lo.matrix_world = mathutils.Matrix.Translation(t + w) @ mathutils.Matrix((rr, uu, d)).transposed().to_4x4()
    if floor:
        f = mesh("_floor", [(-9, 0, -9), (-9, 0, 9), (9, 0, 9), (9, 0, -9)], [(0, 1, 2, 3)], (0.22, 0.22, 0.23), 0.9)
    if not sc.world:
        w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
        bg = w.node_tree.nodes.get("Background") or w.node_tree.nodes.new("ShaderNodeBackground")
        bg.inputs[0].default_value = (0.35, 0.37, 0.4, 1); bg.inputs[1].default_value = 0.6
    sc.cycles.samples = samples
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.render.film_transparent = False
    sc.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)


def sheet(paths, out, cols=None):
    """Glues equally sized pictures side by side."""
    ims = []
    for p in paths:
        im = bpy.data.images.load(os.path.abspath(p)); w, h = im.size
        a = np.empty(w * h * 4, np.float32); im.pixels.foreach_get(a); ims.append(a.reshape(h, w, 4)); bpy.data.images.remove(im)
    cols = cols or len(ims)
    rows = [np.concatenate(ims[k:k + cols] + [np.zeros_like(ims[0])] * (cols - len(ims[k:k + cols])), 1) for k in range(0, len(ims), cols)]
    a = np.concatenate(rows[::-1], 0)
    a[..., 3] = 1
    im = bpy.data.images.new("sheet", a.shape[1], a.shape[0]); im.pixels.foreach_set(a.ravel())
    im.filepath_raw = os.path.abspath(out); im.file_format = "PNG" if out.endswith("png") else "JPEG"; im.save(); bpy.data.images.remove(im)
