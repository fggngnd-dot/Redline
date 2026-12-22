"""Procedural surfaces for the Tokyo vehicles, at real scale: every pore, brush
line and stitch below is given in metres. Each surface returns a colour, a
roughness, a metalness and a height (metres); tv_bake turns those into textures.

A surface is a function of `Nodes`, a little algebra over Blender's shader nodes.
n.x n.y n.z = position in the game's frame, n.u n.v = metric texture coordinates
(u runs along a rail or round a turning, v across it).
"""
import bpy

from tv_art import ART, lin
from tv_geo import TAU


class X:
    """One value or colour in a node tree."""
    __slots__ = ("n", "s")

    def __init__(self, n, s):
        self.n, self.s = n, s

    def __add__(self, o): return self.n.m("ADD", self, o)
    __radd__ = __add__
    def __sub__(self, o): return self.n.m("SUBTRACT", self, o)
    def __rsub__(self, o): return self.n.m("SUBTRACT", o, self)
    def __mul__(self, o): return self.n.m("MULTIPLY", self, o)
    __rmul__ = __mul__
    def __truediv__(self, o): return self.n.m("DIVIDE", self, o)
    def __rtruediv__(self, o): return self.n.m("DIVIDE", o, self)


class Nodes:
    def __init__(self, nt):
        self.nt = nt
        geo = self.new("ShaderNodeNewGeometry")
        sep, sn, su = (self.new("ShaderNodeSeparateXYZ") for _ in range(3))
        nt.links.new(geo.outputs["Position"], sep.inputs[0])
        nt.links.new(geo.outputs["Normal"], sn.inputs[0])
        uv = self.new("ShaderNodeUVMap")
        uv.uv_map = "metric"
        nt.links.new(uv.outputs[0], su.inputs[0])
        self.x, self.y, self.z = X(self, sep.outputs[0]), X(self, sep.outputs[2]), self.m("MULTIPLY", X(self, sep.outputs[1]), -1.0)
        self.nx, self.ny, self.nz = X(self, sn.outputs[0]), X(self, sn.outputs[2]), self.m("MULTIPLY", X(self, sn.outputs[1]), -1.0)
        self.u, self.v = X(self, su.outputs[0]), X(self, su.outputs[1])
        self.P = self.vec(self.x, self.y, self.z)
        self._ao = {}

    def new(self, t):
        return self.nt.nodes.new(t)

    def put(self, sock, val):
        if isinstance(val, X):
            self.nt.links.new(val.s, sock)
        elif val is not None:
            if isinstance(val, str):
                val = lin(val)
            if isinstance(val, (tuple, list)) and len(sock.default_value) == 4 and len(val) == 3:
                val = (*val, 1.0)
            sock.default_value = val

    def m(self, op, a, b=None, c=None):
        k = self.new("ShaderNodeMath")
        k.operation = op
        for i, q in enumerate((a, b, c)):
            if q is not None:
                self.put(k.inputs[i], q)
        return X(self, k.outputs[0])

    def vec(self, x, y, z=0.0):
        k = self.new("ShaderNodeCombineXYZ")
        for i, q in enumerate((x, y, z)):
            self.put(k.inputs[i], q)
        return X(self, k.outputs[0])

    def noise(self, vec, scale=1.0, detail=2.0, rough=0.5, dist=0.0):
        k = self.new("ShaderNodeTexNoise")
        self.put(k.inputs["Vector"], vec)
        for nm, q in (("Scale", scale), ("Detail", detail), ("Roughness", rough), ("Distortion", dist)):
            k.inputs[nm].default_value = q
        return X(self, k.outputs[0])

    def vor(self, vec, scale=1.0, feature="F1", rnd=1.0, out="Distance"):
        k = self.new("ShaderNodeTexVoronoi")
        k.feature = feature
        self.put(k.inputs["Vector"], vec)
        k.inputs["Scale"].default_value = scale
        k.inputs["Randomness"].default_value = rnd
        return X(self, k.outputs[out])

    def ss(self, x, lo, hi, a=0.0, b=1.0):
        """Smooth step from a (at lo) to b (at hi); lo may be the larger."""
        k = self.new("ShaderNodeMapRange")
        k.interpolation_type = "SMOOTHSTEP"
        if not isinstance(lo, X) and not isinstance(hi, X) and lo > hi:
            lo, hi, a, b = hi, lo, b, a
        for i, q in enumerate((x, lo, hi, a, b)):
            self.put(k.inputs[i], q)
        return X(self, k.outputs[0])

    def clamp(self, x):
        k = self.new("ShaderNodeClamp")
        self.put(k.inputs[0], x)
        return X(self, k.outputs[0])

    def mix(self, a, b, f, mode="MIX"):
        k = self.new("ShaderNodeMix")
        k.data_type = "RGBA"
        k.blend_type = mode
        ids = {s.identifier: s for s in k.inputs}
        self.put(ids["Factor_Float"], f)
        self.put(ids["A_Color"], a)
        self.put(ids["B_Color"], b)
        return X(self, next(s for s in k.outputs if s.identifier == "Result_Color"))

    def shade(self, c, f):
        """A colour made lighter or darker by a factor."""
        k = self.new("ShaderNodeVectorMath")
        k.operation = "SCALE"
        if isinstance(c, X):
            self.put(k.inputs[0], c)
        else:
            k.inputs[0].default_value = (lin(c) if isinstance(c, str) else c)[:3]
        self.put(k.inputs["Scale"], f)
        return X(self, k.outputs[0])

    def lerp(self, a, b, f):
        return (b - a) * f + a

    def max(self, a, b): return self.m("MAXIMUM", a, b)
    def min(self, a, b): return self.m("MINIMUM", a, b)
    def abs(self, a): return self.m("ABSOLUTE", a)
    def sin(self, a): return self.m("SINE", a)
    def angle(self, a, b): return self.m("ARCTAN2", a, b)
    def radius(self, a, b): return self.m("SQRT", a * a + b * b)

    def tri(self, x, period):
        """0..1..0 across every period."""
        return self.m("PINGPONG", x, period / 2) / (period / 2)

    def ao(self, dist=0.4, inside=False, samples=12):
        key = (dist, inside)
        if key not in self._ao:
            k = self.new("ShaderNodeAmbientOcclusion")
            k.samples = samples
            k.inside = inside
            k.inputs["Distance"].default_value = dist
            self._ao[key] = X(self, k.outputs["AO"])
        return self._ao[key]

    def edges(self, w=0.004):
        """1 on outside edges and corners, 0 on flats."""
        return self.ss(self.ao(w, inside=True), 0.93, 0.5)

    def cavity(self, w=0.02):
        """1 in grooves and inside corners."""
        return self.ss(self.ao(w), 0.9, 0.35)

    def art(self, name, u, v):
        """A printed sheet; u and v in the sheet's own metres -> (colour, coverage, foil)."""
        path, foil, (x0, y0, x1, y1) = ART[name]
        co = self.vec((u - x0) / (x1 - x0), (v - y0) / (y1 - y0))
        out = []
        for p, cs in ((path, "sRGB"), (foil, "Non-Color")):
            if not p:
                out.append(X(self, self._value(0.0)))
                continue
            k = self.new("ShaderNodeTexImage")
            k.image = bpy.data.images.load(p, check_existing=True)
            k.image.colorspace_settings.name = cs
            k.interpolation = "Cubic"
            k.extension = "CLIP"
            self.put(k.inputs[0], co)
            out.append(X(self, k.outputs[0]))
            if cs == "sRGB":
                out.append(X(self, k.outputs[1]))
        return out

    def _value(self, q):
        k = self.new("ShaderNodeValue")
        k.outputs[0].default_value = q
        return k.outputs[0]


