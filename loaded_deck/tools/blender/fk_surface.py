"""Procedural surfaces for the Fathom Club kit, at real scale: every pore, brush
line and stitch below is given in metres. Each surface returns a colour, a
roughness, a metalness and a height (metres); fk_bake turns those into textures.

A surface is a function of `Nodes`, a little algebra over Blender's shader nodes.
n.x n.y n.z = position in the game's frame, n.u n.v = metric texture coordinates
(u runs along a rail or round a turning, v across it).
"""
import bpy

from fk_art import ART, lin
from fk_geo import TAU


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


def build_material(name):
    mt = bpy.data.materials.get("fk_" + name)
    if mt:
        return mt
    if name not in SURF:
        raise KeyError("no surface called " + name)
    mt = bpy.data.materials.new("fk_" + name)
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


MAHOG = ("#6b2a16", "#2c0d07")
WALNUT = ("#6a4427", "#2a170c")
SATIN = ("#b67a3a", "#7a4a1e")

for _ax, _f in {"x": lambda n: (n.x, n.y, n.z), "y": lambda n: (n.y, n.x, n.z), "z": lambda n: (n.z, n.x, n.y), "u": lambda n: (n.u, n.v, n.v * 0.3)}.items():
    SURF["mahog_" + _ax] = lambda n, f=_f: wood(n, *f(n), *MAHOG)
    SURF["walnut_" + _ax] = lambda n, f=_f: wood(n, *f(n), *WALNUT)
    SURF["satin_" + _ax] = lambda n, f=_f: wood(n, *f(n), *SATIN, figure=2.0)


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


TEAL, OX, CREAM = "#0b4a50", "#5a0f16", "#e8dcc0"
SURF["enamel_teal"] = lambda n: paint(n, TEAL, (0.12, 0.26), chips=0.3)
SURF["enamel_ox"] = lambda n: paint(n, OX, (0.12, 0.26), chips=0.3)
SURF["enamel_cream"] = lambda n: paint(n, CREAM, (0.16, 0.3), chips=0.3)
SURF["enamel_black"] = lambda n: paint(n, "#0c0c0e", (0.1, 0.24), chips=0.35)
SURF["ship_grey"] = lambda n: paint(n, "#8d9a94", (0.34, 0.52), "#6d5140", 0.0, 0.75, 0.00008, rust=0.55)
SURF["ship_white"] = lambda n: paint(n, "#cfd0c4", (0.3, 0.48), "#6d5140", 0.0, 0.7, 0.00008, rust=0.5)
SURF["ship_red"] = lambda n: paint(n, "#a01c14", (0.26, 0.42), "#77716a", 1.0, 0.95, 0.00006, rust=0.3)
SURF["ship_green"] = lambda n: paint(n, "#2c6b4c", (0.3, 0.46), "#6d5140", 0.0, 0.8, 0.00008, rust=0.5)
SURF["lacquer_black"] = lambda n: dict(c=n.mix("#0a0908", "#020202", n.cavity(0.01)), r=smudge(n, 0.05, 0.17), h=(n.noise(n.P, 60, 2) - 0.5) * 0.00002, bevel=0.0015)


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


SURF["leather_ox"] = lambda n: leather(n, "#5c0f15", "#8e3a30")
SURF["leather_teal"] = lambda n: leather(n, "#0d454b", "#3c7b7c")
SURF["leather_black"] = lambda n: leather(n, "#141212", "#3a3430")
SURF["leather_cream"] = lambda n: leather(n, "#d8c8a4", "#b39a6c")


def felt(n, col, wear=None):
    """Baize: combed wool fibres, a nap that catches light, chalky wear."""
    f1 = n.noise(n.vec(n.x * 1900, n.y * 1900, n.z * 520), 1.0, 2, 0.7, 0.8)
    f2 = n.noise(n.vec(n.x * 620, n.y * 1500, n.z * 2100), 1.0, 2, 0.7, 0.8)
    fib = f1 * 0.5 + f2 * 0.5
    nap = n.noise(n.P, 5.0, 4, 0.55)
    c = n.shade(col, n.ss(fib, 0.3, 0.7, 0.74, 1.2) * n.ss(nap, 0.3, 0.7, 0.94, 1.04))
    fuzz = n.ss(n.vor(n.P, 310.0), 0.10, 0.03) * n.ss(n.noise(n.P, 90.0, 1), 0.62, 0.7)
    c = n.mix(c, "#8d938c", fuzz * 0.25)
    if wear is not None:
        c = n.mix(c, "#9aa08e", wear * 0.045)
    return dict(c=c, r=n.ss(fib, 0.3, 0.7, 0.86, 0.99), h=fib * 0.00022, bevel=0.0015)


