"""Pictures of the street kit: one of each piece, then a wet street at night. Used by make_tokyo_street.py."""
import math
import os

import bpy
from mathutils import Vector


def aim(o, at):
    o.rotation_euler = (Vector(at) - o.location).to_track_quat("-Z", "Y").to_euler()


def lamp(kind, loc, power, size=1.0, colour=(1, 1, 1), at=None):
    d = bpy.data.lights.new("l", kind)
    d.energy, d.color = power, colour
    if kind == "AREA":
        d.size = size
    else:
        d.shadow_soft_size = size
    o = bpy.data.objects.new("l", d)
    o.location = loc
    bpy.context.scene.collection.objects.link(o)
    if at is not None:
        aim(o, at)
    return o


def G(x, y, z):
    """Game axes to Blender's."""
    return Vector((x, -z, y))


def setup(w, h, samples):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    p = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            p.compute_device_type = kind
            p.get_devices()
            if any(d.type == kind for d in p.devices):
                for d in p.devices:
                    d.use = d.type == kind
                sc.cycles.device = "GPU"
                break
        except TypeError:
            pass
    sc.cycles.samples, sc.cycles.use_denoising = samples, True
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.view_settings.view_transform = "AgX"
    if sc.world is None:
        sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    if sc.camera is None:
        cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        sc.collection.objects.link(cam)
        sc.camera = cam
    return sc, sc.camera, sc.world.node_tree.nodes["Background"]


def render(built, out, full):
    everything = [o for objs, _, far in built.values() for o in objs + (far or [])]
    sc, cam, bg = setup(560, 560, 48)
    bg.inputs[0].default_value, bg.inputs[1].default_value = (0.55, 0.60, 0.68, 1), 0.6
    cam.data.lens = 55
    floor = bpy.data.meshes.new("floor")
    floor.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)])
    fo = bpy.data.objects.new("floor", floor)
    sc.collection.objects.link(fo)
    m = bpy.data.materials.new("floor")
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value, b.inputs["Roughness"].default_value = (0.16, 0.165, 0.175, 1), 0.7
    floor.materials.append(m)
    lights = [lamp("AREA", (0, 0, 0), 1), lamp("AREA", (0, 0, 0), 1)]
    for name, (objs, _, far) in built.items():
        for tag, group in (("", objs), (".far", far)):
            if not group or (tag and full):
                continue
            for o in everything:
                o.hide_render = o not in group
            pts = [o.matrix_world @ Vector(c) for o in group for c in o.bound_box]
            lo, hi = (Vector(f(p[i] for p in pts) for i in range(3)) for f in (min, max))
            mid, size = (lo + hi) / 2, max((hi - lo).length, 0.1)
            fo.location.z = min(0.0, lo.z) - (0.0 if lo.z > -0.3 else size)
            cam.location = mid + Vector((0.42, -1.0, 0.24)).normalized() * size * 1.85
            aim(cam, mid)
            cam.data.clip_start = size * 0.01
            for L, off, e in ((lights[0], Vector((-1.0, -1.1, 1.3)), 55), (lights[1], Vector((1.3, -0.3, 0.5)), 16)):
                L.location, L.data.size, L.data.energy = mid + off * size, size, e * size * size
                aim(L, mid)
            sc.render.filepath = os.path.join(out, f"{name}{tag}.png")
            bpy.ops.render.render(write_still=True)
    if full:
        for L in lights:
            L.hide_render = True
        night(built, out, fo, b)