SURF = {}  # name -> function(n) -> dict(c colour, r roughness, m metalness, h height, bevel)


def surf(*names):
    def wrap(fn):
        for nm in names:
            SURF[nm] = fn
        return fn
    return wrap


NOW = {"variant": ""}  # which paint scheme is being mixed


def build_material(name):
    key = "tv_" + name + NOW["variant"]
    mt = bpy.data.materials.get(key)
    if mt:
        return mt
    if name not in SURF:
        raise KeyError("no surface called " + name)
    mt = bpy.data.materials.new(key)
    mt["surface"] = name
    mt.use_nodes = True
    nt = mt.node_tree
    nt.nodes.clear()
    n = Nodes(nt)
    d = SURF[name](n)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.name = "OUT"
    nt.nodes.new("ShaderNodeTexImage").name = "BAKE"
    e1 = nt.nodes.new("ShaderNodeEmission")
    e1.name = "PASS_color"
    n.put(e1.inputs[0], d["c"])
    arm = nt.nodes.new("ShaderNodeCombineColor")
    n.put(arm.inputs[0], n.clamp(n.ao(0.3, samples=20) * (n.ao(0.05) * 0.35 + 0.65)))
    for i, k, dflt in ((1, "r", 0.5), (2, "m", 0.0)):
        q = d.get(k, dflt)
        n.put(arm.inputs[i], n.clamp(q) if isinstance(q, X) else q)
    e2 = nt.nodes.new("ShaderNodeEmission")
    e2.name = "PASS_arm"
    nt.links.new(arm.outputs[0], e2.inputs[0])
    bs = nt.nodes.new("ShaderNodeBsdfDiffuse")
    bs.name = "PASS_normal"
    bv = nt.nodes.new("ShaderNodeBevel")
    bv.samples = 8
    bv.inputs["Radius"].default_value = d.get("bevel", 0.0008)
    nrm = bv.outputs[0]
    if d.get("h") is not None:
        bp = nt.nodes.new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = 1.0
        bp.inputs["Distance"].default_value = 1.0
        n.put(bp.inputs["Height"], d["h"])
        nt.links.new(nrm, bp.inputs["Normal"])
        nrm = bp.outputs[0]
    nt.links.new(nrm, bs.inputs["Normal"])
    nt.links.new(e1.outputs[0], out.inputs[0])
    return mt