def printed_felt(n, sheet, base, u, v, wear=None):
    """Baize with a screen-printed layout: ink sits on the fibres and thins where hands rub."""
    ink, cover, _ = n.art(sheet, u, v)
    thin = n.ss(n.noise(n.P, 420.0, 3, 0.7), 0.24, 0.42, 0.72, 1.0) * n.ss(n.noise(n.P, 4.0, 5, 0.6), 0.25, 0.5, 0.86, 1.0)
    d = felt(n, n.mix(base, ink, cover * thin), wear)
    d["r"] = d["r"] - cover * 0.10
    d["h"] = d["h"] * (1.0 - cover * 0.35) + cover * 0.00005
    return d


@surf("rubber_black")
def _(n):
    return dict(c=n.mix("#121212", "#2c2a28", n.ss(n.noise(n.P, 30, 4), 0.45, 0.75)), r=smudge(n, 0.6, 0.85), h=n.noise(n.P, 900, 2) * 0.00005)


@surf("gasket")
def _(n):
    return dict(c=n.mix("#1a1815", "#4b443a", n.ss(n.noise(n.P, 60, 4), 0.45, 0.75)), r=0.85, h=n.noise(n.P, 500, 3) * 0.0001)


@surf("slotblack")
def _(n):
    return dict(c="#060505", r=0.7, m=0.0)


@surf("bakelite")
def _(n):
    return dict(c=n.mix("#0d0b0a", "#241612", n.ss(n.noise(n.P, 45, 5, 0.6, 2.0), 0.4, 0.75)), r=smudge(n, 0.14, 0.3), h=(n.noise(n.P, 300, 2) - 0.5) * 0.00001, bevel=0.001)


@surf("bakelite_red")
def _(n):
    return dict(c=n.mix("#a3100e", "#5d0707", n.ss(n.noise(n.P, 38, 4, 0.6, 2.5), 0.35, 0.7)), r=smudge(n, 0.08, 0.2), bevel=0.001)


@surf("ivory")
def _(n):
    return dict(c=n.mix(n.mix("#efe4c6", "#dcc795", n.ss(n.noise(n.P, 26, 4), 0.35, 0.75)), "#7d5f33", n.cavity(0.006) * 0.6), r=smudge(n, 0.16, 0.3), bevel=0.0008)


@surf("terrazzo")
def _(n):
    k = n.vor(n.P, 130.0, out="Color")
    chips = n.ss(n.vor(n.P, 130.0, "DISTANCE_TO_EDGE"), 0.03, 0.08)
    c = n.mix("#1a3034", n.mix("#0f5a60", "#d8ceb4", n.ss(k, 0.3, 0.7)), chips)
    return dict(c=c, r=smudge(n, 0.12, 0.26), bevel=0.0015)


@surf("cloth_dark")
def _(n):
    w = n.sin(n.x * 5200) * n.sin(n.z * 5200 + n.y * 5200)
    return dict(c=n.shade("#141313", n.ss(w, -1, 1, 0.6, 1.4)), r=0.95, h=w * 0.0001)


# Parts the game draws as see-through panes: their texture is only a fallback tint.
@surf("pane")
def _(n):
    return dict(c="#dfeceb", r=smudge(n, 0.03, 0.09), m=0.0)


# Parts the game draws as lights: the colour is the light's.
SURF["glow_warm"] = lambda n: dict(c=n.mix("#ffd59a", "#ffb765", n.ss(n.noise(n.P, 20, 2), 0.3, 0.7)), r=0.4)
SURF["glow_red"] = lambda n: dict(c="#ff3a1e", r=0.4)
SURF["glow_green"] = lambda n: dict(c="#39ff8a", r=0.4)