def night(built, out, floor, wet):
    """A side street off the tram line, after the first rain."""
    sc, cam, bg = setup(1920, 1080, 220)
    bg.inputs[0].default_value, bg.inputs[1].default_value = (0.030, 0.045, 0.085, 1), 0.55
    for objs, _, far in built.values():
        for o in objs + (far or []):
            o.hide_render = True
    floor.location.z = 0
    t = wet.id_data
    noise, ramp = t.nodes.new("ShaderNodeTexNoise"), t.nodes.new("ShaderNodeMapRange")
    noise.inputs["Scale"].default_value = 60
    ramp.inputs["From Min"].default_value, ramp.inputs["From Max"].default_value = 0.42, 0.60
    ramp.inputs["To Min"].default_value, ramp.inputs["To Max"].default_value = 0.05, 0.38
    t.links.new(noise.outputs[0], ramp.inputs[0])
    t.links.new(ramp.outputs[0], wet.inputs["Roughness"])
    wet.inputs["Base Color"].default_value = (0.022, 0.023, 0.026, 1)

    def put(name, x, z, ry=0.0, y=0.0):
        for o in built[name][0]:
            c = o.copy()
            c.hide_render = False
            c.location, c.rotation_euler = G(x, y, z), (0, 0, math.radians(ry))
            sc.collection.objects.link(c)

    def block(x0, x1, y0, y1, z0, z1, colour, rough=0.8):
        me = bpy.data.meshes.new("b")
        a, b = G(x0, y0, z1), G(x1, y1, z0)
        v = [(a.x if i & 1 else b.x, a.y if i & 2 else b.y, a.z if i & 4 else b.z) for i in range(8)]
        me.from_pydata(v, [], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])
        m = bpy.data.materials.new("b")
        m.use_nodes = True
        p = m.node_tree.nodes["Principled BSDF"]
        p.inputs["Base Color"].default_value, p.inputs["Roughness"].default_value = (*colour, 1), rough
        me.materials.append(m)
        o = bpy.data.objects.new("b", me)
        sc.collection.objects.link(o)
        return p
    # Plain stand-ins for the buildings, which are not part of this kit.
    block(-14, 14, 0, 0.14, -9, -2.2, (0.10, 0.10, 0.10), 0.35)
    for i, (x0, x1, h, c) in enumerate(((-14, -6.6, 6.5, (0.10, 0.075, 0.05)), (-6.6, -1.2, 5.6, (0.16, 0.14, 0.11)), (-1.2, 4.4, 7.5, (0.08, 0.085, 0.09)), (4.4, 14, 6.0, (0.13, 0.10, 0.075)))):
        block(x0, x1, 0, h, -12, -5.6, c)
        p = block(x0 + 0.8, x1 - 0.8, 0.5, 2.5, -5.62, -5.58, (0.5, 0.35, 0.18))
        p.inputs["Emission Color"].default_value, p.inputs["Emission Strength"].default_value = (1.0, 0.55, 0.22, 1), 0.10
        for j in range(9):  # sliding doors
            x = x0 + 0.8 + (x1 - x0 - 1.6) * j / 8
            block(x - 0.03, x + 0.03, 0.14, 2.5, -5.58, -5.52, (0.05, 0.03, 0.02))
        for yy in (0.95, 1.7, 2.5):
            block(x0 + 0.8, x1 - 0.8, yy - 0.025, yy + 0.025, -5.58, -5.53, (0.05, 0.03, 0.02))
    y = 0.14
    put("yatai", -1.5, -3.6, 0, y)
    put("phone_box", 3.0, -4.2, -12, y)
    put("post_box", 4.1, -3.7, 0, y)
    put("lamp_suzuran", 1.3, -2.8, 0, y)
    put("lamp_suzuran", -7.2, -2.8, 0, y)
    put("pole_wood_transformer", -4.6, -4.7, 0, y)
    put("pole_wood", 6.6, -2.9, 0, y)
    put("bicycle_delivery", -8.6, -3.2, 80, y)
    put("bicycle", -4.6, -3.4, 105, y)
    put("beer_crate_stack", -6.0, -4.9, 12, y)
    put("dustbin_poly", 0.3, -4.9, 0, y)
    put("noren_indigo", -9.3, -5.45, 0, 2.55)
    put("awning_striped", 0.9, -5.55, 0, 3.05)
    put("lantern_red", -10.6, -5.2, 0, 2.6)
    put("lantern_string", -4.0, -5.0, 0, 3.3)
    put("lantern_white", 5.6, -5.2, 0, 2.6)
    put("works_barrier", 4.0, -0.9, -14)
    put("red_phone_stand", -0.2, -5.0, 0, y)
    put("works_sign", 6.0, -1.2, -22)
    put("advert_column", 8.4, -3.9, 20, y)
    warm, red = (1.0, 0.68, 0.36), (1.0, 0.22, 0.10)
    for x, yy, z, e, c in ((-1.9, 1.80, -3.5, 70, warm), (-1.1, 1.80, -3.5, 70, warm), (1.3, 3.55, -2.8, 190, warm), (-7.2, 3.55, -2.8, 190, warm), (3.0, 2.05, -4.2, 45, warm),
                           (-4, 2.7, -4.6, 60, red), (-10.6, 2.2, -4.8, 40, red), (4.6, 1.1, -0.6, 14, red), (6.0, 1.4, -0.9, 14, red), (8.4, 2.8, -2.9, 40, warm)):
        lamp("POINT", G(x, yy + 0.14, z), e, 0.12, c)
    lamp("AREA", G(-3, 9, 9), 260, 9, (0.35, 0.55, 1.0), G(0, 1, -4))
    cam.data.lens = 34
    cam.location = G(3.4, 1.55, 5.4)
    aim(cam, G(-0.7, 2.0, -4))
    sc.view_settings.exposure = 0.6
    sc.render.filepath = os.path.join(out, "_street_at_night.png")
    bpy.ops.render.render(write_still=True)