# --- Families --------------------------------------------------------------------

def smudge(n, lo, hi):
    """Roughness that wanders the way a wiped, handled surface does."""
    a = n.noise(n.P, 9.0, 4, 0.6)
    b = n.noise(n.P, 55.0, 3, 0.6, 1.5)
    return n.ss(a * 0.65 + b * 0.35, 0.36, 0.66, lo, hi)


def wood(n, a, b, c, light, dark, gloss=(0.10, 0.24), figure=1.0):
    """Lacquered hardwood: a runs along the grain, b and c across it."""
    warp = (n.noise(n.vec(a * 2.2, b * 5.0, c * 5.0), 1.0, 2) - 0.5) * 0.035
    b2, c2 = b + warp, c + warp * 0.7
    rings = n.noise(n.vec(a * 0.7, b2 * 26.0, c2 * 26.0), 1.0, 3, 0.55)
    fine = n.noise(n.vec(a * 5.0, b2 * 420.0, c2 * 420.0), 1.0, 2, 0.6)
    ribbon = n.noise(n.vec(a * 13.0, b * 3.0, c * 3.0), 1.0, 2, 0.5, 0.6)
    pores = n.ss(n.noise(n.vec(a * 34.0, b2 * 950.0, c2 * 950.0), 1.0, 1), 0.66, 0.76)
    t = n.clamp(n.ss(rings, 0.3, 0.7) * 0.6 + n.ss(fine, 0.25, 0.75) * 0.28 + n.ss(ribbon, 0.35, 0.65) * (0.22 * figure))
    col = n.mix(dark, light, t)
    col = n.mix(col, n.shade(dark, 0.35), pores * 0.75)
    e = n.edges(0.005)
    col = n.mix(col, n.shade(light, 1.35), e * n.ss(n.noise(n.P, 40, 3), 0.45, 0.62) * 0.5)
    col = n.mix(col, n.shade(dark, 0.28), n.cavity(0.012) * 0.6)
    scratch = n.ss(n.noise(n.vec(n.x * 30 + n.z * 210, n.y * 160 + n.z * 60, n.x * 45), 1.0, 1), 0.71, 0.76)
    return dict(c=col, r=smudge(n, *gloss) + pores * 0.12 + scratch * 0.10, m=0.0, h=pores * -0.000035 + scratch * -0.00001, bevel=0.0012)


def metal(n, col, rough=(0.18, 0.34), along=None, brush=0.0, dirt="#1b130a", dirty=0.6, tarnish=None, tar=0.35, pit=0.0):
    """Bare metal. along: a coordinate ACROSS the brush lines (they run the other way)."""
    r = smudge(n, *rough)
    h = None
    c = col
    if tarnish:
        spots = n.ss(n.noise(n.P, 14.0, 5, 0.65), 0.42, 0.72)
        c = n.mix(c, tarnish, spots * tar)
    if brush and along is not None:
        k = n.noise(n.vec(along * 2600.0, n.y * 3.0 + n.x * 3.0, n.z * 3.0), 1.0, 2, 0.7)
        r = r + (k - 0.5) * brush
        c = n.shade(c, 1.0 + (k - 0.5) * brush * 0.9)
        h = (k - 0.5) * 0.000006 * brush / 0.2
    cav = n.cavity(0.012)
    c = n.mix(c, dirt, cav * dirty)
    e = n.edges(0.003)
    r = r + cav * 0.3 - e * 0.06
    if pit:
        q = n.noise(n.P, 700.0, 3, 0.6) * pit
        h = q if h is None else h + q
    return dict(c=c, r=r, m=1.0 - cav * dirty * 0.7, h=h, bevel=0.0007)


