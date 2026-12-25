"""Teo with skin, eyes and hair, in Blender: the look the game has to match,
and the surface the game's textures are baked from.

    blender -b --factory-startup -P look.py -- head.npz out.png views size samples
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Vector

import face
import groom
from person import WHO, WOMAN
from head import EYE, warp

S = 0.01                                                    # mm -> scene units (1 = 10 cm)


def place(v):
    return np.column_stack([v[:, 0], -v[:, 2], v[:, 1]]) * S


def mesh(name, V, F, attrs=None):
    me = bpy.data.meshes.new(name)
    k = F.shape[1]
    me.vertices.add(len(V)); me.vertices.foreach_set("co", place(V).ravel().astype(np.float32))
    me.loops.add(F.size); me.loops.foreach_set("vertex_index", F.ravel().astype(np.int32))
    me.polygons.add(len(F)); me.polygons.foreach_set("loop_start", np.arange(0, F.size, k, dtype=np.int32))
    me.update(calc_edges=True)
    me.polygons.foreach_set("use_smooth", np.ones(len(F), bool))
    for n, a in (attrs or {}).items():
        a = np.asarray(a, np.float32)
        at = me.attributes.new(n, "FLOAT" if a.ndim == 1 else "FLOAT_VECTOR", "POINT")
        at.data.foreach_set("value" if a.ndim == 1 else "vector", a.ravel())
    o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o)
    return o


class Nodes:
    """Small helper to write shaders as sums."""
    def __init__(self, name):
        self.m = bpy.data.materials.new(name); self.m.use_nodes = True
        self.t = self.m.node_tree; self.b = self.t.nodes["Principled BSDF"]

    def new(self, kind, **inp):
        n = self.t.nodes.new(kind)
        for k, v in inp.items():
            if k.startswith("_"): setattr(n, k[1:], v)
            else: self.put(n.inputs[k.replace("_", " ")], v)
        return n

    def put(self, sock, v):
        if isinstance(v, bpy.types.NodeSocket): self.t.links.new(v, sock)
        else: sock.default_value = v

    def attr(self, n):
        return self.new("ShaderNodeAttribute", _attribute_name=n).outputs["Fac"]

    def math(self, op, a, b=0.0, clamp=False):
        n = self.new("ShaderNodeMath", _operation=op, _use_clamp=clamp)
        self.put(n.inputs[0], a); self.put(n.inputs[1], b)
        return n.outputs[0]

    def mix(self, f, a, b, mode="MIX"):
        n = self.t.nodes.new("ShaderNodeMix"); n.data_type = "RGBA"; n.blend_type = mode
        self.put(n.inputs[0], f)
        for s, v in ((n.inputs[6], a), (n.inputs[7], b)): self.put(s, (*v, 1) if isinstance(v, tuple) and len(v) == 3 else v)
        return n.outputs[2]

    def noise(self, scale, detail=3.0, rough=0.55, vec=None):
        n = self.new("ShaderNodeTexNoise", Scale=scale, Detail=detail, Roughness=rough)
        self.put(n.inputs["Vector"], vec or self.co)
        return n.outputs[0]

    def span(self, v, a, b, c=0.0, d=1.0):
        n = self.new("ShaderNodeMapRange", _interpolation_type="SMOOTHSTEP")
        for i, q in enumerate((v, a, b, c, d)): self.put(n.inputs[i], q)
        return n.outputs[0]


def skin():
    n = Nodes("skin"); A = n.attr
    n.co = n.new("ShaderNodeTexCoord").outputs["Object"]
    lips, beard, under, blood, eye, scalp, brow, pink = (A(k) for k in ("lips", "beard", "under", "blood", "eye", "scalp", "brow", "pink"))
    big, mid, fine = n.noise(2.2), n.noise(9.0, 4), n.noise(45.0, 3)
    c = n.mix(n.span(big, 0.3, 0.7), *(((0.440, 0.250, 0.170), (0.490, 0.290, 0.200)) if WOMAN else ((0.355, 0.178, 0.105), (0.405, 0.215, 0.130))))
    c = n.mix(n.span(mid, 0.35, 0.75, 0, 0.45), c, (0.42, 0.215, 0.140) if WOMAN else (0.33, 0.145, 0.082))
    c = n.mix(n.math("MULTIPLY", blood, n.span(mid, 0.2, 0.8, 0.45, 0.9)), c, (0.42, 0.120, 0.072))
    c = n.mix(n.math("MULTIPLY", under, 0.45), c, (0.22, 0.095, 0.075))
    c = n.mix(n.math("MULTIPLY", eye, 0.22), c, (0.24, 0.10, 0.070))
    c = n.mix(n.math("MULTIPLY", beard, 0.55), c, (0.155, 0.092, 0.070))
    c = n.mix(n.math("MULTIPLY", scalp, 0.85), c, (0.055, 0.034, 0.025))
    c = n.mix(n.math("MULTIPLY", brow, 0.35), c, (0.14, 0.075, 0.050))
    spots = n.span(n.noise(60.0 if WOMAN else 21.0, 2), 0.68 if WOMAN else 0.655, 0.75 if WOMAN else 0.72)                                        # freckles and sun marks
    c = n.mix(n.math("MULTIPLY", spots, 0.35), c, (0.17, 0.070, 0.036))
    lipc = n.mix(n.span(mid, 0.3, 0.7), *(((0.375, 0.125, 0.105), (0.430, 0.165, 0.135)) if WOMAN else ((0.255, 0.098, 0.074), (0.315, 0.128, 0.094))))
    c = n.mix(lips, c, lipc)
    c = n.mix(n.span(fine, 0.3, 0.7, 0, 0.16), c, (0.46, 0.27, 0.17))
    c = n.mix(pink, c, (0.46, 0.155, 0.125))
    n.put(n.b.inputs["Base Color"], c)
    # pores: two sizes of cells, plus the net of fine lines between them
    def cells(scale, feature="F1", stretch=None):
        v = n.new("ShaderNodeTexVoronoi", Scale=scale, Randomness=1.0, _feature=feature)
        warpv = n.new("ShaderNodeVectorMath", _operation="ADD"); w = n.new("ShaderNodeTexNoise", Scale=30.0, Detail=2.0); n.put(w.inputs["Vector"], n.co)
        sc = n.new("ShaderNodeVectorMath", _operation="SCALE"); n.put(sc.inputs[0], w.outputs[1]); sc.inputs["Scale"].default_value = 0.012
        n.put(warpv.inputs[0], n.co); n.put(warpv.inputs[1], sc.outputs[0]); n.put(v.inputs["Vector"], warpv.outputs[0])
        return v.outputs["Distance"]
    notlip = n.math("SUBTRACT", 1.0, lips)
    pore = n.span(cells(105.0), 0.0, 0.42)
    tiny = n.span(cells(230.0), 0.0, 0.5)
    net = n.span(cells(150.0, "DISTANCE_TO_EDGE"), 0.0, 0.12)
    hgt = n.math("ADD", n.math("MULTIPLY", pore, n.math("ADD", 0.55, n.math("MULTIPLY", blood, 0.6))), n.math("MULTIPLY", tiny, 0.30))
    hgt = n.math("MULTIPLY", n.math("ADD", hgt, n.math("MULTIPLY", net, 0.30)), notlip)
    wave = n.new("ShaderNodeTexNoise", Scale=1.0, Detail=3.0)                          # lips: fine upright lines
    mp = n.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (110, 14, 12); n.put(mp.inputs["Vector"], n.co); n.put(wave.inputs["Vector"], mp.outputs[0])
    hgt = n.math("ADD", hgt, n.math("MULTIPLY", n.math("MULTIPLY", wave.outputs[0], lips), 2.6))
    hgt = n.math("ADD", hgt, n.math("MULTIPLY", n.noise(22.0, 4), 1.8))
    bump = n.new("ShaderNodeBump", Strength=0.85, Distance=0.0017); n.put(bump.inputs["Height"], hgt)
    n.put(n.b.inputs["Normal"], bump.outputs[0])
    tz = A("oil")
    r = n.math("SUBTRACT", n.span(mid, 0.2, 0.8, 0.47, 0.62), n.math("MULTIPLY", tz, 0.10))
    r = n.math("SUBTRACT", r, n.math("MULTIPLY", lips, 0.10)); r = n.math("SUBTRACT", r, n.math("MULTIPLY", pink, 0.28))
    n.put(n.b.inputs["Roughness"], r)
    i = n.b.inputs
    i["Specular IOR Level"].default_value = 0.42
    i["Subsurface Weight"].default_value = 1.0
    i["Subsurface Radius"].default_value = (1.0, 0.36, 0.18)
    i["Subsurface Scale"].default_value = 0.012
    i["Coat Weight"].default_value = 0.10; i["Coat Roughness"].default_value = 0.28
    return n.m


def iris_image(n=1024, seed=5):
    """Painted fibre by fibre: a brown iris with a dark rim and a lighter ring by the pupil."""
    rng = np.random.default_rng(seed)
    g = (np.arange(n) + 0.5) / n * 2 - 1
    x, y = np.meshgrid(g, g); r, a = np.hypot(x, y) / 0.45, np.arctan2(y, x)          # r = 1 at the edge of the iris
    fib = np.zeros_like(r)
    for k in range(5):
        f = 40 * 1.7 ** k
        ph = rng.uniform(0, 6.28, 3)
        fib += (np.sin(a * round(f) + ph[0] + 2.2 * np.sin(3 * r + ph[1]) + np.sin(a * 7 + ph[2])) * 0.5 + 0.5) / 1.35 ** k
    fib = (fib - fib.min()) / np.ptp(fib)
    t = np.clip((r - 0.36) / 0.64, 0, 1)
    c = np.array(WHO["iris"] if WHO else [0.062, 0.050, 0.020] if WOMAN else [0.060, 0.024, 0.0095])[None, None] * (0.45 + 1.5 * fib[..., None]) * (1 + 1.1 * np.exp(-((r - 0.52) / 0.10) ** 2))[..., None]
    c *= (1 - 0.82 * np.clip((r - 0.80) / 0.20, 0, 1) ** 1.6)[..., None]
    c *= (1 / (1 + np.exp(-(r - 0.37) / 0.012)))[..., None]                            # pupil
    white = np.array([0.47, 0.425, 0.385]) * (1 - 0.10 * np.clip(r - 1, 0, 1))[..., None]
    red = np.clip((r - 1.35) / 0.65, 0, 1) ** 1.5
    vein = np.zeros_like(r)
    for _ in range(46):
        aa, w = rng.uniform(-math.pi, math.pi), rng.uniform(0.006, 0.013)
        d = np.angle(np.exp(1j * (a - aa - 0.10 * np.sin(r * rng.uniform(5, 11) + aa * 3))))
        vein = np.maximum(vein, np.exp(-(d * r / w) ** 2) * np.clip((r - rng.uniform(1.15, 1.6)) / 0.5, 0, 1) * rng.uniform(0.3, 0.9))
    white = white * (1 - red[..., None] * [0.05, 0.22, 0.24]) * (1 - vein[..., None] * [0.14, 0.68, 0.70])
    e = 1 / (1 + np.exp(-(r - 1.0) / 0.022))
    c = c * (1 - e[..., None]) + white * e[..., None]
    im = bpy.data.images.new("iris", n, n, float_buffer=True)
    im.colorspace_settings.name = "Linear Rec.709"
    im.pixels.foreach_set(np.dstack([c, np.ones_like(r)]).astype(np.float32).ravel()); im.pack()
    return im


def eyeball(side, img):
    n, m = 128, 96
    a, e = np.meshgrid(np.linspace(0, 2 * np.pi, n, endpoint=False), np.linspace(0, np.pi, m) ** 1.0, indexing="ij")
    q = np.arange(n * m).reshape(n, m)
    f = np.stack([q, np.roll(q, -1, 0), np.roll(np.roll(q, -1, 0), -1, 1), np.roll(q, -1, 1)], -1)[:, :-1].reshape(-1, 4)[:, ::-1]
    d = np.stack([np.sin(e) * np.cos(a), np.sin(e) * np.sin(a), np.cos(e)], -1).reshape(-1, 3)
    c = EYE * [side, 1, 1]
    lim = math.asin(6.0 / 12.0); ee = e.ravel()
    inner = d * 11.9
    dish = ee < lim
    inner[dish, 2] = 11.9 * math.cos(lim) - 0.15 - 0.6 * (1 - (ee[dish] / lim) ** 2)      # the iris: a shallow dish behind the cornea
    o = mesh("eye", warp(inner + c), f, dict(flat=np.column_stack([d[:, 0], d[:, 1], d[:, 2]]) * 11.9))
    M = Nodes("eye"); M.co = None
    at = M.new("ShaderNodeAttribute", _attribute_name="flat")
    mp = M.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (1 / 24, 1 / 24, 0); mp.inputs["Location"].default_value = (0.5, 0.5, 0)
    M.put(mp.inputs["Vector"], at.outputs["Vector"])
    tx = M.new("ShaderNodeTexImage", _image=img, _extension="EXTEND"); M.put(tx.inputs["Vector"], mp.outputs[0])
    M.put(M.b.inputs["Base Color"], tx.outputs[0])
    M.b.inputs["Roughness"].default_value = 0.35; M.b.inputs["Subsurface Weight"].default_value = 0.25; M.b.inputs["Subsurface Scale"].default_value = 0.012
    o.data.materials.append(M.m)
    outer = d * 12.05
    outer += d * (0.95 * np.clip(1 - (ee / lim) ** 2, 0, 1) ** 1.0)[:, None]
    k = mesh("cornea", warp(outer + c), f)
    G = Nodes("cornea"); t = G.t
    gl = t.nodes.new("ShaderNodeBsdfGlass"); gl.inputs["IOR"].default_value = 1.376; gl.inputs["Roughness"].default_value = 0.01
    tr = t.nodes.new("ShaderNodeBsdfTransparent"); mx = t.nodes.new("ShaderNodeMixShader"); lp = t.nodes.new("ShaderNodeLightPath")
    mth = t.nodes.new("ShaderNodeMath"); mth.operation = "MAXIMUM"
    t.links.new(lp.outputs["Is Shadow Ray"], mth.inputs[0]); t.links.new(lp.outputs["Is Diffuse Ray"], mth.inputs[1])
    t.links.new(mth.outputs[0], mx.inputs[0]); t.links.new(gl.outputs[0], mx.inputs[1]); t.links.new(tr.outputs[0], mx.inputs[2])
    t.links.new(mx.outputs[0], t.nodes["Material Output"].inputs["Surface"])
    k.data.materials.append(G.m)


def hairs(name, pts, radius, melanin, red, rough=0.28):
    n, k, _ = pts.shape
    cu = bpy.data.hair_curves.new(name); cu.add_curves([k] * n)
    cu.attributes["position"].data.foreach_set("vector", place(pts.reshape(-1, 3)).ravel().astype(np.float32))
    t = np.tile(np.linspace(0, 1, k), n)
    rad = cu.attributes.get("radius") or cu.attributes.new("radius", "FLOAT", "POINT")
    rad.data.foreach_set("value", (radius * S * (1 - 0.82 * t ** 2.2)).astype(np.float32))
    m = bpy.data.materials.new(name); m.use_nodes = True; tr = m.node_tree
    h = tr.nodes.new("ShaderNodeBsdfHairPrincipled"); h.parametrization = "MELANIN"
    for key, v in (("Melanin", melanin), ("Melanin Redness", red), ("Roughness", rough), ("Radial Roughness", 0.35), ("Random Color", 0.35), ("Random Roughness", 0.3), ("Coat", 0.0)):
        if key in h.inputs: h.inputs[key].default_value = v
    tr.links.new(h.outputs[0], tr.nodes["Material Output"].inputs["Surface"])
    cu.materials.append(m)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new(name, cu))


VIEWS = {"portrait": (22, 1, (2, -22, 25), 330), "front": (0, 0, (0, -18, 25), 310), "side": (88, 0, (0, -18, 5), 320),
         "eye": (14, 0, (31, 3, 80), 58), "face": (28, 0, (12, -22, 75), 170), "mouth": (30, -4, (6, -58, 95), 90), "back": (160, 6, (0, -10, -20), 320), "top": (25, 40, (0, 40, 10), 270)}


def main():
    a = sys.argv[sys.argv.index("--") + 1:]
    D = np.load(a[0]); views = a[2].split(","); size, samples = int(a[3]), int(a[4])
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    V, F, P = D["head_v"], D["head_f"], D["rest"]
    H, g = groom.grow(P, V, F)
    V = V + 0.85 * face.move("mouth-closed", P)                                          # lips together, as the game holds them at rest
    x, y = np.abs(P[:, 0]), P[:, 1]
    oil = np.clip(np.exp(-(x / 16) ** 2) * (y > -48) * (P[:, 2] > 70) + 0.6 * np.exp(-((y - 45) / 22) ** 2) * (P[:, 2] > 60), 0, 1)
    mesh("head", V, F, dict(g.M, oil=oil)).data.materials.append(skin())
    img = iris_image()
    for s in (1, -1): eyeball(s, img)
    hairs("scalp", *H["scalp"], 0.72 if WOMAN else 0.93, 0.30); hairs("brow", *H["brow"], 0.93, 0.3); hairs("lash", *H["lash"], 0.98, 0.2)
    if "stubble" in H: hairs("stubble", *H["stubble"], 0.94, 0.3)
    s = bpy.context.scene
    s.render.engine = "CYCLES"; s.cycles.samples = samples; s.cycles.use_denoising = True; s.cycles.transparent_max_bounces = 16
    p = bpy.context.preferences.addons["cycles"].preferences
    try:
        p.compute_device_type = "OPTIX"; p.get_devices()
        for d in p.devices: d.use = d.type == "OPTIX"
        s.cycles.device = "GPU"
    except Exception as e: print("no GPU", e)
    w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.30, 0.34, 0.40, 1); w.node_tree.nodes["Background"].inputs[1].default_value = 0.35
    s.view_settings.view_transform = "AgX"; s.view_settings.look = "AgX - Medium High Contrast"
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); s.collection.objects.link(cam); s.camera = cam
    lights = []
    for nm, off, up, dist, size_, power in (("key", -48, 5.5, 9, 3.0, 1150), ("fill", 60, 1, 10, 6.0, 170), ("rim", 152, 5, 8, 2.2, 330)):
        L = bpy.data.objects.new(nm, bpy.data.lights.new(nm, "AREA")); L.data.size = size_; L.data.energy = power
        if nm == "key": L.data.color = (1.0, 0.93, 0.85)
        if nm == "rim": L.data.color = (0.82, 0.90, 1.0)
        s.collection.objects.link(L); lights.append((L, off, up, dist))
    s.render.resolution_x, s.render.resolution_y = int(size * 0.86), size
    for v in views:
        ang, el, at, tall = VIEWS[v]
        at = Vector((at[0], -at[2], at[1])) * S; A, E = math.radians(ang), math.radians(el)
        d = Vector((math.sin(A) * math.cos(E), -math.cos(A) * math.cos(E), math.sin(E)))
        cam.location = at + d * 15; cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        cam.data.sensor_fit = "VERTICAL"; cam.data.sensor_height = 24; cam.data.lens = 24 * 15 / (tall * S)
        for L, off, up, dist in lights:
            B = (A if v not in ("side", "back") else math.radians(ang * 0.8)) + math.radians(off)
            L.location = Vector((math.sin(B) * dist, -math.cos(B) * dist, up)); L.rotation_euler = (-L.location).to_track_quat("-Z", "Y").to_euler()
        s.render.filepath = a[1].replace(".png", "-%s.png" % v)
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__": main()