BRASS, BRASS_OLD = "#d9a950", "#7a5120"
SURF["brass"] = lambda n: metal(n, BRASS, (0.12, 0.28), tarnish=BRASS_OLD, tar=0.3)
SURF["brass_turned"] = lambda n: metal(n, BRASS, (0.14, 0.28), n.v, 0.18, tarnish=BRASS_OLD, tar=0.22)
SURF["brass_old"] = lambda n: metal(n, "#a97c37", (0.28, 0.5), tarnish="#4a2f13", tar=0.6, dirty=0.9)
SURF["chrome"] = lambda n: metal(n, "#dfe2e5", (0.04, 0.13), dirty=0.5)
SURF["chrome_turned"] = lambda n: metal(n, "#d6dadd", (0.08, 0.18), n.v, 0.14, dirty=0.5)
SURF["alu"] = lambda n: metal(n, "#c9ccd0", (0.24, 0.38), n.v, 0.22, dirty=0.45)
SURF["alu_x"] = lambda n: metal(n, "#c9ccd0", (0.24, 0.38), n.y + n.z, 0.22, dirty=0.45)
SURF["alu_y"] = lambda n: metal(n, "#c9ccd0", (0.24, 0.38), n.x + n.z, 0.22, dirty=0.45)
SURF["alu_cast"] = lambda n: metal(n, "#b9bcc0", (0.34, 0.5), dirty=0.7, pit=0.00006)
SURF["steel"] = lambda n: metal(n, "#a3a7ab", (0.25, 0.42), n.v, 0.15, tarnish="#6b655e", tar=0.35)
SURF["steel_dark"] = lambda n: metal(n, "#4a4c50", (0.34, 0.5), tarnish="#2f2a26", tar=0.4)
SURF["copper"] = lambda n: metal(n, "#d9875c", (0.18, 0.34), n.v, 0.12, tarnish="#7a3f22", tar=0.4)


def paint(n, col, gloss=(0.18, 0.34), under="#b9bcc0", under_m=1.0, chips=0.5, peel=0.00003, rust=0.0, flake=0.0):
    """Enamel over metal: orange peel, worn edges, chips, and rust that weeps down."""
    e = n.edges(0.004)
    k = n.noise(n.P, 85.0, 4, 0.7)
    chip = n.clamp(n.ss(e * 0.75 + k * 0.6, 0.96 - chips * 0.25, 1.0 - chips * 0.22) + n.ss(n.noise(n.P, 38.0, 5, 0.75), 0.80 - chips * 0.07, 0.82 - chips * 0.07))
    blot = n.noise(n.P, 3.0, 4)
    c = n.shade(col, n.ss(blot, 0.3, 0.7, 0.88, 1.08))
    cav = n.cavity(0.018)
    c = n.mix(c, n.shade(col, 0.25), cav * 0.55)
    if flake:
        sp = n.vor(n.P, 1600.0, out="Color")
        c = n.mix(c, n.shade(col, 2.2), n.ss(n.m("ADD", sp, 0.0), 0.7, 0.95) * flake)
    m = chip * under_m
    r = smudge(n, *gloss)
    h = (n.noise(n.P, 420.0, 2) - 0.5) * peel + chip * -0.00012
    c = n.mix(c, under, chip)
    if rust:
        weep = n.noise(n.vec(n.x * 55, n.y * 3.2, n.z * 55), 1.0, 4, 0.6)
        grow = n.ss(n.noise(n.P, 7.0, 5, 0.65) + cav * 0.28 + chip * 0.2, 0.74 - rust * 0.18, 0.86 - rust * 0.12)
        run = n.ss(weep + cav * 0.2, 0.68 - rust * 0.05, 0.86) * 0.55 * rust
        rc = n.mix("#7a3412", "#2e1408", n.noise(n.P, 130.0, 4, 0.7))
        c = n.mix(c, "#8a4a22", run)
        c = n.mix(c, rc, grow)
        r = n.lerp(r + run * 0.2, 0.88, grow)
        m = m * (1.0 - grow)
        h = h + grow * (n.noise(n.P, 500.0, 4, 0.7) - 0.3) * 0.0004
    return dict(c=c, r=r + chip * 0.12, m=m, h=h, bevel=0.0012)


def leather(n, col, worn, gloss=(0.34, 0.5)):
    """Hide: pebbled grain, creases that follow the padding, rubbed high spots."""
    p = n.P
    cell = n.vor(p, 780.0, "DISTANCE_TO_EDGE")
    grain = n.ss(cell, 0.0, 0.16)
    big = n.noise(p, 28.0, 4, 0.6)
    crease = n.ss(n.abs(n.noise(p, 34.0, 3, 0.55, 1.2) - 0.5), 0.018, 0.0) * n.ss(n.noise(p, 6.0, 2), 0.46, 0.66)
    rub = n.ss(n.ao(0.02, inside=True), 0.9, 0.5) * 0.6 + n.ss(n.noise(p, 11.0, 4, 0.6), 0.5, 0.78) * 0.35
    c = n.shade(col, n.ss(big, 0.3, 0.7, 0.82, 1.12))
    c = n.mix(c, worn, n.clamp(rub) * 0.45)
    c = n.mix(n.shade(col, 0.32), c, grain * 0.55 + 0.45)
    c = n.mix(c, n.shade(col, 0.22), crease * 0.55)
    c = n.mix(c, n.shade(col, 0.14), n.cavity(0.012) * 0.8)
    return dict(c=c, r=smudge(n, *gloss) - n.clamp(rub) * 0.08 + (1.0 - grain) * 0.12, h=grain * 0.00007 + crease * -0.00025 + big * 0.0003, bevel=0.001)



SURF.pop("copper", None)

# --- Vehicles ------------------------------------------------------------------------

FINISH = {}  # scheme name -> how its paint is kept
LIVERY = {}  # scheme name -> function(n) -> colour


def road_dirt(n, low=0.18, high=0.75):
    """0..1: the film thrown up by a day's wet streets, thick at the sills, streaked upward."""
    k = n.noise(n.P, 6.0, 5, 0.6) * 0.6 + n.noise(n.vec(n.x * 26, n.y * 5, n.z * 26), 1.0, 4, 0.6) * 0.4
    return n.clamp(n.ss(n.y + (k - 0.5) * 0.45, high, low))


def coat(n, col, gloss=(0.07, 0.17), dirt=0.55, chips=0.25, low=0.18, high=0.7, rust=0.0, dirtcol="#4b4238", fade=0.0, rivets=None):
    """Stoved enamel, waxed by hand and driven all day."""
    blot = n.noise(n.P, 2.0, 3)
    c = n.shade(col, n.ss(blot, 0.3, 0.7, 0.95, 1.04))
    c = n.mix(c, n.shade(col, 0.10), n.cavity(0.011) * 0.92)
    r = smudge(n, *gloss)
    if fade:
        c = n.mix(c, "#8f8b80", n.ss(n.noise(n.P, 3.5, 5, 0.65), 0.4, 0.75) * fade)
        r = r + fade * 0.25
    d = road_dirt(n, low, high) * dirt
    c = n.mix(c, dirtcol, d * 0.75)
    e = n.edges(0.003)
    k = n.noise(n.P, 95.0, 4, 0.7)
    chip = n.ss(e * 0.55 + k * 0.7, 0.98 - chips * 0.3, 1.02 - chips * 0.28)
    c = n.mix(c, "#5b3a28", chip)
    r = r + d * 0.42 + chip * 0.3
    h = (n.noise(n.P, 380.0, 2) - 0.5) * 0.000015 + chip * -0.0001
    if rivets:  # (heights of the rows, spacing along the body)
        rows, pitch = rivets
        near = None
        for y in rows:
            q = n.radius(n.y - y, (n.m("PINGPONG", n.z, pitch / 2)))
            near = q if near is None else n.min(near, q)
        h = h + n.ss(near, 0.0085, 0.004) * 0.0022
    if rust:
        cav = n.cavity(0.03)
        g = n.ss(n.noise(n.P, 9.0, 5, 0.68) + cav * 0.25 + d * 0.12, 0.76 - rust * 0.16, 0.86 - rust * 0.12)
        run = n.ss(n.noise(n.vec(n.x * 48, n.y * 3.0, n.z * 48), 1.0, 4, 0.6) + cav * 0.2, 0.68, 0.88) * 0.5 * rust
        rc = n.mix("#7a3412", "#2e1408", n.noise(n.P, 130.0, 4, 0.7))
        c = n.mix(n.mix(c, "#82451f", run), rc, g)
        r = n.lerp(r + run * 0.2, 0.88, g)
        h = h + g * n.noise(n.P, 500.0, 4, 0.7) * 0.0003
    return dict(c=c, r=r, m=0.0, h=h, bevel=0.0015)


def livery(scheme):
    f = LIVERY[scheme]
    return f(NOW["variant"])


def paintwork(name, scheme, **kw):
    """scheme(n, variant) -> colour"""
    LIVERY[name] = scheme
    FINISH[name] = kw
    SURF["paint_" + name] = lambda n: coat(n, scheme(n, NOW["variant"]), **kw)


def decal(name, sheet, scheme=None, base="#ffffff", rough=None, **kw):
    """A painted or printed sheet laid over the bodywork, or on a plain base."""
    def f(n):
        ink, cover, _ = n.art(sheet, n.u, n.v)
        under = LIVERY[scheme](n, NOW["variant"]) if scheme else base
        return coat(n, n.mix(under, ink, cover), **{"gloss": rough or (0.12, 0.25), **(FINISH.get(scheme) or {"chips": 0.1}), **kw})
    SURF["sheet_" + name] = f


def sheet_glow(name, sheet, base):
    def f(n):
        ink, cover, _ = n.art(sheet, n.u, n.v)
        return dict(c=n.mix(base, ink, cover), r=0.3)
    SURF["sheet_" + name] = f


def dull(col, rough=(0.55, 0.8), col2=None, scale=20.0, h=0.00003, hs=300.0, dirt=0.4):
    def f(n):
        c = n.mix(col, col2, n.ss(n.noise(n.P, scale, 4), 0.35, 0.7)) if col2 else n.shade(col, n.ss(n.noise(n.P, scale, 4), 0.3, 0.7, 0.85, 1.12))
        c = n.mix(c, "#241f1a", n.cavity(0.02) * dirt)
        return dict(c=c, r=smudge(n, *rough), h=(n.noise(n.P, hs, 3) - 0.5) * h, bevel=0.0012)
    return f


SURF["chrome"] = lambda n: metal(n, "#dcdfe2", (0.05, 0.14), dirty=0.55)
SURF["alu"] = lambda n: metal(n, "#c4c7ca", (0.25, 0.4), dirty=0.5)
SURF["steel_dark"] = lambda n: metal(n, "#4a4c50", (0.36, 0.55), tarnish="#2f2a26", tar=0.5)
SURF["reflector"] = lambda n: dict(c="#e6e8ea", r=0.12, m=1.0)
SURF["tyre"] = lambda n: tyre(n)
SURF["rubber"] = dull("#161514", (0.6, 0.85), "#262421")
SURF["under"] = dull("#15130f", (0.8, 0.95), "#2c241b", 12.0, 0.0004)
SURF["chassis"] = dull("#1b1a19", (0.5, 0.75), "#3a2a1e", 14.0, 0.0002)
SURF["black_enamel"] = lambda n: coat(n, "#0d0d0e", gloss=(0.12, 0.28))
SURF["dash_grey"] = lambda n: coat(n, "#7f8583", dirt=0.0)
SURF["cream_plastic"] = dull("#ddd3b8", (0.2, 0.35), hs=60.0, h=0.00001)
SURF["black_plastic"] = dull("#121212", (0.25, 0.45), hs=200.0, h=0.00001)
SURF["headlining"] = lambda n: dict(c=n.mix("#c9c2ae", "#a89f88", n.ss(n.noise(n.P, 8, 4), 0.4, 0.75)), r=0.85, h=n.ss(n.vor(n.P, 160.0), 0.0, 0.3) * 0.0002)
SURF["floor_rubber"] = lambda n: dict(c=n.mix("#23211f", "#4a443c", n.ss(n.noise(n.P, 9, 5), 0.42, 0.75)), r=smudge(n, 0.6, 0.85), h=n.ss(n.tri(n.x, 0.02), 0.4, 0.6) * 0.0008)
SURF["lace"] = lambda n: lace(n)
SURF["canvas"] = lambda n: canvas(n, "#5d6a55")
SURF["canvas_white"] = lambda n: canvas(n, "#cfc8b4")
SURF["rope"] = lambda n: dict(c=n.mix("#9c8455", "#5c4a2c", n.ss(n.tri(n.u + n.v * 1.5, 0.02), 0.1, 0.6)), r=0.92, h=n.tri(n.u + n.v * 1.5, 0.02) * 0.001)
SURF["cane"] = lambda n: dict(c=n.mix("#a98b55", "#6d5530", n.ss(n.tri(n.x, 0.012) * n.tri(n.z + n.y, 0.012), 0.15, 0.4)), r=0.6, h=n.tri(n.x, 0.012) * 0.0005)
SURF["brass"] = lambda n: metal(n, BRASS, (0.16, 0.34), tarnish=BRASS_OLD, tar=0.45)
SURF["bronze"] = lambda n: metal(n, "#9a7a45", (0.25, 0.5), tarnish="#3d5a48", tar=0.5)
SURF["interior_lamp"] = lambda n: dict(c="#fff1d2", r=0.4)
SURF["cool_lamp"] = lambda n: dict(c="#eaf3f0", r=0.4)
SURF["amber_glow"] = lambda n: dict(c="#ff9a2a", r=0.4)
SURF["mirror"] = lambda n: dict(c="#d8dde0", r=0.04, m=1.0)


def vinyl(col, worn):
    def f(n):
        d = leather(n, col, worn, (0.3, 0.46))
        return d
    return f


for _k, _a, _b in (("red", "#6e1a1c", "#96504a"), ("blue", "#2b4660", "#5f7a8e"), ("green", "#2f4d3d", "#647f6c"), ("grey", "#6b6a66", "#8f8d86"), ("black", "#171616", "#3c3834"), ("tan", "#8a6a48", "#ab916d"), ("moquette", "#1f4a3c", "#4b6f5e")):
    SURF["vinyl_" + _k] = vinyl(_a, _b)


@surf("moquette")
def _(n):
    """Tram-seat plush: short pile, rubbed along the front edge."""
    f = n.noise(n.P, 900.0, 2, 0.7)
    c = n.shade("#1d5a46", n.ss(f, 0.3, 0.7, 0.75, 1.2) * n.ss(n.noise(n.P, 5.0, 4), 0.3, 0.7, 0.88, 1.08))
    c = n.mix(c, "#5b7f6c", n.edges(0.02) * 0.4)
    return dict(c=n.mix(c, "#0c1c16", n.cavity(0.02) * 0.6), r=0.93, h=f * 0.0004)


def tyre(n):
    """u runs round the tread, v across the section: ribs, sipes and a scuffed sidewall."""
    rr = n.radius(n.y, n.z)
    c = n.mix("#141312", "#2b2926", n.ss(n.noise(n.P, 26.0, 5, 0.65), 0.4, 0.75))
    return dict(c=n.mix(c, "#3d362d", n.ss(n.noise(n.P, 12.0, 5, 0.6), 0.5, 0.8) * 0.5), r=smudge(n, 0.68, 0.9), h=n.noise(n.P, 220.0, 3) * 0.00025, bevel=0.002)


def tread(n):
    """The road face: zig-zag ribs."""
    zz = n.tri(n.u, 0.028) * 0.007
    g = n.ss(n.tri(n.v + zz, 0.026), 0.30, 0.18)
    s = n.ss(n.tri(n.u + n.v * 0.4, 0.024), 0.10, 0.05) * 0.5
    k = n.max(g, s)
    c = n.mix(n.mix("#1d1b19", "#38332c", n.ss(n.noise(n.P, 20.0, 5), 0.4, 0.7)), "#080706", k)
    return dict(c=c, r=smudge(n, 0.7, 0.92), h=k * -0.004, bevel=0.002)


SURF["tread"] = tread


def lace(n):
    """White cotton seat covers, pressed every morning."""
    w = n.vor(n.P, 240.0, "DISTANCE_TO_EDGE")
    hole = n.ss(w, 0.10, 0.22)
    c = n.mix("#ece9df", "#a7a294", hole * 0.55)
    return dict(c=n.mix(c, "#8d8574", n.cavity(0.03) * 0.5), r=0.93, h=hole * -0.0005 + n.noise(n.P, 18, 3) * 0.002)


def canvas(n, col):
    w = n.tri(n.u, 0.0035) * n.tri(n.v, 0.0035)
    fold = n.noise(n.vec(n.x * 3, n.y * 9, n.z * 3), 1.0, 4, 0.6)
    c = n.shade(col, n.ss(fold, 0.3, 0.7, 0.72, 1.12))
    c = n.mix(c, n.shade(col, 0.45), n.ss(n.noise(n.P, 3.0, 5, 0.65), 0.5, 0.75) * 0.5)
    return dict(c=c, r=0.88, h=w * 0.0003 + fold * 0.006)


def planks(axis, across, light, dark, width=0.11, gloss=(0.45, 0.7), bare=0.3):
    """Boards laid edge to edge: `axis` runs along them, `across` counts them."""
    def f(n):
        g = {"x": n.x, "y": n.y, "z": n.z}
        a, b = g[axis], g[across]
        other = g[({"x", "y", "z"} - {axis, across}).pop()]
        i = n.m("FLOOR", b / width)
        d = wood(n, a + i * 3.7, b, other + i * 1.3, light, dark, gloss, 0.6)
        seam = n.ss(n.tri(b, width), 0.075, 0.035)
        tone = n.noise(n.vec(i * 7.3, 0.5, 0.5), 1.0, 0)
        c = n.shade(d["c"], n.ss(tone, 0.3, 0.7, 0.78, 1.18))
        wear = n.ss(n.noise(n.P, 4.0, 5, 0.65), 0.45, 0.75) * bare
        c = n.mix(c, "#7d776b", wear)
        return dict(c=n.mix(c, "#0f0b08", seam), r=d["r"] + wear * 0.25, h=d["h"] * 3.0 + seam * -0.004, bevel=0.002)
    return f


SURF["bed_boards"] = planks("z", "x", "#8c7350", "#4c3a26", 0.14, bare=0.6)
SURF["tram_floor"] = planks("z", "x", "#6b4c30", "#35231a", 0.09, bare=0.25)
SURF["deck_teak"] = planks("z", "x", "#9c7446", "#5b3d20", 0.07, bare=0.45)
SURF["varnish_z"] = lambda n: wood(n, n.z, n.y, n.x, "#8d5227", "#44200d", (0.10, 0.22))
SURF["varnish_x"] = lambda n: wood(n, n.x, n.y, n.z, "#8d5227", "#44200d", (0.10, 0.22))
SURF["varnish_y"] = lambda n: wood(n, n.y, n.x, n.z, "#8d5227", "#44200d", (0.10, 0.22))
SURF["crate_wood"] = lambda n: wood(n, n.z + n.x * 0.2, n.y, n.x, "#b39565", "#6e5532", (0.6, 0.85))
SURF["hull_planks"] = lambda n: hull(n)
SURF["galv"] = lambda n: metal(n, "#8f9494", (0.38, 0.6), tarnish="#6a5a48", tar=0.5, dirty=0.8)


def hull(n):
    """Painted planking: red below the water, a white boot line, dark green topsides."""
    c = n.mix("#7c2a1e", "#c9c4b2", n.ss(n.y, 0.06, 0.065))
    c = n.mix(c, LIVERY["launch"](n, NOW["variant"]), n.ss(n.y, 0.14, 0.145))
    d = coat(n, c, gloss=(0.2, 0.38), chips=0.7, dirt=0.35, low=0.0, high=0.5, rust=0.12, dirtcol="#39402f")
    seam = n.ss(n.tri(n.v, 0.13), 0.05, 0.02)
    d["c"] = n.mix(d["c"], "#12100d", seam * 0.45)
    d["h"] = d["h"] + seam * -0.002 + n.noise(n.vec(n.u * 1.5, n.v * 30, 0.0), 1.0, 2) * 0.0008
    return d
SURF["whitewall"] = lambda n: dict(c=n.mix("#d9d4c6", "#8d8576", n.ss(n.noise(n.P, 14, 5, 0.65), 0.45, 0.8)), r=0.7)


def use(scheme):
    """Every plain "paint" on the vehicle being built now is this scheme."""
    SURF["paint"] = SURF["paint_" + scheme]
SURF["slotblack"] = lambda n: dict(c="#060505", r=0.7, m=0.0)
